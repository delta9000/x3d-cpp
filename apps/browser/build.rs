// The x3d crate links the library. Its run path is not passed on. A package
// sets X3D_BROWSER_RUN_PATH to where it puts the library.
fn main() {
    println!("cargo:rerun-if-env-changed=X3D_BROWSER_RUN_PATH");
    if std::env::var("CARGO_CFG_TARGET_FAMILY").as_deref() != Ok("unix") {
        // Windows looks for the library beside the program.
        #[cfg(windows)]
        for file in ["package/x3d-browser.ico", "package/x3d-browser.manifest"] {
            println!("cargo:rerun-if-changed={file}");
        }
        #[cfg(windows)]
        winresource::WindowsResource::new()
            .set("ProductName", "X3D Browser")
            .set("FileDescription", "X3D Browser")
            .set("LegalCopyright", "MIT licence")
            .set_icon("package/x3d-browser.ico")
            .set_manifest_file("package/x3d-browser.manifest")
            .compile()
            .unwrap();
        return;
    }
    let lib = std::env::var("X3D_BROWSER_RUN_PATH")
        .unwrap_or_else(|_| std::env::var("DEP_X3D_C_LIB_DIR").unwrap());
    println!("cargo:rustc-link-arg=-Wl,-rpath,{lib}");
}
