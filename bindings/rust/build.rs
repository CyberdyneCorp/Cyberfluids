//! Provides the C++ engine. In order of preference: a shared `libcyberfluids_c` in
//! `$CYBERFLUIDS_LIB_DIR`; the sources in `vendor/`, which the published crate contains; a
//! shared library in the repository's `build/` directory.

use std::path::{Path, PathBuf};
use std::{env, fs};

fn main() {
    println!("cargo:rerun-if-env-changed=CYBERFLUIDS_LIB_DIR");
    println!("cargo:rerun-if-changed=build.rs");
    if env::var_os("DOCS_RS").is_some() {
        return; // documentation needs no engine
    }
    let manifest = PathBuf::from(env::var("CARGO_MANIFEST_DIR").unwrap());
    let vendor = manifest.join("vendor");
    match env::var_os("CYBERFLUIDS_LIB_DIR") {
        Some(dir) => link_shared(Path::new(&dir)),
        None if vendor.exists() => compile(&vendor),
        None => link_shared(&manifest.join("../../build")),
    }
}

fn link_shared(dir: &Path) {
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

/// Compile the engine and NumPP into a static library, without GPU or mesh support.
fn compile(vendor: &Path) {
    println!("cargo:rerun-if-changed={}", vendor.display());
    let mut build = cc::Build::new();
    build
        .cpp(true)
        .std("c++20")
        .warnings(false)
        .opt_level(3) // a simulation without optimization is unusably slow
        .define("NDEBUG", None)
        .define("NUMPP_BUILDING", None)
        .define("CYBERFLUIDS_VERSION", Some(concat!("\"", env!("CARGO_PKG_VERSION"), "\"")))
        .include(vendor.join("cyberfluids/include"))
        .include(vendor.join("numpp/include"));
    let parallel = has_tbb(&build);
    build.files(cpp_files(&vendor.join("cyberfluids/src")));
    build.files(cpp_files(&vendor.join("numpp/src")));
    build.compile("cyberfluids_c");

    if parallel {
        println!("cargo:rustc-link-lib=dylib=tbb");
    } else if env::var("CARGO_CFG_TARGET_OS").as_deref() == Ok("linux") {
        println!("cargo:warning=TBB headers not found: simulations will use one core only");
    }
}

/// Whether the C++ standard library runs parallel algorithms on TBB: libstdc++ does so
/// whenever it finds the headers, and then the library has to be linked.
fn has_tbb(build: &cc::Build) -> bool {
    let probe = PathBuf::from(env::var("OUT_DIR").unwrap()).join("probe.cpp");
    fs::write(
        &probe,
        "#include <version>\n\
         #if defined(__GLIBCXX__) && __has_include(<tbb/tbb.h>)\n\
         cyberfluids_has_tbb\n\
         #endif\n",
    )
    .expect("OUT_DIR is writable");
    let output = build.clone().file(probe).expand();
    String::from_utf8_lossy(&output).contains("cyberfluids_has_tbb")
}

/// All `.cpp` files below `dir`, sorted to keep builds reproducible.
fn cpp_files(dir: &Path) -> Vec<PathBuf> {
    let mut files = Vec::new();
    for entry in fs::read_dir(dir).expect("vendored sources are readable") {
        let path = entry.expect("vendored sources are readable").path();
        if path.is_dir() {
            files.extend(cpp_files(&path));
        } else if path.extension().is_some_and(|e| e == "cpp") {
            files.push(path);
        }
    }
    files.sort();
    files
}
