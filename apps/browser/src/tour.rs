//! Goes to each viewpoint in turn and hands out a picture from there.
use crate::view::View;
use anyhow::Result;
use glam::Mat4;
use std::time::{Duration, Instant};
use x3d::Session;

/// How long one viewpoint may take to come to rest, with its files here.
const PATIENCE: Duration = Duration::from_secs(10);

/// Takes a picture and the place of its viewpoint in the world's list.
pub type Take = Box<dyn FnMut(&wgpu::TextureView, usize) + Send>;

pub struct Tour {
    stops: Vec<usize>,
    at: usize,
    since: Instant,
    last: Option<Mat4>,
    /// Where the user was.
    home: View,
    take: Take,
}

impl Tour {
    /// None in a world without viewpoints to go to.
    pub fn start(world: &mut Session, home: View, take: Take) -> Result<Option<Self>> {
        let viewpoints = world.viewpoints()?;
        let stops: Vec<_> = (0..viewpoints.len())
            .filter(|&i| viewpoints[i].listed)
            .collect();
        let Some(&first) = stops.first() else {
            return Ok(None);
        };
        world.bind_viewpoint(first)?;
        Ok(Some(Self {
            stops,
            at: 0,
            since: Instant::now(),
            last: None,
            home,
            take,
        }))
    }

    /// The pictures taken and how many there will be.
    pub fn progress(&self) -> (usize, usize) {
        (self.at, self.stops.len())
    }

    /// Looks at the picture drawn last, with or without files on their way. It
    /// says whether the tour goes on.
    pub fn look(
        &mut self,
        world: &mut Session,
        picture: &wgpu::TextureView,
        pending: bool,
    ) -> Result<bool> {
        let stop = self.stops[self.at];
        let view = Mat4::from_cols_array(&world.camera()?.view);
        let viewpoints = world.viewpoints()?;
        // A viewpoint may itself move, and one may keep the user's moves.
        let there = viewpoints.get(stop).is_some_and(|v| {
            (view * Mat4::from_cols_array(&v.pose)).abs_diff_eq(Mat4::IDENTITY, 1e-3)
        });
        let settled = there || self.last == Some(view);
        self.last = Some(view);
        if (!settled || pending) && self.since.elapsed() < PATIENCE {
            return Ok(true);
        }
        (self.take)(picture, stop);
        self.at += 1;
        self.since = Instant::now();
        self.last = None;
        match self.stops.get(self.at) {
            Some(&next) if next < viewpoints.len() => {
                world.bind_viewpoint(next)?;
                Ok(true)
            }
            _ => {
                self.home.apply(world)?;
                Ok(false)
            }
        }
    }
}
