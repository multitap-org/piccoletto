#!/bin/sh
# Builds piccoletto's Android APK without Gradle (Gradle's Android plugin only
# ships aapt2 for x86_64; the development machine is Linux arm64). The same
# steps as piccolo's android/build-apk.sh.
#
#   android/build-apk.sh      debug build -> android/build/piccoletto.apk: arm64-v8a,
#       armeabi-v7a (TVs and phones with a 32-bit system) and x86_64
#       (Chromebooks, emulators) in one APK, Android 9+. PICCOLETTO_ABIS="arm64-v8a"
#       builds fewer (quicker for a test on one device).
#   android/build-apk.sh --legacy  -> android/build/piccoletto-legacy.apk: Android 5+
#       on 32-bit ARM, OpenGL ES 2 only (the SHIELD Portable, Tegra 4), as
#       piccolo's --legacy. No Vulkan in it (Android 5 has no libvulkan.so):
#       armeabi-v7a, minSdk 21, MULTITAP_GPU_VULKAN=OFF, MULTITAP_GL_ES2=ON, no
#       librashader and no slang presets (they need Vulkan): only the OpenGL
#       ES presets (deps/piccolo-shaders-legacy). Its own package
#       (site.multitap.piccoletto.legacy), name ("piccoletto legacy") and
#       banner (a LEGACY tag, android/res-legacy from
#       assets/branding/piccoletto-banner-tv-legacy.svg): it installs next to
#       the main APK and keeps its own pairing. PICCOLETTO_LEGACY_ABI=arm64-v8a
#       builds the same for 64-bit devices.
#   adb install -r android/build/piccoletto.apk
#   adb logcat -s piccoletto SDL
#
# Steps: native library (CMake, with hosts-common's Android toolchain), Java
# (javac), dex (d8), manifest and resources (aapt2: icon, TV banner), then the native library and dex go into
# the APK, which is aligned (zipalign) and signed (apksigner).
#
# The key:
#   PICCOLETTO_KEYSTORE set: signed with the release key in that keystore
#     (PICCOLETTO_KEY_ALIAS, PICCOLETTO_KEYSTORE_PASS; the key's password is
#     the same), as CI does when the repository has the secrets.
#   Not set: signed with the standard Android debug key. Unlike piccolo, the
#     package and name stay the same (no .debug variant yet): installing over
#     a build signed by the other key needs an uninstall first.
#
# Tools, overridable from the environment:
#   ANDROID_NDK_ROOT  NDK, only its sysroot is used (default ~/Android/ndk/android-ndk-r30)
#   ANDROID_JAR       android.jar that Java compiles against (default /usr/lib/android-sdk/platforms/android-35/android.jar)
#   AAPT_ANDROID_JAR  android.jar that aapt2 links the manifest against (default .../android-32/android.jar):
#                     Debian's aapt2 (2.19) can't read the resource table of API 33+ jars.
#   D8_JAR            the r8/d8 jar (default ~/Android/r8/r8.jar)
#   JAVA_HOME         a JDK for javac/java (default /usr/lib/jvm/java-21-openjdk-arm64)
#   BUILD_TYPE        CMake build type (default Debug: Vulkan validation on if the layers are in the APK)

set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/.." && pwd)
build="$here/build"
native="$build/native"
apk_dir="$build/apk"
host_build="$build/host"

ANDROID_JAR=${ANDROID_JAR:-/usr/lib/android-sdk/platforms/android-35/android.jar}
AAPT_ANDROID_JAR=${AAPT_ANDROID_JAR:-/usr/lib/android-sdk/platforms/android-32/android.jar}
D8_JAR=${D8_JAR:-$HOME/Android/r8/r8.jar}
JAVA_HOME=${JAVA_HOME:-/usr/lib/jvm/java-21-openjdk-arm64}
BUILD_TYPE=${BUILD_TYPE:-Debug}

