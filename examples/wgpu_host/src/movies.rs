//! MovieTextures: opened and decoded on worker threads, drawn from textures
//! that take each new picture in place.
use crate::{
    feed::{Asset, Assets},
    gpu::{Gpu, write},
    images::{Image, mipmaps},
};
use anyhow::Result;
use std::{
    cell::{Cell, RefCell},
    collections::VecDeque,
    sync::{Arc, Condvar, Mutex, MutexGuard, PoisonError, Weak},
    thread,
};
use wgpu::Texture;
use x3d::{Movie, MovieSource, MovieTexture};

/// What the open movies of one world may hold: the files and their pictures.
const MEMORY: u64 = 1 << 30;
const WORKERS: usize = 4;

struct Picture {
    size: [u32; 2],
    rgba: Vec<u8>,
    time: f64,
}

/// A movie file on its way or open. The session's thread asks for a time and
/// takes what is ready; one worker at a time has the movie.
#[derive(Default)]
struct State {
    movie: Option<Movie>,
    picture: Option<Arc<Picture>>,
    /// The time asked for last, if it still has to be decoded.
    wanted: Option<f64>,
    /// A worker has it or will.
    busy: bool,
    stage: Stage,
}
#[derive(Default)]
enum Stage {
    #[default]
    Opening,
    /// The session's thread has not yet looked at how it went.
    Settled(Result<MovieSource, String>),
    Open,
    Failed,
}

pub(crate) struct Player {
    /// Its place among the session's players, from 1.
    number: u64,
    source: MovieTexture,
    state: Mutex<State>,
    ready: Condvar,
    screens: Mutex<Vec<Screen>>,
    /// Bytes counted against [`MEMORY`].
    held: Mutex<u64>,
    pool: Arc<Pool>,
}
/// A place in a texture that shows the movie.
struct Screen {
    device: wgpu::Device,
    texture: Weak<Texture>,
    origin: [u32; 3],
    shown: f64,
}

fn lock<T>(mutex: &Mutex<T>) -> MutexGuard<'_, T> {
    mutex.lock().unwrap_or_else(PoisonError::into_inner)
}

impl Drop for Player {
    fn drop(&mut self) {
        *lock(&self.pool.held) -= *lock(&self.held);
    }
}
impl Player {
    /// Keeps the picture at `origin` of `texture` up to date. It shows the one
    /// of the time `shown` now.
    pub(crate) fn follow(&self, g: &Gpu, texture: &Arc<Texture>, origin: [u32; 3], shown: f64) {
        lock(&self.screens).push(Screen {
            device: g.device.clone(),
            texture: Arc::downgrade(texture),
            origin,
            shown,
        });
    }

    fn screens(&self) -> MutexGuard<'_, Vec<Screen>> {
        let mut screens = lock(&self.screens);
        screens.retain(|s| s.texture.strong_count() > 0);
        screens
    }

    fn reserve(&self, bytes: u64) -> bool {
        let mut total = lock(&self.pool.held);
        let fits = total.checked_add(bytes).is_some_and(|sum| sum <= MEMORY);
        if fits {
            *total += bytes;
            *lock(&self.held) += bytes;
        }
        fits
    }

    // The first url that is a movie. None while one is still on its way.
    fn open(&self, assets: &dyn Assets) -> Option<Result<Movie, String>> {
        let mut problem = String::new();
        for url in &self.source.urls {
            let bytes = match assets.read(&self.source.base, url, self.source.refresh) {
                Asset::Ready(bytes) => bytes,
                Asset::Pending | Asset::Old(_) => return None,
                Asset::Failed => continue,
            };
            // Three planar frames in the decoder, and its picture, the newest
            // and the one before as RGBA.
            let cost = |m: &Movie| {
                let [w, h] = m.info().size.map(u64::from);
                bytes.len() as u64 + w * h * 16
            };
            match Movie::open(&bytes) {
                Ok(movie) if self.reserve(cost(&movie)) => return Some(Ok(movie)),
                Ok(_) => problem = format!("{url}: the world's movies need too much memory"),
                Err(error) => problem = format!("{url}: {error}"),
            }
        }
        Some(Err(problem))
    }

    fn work(&self, assets: &dyn Assets) {
        let mut state = lock(&self.state);
        if matches!(state.stage, Stage::Opening) {
            drop(state);
            let opened = self.open(assets);
            state = lock(&self.state);
            match opened {
                // Asked again at the next tick.
                None => {}
                Some(Ok(movie)) => {
                    state.stage = Stage::Settled(Ok(movie.source()));
                    state.movie = Some(movie);
                }
                Some(Err(problem)) => state.stage = Stage::Settled(Err(problem)),
            }
        }
        while let Some(time) = state.wanted.take()
            && let Some(mut movie) = state.movie.take()
        {
            let last = state.picture.as_ref().map(|p| p.time);
            drop(state);
            let size = movie.info().size;
            // A movie that no longer decodes keeps its last picture.
            let picture = movie.frame(time).ok().filter(|f| Some(f.time) != last);
            let picture = picture.map(|frame| {
                Arc::new(Picture {
                    size,
                    rgba: frame.rgba.to_vec(),
                    time: frame.time,
                })
            });
            state = lock(&self.state);
            state.movie = Some(movie);
            state.picture = picture.or(state.picture.take());
        }
        state.busy = false;
        drop(state);
        self.ready.notify_all();
    }
}

