//! Embeds the directory of `libcyberfluids_c`, as found by the `cyberfluids` crate, in
//! the run path so that the studio starts without setting `LD_LIBRARY_PATH`.

fn main() {
    if std::env::var("CARGO_CFG_TARGET_FAMILY").as_deref() == Ok("unix") {
        let dir = std::env::var("DEP_CYBERFLUIDS_C_LIB_DIR").expect("set by the cyberfluids crate");
        println!("cargo:rustc-link-arg=-Wl,-rpath,{dir}");
    }
}
