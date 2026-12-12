#!/bin/bash
set -eu
mkdir -p deps
curl --retry 3 -fLsS https://codeload.github.com/raysan5/raylib/tar.gz/refs/tags/5.5 -o deps/raylib.tgz
verify() { if command -v sha256sum >/dev/null; then sha256sum -c -; else shasum -a 256 -c -; fi; }
echo "aea98ecf5bc5c5e0b789a76de0083a21a70457050ea4cc2aec7566935f5e258e  deps/raylib.tgz" | verify
tar -xzf deps/raylib.tgz -C deps
if [[ ${1:-} == android ]]; then exit 0; fi
make -C deps/raylib-5.5/src -j8 PLATFORM=PLATFORM_DESKTOP RAYLIB_LIBTYPE=STATIC