#[derive(Default)]
struct Pool {
    queue: Mutex<(VecDeque<Weak<Player>>, bool)>,
    wake: Condvar,
    held: Mutex<u64>,
}
impl Pool {
    fn run(&self, assets: &dyn Assets) {
        loop {
            let mut queue = lock(&self.queue);
            let player = loop {
                if queue.1 {
                    return;
                }
                if let Some(player) = queue.0.pop_front() {
                    break player;
                }
                queue = (self.wake.wait(queue)).unwrap_or_else(PoisonError::into_inner);
            };
            drop(queue);
            // A movie that has left the world is not worth decoding.
            if let Some(player) = player.upgrade() {
                player.work(assets);
            }
        }
    }
}

/// A MovieTexture. After autoRefresh its movie plays on until `next` has opened,
/// and for good if that fails.
struct Slot {
    player: Arc<Player>,
    next: Option<Arc<Player>>,
}
impl Slot {
    fn newest(&self) -> &Arc<Player> {
        self.next.as_ref().unwrap_or(&self.player)
    }
}

/// The movies of one session.
pub struct Movies {
    pool: Arc<Pool>,
    assets: Arc<dyn Assets>,
    workers: Cell<usize>,
    slots: RefCell<Vec<Slot>>,
    /// Players there have been.
    players: Cell<u64>,
    /// Movies that something draws have opened since the start.
    epoch: Cell<u64>,
    /// The movies a scene was read without.
    missing: RefCell<Vec<u64>>,
    problems: RefCell<Vec<String>>,
}
impl Drop for Movies {
    fn drop(&mut self) {
        // A worker may be far into a file. It ends when it is done with that.
        lock(&self.pool.queue).1 = true;
        self.pool.wake.notify_all();
    }
}

impl Movies {
    pub(crate) fn new(assets: Arc<dyn Assets>) -> Self {
        Self {
            pool: Arc::default(),
            assets,
            workers: Cell::default(),
            slots: RefCell::default(),
            players: Cell::default(),
            epoch: Cell::default(),
            missing: RefCell::default(),
            problems: RefCell::default(),
        }
    }

    /// Changes when a movie has a first picture for a scene that was read
    /// without it.
    pub(crate) fn epoch(&self) -> u64 {
        self.epoch.get()
    }

    fn player(&self, source: MovieTexture) -> Arc<Player> {
        let stage = if source.urls.is_empty() {
            Stage::Failed
        } else {
            Stage::Opening
        };
        self.players.set(self.players.get() + 1);
        Arc::new(Player {
            number: self.players.get(),
            source,
            state: Mutex::new(State {
                stage,
                ..Default::default()
            }),
            ready: Condvar::new(),
            screens: Mutex::default(),
            held: Mutex::default(),
            pool: self.pool.clone(),
        })
    }

    // Has a worker bring the player to `time`, or on its way there.
    fn ask(&self, player: &Arc<Player>, time: f64) {
        let mut state = lock(&player.state);
        state.wanted = Some(time);
        if std::mem::replace(&mut state.busy, true) {
            return;
        }
        drop(state);
        let mut queue = lock(&self.pool.queue);
        queue.0.push_back(Arc::downgrade(player));
        let workers = self.workers.get();
        if workers == 0 || (workers < WORKERS && queue.0.len() > 1) {
            let (pool, assets) = (self.pool.clone(), self.assets.clone());
            let run = move || pool.run(&*assets);
            if (thread::Builder::new().name("movie".into()).spawn(run)).is_ok() {
                self.workers.set(workers + 1);
            }
        }
        self.pool.wake.notify_one();
    }

