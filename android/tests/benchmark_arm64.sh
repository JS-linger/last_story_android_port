#!/usr/bin/env bash
# Run on a private static build with the NDK on PATH. Optional QEMU_AARCH64
# gives a path to the ARM64 user-mode runner.
set -euo pipefail
cd "$(dirname "$0")/../.."
rt=build/android/stage/wiikit/runtime
arch=${TLS_RECOMP_ARCHIVE:-build/android/static-portable/arm64-v8a/runtime/librecomp.a}
if [[ $# != 1 || ! -f "$arch" ]]; then
    echo "Build the private ARM64 APK first, then pass TLS-Static-Inputs.zip" >&2
    exit 1
fi
out="$(mktemp -d)/benchmark-check"
trap 'rm -f "$out"; rmdir "$(dirname "$out")"' EXIT
aarch64-linux-android28-clang++ -std=c++20 -O2 -ffp-contract=off -static -DTLS_PORTABLE -DTLS_STATIC_GAME -DTLS_TIMING_TEST \
    -ffunction-sections -fdata-sections -Wl,--gc-sections -I"$rt" -Iandroid/native \
    android/tests/{benchmark_arm64,movement_arm64}.cpp tools/tls.cpp "$rt"/{mem,core,rso,services_stub}.cpp tools/natives.cpp "$arch" -o "$out"
python3 - "$out" "$1" <<'PY'
import os, subprocess, sys
from pathlib import Path
sys.path.insert(0, 'android')
from build import static_inputs
with static_inputs(Path(sys.argv[2])) as game:
    subprocess.run([os.environ.get("QEMU_AARCH64", "qemu-aarch64"),
                    sys.argv[1], game / "sys/main.dol"], check=True)
PY