# The main APK: arm64-v8a, armeabi-v7a and x86_64, Android 9+ (its libvulkan
# exports Vulkan 1.1), Vulkan with an OpenGL ES 3 fallback. --legacy: see the
# top of this file.
legacy=0
if [ "${1:-}" = "--legacy" ]; then
    legacy=1
fi
if [ "$legacy" = 1 ]; then
    MIN_API=21
    ABIS=${PICCOLETTO_LEGACY_ABI:-armeabi-v7a}
    apk_dir="$build/apk-legacy"
    apk_name=piccoletto-legacy.apk
    gpu_flags="-DMULTITAP_GPU_VULKAN=OFF -DMULTITAP_GL_ES2=ON"
else
    MIN_API=28
    ABIS=${PICCOLETTO_ABIS:-arm64-v8a armeabi-v7a x86_64}
    apk_name=piccoletto.apk
    gpu_flags=""
fi
echo "piccoletto: $ABIS, minSdk $MIN_API${gpu_flags:+ ($gpu_flags)}"

for f in "$ANDROID_JAR" "$AAPT_ANDROID_JAR" "$D8_JAR" "$JAVA_HOME/bin/javac"; do
    if [ ! -e "$f" ]; then
        echo "missing: $f" >&2
        exit 1
    fi
done

echo "== build tools for this machine"
# piccoletto's build runs multitap_strings_generator (the string IDs, from
# src/ui/strings.txt); a cross build can't run what it builds, so it's built
# for this machine first (as piccolo's build-apk.sh). SDL_UNIX_CONSOLE_BUILD:
# nothing here opens a window, so SDL needn't find X11 / Wayland development
# packages on the build machine (CI runners); no Vulkan or WebRTC either (the
# runner has no Vulkan SDK, and the generator needs neither).
cmake -S "$root" -B "$host_build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DMULTITAP_BUILD_TESTS=OFF \
    -DMULTITAP_PICCOLETTO_DIR= -DSDL_UNIX_CONSOLE_BUILD=ON -DMULTITAP_GPU_VULKAN=OFF -DMULTITAP_NET_RTC=OFF >/dev/null
cmake --build "$host_build" --target multitap_strings_generator
generator=$(find "$host_build" -type f -name multitap_strings_generator | head -n 1)

# piccoletto's own CMakeLists: with ANDROID set (the toolchain) it builds
# libmain.so instead of the program. WebRTC (deps/libdatachannel) comes with
# it, its TLS and DTLS from deps/mbedtls: multitap-net turns
# MULTITAP_NET_RTC_MBEDTLS on for Android by itself (no OpenSSL there).
# One build folder per ABI.
for ABI in $ABIS; do
    echo "== native library ($ABI)"
    if [ "$legacy" = 1 ]; then
        native="$build/native-legacy-$ABI"
    else
        native="$build/native-$ABI"
    fi
    # shellcheck disable=SC2086 # $gpu_flags is a list of words without spaces
    cmake -S "$root" -B "$native" -G Ninja -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
        -DCMAKE_TOOLCHAIN_FILE="$root/deps/common/hosts-common/cmake/android-toolchain.cmake" \
        -DMULTITAP_ANDROID_ABI="$ABI" -DMULTITAP_ANDROID_API="$MIN_API" $gpu_flags \
        -DMULTITAP_BUILD_TESTS=OFF -DMULTITAP_WARNINGS_AS_ERRORS=ON -DMULTITAP_STRINGS_GENERATOR="$generator" >/dev/null
    cmake --build "$native" --target piccoletto
done

# Version: piccoletto's (the build's piccoletto_version.h) as versionName; the
# number of commits as versionCode, which only grows on one branch (CI checks
# out the whole history for it). As piccolo's build-apk.sh.
version_name=$(sed -n 's/^#define PICCOLETTO_VERSION "\(.*\)"$/\1/p' "$native/generated/piccoletto_version.h")
version_code=$(git -C "$root" rev-list --count HEAD)
if [ -z "$version_name" ] || [ -z "$version_code" ]; then
    echo "no version (generated/piccoletto_version.h, git rev-list)" >&2
    exit 1
