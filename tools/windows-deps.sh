#!/usr/bin/env bash
# Build the static MinGW dependencies missing from a stock GCC + SDL2 + zlib installation.
set -euo pipefail
toolchain="$(cd "$(dirname "$0")/.." && pwd)/cmake/mingw64.cmake"
mkdir -p "${1:?expected a build directory}"
cd "$1"
fetch() {
    if ! echo "$2  $1" | sha256sum -c --status; then
        curl --retry 3 -fLsS "$3" -o "$1"
        echo "$2  $1" | sha256sum -c
    fi
    tar xf "$1"
}
fetch archive.tar.xz db0dee91561cbd957689036a3a71281efefd131d35d1d98ebbc32720e4da58e2 https://www.libarchive.org/downloads/libarchive-3.8.2.tar.xz
fetch lz4.tar.gz 537512904744b35e232912055ccf8ec66d768639ff3abe5788d90d792ec5f48b https://github.com/lz4/lz4/releases/download/v1.10.0/lz4-1.10.0.tar.gz
build() {
    local src=$1 dir=$2
    shift 2
    cmake -G Ninja -S "$src" -B "$dir" -DCMAKE_TOOLCHAIN_FILE="$toolchain" \
        -DCMAKE_INSTALL_PREFIX="$PWD/prefix" -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF "$@"
    cmake --build "$dir" --target install -j "${JOBS:-6}"
}
build lz4-1.10.0/build/cmake lz4-build -DLZ4_BUILD_CLI=OFF
build libarchive-3.8.2 archive-build -DZLIB_DLL=OFF -DZLIB_USE_STATIC_LIBS=ON -DENABLE_{TEST,TAR,CPIO,CAT,UNZIP,OPENSSL,LIBB2,LZ4,LZMA,ZSTD,BZip2,LIBXML2,EXPAT,WIN32_XMLLITE,PCREPOSIX,PCRE2POSIX,ICONV,CNG}=OFF
