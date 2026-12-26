use std::{env, fs, path::Path};

const SHADERS: &str = "../web/shaders";

/// FNV-1a of the shader sources, as generate.py computes it.
fn fingerprint(root: &Path) -> String {
    let (mut files, mut folders) = (Vec::new(), vec![root.to_path_buf()]);
    while let Some(folder) = folders.pop() {
        for entry in fs::read_dir(folder).unwrap() {
            let path = entry.unwrap().path();
            if path.is_dir() {
                folders.push(path);
            } else if path
                .extension()
                .is_some_and(|e| e == "slang" || e == "json")
            {
                let name = path.strip_prefix(root).unwrap().to_str().unwrap();
                files.push((name.replace('\\', "/"), path));
            }
        }
    }
    files.sort();
    let mut value = 0xcbf29ce484222325_u64;
    for (name, path) in files {
        for byte in name.into_bytes().into_iter().chain(fs::read(path).unwrap()) {
            value = (value ^ u64::from(byte)).wrapping_mul(0x100000001b3);
        }
    }
    format!("{value:016x}")
}

fn main() {
    println!("cargo:rerun-if-changed=generated/sources.fnv");
    println!("cargo:rerun-if-changed={SHADERS}");
    if fingerprint(Path::new(SHADERS)) != include_str!("generated/sources.fnv").trim() {
        panic!(
            "examples/web/shaders has changed since examples/wgpu_host/generated was written. \
             Run `python3 examples/wgpu_host/generate.py`, which needs slangc and Node."
        );
    }
    // The x3d crate links the library. Its run path is not passed on.
    let lib = env::var("DEP_X3D_C_LIB_DIR").unwrap();
    if env::var("CARGO_CFG_TARGET_FAMILY").as_deref() == Ok("unix") {
        println!("cargo:rustc-link-arg=-Wl,-rpath,{lib}");
    }
}
