#!/usr/bin/env bash
# Run a static arm64-v8a Android executable under qemu-user in the
# mcr-android-run image (packaging/docker/android-run.Dockerfile). Used as
# CMAKE_CROSSCOMPILING_EMULATOR by the android-headless preset. This is
# user-mode emulation of the ARM64 instruction set, not an Android device.
# Killing the docker client leaves the container running, so the
# emulated process carries its own time limit (below the CTest timeout).
set -euo pipefail
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
exec docker run --rm -i --network none --ulimit core=0 --user "$(id -u):$(id -g)" -e HOME=/tmp -e TMPDIR=/tmp \
  -v "$root:$root" -w "$PWD" "${MCR_ANDROID_RUN_IMAGE:-mcr-android-run:24.04}" \
  timeout --kill-after=10 "${MCR_QEMU_TIMEOUT:-1700}" qemu-aarch64 "$@"
