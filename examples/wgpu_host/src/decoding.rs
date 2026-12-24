//! Image files decoded on threads of their own, so that a world with many
//! images is drawn before they are all ready.
use crate::{
    feed::Asset,
    images::{Image, decode},
};
use std::{
    cell::{Cell, RefCell},
    collections::{HashMap, VecDeque},
    panic::{AssertUnwindSafe, catch_unwind},
    sync::{Arc, Condvar, Mutex, MutexGuard, PoisonError, Weak},
    thread,
};

/// Smaller files are decoded where they are read.
const SMALL: usize = 16 << 10;
/// Decoding waits while this many bytes of pictures have not been taken.
const MEMORY: usize = 256 << 20;

fn lock<T>(mutex: &Mutex<T>) -> MutexGuard<'_, T> {
    mutex.lock().unwrap_or_else(PoisonError::into_inner)
}

enum Stage {
    Waiting(Vec<u8>),
    Running,
    Decoded(Image),
    Failed,
    Taken,
}
/// One file on its way to being an image.
pub(crate) struct Job {
    pool: Arc<Pool>,
    limit: u32,
    stage: Mutex<Stage>,
}
impl Job {
    pub fn done(&self) -> bool {
        !matches!(*lock(&self.stage), Stage::Waiting(_) | Stage::Running)
    }
    fn failed(&self) -> bool {
        matches!(*lock(&self.stage), Stage::Failed)
    }
    fn take(&self) -> Option<Image> {
        let mut stage = lock(&self.stage);
        if !matches!(*stage, Stage::Decoded(_)) {
            return None;
        }
        let Stage::Decoded(image) = std::mem::replace(&mut *stage, Stage::Taken) else {
            return None;
        };
        self.pool.release(image.data.len());
        Some(image)
    }
    fn run(&self) {
        let Stage::Waiting(bytes) = std::mem::replace(&mut *lock(&self.stage), Stage::Running)
        else {
            return;
        };
        let image = catch_unwind(AssertUnwindSafe(|| decode(&bytes, self.limit)));
        let stage = match image {
            Ok(Some(image)) => {
                lock(&self.pool.state).held += image.data.len();
                Stage::Decoded(image)
            }
            _ => Stage::Failed,
        };
        *lock(&self.stage) = stage;
    }
}
impl Drop for Job {
    fn drop(&mut self) {
        self.take();
    }
}

#[derive(Default)]
struct State {
    queue: VecDeque<Weak<Job>>,
    held: usize,
    over: bool,
}
#[derive(Default)]
struct Pool {
    state: Mutex<State>,
    wake: Condvar,
}
impl Pool {
    fn release(&self, bytes: usize) {
        lock(&self.state).held -= bytes;
        self.wake.notify_all();
    }
    fn work(&self) {
        loop {
            let mut state = lock(&self.state);
            let job = loop {
                if state.over {
                    return;
                }
                if state.held < MEMORY
                    && let Some(job) = state.queue.pop_front()
                {
                    break job;
                }
                state = (self.wake.wait(state)).unwrap_or_else(PoisonError::into_inner);
            };
            drop(state);
            // An image nobody waits for any more is not worth decoding.
            if let Some(job) = job.upgrade() {
                job.run();
            }
        }
    }
}

#[derive(PartialEq, Eq, Hash, Clone)]
pub(crate) struct Name {
    pub base: String,
    pub url: String,
    pub generation: u64,
}
/// What is known of an image file.
pub(crate) enum Found {
    Image(Image),
    /// Its bytes are missing or are no image.
    Nothing,
    /// Its bytes are on their way or are being decoded.
    Decoding,
}

/// The decoding of one session's images.
#[derive(Default)]
pub(crate) struct Decoder {
    pub background: Cell<bool>,
    pool: Arc<Pool>,
    started: Cell<bool>,
    jobs: RefCell<HashMap<Name, Arc<Job>>>,
    // The jobs that the material being read waits for.
    wanted: RefCell<Vec<Arc<Job>>>,
}
impl Drop for Decoder {
    fn drop(&mut self) {
        lock(&self.pool.state).over = true;
        self.pool.wake.notify_all();
    }
}
impl Decoder {
    pub fn find(&self, name: Name, limit: u32, read: impl FnOnce() -> Asset) -> Found {
        let mut jobs = self.jobs.borrow_mut();
        if let Some(job) = jobs.get(&name) {
            if job.failed() {
                return Found::Nothing;
            }
            if let Some(image) = job.take() {
                jobs.remove(&name);
                return Found::Image(image);
            }
            self.wanted.borrow_mut().push(job.clone());
            return Found::Decoding;
        }
        let bytes = match read() {
            Asset::Ready(bytes) | Asset::Old(bytes) => bytes,
            Asset::Pending => return Found::Decoding,
            Asset::Failed => return Found::Nothing,
        };
        if bytes.len() < SMALL {
            return decode(&bytes, limit).map_or(Found::Nothing, Found::Image);
        }
        let job = Arc::new(Job {
            pool: self.pool.clone(),
            limit,
            stage: Mutex::new(Stage::Waiting(bytes)),
        });
        lock(&self.pool.state).queue.push_back(Arc::downgrade(&job));
        self.pool.wake.notify_one();
        if !self.started.replace(true) {
            let threads = thread::available_parallelism().map_or(1, |n| n.get() - 1);
            for _ in 0..threads.clamp(1, 8) {
                let pool = self.pool.clone();
                thread::spawn(move || pool.work());
            }
        }
        jobs.insert(name, job.clone());
        self.wanted.borrow_mut().push(job);
        Found::Decoding
    }
    /// How many jobs the material being read waits for.
    pub fn waits(&self) -> usize {
        self.wanted.borrow().len()
    }
    pub fn take_wanted(&self) -> Vec<Arc<Job>> {
        self.wanted.take()
    }
    /// Forgets the images that nothing waits for. Those that failed stay, so
    /// that they are not read again.
    pub fn sweep(&self) {
        let mut jobs = self.jobs.borrow_mut();
        jobs.retain(|_, job| Arc::strong_count(job) > 1 || job.failed());
    }
    /// The images that are not on screen yet.
    pub fn pending(&self) -> usize {
        self.jobs.borrow().values().filter(|j| !j.failed()).count()
    }
}