fi
echo "piccoletto $version_name (versionCode $version_code)"

echo "== java"
rm -rf "$apk_dir"
mkdir -p "$apk_dir/classes" "$apk_dir/dex"
# SDL's Java side straight from the submodule, plus our activity.
find "$root/deps/SDL/android-project/app/src/main/java" "$here/java" -name '*.java' > "$apk_dir/sources.txt"
# Java 8 bytecode against android.jar as the boot class path (not the JDK's
# classes): only Android APIs can be used. d8 handles the rest.
"$JAVA_HOME/bin/javac" -nowarn -Xlint:-options -source 8 -target 8 -bootclasspath "$ANDROID_JAR" \
    -d "$apk_dir/classes" @"$apk_dir/sources.txt"

echo "== dex"
find "$apk_dir/classes" -name '*.class' > "$apk_dir/classes.txt"
# --release for a release build (CI), --debug otherwise (keeps what a debugger needs).
dex_mode=--debug
if [ "$BUILD_TYPE" = Release ]; then
    dex_mode=--release
fi
"$JAVA_HOME/bin/java" -cp "$D8_JAR" com.android.tools.r8.D8 "$dex_mode" --min-api "$MIN_API" \
    --lib "$ANDROID_JAR" --output "$apk_dir/dex" @"$apk_dir/classes.txt"

echo "== package"
# Resources: the adaptive launcher icon (with the themed monochrome layer) and
# the TV banner, straight from assets/branding/android/res (one copy: no
# exports kept here to fall behind).
aapt2 compile --dir "$root/assets/branding/android/res" -o "$apk_dir/res.zip"
# The backup rules (android/res/xml): the manifest's @xml/ references.
aapt2 compile --dir "$here/res" -o "$apk_dir/res-backup.zip"
# Assets: REMOTE PLAY's shader presets under shaders/, which the app copies
# out to its own folder (librashader and gl_shader_chain read plain files,
# not the APK; frontends-common's app_assets, again when the APK changes):
# the OpenGL ES ones (deps/piccolo-shaders-legacy) in shaders/gl in both APKs
# (the main one falls back to OpenGL ES without Vulkan), the slang ones
# (deps/piccolo-shaders) in shaders/presets only in the main APK (they need
# librashader's Vulkan runtime).
rm -rf "$apk_dir/assets"
mkdir -p "$apk_dir/assets/shaders"
pack_shaders() {   # <source folder> <folder under shaders/>
    mkdir -p "$apk_dir/assets/shaders/$2"
    (cd "$1" && find . -type f ! -path './.git*' | sed 's|^\./||' | sort | tar cf - -T -) | (cd "$apk_dir/assets/shaders/$2" && tar xf -)
}
pack_shaders "$root/deps/piccolo-shaders-legacy" gl
# COLOR PROFILE's pass 0 and the final scales (frontends-common's, as
# piccolo's) in shaders/picture: .slangp there, .glpreset in its gl/.
pack_shaders "$root/deps/common/frontends-common/shaders/picture" picture
if [ "$legacy" = 0 ]; then
    pack_shaders "$root/deps/piccolo-shaders" presets
fi
# The translations (lang/<code>.po): read straight from the APK (SDL's base
# path on Android is its assets, and frontends-common's localization reads
# through SDL's files), as piccolo's: nothing to copy out.
cp -r "$root/lang" "$apk_dir/assets/"
# The legacy APK: minSdk 21, no Vulkan requirement (the uses-feature line
# would hide it from devices without Vulkan), its own name; the overlay
# (android/res-legacy: the LEGACY banner) and its own package.
manifest="$here/AndroidManifest.xml"
variant_flags=""
if [ "$legacy" = 1 ]; then
    manifest="$apk_dir/AndroidManifest.xml"
    sed -e 's/android:minSdkVersion="28"/android:minSdkVersion="21"/' \
        -e '/android.hardware.vulkan.version/d' \
        -e 's/android:label="piccoletto"/android:label="piccoletto legacy"/g' "$here/AndroidManifest.xml" > "$manifest"
    grep -q 'android:minSdkVersion="21"' "$manifest" || { echo "legacy manifest: minSdkVersion not set" >&2; exit 1; }
    if grep -q 'android.hardware.vulkan' "$manifest"; then
        echo "legacy manifest: still requires Vulkan" >&2
        exit 1
    fi
    aapt2 compile --dir "$here/res-legacy" -o "$apk_dir/res-legacy.zip"
    variant_flags="-R $apk_dir/res-legacy.zip --rename-manifest-package site.multitap.piccoletto.legacy"