    /// Takes up the movies of the last tick: opens new ones, gives the session
    /// those that have opened, and asks for the pictures of those on screen, or
    /// of `all`. True when the world has learned of a movie's duration.
    pub(crate) fn step(&self, world: &RefCell<x3d::Session>, all: bool) -> Result<bool> {
        let list = world.borrow().movies()?;
        let mut slots = self.slots.borrow_mut();
        if list.is_empty() && slots.is_empty() {
            return Ok(false);
        }
        let mut opened = false;
        let mut old = std::mem::take(&mut *slots);
        let mut missing = self.missing.borrow_mut();
        missing.retain(|key| list.iter().any(|m| m.key == *key));
        for source in list {
            let time = source.time;
            let found = old.iter().position(|s| s.player.source.same_node(&source));
            let mut slot = match found.map(|i| old.swap_remove(i)) {
                Some(mut slot) => {
                    let last = &slot.newest().source;
                    if !last.same_source(&source) {
                        if last.urls == source.urls && last.base == source.base {
                            slot.next = Some(self.player(source));
                        } else {
                            // Another movie: the old one is silent from now on.
                            self.give(world, &source, None)?;
                            slot = Slot {
                                player: self.player(source),
                                next: None,
                            };
                        }
                    }
                    slot
                }
                None => Slot {
                    player: self.player(source),
                    next: None,
                },
            };
            if let Some(next) = &slot.next
                && let Some(movie) = self.settled(next)
            {
                self.give(world, &next.source, Some(&movie))?;
                let key = next.source.key;
                if !slot.player.screens().is_empty() && !missing.contains(&key) {
                    missing.push(key);
                }
                slot.player = next.clone();
                slot.next = None;
                opened = true;
            } else if let Some(movie) = self.settled(&slot.player) {
                self.give(world, &slot.player.source, Some(&movie))?;
                opened = true;
            }
            for player in slot.next.iter().chain([&slot.player]) {
                let key = player.source.key;
                let state = lock(&player.state);
                let (open, waiting) = (
                    matches!(state.stage, Stage::Open),
                    matches!(state.stage, Stage::Opening),
                );
                let drawn = open && missing.contains(&key);
                if drawn && state.picture.is_some() {
                    self.epoch.set(self.epoch.get() + 1);
                    missing.retain(|k| *k != key);
                }
                drop(state);
                if waiting || (open && (all || drawn || !player.screens().is_empty())) {
                    self.ask(player, time);
                }
            }
            slots.push(slot);
        }
        Ok(opened)
    }

    // The movie, once, when it has opened. Notes why it did not.
    fn settled(&self, player: &Player) -> Option<MovieSource> {
        let mut state = lock(&player.state);
        if !matches!(state.stage, Stage::Settled(_)) {
            return None;
        }
        let Stage::Settled(result) = std::mem::replace(&mut state.stage, Stage::Failed) else {
            unreachable!("checked above")
        };
        match result {
            Ok(movie) => {
                state.stage = Stage::Open;
                Some(movie)
            }
            Err(problem) => {
                let mut problems = self.problems.borrow_mut();
                if !problem.is_empty() && problems.len() < 100 {
                    problems.push(problem);
                }
                None
            }
        }
    }

    fn give(
        &self,
        world: &RefCell<x3d::Session>,
        to: &MovieTexture,
        movie: Option<&MovieSource>,
    ) -> Result<()> {
        Ok(world.borrow_mut().set_movie(to, movie)?)
    }

    /// Waits until every movie has the picture of the last tick, for an image
    /// of one moment. Movies whose file is still on its way are left out. True
    /// when the world has learned of a duration, which can change that moment.
    pub(crate) fn settle(&self, world: &RefCell<x3d::Session>) -> Result<bool> {
        let opened = self.step(world, true)?;
        for slot in &*self.slots.borrow() {
            let player = slot.newest();
            let state = player.ready.wait_while(lock(&player.state), |s| s.busy);
            drop(state.unwrap_or_else(PoisonError::into_inner));
        }
        Ok(self.step(world, false)? || opened)
    }

