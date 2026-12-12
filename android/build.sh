#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
sdk=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-$HOME/Library/Android/sdk}}
ndk=${QUICKGIT_NDK:-$sdk/ndk/29.0.14206865}
tools="$sdk/build-tools/36.0.0"
api="$sdk/platforms/android-36/android.jar"
cc=("$ndk"/toolchains/llvm/prebuilt/*/bin/aarch64-linux-android26-clang)
rl=deps/raylib-5.5/src
json=deps/json-c-json-c-0.18-20240915
out="$PWD/build/android"
abi=arm64-v8a
mkdir -p "$out"/{assets,classes,dex,lib/arm64-v8a} dist deps
if [[ ! -f $rl/rcore.c ]]; then ./deps.sh android; fi
if [[ ! -d $json ]]; then
    curl --retry 3 -fLsS https://codeload.github.com/json-c/json-c/tar.gz/refs/tags/json-c-0.18-20240915 -o deps/json-c.tgz
    echo '3112c1f25d39eca661fe3fc663431e130cc6e2f900c081738317fba49d29e298  deps/json-c.tgz' | shasum -a 256 -c -
    tar -xzf deps/json-c.tgz -C deps
fi
if [[ ! -f "$out/prefix/lib/libjson-c.a" ]]; then
    cmake -S "$json" -B "$out/json" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
      -DANDROID_ABI=$abi -DANDROID_PLATFORM=android-26 -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
      -DBUILD_SHARED_LIBS=OFF -DBUILD_TESTING=OFF -DENABLE_THREADING=ON -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
      -DCMAKE_INSTALL_PREFIX="$out/prefix" -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_BUILD_TYPE=Release
    cmake --build "$out/json" --target install
fi
glue="$ndk/sources/android/native_app_glue"
flags=(-std=gnu11 -O2 -fPIC -DPLATFORM_ANDROID -DGRAPHICS_API_OPENGL_ES2 -I"$glue" -I"$rl" -Isrc -Iandroid -I"$out/prefix/include")
for src in "$rl"/{rcore,rshapes,rtextures,rtext,rmodels,utils}.c "$glue/android_native_app_glue.c"; do
    obj="$out/$(basename "$src").o"
    if [[ ! -f "$obj" || "$src" -nt "$obj" ]]; then
        "$cc" "${flags[@]}" -c "$src" -o "$obj"
    fi
done
"$cc" "${flags[@]}" -shared -Wl,--no-undefined,-z,max-page-size=16384 "$out"/*.c.o \
    src/{app,net,core,photo}.c android/bridge.c "$out/prefix/lib/libjson-c.a" \
    -landroid -llog -lEGL -lGLESv2 -lm -o "$out/lib/$abi/libquickgit.so"

cp assets/*.ttf assets/*.txt "$out/assets/"
javac --release 17 -cp "$api" -d "$out/classes" android/QuickGit.java
jar cf "$out/app.jar" -C "$out/classes" .
"$tools/d8" --min-api 26 --lib "$api" --output "$out/dex" "$out/app.jar"
"$tools/aapt2" compile --dir android/res -o "$out/res.zip"
"$tools/aapt2" link -I "$api" --manifest android/AndroidManifest.xml --version-code "$((${GITHUB_RUN_NUMBER:-0}+1))" -A "$out/assets" -o "$out/app.apk" "$out/res.zip"
(cd "$out" && zip -qj app.apk dex/classes.dex && zip -q0 app.apk lib/$abi/libquickgit.so)
"$tools/zipalign" -f -P 16 4 "$out/app.apk" "$out/aligned.apk"
apk=dist/QuickGit-Android-arm64.apk
if [[ -z ${QUICKGIT_KEYSTORE:-} ]]; then
    QUICKGIT_KEYSTORE="$out/debug.jks"
    export QUICKGIT_PASSWORD=android
    if [[ ! -f "$QUICKGIT_KEYSTORE" ]]; then
        keytool -genkeypair -keystore "$QUICKGIT_KEYSTORE" -storepass:env QUICKGIT_PASSWORD -alias debug \
          -keyalg RSA -keysize 2048 -validity 10000 -dname 'CN=QuickGit Debug'
    fi
fi
"$tools/apksigner" sign --ks "$QUICKGIT_KEYSTORE" --ks-pass env:QUICKGIT_PASSWORD --out "$apk" "$out/aligned.apk"
"$tools/apksigner" verify --verbose "$apk"
"$tools/zipalign" -c -P 16 4 "$apk"
