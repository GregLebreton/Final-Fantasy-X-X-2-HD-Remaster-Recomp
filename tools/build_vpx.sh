#!/bin/sh
# Build libvpx's VP8 decoder (third_party/libvpx, v1.14.1 from github.com/webmproject/libvpx)
# for the movies (runtime/host/ffx_movie.c): build/vpx-arm64/libvpx.a for the Thor (NEON) and
# build/vpx-win/libvpx.a for the Windows test host. VP8 decoding only: no VP9, no encoder.
# Uses the NDK's make and yasm and the llvm-mingw toolchain from DEV_TOOLS; nothing else.
set -e
HERE=$(cd "$(dirname "$0")/.." && pwd)
DEV_TOOLS=${DEV_TOOLS:-$HOME/dev-tools}
NDK=${NDK:-$(ls -d "$DEV_TOOLS"/android-sdk/ndk/* | tail -1)}
case $(uname -s) in
    MINGW*|CYGWIN*) HOST=windows-x86_64 ;;
    *) HOST=linux-x86_64 ;;
esac
NDK_LLVM=$NDK/toolchains/llvm/prebuilt/$HOST/bin
NDK_BIN=$NDK/prebuilt/$HOST/bin
COMMON="--disable-vp9 --disable-vp8-encoder --disable-examples --disable-tools --disable-docs
        --disable-unit-tests --enable-multithread --disable-webm-io --disable-libyuv"

mkdir -p "$HERE/build/vpx-arm64" && cd "$HERE/build/vpx-arm64"
PATH="$NDK_LLVM:$NDK_BIN:$PATH" CC=aarch64-linux-android30-clang CXX=aarch64-linux-android30-clang++ \
    AR=llvm-ar LD=aarch64-linux-android30-clang AS=aarch64-linux-android30-clang STRIP=llvm-strip NM=llvm-nm \
    "$HERE/third_party/libvpx/configure" --target=arm64-android-gcc --enable-pic --enable-runtime-cpu-detect $COMMON
PATH="$NDK_LLVM:$NDK_BIN:$PATH" make -j6 libvpx.a

if [ "${SKIP_WIN:-0}" != 1 ]; then
    MINGW=$(ls -d "$DEV_TOOLS"/llvm-mingw-* | tail -1)/bin
    mkdir -p "$HERE/build/vpx-win" && cd "$HERE/build/vpx-win"
    PATH="$MINGW:$NDK_BIN:$PATH" CROSS=x86_64-w64-mingw32- \
        "$HERE/third_party/libvpx/configure" --target=x86_64-win64-gcc --as=yasm $COMMON
    PATH="$MINGW:$NDK_BIN:$PATH" make -j6 libvpx.a
fi
