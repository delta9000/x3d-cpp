// The x3d crate links the library. Its run path is not passed on. A package
// sets X3D_BROWSER_RUN_PATH to where it puts the library.
fn main() {
    println!("cargo:rerun-if-env-changed=X3D_BROWSER_RUN_PATH");
    let lib = std::env::var("X3D_BROWSER_RUN_PATH")
        .unwrap_or_else(|_| std::env::var("DEP_X3D_C_LIB_DIR").unwrap());
    println!("cargo:rustc-link-arg=-Wl,-rpath,{lib}");
}
