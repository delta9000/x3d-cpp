//! OGC 3D Tiles: a world made around a tileset, whose tiles come and go with
//! the view.
use crate::fetch::{Fetched, World};
use anyhow::{Context, Result};
use std::{
    collections::{HashMap, HashSet},
    sync::{Arc, Mutex, PoisonError},
    time::{Duration, Instant},
};
use x3d::{Answer, ResourceRequest, Session, Tileset, TilesetOptions, sys::x3d_camera_data};

/// How many pixels of detail may be missing.
const ERROR: f64 = 16.;
/// Files asked for or decoded for one picture, so that arriving tiles do not
/// hold it up for long.
const REQUESTS: usize = 4;
/// How long the bytes of a tile are kept once it has them: a model is asked
/// for as a tile and then as a scene.
const DELIVERED: Duration = Duration::from_secs(10);
/// Failures told of one tileset.
const ERRORS: usize = 1000;
/// How the first viewpoint looks down, and how wide it sees.
const TILT: f32 = 0.44;
const FIELD_OF_VIEW: f32 = 0.8;
/// The DEF name of the Group the tiles go to.
const GROUP: &str = "Tiles";

/// Whether this is JSON and not an X3D world.
pub fn is_tileset(bytes: &[u8]) -> bool {
    let bytes = bytes.strip_prefix(b"\xef\xbb\xbf").unwrap_or(bytes);
    bytes.trim_ascii_start().starts_with(b"{")
        && (x3d::tileset_frame(bytes).is_ok() || !bytes.windows(5).any(|w| w == b"\"X3D\""))
}

type Delivered = Arc<Mutex<HashMap<String, Instant>>>;

pub struct Tiles {
    set: Tileset,
    delivered: Delivered,
    told: HashSet<String>,
    pub pending: bool,
}

/// The tileset, and the X3D world that shows it from the south and above.
pub fn open(found: &Fetched, assets: &Arc<World>, size: [u32; 2]) -> Result<(Tiles, String)> {
    let json = found.bytes.strip_prefix(b"\xef\xbb\xbf");
    let json = json.unwrap_or(&found.bytes);
    let frame = x3d::tileset_frame(json).context("neither an X3D world nor a 3D Tiles tileset")?;
    let delivered = Delivered::default();
    let (world, noted) = (assets.clone(), delivered.clone());
    let resolver = move |request: ResourceRequest| {
        let answer = world.resolve(request);
        if matches!(answer, Answer::Ready { .. }) {
            let mut noted = noted.lock().unwrap_or_else(PoisonError::into_inner);
            noted.insert(request.url.to_owned(), Instant::now());
        }
        answer
    };
    let options = TilesetOptions {
        origin: frame.origin,
        basis: Some(frame.basis),
        requests_per_tick: REQUESTS,
        ..Default::default()
    };
    let mut set = Tileset::new(json, found.url.as_str(), resolver, &options)?;
    let ([x, y, z], radius) = (frame.center, frame.radius.max(0.01));
    let from = near_enough(&mut set, frame.center, radius, size)?;
    let (above, behind, speed) = (y + from * 0.9, z + from * 1.9, radius / 20.);
    let scene = format!(
        "<X3D profile='Interchange' version='4.0'><Scene>
<NavigationInfo type='\"EXAMINE\" \"ANY\"' headlight='false' speed='{speed}'/>
<Background skyColor='0.18 0.24 0.34 0.55 0.66 0.80' skyAngle='1.4'
  groundColor='0.16 0.15 0.14 0.30 0.28 0.26' groundAngle='1.5'/>
<DirectionalLight global='true' direction='-0.4 -0.8 -0.45' intensity='0.9' ambientIntensity='0.3'/>
<DirectionalLight global='true' direction='0.6 -0.2 0.7' intensity='0.35'/>
<Viewpoint description='Tileset' position='{x} {above} {behind}' orientation='1 0 0 -{TILT}'
  centerOfRotation='{x} {y} {z}' fieldOfView='{FIELD_OF_VIEW}'/>
<Group DEF='{GROUP}'/>
</Scene></X3D>"
    );
    let tiles = Tiles {
        set,
        delivered,
        told: HashSet::new(),
        pending: true,
    };
    Ok((tiles, scene))
}

// How far to stand back, up to the radius. A tileset whose root has no content
// shows nothing from where its error is small.
fn near_enough(set: &mut Tileset, center: [f32; 3], radius: f32, size: [u32; 2]) -> Result<f32> {
    let [x, y, z] = center;
    let (sin, cos) = TILT.sin_cos();
    let mut from = radius;
    for _ in 0..40 {
        let (up, back) = (y + from * 0.9, z + from * 1.9);
        let camera = x3d_camera_data {
            view: [
                [1., 0., 0., 0.],
                [0., cos, sin, 0.],
                [0., -sin, cos, 0.],
                [-x, sin * back - cos * up, -sin * up - cos * back, 1.],
            ]
            .concat()
            .try_into()
            .expect("four columns of four"),
            field_of_view: FIELD_OF_VIEW,
            near_plane: from / 1000.,
            ..Default::default()
        };
        // With some room for a window that shrinks.
        let shown = set.tick(&camera, size, ERROR * 1.5)?;
        if shown.count()? > 0 || shown.pending()? || !shown.errors()?.is_empty() {
            return Ok(from);
        }
        from *= 0.8;
    }
    Ok(radius)
}

impl Tiles {
    /// Goes on loading for the camera, and puts what there is into the world.
    /// Returns the failures there have not been before.
    pub fn update(
        &mut self,
        world: &mut Session,
        size: [u32; 2],
        assets: &World,
    ) -> Result<Vec<String>> {
        let selected = self.set.tick(&world.camera()?, size, ERROR)?;
        world.show_tiles(GROUP, Some(&selected))?;
        self.pending = selected.pending()?;
        let mut delivered = self
            .delivered
            .lock()
            .unwrap_or_else(PoisonError::into_inner);
        delivered.retain(|url, at| {
            let keep = at.elapsed() < DELIVERED;
            if !keep {
                assets.forget(url);
            }
            keep
        });
        drop(delivered);
        let mut errors = selected.errors()?;
        // The fetch has said why.
        errors.retain(|error| !error.ends_with("asset resolver failed"));
        errors.retain(|error| self.told.len() < ERRORS && self.told.insert(error.clone()));
        Ok(errors)
    }
}
