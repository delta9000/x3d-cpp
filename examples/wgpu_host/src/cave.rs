//! Linux host-thread CPU benchmark for gen_bench_scenes' transform-only workloads.
use crate::{camera::inverse, feed::*, ffi::*, gpu::Gpu, material::Captures};
use anyhow::{Result, ensure};
use glam::{Mat4, Vec3};
use std::path::Path;

#[derive(Default)]
pub struct Times {
    pub groups: f64,
    pub visible: f64,
    pub submit: f64,
    pub prepared: usize,
    pub drawn: usize,
}

pub fn cpu() -> f64 {
    #[cfg(target_os = "linux")]
    unsafe {
        let mut ts = std::mem::zeroed();
        assert_eq!(
            libc::clock_gettime(libc::CLOCK_THREAD_CPUTIME_ID, &mut ts),
            0
        );
        ts.tv_sec as f64 * 1000. + ts.tv_nsec as f64 / 1e6
    }
    #[cfg(not(target_os = "linux"))]
    unreachable!()
}

const SIDE: u32 = 1024;
// tools/cave_bench.cpp, default walk=0. Each wall is (lower left, right, up corners).
fn views(s: &Session, room: Mat4, t: f64) -> Result<Vec<(Mat4, Mat4)>> {
    let walls = [
        [[-1, -1, -1], [1, -1, -1], [-1, 1, -1]],
        [[1, -1, 1], [-1, -1, 1], [1, 1, 1]],
        [[-1, -1, 1], [-1, -1, -1], [-1, 1, 1]],
        [[1, -1, -1], [1, -1, 1], [1, 1, -1]],
        [[-1, 1, -1], [1, 1, -1], [-1, 1, 1]],
        [[-1, -1, 1], [1, -1, 1], [-1, -1, -1]],
    ];
    let head = room
        * (Mat4::from_translation(Vec3::new(
            0.03 * (t * 1.7).sin() as f32 + 0.002 * (t * 97.).sin() as f32,
            0.02 * (t * 1.1).sin() as f32,
            0.002 * (t * 83.).cos() as f32,
        )) * Mat4::from_rotation_y(0.4 * (t * 0.5).sin() as f32));
    let mut cameras = Vec::new();
    let mut clips = Vec::new();
    let mut eyes = Vec::new();
    for wall in walls {
        let [ll, lr, ul] = wall.map(|p| {
            room.transform_point3(Vec3::from(p.map(|x| x as f32)))
                .to_array()
        });
        for offset in [-0.032, 0.032] {
            let position = head.transform_point3(Vec3::X * offset).to_array();
            let (mut p, mut v) = ([0.; 16], [0.; 16]);
            unsafe {
                check(x3d_off_axis_projection(
                    position.as_ptr(),
                    ll.as_ptr(),
                    lr.as_ptr(),
                    ul.as_ptr(),
                    0.05,
                    1000.,
                    1,
                    1,
                    p.as_mut_ptr(),
                    v.as_mut_ptr(),
                ))?;
            }
            eyes.push(x3d_view_eye {
                position,
                up: [v[1], v[5], v[9]],
            });
            let (view, proj) = (Mat4::from_cols_array(&v), Mat4::from_cols_array(&p));
            clips.push((proj * view).to_cols_array());
            cameras.push((view, proj));
        }
    }
    unsafe {
        check(x3d_session_set_view_volumes_ex(
            s.raw,
            clips.as_ptr().cast(),
            eyes.as_ptr(),
            [SIDE as i32; 24].as_ptr(),
            12,
            X3D_CLIP_ZERO_TO_ONE,
        ))?;
    }
    Ok(cameras)
}

fn advance(scene: &mut Scene, t: f64) -> Result<()> {
    let s = scene.session.raw;
    unsafe {
        check(x3d_session_tick(s, t))?;
        let delta = Owned(out(|p| x3d_session_delta(s, p))?, x3d_delta_free);
        let d = out(|p| x3d_delta_view(delta.0, p))?;
        ensure!(
            out(|p| x3d_delta_truncated(delta.0, p))? == 0
                && [
                    d.added,
                    d.removed,
                    d.updated_geometry,
                    d.updated_skin_pose,
                    d.updated_material
                ]
                .iter()
                .all(|ids| ids.count == 0)
                && d.lights_changed == 0
                && d.background_changed == 0
                && d.fog_changed == 0,
            "expected transform-only benchmark scene"
        );
        for &id in slice(&delta, d.updated_transform.data, d.updated_transform.count) {
            let i = scene
                .items
                .binary_search_by_key(&id, |it| it.id)
                .map_err(|_| anyhow::anyhow!("unknown item {id}"))?;
            let mut m = [0.; 16];
            check(x3d_session_item_transform(s, id, m.as_mut_ptr()))?;
            scene.items[i].model = Mat4::from_cols_array(&m);
        }
    }
    Ok(())
}

pub fn run(g: &Gpu, path: &Path, frames: u32) -> Result<()> {
    ensure!(
        cfg!(target_os = "linux") && (1..=u32::MAX - 2).contains(&frames),
        "--cave needs Linux and a positive frame count"
    );
    let mut session = Session::load(path, SIDE, SIDE)?;
    // All cameras are explicit. Skip the initial auto-fit viewpoint scan.
    session.fit = false;
    let layer = unsafe { out(|p| x3d_session_layer(session.raw, 0, p))? };
    let room = inverse(Mat4::from_cols_array(&layer.camera.view));
    views(&session, room, 0.)?;
    let mut scene = session.tick(g, 0., false)?;
    ensure!(
        scene.layers.len() == 1
            && scene.layers[0].data.active != 0
            && scene.items.windows(2).all(|w| w[0].id < w[1].id),
        "expected one active layer and ordered items"
    );
    let mut images = Captures::new();
    println!("feed,visible,groups,encode,submit,total,prepared,drawn");
    for f in 1..=frames + 2 {
        let t = f as f64 / 90.;
        let start = cpu();
        let cameras = views(scene.session, room, t)?;
        advance(&mut scene, t)?;
        let feed = cpu() - start;
        let mut times = Times::default();
        let mut total = feed;
        for camera in cameras {
            let begin = cpu();
            scene.pixels(
                g,
                SIDE,
                SIDE,
                1,
                Some(camera),
                &mut images,
                Some(&mut times),
            )?;
            total += cpu() - begin;
            g.device.poll(wgpu::PollType::wait_indefinitely())?;
        }
        if f > 2 {
            let Times {
                visible,
                groups,
                submit,
                prepared,
                drawn,
            } = times;
            let encode = total - feed - visible - groups - submit;
            println!(
                "{feed:.4},{visible:.4},{groups:.4},{encode:.4},{submit:.4},{total:.4},{prepared},{drawn}"
            );
        }
    }
    Ok(())
}
