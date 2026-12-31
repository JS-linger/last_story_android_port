#!/usr/bin/env bash
# Linux host checks using the pinned WiiKit runtime. No game data required.
set -euo pipefail
cd "$(dirname "$0")/../.."
PYTHONPATH=android python3 -c 'import build; build.stage()'
rt=build/android/stage/wiikit/runtime
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
compile=("${CXX:-c++}" -std=c++20 -O2 -ffp-contract=off -UNDEBUG -Iandroid/native)
"${compile[@]}" -ffunction-sections -fdata-sections -Wl,--gc-sections -I"$rt" -DTLS_STATIC_GAME \
    android/tests/game_timing.cpp "$rt/mem.cpp" -o "$tmp/timing"
"$tmp/timing"
for test in graphics trial_save tick_trace native60_camera; do
    "${compile[@]}" "android/tests/$test.cpp" -o "$tmp/$test"
    "$tmp/$test" "$tmp"
done