fi
# shellcheck disable=SC2086 # $variant_flags is a list of words without spaces
# --replace-version: the version flags only fill in a missing version otherwise.
aapt2 link --manifest "$manifest" -I "$AAPT_ANDROID_JAR" -R "$apk_dir/res.zip" -R "$apk_dir/res-backup.zip" $variant_flags --auto-add-overlay \
    -A "$apk_dir/assets" --replace-version --version-name "$version_name" --version-code "$version_code" -o "$apk_dir/unaligned.apk"
# Each ABI's libraries in lib/<abi>/: Android installs the ones for the
# device's ABI. librashader (android/build-librashader.sh), loaded at run
# time: without it, no shaders. It's Vulkan only: never in the legacy APK.
libs=""
for ABI in $ABIS; do
    if [ "$legacy" = 1 ]; then
        native="$build/native-legacy-$ABI"
    else
        native="$build/native-$ABI"
    fi
    mkdir -p "$apk_dir/lib/$ABI"
    cp "$native/libmain.so" "$apk_dir/lib/$ABI/libmain.so"
    libs="$libs lib/$ABI/libmain.so"
    if [ "$legacy" = 0 ] && [ -f "$build/librashader/$ABI/librashader.so" ]; then
        cp "$build/librashader/$ABI/librashader.so" "$apk_dir/lib/$ABI/librashader.so"
        libs="$libs lib/$ABI/librashader.so"
    elif [ "$legacy" = 0 ]; then
        echo "note: no android/build/librashader/$ABI/librashader.so (android/build-librashader.sh): no shaders on $ABI"
    fi
done
# Paths inside the APK are relative to the folder zip runs in.
(cd "$apk_dir/dex" && zip -q "$apk_dir/unaligned.apk" classes.dex)
# shellcheck disable=SC2086
(cd "$apk_dir" && zip -q "$apk_dir/unaligned.apk" $libs)
zipalign -f -p 4 "$apk_dir/unaligned.apk" "$apk_dir/aligned.apk"

echo "== sign"
if [ -n "${PICCOLETTO_KEYSTORE:-}" ]; then
    JAVA_HOME="$JAVA_HOME" apksigner sign --ks "$PICCOLETTO_KEYSTORE" --ks-key-alias "${PICCOLETTO_KEY_ALIAS:?}" \
        --ks-pass env:PICCOLETTO_KEYSTORE_PASS --key-pass env:PICCOLETTO_KEYSTORE_PASS \
        --out "$build/$apk_name" "$apk_dir/aligned.apk"
else
    # The standard Android debug key, the one Android Studio would create
    # (shared with piccolo's builds).
    keystore="$HOME/.android/debug.keystore"
    if [ ! -f "$keystore" ]; then
        mkdir -p "$HOME/.android"
        "$JAVA_HOME/bin/keytool" -genkeypair -keystore "$keystore" -storepass android -keypass android \
            -alias androiddebugkey -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug,O=Android,C=US"
    fi
    JAVA_HOME="$JAVA_HOME" apksigner sign --ks "$keystore" --ks-pass pass:android --ks-key-alias androiddebugkey \
        --out "$build/$apk_name" "$apk_dir/aligned.apk"
fi
apksigner verify "$build/$apk_name"
echo "built $build/$apk_name"
