#!/usr/bin/env bash
# ps5-native-app-boilerplate - Linux/WSL native dependency bootstrapper.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Fetches the public PS5 payload SDK and static zlib into the ignored cache, and
# builds the start-up code of the helper programs (payload/) for newer firmwares.

set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cache="$root/.deps/native"
sdk="$cache/ps5-payload-sdk"
zlib_directory="$cache/zlib"
zlib_root="$zlib_directory/root"
zlib_version="1.3.2"
zlib_source="$zlib_directory/zlib-$zlib_version"
zlib_archive="$zlib_directory/zlib-$zlib_version.tar.gz"
zlib_stamp="$zlib_root/.source-version"
sdk_url="https://github.com/ps5-payload-dev/sdk/releases/download/v0.42/ps5-payload-sdk.zip"
sdk_hash="8cfbc7cd5811e719eb4f0c47eea668d3dc7b40bc8ab11c4a5031d40c23ec02da"
# The programs in payload/ start through the SDK's crt1.o, which knows every
# firmware by its number and ends the program on one it does not know. The
# pinned release stops at 13.60 (on 14.x no game started from ORION), and none
# knows 14.23 and later yet: crt1.o is built from the SDK's source at a commit
# that does, with ORION's own change to it (payload/start/firmware.patch), and
# takes the release's place. The app itself does not use it.
start_commit="dfcd88c5b30c6afd60a8ee771e46fef23e6a6aa0"
start_url="https://github.com/ps5-payload-dev/sdk/archive/$start_commit.tar.gz"
start_hash="f7c0c8f221c4634355576b4e12d83bda072df0f0614e77147828bc43c6cb1955"
start_patch="$root/payload/start/firmware.patch"
start_source="$cache/ps5-payload-sdk-start"
start_object="$sdk/target/lib/crt1.o"
start_stamp="$start_object.made-from"
zlib_urls=(
    "https://github.com/madler/zlib/releases/download/v$zlib_version/zlib-$zlib_version.tar.gz"
    "https://zlib.net/fossils/zlib-$zlib_version.tar.gz"
)
zlib_hash="bb329a0a2cd0274d05519d61c667c062e06990d72e125ee2dfa8de64f0119d16"
skip_sdk=false

if [[ ${1:-} == "--skip-sdk" ]]; then
    skip_sdk=true