    /// The picture a texture of the feed shows now. None until its movie has
    /// opened, which changes [`Movies::epoch`].
    pub(crate) fn image(&self, key: u64, limit: u32) -> Option<Image> {
        let slots = self.slots.borrow();
        let player = &slots.iter().find(|s| s.player.source.key == key)?.player;
        let Some(picture) = lock(&player.state).picture.clone() else {
            let mut missing = self.missing.borrow_mut();
            if !missing.contains(&key) {
                missing.push(key);
            }
            return None;
        };
        let [w, h] = picture.size;
        (w <= limit && h <= limit).then(|| Image {
            w,
            h,
            d: 1,
            data: picture.rgba.clone(),
            alpha: false,
            channel: false,
            components: 3,
            movie: Some((player.clone(), picture.time)),
        })
    }

    /// Tells the open movie behind `key` from an earlier one. 0 before it has a
    /// picture.
    pub(crate) fn identity(&self, key: u64) -> u64 {
        let slots = self.slots.borrow();
        let slot = slots.iter().find(|s| s.player.source.key == key);
        let player = slot.map(|s| &s.player);
        let open = player.filter(|p| lock(&p.state).picture.is_some());
        open.map_or(0, |p| p.number)
    }

    pub(crate) fn is_empty(&self) -> bool {
        self.slots.borrow().is_empty()
    }

    /// Puts the newest pictures into the textures of one device.
    pub(crate) fn paint(&self, g: &Gpu) {
        for slot in &*self.slots.borrow() {
            let mut screens = slot.player.screens();
            if screens.is_empty() {
                continue;
            }
            let Some(picture) = lock(&slot.player.state).picture.clone() else {
                continue;
            };
            let [w, h] = picture.size;
            for screen in screens.iter_mut() {
                if screen.shown == picture.time || screen.device != g.device {
                    continue;
                }
                let Some(texture) = screen.texture.upgrade() else {
                    continue;
                };
                screen.shown = picture.time;
                write(&g.queue, &texture, screen.origin, [w, h, 1], &picture.rgba);
                if texture.mip_level_count() > 1 {
                    let mut enc = g.device.create_command_encoder(&Default::default());
                    mipmaps(g, &mut enc, &texture);
                    g.queue.submit([enc.finish()]);
                }
            }
        }
    }

