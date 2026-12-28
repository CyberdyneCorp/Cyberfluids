//! Locates `libcyberfluids_c`, in `$CYBERFLUIDS_LIB_DIR` or the repository's `build/`
//! directory, and links against it.

use std::{env, path::PathBuf};

fn main() {
    println!("cargo:rerun-if-env-changed=CYBERFLUIDS_LIB_DIR");
    let manifest = PathBuf::from(env::var("CARGO_MANIFEST_DIR").unwrap());
    let dir = env::var_os("CYBERFLUIDS_LIB_DIR")
        .map(PathBuf::from)
        .unwrap_or_else(|| manifest.join("../../build"));

    let names = ["libcyberfluids_c.so", "libcyberfluids_c.dylib", "cyberfluids_c.lib"];
    let Some(library) = names.iter().map(|n| dir.join(n)).find(|p| p.exists()) else {
        panic!(
            "libcyberfluids_c not found in {}.\n\
             Build it first (`just build`), or set CYBERFLUIDS_LIB_DIR to its directory.",
            dir.display()
        );
    };
    let dir = dir.canonicalize().expect("library directory is readable");

    println!("cargo:rerun-if-changed={}", library.display());
    println!("cargo:rustc-link-search=native={}", dir.display());
    println!("cargo:rustc-link-lib=dylib=cyberfluids_c");
    if env::var("CARGO_CFG_TARGET_FAMILY").as_deref() == Ok("unix") {
        println!("cargo:rustc-link-arg=-Wl,-rpath,{}", dir.display());
    }
    // Link arguments do not propagate: dependents read DEP_CYBERFLUIDS_C_LIB_DIR and
    // add the rpath to their own binaries.
    println!("cargo:lib_dir={}", dir.display());
}
