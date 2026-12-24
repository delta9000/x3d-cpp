// The x3d crate links the library. Its run path is not passed on.
fn main() {
    let lib = std::env::var("DEP_X3D_C_LIB_DIR").unwrap();
    println!("cargo:rustc-link-arg=-Wl,-rpath,{lib}");
}
