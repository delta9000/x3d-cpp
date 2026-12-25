use std::{env, fs, path::PathBuf};

fn main() {
    for name in ["X3D_C_PREFIX", "X3D_C_INCLUDE_DIR"] {
        println!("cargo:rerun-if-env-changed={name}");
    }
    let prefix = env::var("X3D_C_PREFIX").ok();
    let installed = |folder: &str| prefix.as_ref().map(|prefix| format!("{prefix}/{folder}"));
    // CMake installs libraries to lib64 on some Linux systems.
    let holds_library = |folder: &String| {
        fs::read_dir(folder).is_ok_and(|mut files| {
            files.any(|file| file.is_ok_and(|f| f.file_name().to_string_lossy().contains("x3d_c.")))
        })
    };
    let include = env::var("X3D_C_INCLUDE_DIR")
        .ok()
        .or_else(|| installed("include"))
        .unwrap_or_else(|| "../include".into());
    let header = format!("{include}/x3d/x3d_c.h");
    assert!(
        fs::exists(&header).unwrap_or(false),
        "{header} is missing: set X3D_C_PREFIX to an installed x3d-cpp"
    );
    println!("cargo:rerun-if-changed={header}");
    println!("cargo:rerun-if-env-changed=X3D_C_LIB_DIR");
    println!("cargo:rerun-if-env-changed=X3D_C_LIB_NAME");
    let lib = env::var("X3D_C_LIB_DIR")
        .ok()
        .or_else(|| installed("lib64").filter(holds_library))
        .or_else(|| installed("lib"))
        .expect(
            "set X3D_C_PREFIX to an installed x3d-cpp, or X3D_C_LIB_DIR to the directory of \
             the built x3d_c library (cmake -DX3D_CPP_BUILD_C_API=ON, target x3d_c)",
        );
    let lib = PathBuf::from(lib)
        .canonicalize()
        .expect("the directory of the x3d_c library does not exist");
    let name = env::var("X3D_C_LIB_NAME").unwrap_or_else(|_| "x3d_c".into());
    assert!(
        !name.is_empty()
            && name
                .bytes()
                .all(|b| b.is_ascii_alphanumeric() || b"_-.".contains(&b)),
        "X3D_C_LIB_NAME is not a library name"
    );
    println!("cargo:rustc-link-search=native={}", lib.display());
    println!("cargo:rustc-link-lib=dylib={name}");
    // A dependent's build script reads this as DEP_X3D_C_LIB_DIR: Cargo does not
    // pass a library's run path on to the programs that use it.
    println!("cargo:lib_dir={}", lib.display());
    if env::var("CARGO_CFG_TARGET_FAMILY").as_deref() == Ok("unix") {
        println!("cargo:rustc-link-arg=-Wl,-rpath,{}", lib.display());
    }
    let bindings = bindgen::Builder::default()
        .header(&header)
        .rust_edition(bindgen::RustEdition::Edition2024)
        .allowlist_function("x3d_.*")
        .allowlist_type("x3d_.*")
        .allowlist_var("X3D_.*")
        .derive_default(true)
        .prepend_enum_name(false)
        .layout_tests(false)
        .generate()
        .expect("bindgen could not read x3d_c.h");
    // An enum without a negative value is unsigned, but for MSVC. The bits are the same.
    let mut text = String::new();
    for line in bindings.to_string().lines() {
        if line.starts_with("pub type ") {
            text += &line.replace("raw::c_int;", "raw::c_uint;");
        } else {
            text += line;
        }
        text.push('\n');
    }
    let out = PathBuf::from(env::var_os("OUT_DIR").unwrap()).join("sys.rs");
    fs::write(out, text).unwrap();
}
