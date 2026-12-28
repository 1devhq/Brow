fn main() {
    println!("cargo:rerun-if-env-changed=BROW_LIB_DIR");
    if let Some(dir) = std::env::var_os("BROW_LIB_DIR") {
        println!("cargo:rustc-link-search=native={}", std::path::PathBuf::from(dir).display());
    }
    println!("cargo:rustc-link-lib=dylib=brow_abi");
}
