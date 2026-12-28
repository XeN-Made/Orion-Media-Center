#!/usr/bin/env bash
# ORION Media Center - Fuzzing: hostile input for every reader of files and network answers.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
#
# usage: tools/fuzz.sh [program ...]                (make fuzz)
#
# Builds the programs in tests/fuzz with libFuzzer and the address and
# undefined-behaviour sanitizers, then runs them side by side, each for
# FUZZ_SECONDS (60). A program starts from the repository's own fixtures and
# from every input that found something before (tests/fuzz/found/<program>),
# and keeps what it learns in build/fuzz/corpus for the next run.
#
# FUZZ_SECONDS=0 only goes over those starting inputs once: a few seconds,
# and enough to see that nothing found before is back.
#
# Anything found stays in build/fuzz/findings/<program>/ (the report is
# build/fuzz/<program>.log) and the exit status is 1. To see one again:
# build/fuzz/bin/<program> <file>. Once fixed, the input belongs in
# tests/fuzz/found/<program>/ and its case in a unit test.

set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
source "$root/tools/ninja-build.sh"
cd "$root"
shopt -s nullglob

seconds=${FUZZ_SECONDS:-60}
[[ $seconds =~ ^[0-9]+$ ]] || { echo 'FUZZ_SECONDS must be a number of seconds' >&2; exit 2; }
cxx=$(command -v "${HOST_CXX:-clang++}")
cc=$(command -v "${HOST_CC:-clang}")
out="$root/build/fuzz"

programs=()
for source in tests/fuzz/*_fuzz.cpp tests/fuzz/*_fuzz.c; do
    name=${source##*/}
    programs+=("${name%_fuzz.*}")
