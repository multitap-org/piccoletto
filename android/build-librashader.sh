#!/bin/sh
# librashader for the APK: deps/librashader's C API built for each of the
# main APK's ABIs, Vulkan runtime only, into
# android/build/librashader/<abi>/librashader.so (the APK carries it in
# lib/<abi>; frontends-common's shader_chain loads it at run time).
#
#   android/build-librashader.sh                 arm64-v8a, armeabi-v7a, x86_64
#   android/build-librashader.sh arm64-v8a ...   only those Same toolchain as the rest of the APK: the distro's clang + lld with
# the NDK's sysroot (hosts-common's android-toolchain.cmake does the same for
# CMake), and rustup's Android targets (aarch64-linux-android,
# armv7-linux-androideabi, x86_64-linux-android).
#
# Environment (all optional):
#   ANDROID_NDK_ROOT     the unpacked NDK (default ~/Android/ndk/android-ndk-r30)
#   MULTITAP_LLVM_ROOT   clang + lld (default /usr/lib/llvm-21)
#   CARGO                rustup's cargo (default ~/.cargo/bin/cargo)
#   MIN_API              the APK's minSdk (default 28)
set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/.." && pwd)
ANDROID_NDK_ROOT=${ANDROID_NDK_ROOT:-$HOME/Android/ndk/android-ndk-r30}
MULTITAP_LLVM_ROOT=${MULTITAP_LLVM_ROOT:-/usr/lib/llvm-21}
CARGO=${CARGO:-$HOME/.cargo/bin/cargo}
MIN_API=${MIN_API:-28}

sysroot="$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/sysroot"
for f in "$sysroot/usr/include/android/api-level.h" "$MULTITAP_LLVM_ROOT/bin/clang" "$CARGO" \
         "$root/deps/librashader/Cargo.toml"; do
    if [ ! -e "$f" ]; then
        echo "missing: $f" >&2
        exit 1
    fi
done

out="$here/build/librashader"
mkdir -p "$out"
# Build output outside the submodule (deps/ stays untouched); one folder for
# every target.
export CARGO_TARGET_DIR="$out/target"
abis=${*:-arm64-v8a armeabi-v7a x86_64}

for abi in $abis; do
    # The ABI's clang target (without the API level), Rust's target and the
    # folder of clang's runtime in the NDK.
    case "$abi" in
        arm64-v8a)   clang_target=aarch64-linux-android; rust_target=aarch64-linux-android; runtime=aarch64 ;;
        armeabi-v7a) clang_target=armv7a-linux-androideabi; rust_target=armv7-linux-androideabi; runtime=arm ;;
        x86_64)      clang_target=x86_64-linux-android; rust_target=x86_64-linux-android; runtime=x86_64 ;;
        *) echo "build-librashader.sh: unknown ABI $abi" >&2; exit 1 ;;
    esac
    rust_env=$(echo "$rust_target" | tr '-' '_')
    # libunwind (Rust's std links it) sits with clang's runtime in the NDK.
    unwind_dir=$(dirname "$(find "$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/lib/clang" -path "*linux/$runtime/libunwind.a" | head -1)")
    mkdir -p "$out/$abi"

    # cargo calls the linker (and cc-rs the C compiler) by name: small wrappers
    # that are clang for Android with the NDK's sysroot. Our --target goes last:
    # cc-rs passes its own without the API level, and the last one wins.
    cat > "$out/$abi/clang-android" <<EOF
#!/bin/sh
# Linking the library: libc++abi too (the static libc++ needs it; cc-rs only
# asks for libc++_static), and 16 KB page alignment (Android 15+ devices with
# 16 KB pages refuse a 4 KB-aligned library; target 35).
case " \$* " in
    *" -shared "*) exec "$MULTITAP_LLVM_ROOT/bin/clang" "\$@" --target=$clang_target$MIN_API --sysroot="$sysroot" -fuse-ld=lld -L"$unwind_dir" -Wl,-z,max-page-size=16384 -lc++abi ;;
esac
exec "$MULTITAP_LLVM_ROOT/bin/clang" "\$@" --target=$clang_target$MIN_API --sysroot="$sysroot" -fuse-ld=lld -L"$unwind_dir"
EOF
    cat > "$out/$abi/clang++-android" <<EOF
#!/bin/sh
exec "$MULTITAP_LLVM_ROOT/bin/clang++" "\$@" --target=$clang_target$MIN_API --sysroot="$sysroot" -fuse-ld=lld
EOF
    chmod +x "$out/$abi/clang-android" "$out/$abi/clang++-android"

    echo "== librashader ($abi Android, Vulkan)"
    # libc++ linked in (glslang, SPIRV-Cross are C++), so the APK needs no
    # libc++_shared.so next to it.
    (cd "$root/deps/librashader" && \
        env "CARGO_TARGET_$(echo "$rust_env" | tr 'a-z' 'A-Z')_LINKER=$out/$abi/clang-android" \
            "CC_$rust_env=$out/$abi/clang-android" "CXX_$rust_env=$out/$abi/clang++-android" \
            "AR_$rust_env=$MULTITAP_LLVM_ROOT/bin/llvm-ar" "CXXSTDLIB_$rust_env=c++_static" \
        "$CARGO" build --locked -p librashader-capi --profile optimized --target "$rust_target" \
            --no-default-features --features runtime-vulkan)

    cp "$CARGO_TARGET_DIR/$rust_target/optimized/liblibrashader_capi.so" "$out/$abi/librashader.so"
    "$MULTITAP_LLVM_ROOT/bin/llvm-strip" "$out/$abi/librashader.so"
    echo "built $out/$abi/librashader.so"
done