    pub(crate) fn take_problems(&self) -> Vec<String> {
        std::mem::take(&mut self.problems.borrow_mut())
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::{
        cave::{Mode, Times, live_error},
        feed::{Scene, Session},
        gpu::{COLOR, level, texture, validation_errors},
        material::Captures,
        world_view::WorldView,
    };
    use std::{fs, time::Duration};

    const SIZE: [u32; 2] = [480, 320];

    // A frame that is updated in place equals one that is read afresh, at any
    // time of the movies, and a movie that is not ready does not stop a frame.
    #[test]
    #[ignore = "requires Vulkan"]
    fn movies_play_in_place() -> Result<()> {
        let folder = std::env::temp_dir().join(format!("x3d-movies-{}", std::process::id()));
        fs::create_dir_all(&folder)?;
        let path = folder.join("movies.x3d");
        fs::copy("tests/movies.x3d", &path)?;
        fs::copy(
            "../../runtime/io/plmpeg/tests/fixtures/gop_stereo.mpg",
            folder.join("movie.mpg"),
        )?;
        let g = Gpu::new()?;
        let reference = Session::load(&path, SIZE[0], SIZE[1])?;
        let mut view = WorldView::new(Session::load(&path, SIZE[0], SIZE[1])?, Mode::Live);
        let session = view.session().clone();
        let mut draw = |settled: bool| -> Result<Vec<u8>> {
            if settled {
                session.movies.settle(&session.world)?;
            }
            let color = texture(&g.device, [SIZE[0], SIZE[1], 1], COLOR, 1, 1);
            view.draw(&g, &level(&color, 0, 0), &mut Times::default())?;
            let encoder = g.device.create_command_encoder(&Default::default());
            Scene::readback(&g, encoder, &color)
        };
        session.world.borrow_mut().tick(0.)?;
        draw(false)?;
        // The next tick sees the movies' size and duration.
        draw(true)?;
        let mut last = Vec::new();
        // The movie lasts 1.86 s: 1.9 is after it began again.
        for t in [0., 0.3, 0.32, 1., 1.8, 1.9] {
            session.world.borrow_mut().tick(t)?;
            let actual = draw(true)?;
            let scene = reference.tick(&g, t, false)?;
            let images = &mut Captures::new();
            let expected = scene.pixels(&g, SIZE[0], SIZE[1], 1, None, images, None)?;
            if let Ok(out) = std::env::var("X3D_WGPU_OUT") {
                for (name, data) in [("live", &actual), ("fresh", &expected)] {
                    let to = format!("{out}/movies-{name}-{t}.png");
                    image::save_buffer(to, data, SIZE[0], SIZE[1], image::ColorType::Rgb8)?;
                }
            }
            let e = live_error(&actual, &expected, SIZE[0] as usize, 2);
            assert_eq!(e.over, 0, "at {t}");
            let changed = live_error(&actual, &last, SIZE[0] as usize, 2);
            assert!(last.is_empty() || t == 0.32 || changed.over > 500, "at {t}");
            last = actual;
        }
        assert_eq!(session.take_problems(), Vec::<String>::new());
        assert_eq!(validation_errors(), 0);
        fs::remove_dir_all(&folder)?;
        Ok(())
    }

    // A movie whose file fails is told once, and one that is still being
    // fetched is asked for until it is there.
    #[test]
    fn movies_that_do_not_open() -> Result<()> {
        struct Web(Mutex<u32>);
        impl Assets for Web {
            fn read(&self, _: &str, url: &str, _: u64) -> Asset {
                let mut asked = lock(&self.0);
                *asked += u32::from(url == "late.mpg");
                match url {
                    "late.mpg" if *asked < 3 => Asset::Pending,
                    "late.mpg" => Asset::Ready(
                        fs::read("../../runtime/io/plmpeg/tests/fixtures/red_tone.mpg").unwrap(),
                    ),
                    "text.mpg" => Asset::Ready(b"no movie".to_vec()),
                    _ => Asset::Failed,
                }
            }
        }
        let world = r#"<X3D profile="Full" version="4.1"><Scene>
            <Shape><Appearance><MovieTexture url='"late.mpg"'/></Appearance><Box/></Shape>
            <Shape><Appearance><MovieTexture url='"gone.mpg" "text.mpg"'/></Appearance><Box/></Shape>
            </Scene></X3D>"#;
        let world = x3d::Document::parse(world.as_bytes(), x3d::NoResolver, Default::default())?;
        let world = RefCell::new(world.start(Default::default())?);
        let movies = Movies::new(Arc::new(Web(Mutex::new(0))));
        let mut opened = 0;
        for i in 0..200 {
            world.borrow_mut().tick(i as f64)?;
            opened += u32::from(movies.step(&world, false)?);
            thread::sleep(Duration::from_millis(5));
        }
        assert_eq!(opened, 1);
        let problems = movies.take_problems();
        assert_eq!(problems.len(), 1, "{problems:?}");
        assert!(problems[0].starts_with("text.mpg: "), "{problems:?}");
        Ok(())
    }

    // autoRefresh opens the movie again. A failed refresh keeps the one there is.
    #[test]
    fn a_refresh_opens_the_movie_again() -> Result<()> {
        struct Web(Mutex<Vec<u64>>);
        impl Assets for Web {
            fn read(&self, _: &str, _: &str, refresh: u64) -> Asset {
                let mut seen = lock(&self.0);
                seen.push(refresh);
                if seen.len() == 2 {
                    return Asset::Failed;
                }
                let path = "../../runtime/io/plmpeg/tests/fixtures/gop_stereo.mpg";
                Asset::Ready(fs::read(path).unwrap())
            }
        }
        let world = r#"<X3D profile="Full" version="4.1"><Scene><Shape><Appearance>
            <MovieTexture url='"a.mpg"' autoRefresh="1" autoRefreshTimeLimit="2.5" loop="true"/>
            </Appearance><Box/></Shape></Scene></X3D>"#;
        let world = x3d::Document::parse(world.as_bytes(), x3d::NoResolver, Default::default())?;
        let world = RefCell::new(world.start(Default::default())?);
        let web = Arc::new(Web(Mutex::default()));
        let movies = Movies::new(web.clone());
        let mut identities = Vec::new();
        for time in [0., 0.5, 1., 1.5, 2., 2.5, 3., 3.5, 4.] {
            world.borrow_mut().tick(time)?;
            movies.settle(&world)?;
            let key = world.borrow().movies()?[0].key;
            assert!(movies.image(key, 64).is_some(), "at {time}");
            identities.push(movies.identity(key));
        }
        identities.dedup();
        assert_eq!(identities, [1, 3]);
        let seen = lock(&web.0).clone();
        assert!(
            seen.len() == 3 && seen[0] == 0 && seen.is_sorted(),
            "{seen:?}"
        );
        Ok(())
    }
}
