// Cargo does not pass a library's run path on to the programs that use it.
fn main() {
    let lib = std::env::var("DEP_X3D_C_LIB_DIR").unwrap();
    println!("cargo:rustc-link-arg=-Wl,-rpath,{lib}");
}
