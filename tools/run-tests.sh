#!/usr/bin/env bash
# ORION Media Center - Runs a GoogleTest program in parts side by side.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
#
# usage: tools/run-tests.sh <program> [GoogleTest arguments]
#
# One after the other the tests take a quarter of an hour, much of it spent
# waiting: for a server of a test's own, for a thread to end. TEST_SHARDS says
# in how many parts they run: one a core, eight at most, unless it is set; 1
# runs the program as it is, with its output as it comes. They go in a new
# order every time. TEST_SEED=<seed>, with the same TEST_SHARDS, runs an order
# again.
#
# Each part has a temporary folder of its own, since two tests may name a
# folder alike, and, where the system lets everyone make one, a network of its
# own. Nothing is on that but the loopback, so a port that one part's test was
# given (tests/unit/free_port.hpp) cannot go to another's.

set -uo pipefail

program=$1
shift
cores=$(nproc 2>/dev/null || echo 2)
shards=${TEST_SHARDS:-$((cores < 8 ? cores : 8))}
seed=${TEST_SEED:-$(($(date +%s) % 99999 + 1))}
[[ $shards =~ ^[1-9][0-9]?$ ]] || { echo 'TEST_SHARDS must be a number of parts, 1 to 99' >&2; exit 2; }

# What each part says it ran must add up to this, or one ended before its end.
tests=$("$program" "$@" --gtest_list_tests | grep '^  ' | grep -vc '^  DISABLED_')
((tests > 0)) || { echo 'No test has that name' >&2; exit 1; }
((shards <= tests)) || shards=$tests
arguments=(--gtest_brief=1 --gtest_shuffle "--gtest_random_seed=$seed" "$@")
if ((shards == 1)); then
    echo "$tests to run in one part (order seed $seed)"
    exec "$program" "${arguments[@]}"
fi

# Runs a command on a network of its own, without the rights it took to make it.
on_own_network() {
    exec unshare --map-current-user --net --keep-caps bash -c \
        'ip link set lo up && exec setpriv --ambient-caps -all --inh-caps -all "$@"' part "$@"
}
where=
if ! (on_own_network true) 2>/dev/null; then
    on_own_network() { exec "$@"; }
    where=', all on the network of this PC'
fi

folder=$(mktemp -d "${TMPDIR:-/tmp}/orion-tests.XXXXXX") || exit 1
logs=$(dirname -- "$program")/parts
mkdir -p "$logs"
echo "$tests tests in $shards parts (order seed $seed)$where"
start=$SECONDS
parts=()
# A part does not hear Ctrl+C by itself: a shell's background programs ignore it.
trap 'kill "${parts[@]}" 2>/dev/null; echo "Stopped; what the tests had made is in $folder"; exit 130' \
    INT TERM
for ((part = 0; part < shards; ++part)); do
    mkdir "$folder/$part"
    TMPDIR="$folder/$part" GTEST_TOTAL_SHARDS=$shards GTEST_SHARD_INDEX=$part \
        on_own_network "$program" "${arguments[@]}" >"$logs/part-$part.log" 2>&1 &
    parts+=($!)
done

failed=0
ran=0
for ((part = 0; part < shards; ++part)); do
    if ! wait "${parts[$part]}"; then
        failed=$((failed + 1))
        echo "--- part $part of 0 to $((shards - 1)) failed:"
        cat "$logs/part-$part.log"
    fi
    while read -r count; do
        ran=$((ran + count))
    done < <(sed -nE 's/^\[  (PASSED|SKIPPED) *\] ([0-9]+) tests?[.,].*/\2/p' "$logs/part-$part.log")
done

# A test takes away what it made. What is still there is kept to be looked at.
if ! rmdir "$folder"/* "$folder" 2>/dev/null; then
    echo "The tests left files in $folder"
fi
if ((failed > 0)); then
    echo "$failed of $shards parts failed, $((SECONDS - start)) s (order seed $seed)"
    exit 1
fi
if ((ran < tests)); then
    echo "Only $ran of $tests tests ran: a part ended before its end (logs in $logs)"
    exit 1
fi
echo "$ran tests passed in $shards parts, $((SECONDS - start)) s (order seed $seed)"