elif [[ $# -ne 0 ]]; then
    echo "usage: tools/setup-native-dependencies.sh [--skip-sdk]" >&2
    exit 2
fi

for command in wget unzip sha256sum tar make patch; do
    command -v "$command" >/dev/null || {
        echo "missing required command: $command" >&2
        exit 2
    }
done
compiler=$(command -v clang-18 || command -v clang || true)
archiver=$(command -v llvm-ar-18 || command -v llvm-ar || command -v ar || true)
ranlib=$(command -v llvm-ranlib-18 || command -v llvm-ranlib || command -v ranlib || true)
[[ -n $compiler && -n $archiver && -n $ranlib ]] || {
    echo "clang, an archive tool, and ranlib are required to build zlib" >&2
    exit 2
}

mkdir -p "$cache"
if ! $skip_sdk && [[ ! -x "$sdk/bin/prospero-lld" ]]; then
    archive="$cache/ps5-payload-sdk.zip"
    temporary="$archive.download"
    wget -q "$sdk_url" -O "$temporary"
    printf '%s  %s\n' "$sdk_hash" "$temporary" | sha256sum --check --strict
    mv "$temporary" "$archive"
    unzip -q -o "$archive" -d "$cache"
fi
if ! $skip_sdk && [[ ! -x "$sdk/bin/prospero-lld" || ! -d "$sdk/target/include" ]]; then
    echo "the pinned PS5 payload SDK is incomplete" >&2
    exit 2
fi

# What crt1.o was made from, and itself: a release unpacked over it, another
# commit or another patch makes it anew.
start_made() {
    printf '%s %s %s\n' "$start_commit" "$(sha256sum <"$start_patch")" \
        "$(sha256sum <"$start_object")"
}
if ! $skip_sdk && [[ ! -f $start_stamp || $(<"$start_stamp") != "$(start_made)" ]]; then
    echo "==> [deps] Building the start-up code of the helper programs" >&2
    linker=$(command -v ld.lld-18 || command -v ld.lld || true)
    [[ -n $linker ]] || {
        echo "lld is required to build the helper programs' start-up code" >&2
        exit 2
    }
    mkdir -p "$start_source"
    start_archive="$start_source/$start_commit.tar.gz"
    if ! printf '%s  %s\n' "$start_hash" "$start_archive" |
        sha256sum --check --strict >/dev/null 2>&1; then
        wget -q "$start_url" -O "$start_archive.download"
        printf '%s  %s\n' "$start_hash" "$start_archive.download" |
            sha256sum --check --strict >/dev/null
        mv "$start_archive.download" "$start_archive"
    fi
    tar -xzf "$start_archive" -C "$start_source" --strip-components=1 \
        "sdk-$start_commit/Makefile.inc" "sdk-$start_commit/crt"
    patch --silent --directory="$start_source" --strip=1 <"$start_patch"
    # -B: the unpacked files carry the commit's time, older than the last
    # build's. The SDK's own makefile with its flags; the tools are named here,
    # as it looks for them through llvm-config, which a builder need not have.
    make --silent -B -C "$start_source/crt" LLVM_CONFIG=true CC="$compiler" LD="$linker" \
        crt1.o >"$start_source/build.log"
    cp "$start_source/crt/crt1.o" "$start_object.new"
    mv "$start_object.new" "$start_object"
    start_made >"$start_stamp"
fi

zlib_library=$(find "$zlib_root" -type f -name libz.a -print -quit 2>/dev/null || true)
if [[ -z $zlib_library || ! -f $zlib_root/usr/include/zlib.h ||
    ! -f $zlib_stamp || $(<"$zlib_stamp") != "$zlib_version" ]]; then
    echo "==> [deps] Building pinned zlib $zlib_version from source" >&2
    mkdir -p "$zlib_directory"
    if [[ -f $zlib_archive ]] &&
        ! printf '%s  %s\n' "$zlib_hash" "$zlib_archive" |
            sha256sum --check --strict >/dev/null 2>&1; then
        rm -f -- "$zlib_archive"
    fi
    # Two official sources of the same archive: a mirror that answers with
    # something else (a block page, a truncated file) is skipped, not trusted.
    for url in "${zlib_urls[@]}"; do
        [[ ! -f $zlib_archive ]] || break
        if wget -q "$url" -O "$zlib_archive.download" &&
            printf '%s  %s\n' "$zlib_hash" "$zlib_archive.download" |
            sha256sum --check --strict >/dev/null 2>&1; then
            mv "$zlib_archive.download" "$zlib_archive"
        else
            echo "==> [deps] $url did not deliver the pinned archive" >&2
            rm -f -- "$zlib_archive.download"
        fi
    done
    [[ -f $zlib_archive ]] || {
        echo "zlib $zlib_version could not be downloaded" >&2
        exit 2
    }
    printf '%s  %s\n' "$zlib_hash" "$zlib_archive" | sha256sum --check --strict >/dev/null
    rm -rf -- "$zlib_source" "$zlib_root"
    tar -xzf "$zlib_archive" -C "$zlib_directory"
    mkdir -p "$zlib_root"
    jobs=${BUILD_JOBS:-$(nproc 2>/dev/null || printf '2')}
    (
        cd "$zlib_source"
        CC="$compiler" AR="$archiver" RANLIB="$ranlib" ./configure --static --prefix=/usr
        make -j "$jobs" CC="$compiler" AR="$archiver" RANLIB="$ranlib"
        make DESTDIR="$zlib_root" install
    ) >"$zlib_directory/build.log"
    printf '%s\n' "$zlib_version" >"$zlib_stamp"
    zlib_library=$(find "$zlib_root" -type f -name libz.a -print -quit 2>/dev/null || true)
fi
if [[ -z $zlib_library ]]; then
    echo "the pinned native zlib archive was not found after compilation" >&2
    exit 2
fi

printf 'SDK_ROOT=%s\nZLIB_INCLUDE=%s\nZLIB_ARCHIVE=%s\n' \
    "$sdk" "$zlib_root/usr/include" "$zlib_library"
