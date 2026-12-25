//! The Rust host: the `x3d` crate, and `x3d::sys` for the render feed.
use std::{env, fs, path::PathBuf, ptr};
use x3d::{
    Answer, Document, LoadOptions, ResourceKind, ResourceRequest, SessionOptions, Status, check,
    out, sized, sys::*,
};

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let world = PathBuf::from(env::args_os().nth(1).ok_or("no world")?);
    let info: x3d_build_info = sized(|p, n| unsafe { x3d_get_build_info(p, n) })?;
    println!("abi {}.{}", info.abi_major, info.abi_minor);

    let source = fs::read(world.join("world.x3d"))?;
    let serve = move |request: ResourceRequest| {
        let name = request.url.rsplit('/').next().unwrap();
        match fs::read(world.join(name)) {
            Ok(bytes) if request.kind == ResourceKind::Inline => Answer::ready(bytes),
            _ => Answer::Failed,
        }
    };
    let options = SessionOptions {
        scripts: true,
        ..Default::default()
    };
    let mut session = Document::parse(&source, serve, LoadOptions::default())?.start(options)?;
    session.tick(0.0)?;
    session.tick(1.0)?;
    let raw = session.as_ptr();
    // SAFETY: the session is live and used by this thread alone, and each
    // object is freed once, after its last use.
    unsafe {
        let mut delta = ptr::null_mut();
        check(x3d_session_snapshot(raw, X3D_VIEW_NONE, &mut delta))?;
        x3d_delta_free(delta);
        let mut ids = [0; 16];
        let count = out(|n| x3d_session_item_order(raw, ids.as_mut_ptr(), ids.len(), n))?;
        for &id in &ids[..count] {
            let mut at = [0f32; 16];
            check(x3d_session_item_transform(raw, id, at.as_mut_ptr()))?;
            let mut mesh = ptr::null_mut();
            check(x3d_session_item_mesh(raw, id, &mut mesh))?;
            let vertices =
                sized(|p, n| x3d_mesh_view(mesh, p, n)).map(|m: x3d_mesh_data| m.vertex_count);
            x3d_mesh_free(mesh);
            println!(
                "{} vertices at {:.2} {:.2} {:.2}",
                vertices?, at[12], at[13], at[14]
            );
        }
    }
    drop(session);

    match Document::parse(b"<X3D", x3d::NoResolver, LoadOptions::default()) {
        Err(e) if e.status == Status::Parse && !e.message.is_empty() => {
            println!("broken world refused")
        }
        _ => {}
    }
    Ok(())
}
