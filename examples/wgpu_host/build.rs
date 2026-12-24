use std::{env, fs, path::PathBuf, process::Command};

const PYTHON: &str = if cfg!(windows) { "python" } else { "python3" };

fn validate(name: &str, code: &str) {
    let module = naga::front::wgsl::parse_str(code)
        .unwrap_or_else(|e| panic!("{name}: {}", e.emit_to_string(code)));
    naga::valid::Validator::new(
        naga::valid::ValidationFlags::all(),
        naga::valid::Capabilities::default(),
    )
    .validate(&module)
    .unwrap_or_else(|e| panic!("{name}: {}", e.emit_to_string(code)));
}

fn main() {
    let out = PathBuf::from(env::var_os("OUT_DIR").unwrap());
    // A file kept from an earlier build would hide a step that no longer writes it.
    fs::remove_dir_all(&out).unwrap();
    fs::create_dir(&out).unwrap();
    let header = "../../adapters/c_api/include/x3d/x3d_c.h";
    for path in [
        header,
        "extract.mjs",
        "../web/gen_bindings.py",
        "../web/gen_font8x8.py",
        "../web/gen_shaders.py",
        "../web/shaders",
        "../web/web/builtin-font.js",
        "../web/web/x3d-webgpu.js",
        "../web/web/webgpu",
        "../cpu_raster/cpuraster/font8x8.hpp",
    ] {
        println!("cargo:rerun-if-changed={path}");
    }
    println!("cargo:rerun-if-env-changed=SLANGC");
    // The x3d crate links the library. Its run path is not passed on.
    let lib = env::var("DEP_X3D_C_LIB_DIR").unwrap();
    if env::var("CARGO_CFG_TARGET_FAMILY").as_deref() == Ok("unix") {
        println!("cargo:rustc-link-arg=-Wl,-rpath,{lib}");
    }

    let site = out.join("web");
    fs::create_dir_all(&site).unwrap();
    for (script, input, output) in [
        ("../web/gen_bindings.py", header, site.clone()),
        (
            "../web/gen_font8x8.py",
            "../cpu_raster/cpuraster/font8x8.hpp",
            site.join("font8x8.js"),
        ),
    ] {
        let status = Command::new(PYTHON)
            .args([script, input])
            .arg(output)
            .status()
            .unwrap();
        assert!(status.success(), "{script} failed");
    }
    let extract = Command::new("node")
        .arg("extract.mjs")
        .arg(&out)
        .output()
        .unwrap();
    assert!(
        extract.status.success(),
        "{}",
        String::from_utf8_lossy(&extract.stderr)
    );
    let compile = Command::new(PYTHON)
        .args([
            "../web/gen_shaders.py",
            "../web/shaders/modules.json",
            "vulkan",
        ])
        .arg(&out)
        .output()
        .unwrap();
    assert!(
        compile.status.success(),
        "{}",
        String::from_utf8_lossy(&compile.stderr)
    );
    let names = String::from_utf8(compile.stdout).unwrap();
    let mut shaders = String::from("pub const SHADERS: &[(&str, &str)] = &[\n");
    for name in names.split_whitespace() {
        validate(
            name,
            &fs::read_to_string(out.join(format!("{name}.wgsl"))).unwrap(),
        );
        shaders.push_str(&format!("({name:?}, include_str!(\"{name}.wgsl\")),\n"));
    }
    fs::write(out.join("shaders.rs"), shaders + "];\n").unwrap();
    println!("cargo:warning=naga validated {}", names.trim());
}
