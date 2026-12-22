// Exercise the host contract with no calls to frame() on the production
// session. Only the reference session ticks through the snapshot helper.
use super::*;
use crate::gpu::{self, DEPTH, level, texture};
use std::ffi::CStr;

#[test]
#[ignore = "requires Vulkan"]
fn host_driven_frame() -> Result<()> {
    let size = [192, 112];
    let [w, h] = size;
    let path = Path::new("tests/host.x3d");
    let session = unsafe {
        let doc = Document::parse(
            path,
            LoadOptions {
                strict_urls: true,
                ..Default::default()
            },
        )?;
        let s = doc.start(
            size,
            x3d_session_options {
                interaction: X3D_INTERACTION_ALL,
                ..Default::default()
            },
        )?;
        check(x3d_session_set_nav_mode(s.raw, X3D_NAV_NONE))?;
        s
    };
    let reference = Session::load(path, w, h)?;
    let eyes = [-0.08, 0.08].map(|x| {
        let view = Mat4::from_translation(Vec3::new(-x, 0., -5.));
        // Asymmetric reverse-Z frusta through the same physical screen.
        let p = Mat4::from_cols_array(&[
            1.,
            0.,
            0.,
            0.,
            0.,
            w as f32 / h as f32,
            0.,
            0.,
            -x,
            0.,
            0.,
            -1.,
            0.,
            0.,
            0.05,
            0.,
        ]);
        Eye::new(view, p, size).unwrap()
    });
    // Exercise the same frame with and without a host pipeline cache.
    let feature = wgpu::Features::PIPELINE_CACHE;
    let mut cached = Gpu::request(feature)?;
    if cached.device.features().contains(feature) {
        // SAFETY: start empty, with no externally supplied cache data.
        cached.pipeline_cache = Some(unsafe {
            cached
                .device
                .create_pipeline_cache(&wgpu::PipelineCacheDescriptor {
                    label: None,
                    data: None,
                    fallback: true,
                })
        });
    }
    let mut devices = [Gpu::new()?, cached];
    assert_ne!(devices[0].device, devices[1].device);
    let views = devices.each_ref().map(|g| {
        let view = |format| level(&texture(&g.device, [w, h, 1], format, 1, 1), 0, 0);
        (view(COLOR), view(DEPTH))
    });
    let tick = |t| -> Result<()> {
        set_views(&session, &eyes)?;
        set_views(&reference, &eyes)?;
        unsafe { check(x3d_session_tick(session.raw, t)) }
    };
    let snapshot = |devices: &[Gpu]| -> Result<Vec<_>> {
        let full = Owned(
            unsafe { out(|p| x3d_session_snapshot(session.raw, X3D_VIEW_NONE, p))? },
            x3d_delta_free,
        );
        devices
            .iter()
            .enumerate()
            .map(|(i, g)| {
                let scene = session.snapshot(g, &full)?;
                assert!(std::rc::Rc::ptr_eq(&scene.session, &session));
                let images = Captures::new();
                let cache = Cache::new(g, &scene, &images, Mode::Exact, size, COLOR)?;
                let target = Target {
                    size,
                    eyes: i..i + 1,
                    format: COLOR,
                    cache,
                };
                Ok((scene, target, images))
            })
            .collect()
    };
    tick(0.)?;
    let mut batches = snapshot(&devices)?;
    reference.tick(&devices[0], 0., false)?;
    let mut previous = Vec::new();
    for t in [0.1, 0.3, 0.4, 0.6, 0.8] {
        for s in [&session, &reference] {
            let set = |node: &CStr, field: &CStr, kind, value: &[f32]| unsafe {
                let node = out(|p| x3d_session_find_def(s.raw, node.as_ptr(), p))?;
                check(x3d_session_set_field(
                    s.raw,
                    node,
                    field.as_ptr(),
                    &x3d_value {
                        type_: kind,
                        count: 1,
                        data: value.as_ptr().cast(),
                    },
                ))
            };
            if t == 0.3 {
                set(c"Sky", c"skyColor", X3D_MFCOLOR, &[0.2, 0.1, 0.3])?;
            }
            if t == 0.4 {
                set(c"Mist", c"visibilityRange", X3D_SFFLOAT, &[30.])?;
            }
        }
        tick(t)?;
        let delta = Owned(
            unsafe { out(|p| x3d_session_delta(session.raw, X3D_VIEW_NONE, p))? },
            x3d_delta_free,
        );
        for (g, (scene, target, images)) in devices.iter().zip(&mut batches) {
            let hashed = crate::mesh::hashed();
            let status = apply_delta(
                g,
                scene,
                std::slice::from_mut(target),
                images,
                &delta,
                Mode::Exact,
            )?;
            if t == 0.3 {
                assert_eq!(status, Apply::BackgroundRefreshed);
            } else {
                assert_eq!(status, Apply::Applied);
            }
            if t != 0.6 {
                assert_eq!(crate::mesh::hashed(), hashed, "re-imported static meshes");
            }
        }
        let visibility = Visibility::query(&batches[0].0, &eyes, batches.iter().map(|b| &b.1))?;
        let volume = t >= 0.5;
        if !volume {
            assert_eq!(
                visibility.casters.len(),
                1,
                "missing host-frame caster masks"
            );
            assert!(visibility.casters[&0].iter().any(|&m| m != 0));
        }
        std::thread::scope(|scope| -> Result<()> {
            let mut jobs = Vec::new();
            let masks = &visibility;
            for ((g, (scene, target, images)), (color, depth)) in
                devices.iter_mut().zip(&mut batches).zip(&views)
            {
                let i = target.eyes.start;
                let eye = &eyes[i];
                let cache = target.cache.as_mut().expect("expected retained surfaces");
                assert_eq!(cache.needs_scene(), volume, "t={t} device={i}");
                if !volume {
                    let data = Retained::from(&*scene);
                    jobs.push(scope.spawn(move || {
                        cache.draw_into(g, data, i, eye, masks, &mut Times::default(), color, depth)
                    }));
                    continue;
                }
                // One device keeps its surfaces under the volume, the other
                // uses the full renderer. Both must show the same pixels.
                let mut times = Times::default();
                if i == 0 {
                    cache.draw_into(g, &*scene, i, eye, masks, &mut times, color, depth)?;
                } else {
                    scene.draw_into(g, eye, images, &mut times, color, depth)?;
                }
                assert!(times.calls >= 3 && times.drawn >= 3, "volume not drawn");
            }
            for job in jobs {
                job.join().unwrap()?;
            }
            Ok(())
        })?;
        let mut expected = reference.tick(&devices[0], t, false)?;
        for (i, (g, (color, _))) in devices.iter().zip(&views).enumerate() {
            let actual = Scene::readback(
                g,
                g.device.create_command_encoder(&Default::default()),
                color.texture(),
            )?;
            let render = |scene: &Scene| {
                scene.pixels(
                    &devices[0],
                    w,
                    h,
                    1,
                    Some(eyes[i].camera()),
                    &mut Captures::new(),
                    None,
                )
            };
            let pixels = render(&expected)?;
            let different = actual.iter().zip(&pixels).filter(|(x, y)| x != y).count();
            println!("host t={t} device={i} volume={volume} differing_bytes={different}");
            assert_eq!(different, 0);
            if i == 0 {
                assert!(actual != previous);
                previous = actual;
                if t == 0.1 {
                    expected.lights.list[0].shadows = 0;
                    let lit = render(&expected)?;
                    assert!(
                        lit.iter()
                            .zip(&pixels)
                            .filter(|(a, b)| a.saturating_sub(**b) > 20)
                            .count()
                            > 100
                    );
                    expected.lights.list[0].shadows = 1;
                }
            }
        }
    }
    if let Some(cache) = &devices[1].pipeline_cache {
        assert!(cache.get_data().is_some_and(|bytes| !bytes.is_empty()));
    }
    assert_eq!(gpu::validation_errors(), 0);
    Ok(())
}
