#!/usr/bin/env bash
# Assemble the self-contained Rust crate: the binding plus the C++ sources of the engine
# and of the pinned NumPP. Usage: scripts/package_crate.sh OUTPUT_DIR
# Then, in OUTPUT_DIR: cargo test, cargo publish --dry-run, cargo publish.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
out=${1:?usage: scripts/package_crate.sh OUTPUT_DIR}
if [ -e "$out" ]; then
    echo "$out already exists; choose a new directory" >&2
    exit 1
fi
setting() { # value of a variable in the CMake dependency settings
    sed -n "s/^set($1 \"\([^\"]*\)\".*/\1/p" "$root/cmake/CyberfluidsDependencies.cmake"
}

mkdir -p "$out/vendor/cyberfluids/src" "$out/vendor/numpp"
out=$(cd "$out" && pwd)
cd "$root"
cp -r bindings/rust/{src,tests,Cargo.toml,build.rs,README.md} LICENSE "$out"
cp -r include "$out/vendor/cyberfluids/include"
cp src/*.cpp src/*.hpp "$out/vendor/cyberfluids/src"

numpp=$(mktemp -d)
trap 'rm -rf "$numpp"' EXIT
git -c advice.detachedHead=false clone -q --depth 1 \
    --branch "$(setting CYBERFLUIDS_NUMPP_TAG)" "$(setting CYBERFLUIDS_NUMPP_REPO)" "$numpp"
cp -r "$numpp"/{include,src,LICENSE} "$out/vendor/numpp"
cd "$out/vendor/numpp"
# Optional backends that need other libraries; the *_null.cpp files stand in for them.
rm src/backend/{blas,lapack,opencl,refgpu}_backend.cpp src/backend/cuda_backend.cu src/CMakeLists.txt
# The two headers CMake would generate.
sed -E 's/#cmakedefine01 ([A-Z_]+)/#define \1 0/' include/numpp/backend/config.hpp.in \
    >include/numpp/backend/config.hpp
version=$(sed -n 's/^ *VERSION \([0-9.]*\)$/\1/p' "$numpp/CMakeLists.txt")
IFS=. read -r major minor patch <<<"$version"
sed -e "s/@PROJECT_VERSION_MAJOR@/$major/; s/@PROJECT_VERSION_MINOR@/$minor/" \
    -e "s/@PROJECT_VERSION_PATCH@/$patch/; s/@PROJECT_VERSION@/$version/" \
    include/numpp/version.hpp.in >include/numpp/version.hpp
rm include/numpp/version.hpp.in include/numpp/backend/config.hpp.in
if grep -rnE '@[A-Z_]+@|#cmakedefine' include; then
    echo "unexpanded CMake variables in the NumPP headers" >&2
    exit 1
fi
echo "crate assembled in $out"