done
if (($#)); then
    for wanted in "$@"; do
        [[ " ${programs[*]} " == *" $wanted "* ]] ||
            { echo "no fuzz program named $wanted (there are: ${programs[*]})" >&2; exit 2; }
    done
    programs=("$@")
fi

# ---- build ----

ninja_begin "$out/build.ninja"
checks=(-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -g -O1)

# ORION's own sources, as the unit tests list them. The designs and the shell
# read no files and no answers: left out, the build takes half as long.
objects=()
while IFS= read -r line; do
    line=${line%%#*}
    line=${line//[[:space:]]/}
    [[ -n $line ]] || continue
    case $line in src/concepts/* | src/app/* | src/demo/*) continue ;; esac
    for source in $line; do
        object="$out/obj/${source//\//_}.o"
        if [[ $source == *.c ]]; then
            # Vendored decoders shift and wrap as their authors meant them to:
            # with the undefined-behaviour checks on, a run ends at the first
            # picture. The Ogg decoder is the exception: it is clean, and it
            # is where the checks found real faults.
            relaxed=()
            [[ $source == src/third_party/* && $source != */vorbis.c ]] &&
                relaxed=(-fno-sanitize=undefined)
            ninja_inputs=("$root/$source" "$cc")
            ninja_edge CC "$object" "${compiler_cache[@]}" "$cc" -std=c11 -w \
                -fsanitize=fuzzer-no-link "${checks[@]}" "${relaxed[@]}" -I"$root/src" \
                -MD -MF "$object.d" -c "$root/$source" -o "$object"
        else
            ninja_inputs=("$root/$source" "$cxx")
            ninja_edge CXX "$object" "${compiler_cache[@]}" "$cxx" -std=c++20 -w -pthread \
                -fsanitize=fuzzer-no-link "${checks[@]}" "-DHUI_SOURCE_DIR=\"$root\"" \
                -I"$root/src" -I"$root/tests" -MD -MF "$object.d" -c "$root/$source" -o "$object"
        fi
        objects+=("$object")
    done
done < tests/unit/sources.txt

# A library, so that a program takes only what it calls.
library="$out/liborion.a"
ninja_inputs=("${objects[@]}")
ninja_edge AR "$library" bash -c 'rm -f "$0" && ar rcs "$0" "$@"' "$library" "${objects[@]}"

for name in "${programs[@]}"; do
    binary="$out/bin/$name"
    if [[ -f tests/fuzz/${name}_fuzz.c ]]; then
        # The SMB program takes the server's source in whole (its own copy,
        # with the file-system calls checked), so only the crypto is linked.
        ninja_inputs=("$root/tests/fuzz/${name}_fuzz.c" "$root"/payload/smbshare/smb_*.[ch] "$cc")
        ninja_edge LINK "$binary" "$cc" -std=c11 -w -fsanitize=fuzzer "${checks[@]}" -I"$root" \
            "$root/tests/fuzz/${name}_fuzz.c" "$root/payload/smbshare/smb_crypto.c" -o "$binary"
    else
        object="$out/obj/tests_fuzz_${name}_fuzz.cpp.o"
        ninja_inputs=("$root/tests/fuzz/${name}_fuzz.cpp" "$cxx")
        ninja_edge CXX "$object" "${compiler_cache[@]}" "$cxx" -std=c++20 -Wall -Wextra -Wpedantic \
            -Werror -pthread -fsanitize=fuzzer-no-link "${checks[@]}" -I"$root/src" \
            -I"$root/tests/fuzz" -MD -MF "$object.d" -c "$root/tests/fuzz/${name}_fuzz.cpp" \
            -o "$object"
        ninja_inputs=("$object" "$library" "$cxx")
        ninja_edge LINK "$binary" "$cxx" -pthread -fsanitize=fuzzer "${checks[@]}" "$object" \
            "$library" -lm -o "$binary"
    fi
done
printf '==> [fuzz] Building %d programs\n' "${#programs[@]}"
ninja_run

# ---- what each starts from ----

# seed <program> <file>...: the files of the repository a program starts from.
seed() {
    local name=$1 file count=0
    shift
    for file in "$@"; do
        [[ -f $file ]] || continue
        cp -- "$file" "$out/seeds/$name/$count-${file##*/}"
        count=$((count + 1))
    done
}

# fixtures <find tests...>: the test fixtures that match, into the array `fixtures`.
fixtures() {
    mapfile -d '' -t fixtures < <(find tests/fixtures -type f \( "$@" \) -print0 | sort -z)
}

rm -rf -- "$out/seeds"
for name in "${programs[@]}"; do
    mkdir -p "$out/seeds/$name" "$out/corpus/$name" "$out/findings/$name"
    case $name in
    json)
        fixtures -name '*.json'
        seed json assets/themes/*.json "${fixtures[@]}"
        python3 tests/fuzz/game_seeds.py json "$out/seeds/json"
        ;;
    text)
        fixtures -name '*.txt' -o -name '*.info' -o -name SHA256SUMS
        seed text assets/whats-new.txt themes/*.theme themes/index.tsv assets/lang/*.lang \
            docs/lang/template.lang "${fixtures[@]}"
        python3 tests/fuzz/game_seeds.py text "$out/seeds/text"
        ;;
    headers)
        fixtures -name '*.sfo' -o -name '*.zip' -o -name '*.ffpkg' -o -name '*.ffpfsc'
        seed headers "${fixtures[@]}"
        ;;
    games) python3 tests/fuzz/game_seeds.py games "$out/seeds/games" ;;
    zip)
        fixtures -name '*.zip'
        seed zip "${fixtures[@]}"
        ;;
    pictures)
        fixtures -name '*.png' -o -name '*.jpg'
        seed pictures "${fixtures[@]}"
        ;;
    kept_files)
        fixtures -name library.json -o -name favourites.json -o -name shares.json \
            -o -name theme.json
        seed kept_files "${fixtures[@]}"
        ;;
    audio)
        seed audio tests/fixtures/music/*.ogg
        # A whole song is longer than an input may be, and one cut short is
        # refused before it is decoded.
        python3 tests/fuzz/at9_seeds.py sce_sys/snd0.at9 "$out/seeds/audio"
        ;;
    smb) python3 tests/fuzz/smb_seeds.py "$out/seeds/smb" ;;
    esac
done

# ---- run ----

# A folder in memory for the programs that write files, gone afterwards.
if [[ -d /dev/shm && -w /dev/shm ]]; then
    scratch=$(mktemp -d /dev/shm/orion-fuzz.XXXXXX)
else
    scratch=$(mktemp -d)
fi
trap 'rm -rf -- "$scratch"' EXIT
export ORION_FUZZ_DIR=$scratch
# A picture or a song may ask for more than there is: the allocator says no
# (as the console's does) instead of ending the run.
export ASAN_OPTIONS=detect_leaks=1:allocator_may_return_null=1:max_allocation_size_mb=2048
export UBSAN_OPTIONS=print_stacktrace=1

run_one() {
    local name=$1 length=65536 patience=20 status=0
    local limit=(-max_total_time="$seconds") found=()
    case $name in
    headers | pictures | zip) length=262144 ;;
    smb) length=8192 patience=10 ;;
    esac
    ((seconds > 0)) || limit=(-runs=0)
    [[ -d tests/fuzz/found/$name ]] && found=("$root/tests/fuzz/found/$name")
    "$out/bin/$name" "${limit[@]}" -max_len=$length -timeout=$patience -rss_limit_mb=1536 \
        -print_final_stats=1 -artifact_prefix="$out/findings/$name/" \
        "$out/corpus/$name" "$out/seeds/$name" "${found[@]}" >"$out/$name.log" 2>&1 || status=$?
    echo "$status" >"$out/$name.status"
}

if ((seconds > 0)); then
    printf '==> [fuzz] Running %d programs for %d s each\n' "${#programs[@]}" "$seconds"
else
    printf '==> [fuzz] Going over the starting inputs of %d programs once\n' "${#programs[@]}"
fi
running=0
for name in "${programs[@]}"; do
    run_one "$name" &
    running=$((running + 1))
    if ((running >= jobs)); then
        wait -n
        running=$((running - 1))
    fi
done
wait

failed=0
for name in "${programs[@]}"; do
    status=$(<"$out/$name.status")
    findings=("$out/findings/$name"/*)
    runs=$(sed -n 's/^stat::number_of_executed_units: *//p' "$out/$name.log")
    if [[ $status == 0 && ${#findings[@]} -eq 0 ]]; then
        printf '%-11s %9s runs, nothing found\n' "$name" "${runs:-?}"
        continue
    fi
    failed=$((failed + 1))
    printf '%-11s %9s runs, FOUND: exit %s, %d in build/fuzz/findings/%s\n' "$name" "${runs:-?}" \
        "$status" "${#findings[@]}" "$name"
    grep -m 3 -E 'ERROR: |SUMMARY: |runtime error|ESCAPE' "$out/$name.log" | cut -c1-240 || true
done
if ((failed)); then
    echo "Fuzzing found something in $failed program(s); the reports are build/fuzz/<program>.log"
    exit 1
fi
echo "Fuzzing found nothing"
