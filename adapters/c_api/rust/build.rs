use std::{
    env, fs, io,
    path::{Path, PathBuf},
};

struct Library {
    folder: PathBuf,
    include: String,
}

// X3D_C_LIB_DIR, else the library under X3D_C_PREFIX, else the one that pkg-config knows.
fn find() -> Library {
    let set = |name| env::var(name).ok().filter(|value| !value.is_empty());
    let include = set("X3D_C_INCLUDE_DIR");
    let prefix = set("X3D_C_PREFIX");
    if let Some(folder) = set("X3D_C_LIB_DIR") {
        let installed = prefix.map(|prefix| format!("{prefix}/include"));
        return Library {
            folder: folder.into(),
            include: include.or(installed).unwrap_or("../include".into()),
        };
    }
    if let Some(prefix) = prefix {
        // CMake installs libraries to lib64 on some Linux systems.
        let lib64 = PathBuf::from(format!("{prefix}/lib64"));
        let folder = if files(&lib64, "x3d_c").is_empty() {
            format!("{prefix}/lib").into()
        } else {
            lib64
        };
        return Library {
            folder,
            include: include.unwrap_or(format!("{prefix}/include")),
        };
    }
    let known = pkg_config::Config::new()
        .cargo_metadata(false)
        .probe("x3d_c")
        .unwrap_or_else(|error| {
            panic!(
                "set X3D_C_PREFIX to an installed x3d-cpp, or PKG_CONFIG_PATH to its \
                 lib/pkgconfig, or X3D_C_LIB_DIR to the directory of the built x3d_c library \
                 (cmake -DX3D_CPP_BUILD_C_API=ON, target x3d_c).\n{error}"
            )
        });
    // Of the include directories only one has the header.
    let holds_header = |folder: &&PathBuf| folder.join("x3d/x3d_c.h").exists();
    let header = known.include_paths.iter().find(holds_header);
    Library {
        folder: (known.link_paths.first())
            .expect("x3d_c.pc names no library directory")
            .clone(),
        include: include
            .or_else(|| Some(header?.to_str()?.to_owned()))
            .expect("x3d_c.pc names no directory with x3d/x3d_c.h"),
    }
}

// The files of a library in a folder, such as libx3d_c.so and libx3d_c.so.7.
fn files(folder: &Path, name: &str) -> Vec<PathBuf> {
    let of_library = |path: &PathBuf| {
        let file = path.file_name().unwrap_or_default().to_string_lossy();
        let rest = file.strip_prefix("lib").unwrap_or(&file);
        rest.strip_prefix(name)
            .is_some_and(|end| end.starts_with('.'))
    };
    let entries = fs::read_dir(folder).into_iter().flatten().flatten();
    entries.map(|e| e.path()).filter(of_library).collect()
}

// `cargo run` and `cargo test` let a program find the libraries in the folders under
// the target directory that build scripts name, whichever crate they belong to. So
// link through such a folder.
fn stage(folder: &Path, name: &str) -> io::Result<PathBuf> {
    let staged = PathBuf::from(env::var_os("OUT_DIR").unwrap()).join("lib");
    if staged.exists() {
        fs::remove_dir_all(&staged)?;
    }
    fs::create_dir(&staged)?;
    let mut all = files(folder, name);
    if env::var("CARGO_CFG_TARGET_OS").as_deref() == Ok("windows") {
        // An install has the DLL in bin, beside lib.
        all.extend(files(&folder.join("../bin"), name));
    }
    for file in all {
        let to = staged.join(file.file_name().unwrap());
        #[cfg(unix)]
        std::os::unix::fs::symlink(&file, to)?;
        // Making a link takes a privilege elsewhere.
        #[cfg(not(unix))]
        {
            println!("cargo:rerun-if-changed={}", file.display());
            fs::copy(&file, to)?;
        }
    }
    Ok(staged)
}

fn main() {
    for name in [
        "X3D_C_PREFIX",
        "X3D_C_INCLUDE_DIR",
        "X3D_C_LIB_DIR",
        "X3D_C_LIB_NAME",
    ] {
        println!("cargo:rerun-if-env-changed={name}");
    }
    let Library { folder, include } = find();
    let header = format!("{include}/x3d/x3d_c.h");
    assert!(
        fs::exists(&header).unwrap_or(false),
        "{header} is missing: set X3D_C_PREFIX to an installed x3d-cpp"
    );
    println!("cargo:rerun-if-changed={header}");
    let lib = folder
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
    let staged = stage(&lib, &name).expect("cannot link to the x3d_c library's files");
    println!("cargo:rustc-link-search=native={}", staged.display());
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
