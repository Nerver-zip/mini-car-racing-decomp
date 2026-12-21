#!/usr/bin/env bash
# Make two real releases per system, with disposable keys, for the update
# tests (analysis/qa_harness/launcher_e2e.py).
#
#   packaging/make-test-releases.sh OUTPUT_DIR [linux] [windows]
#   packaging/make-test-releases.sh OUTPUT_DIR keys
#
# OUTPUT_DIR gets keys/, root.json, a/ and b/ (what packaging/package.sh
# writes) and the mcr_release tool. B needs launcher B, so updating from A
# replaces both. The programs accept only http://127.0.0.1:8765/ and say
# TEST BUILD. Nothing here may be given to players.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
out=$(realpath -m "${1:?output folder}"); shift
systems=${*:-linux windows}
case "$out" in "$root"/build/*) ;; *) echo "use a folder under build/" >&2; exit 2 ;; esac
mkdir -p "$out/keys"
export MCR_FIXTURE_TRUST=ON MCR_UPDATE_URL=http://127.0.0.1:8765/ MCR_TRUST_ROOT_FILE=$out/root.json
tool=$root/build/package-tool/mcr_release
run() { "$root/packaging/in-container.sh" "${MCR_LINUX_IMAGE:-mcr-linux:24.04}" "$@"; }

# Always rebuilt (incremental): an old tool would sign feeds without newer
# fields such as notes_url.
run bash -euc 'cmake -S . -B build/package-tool -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DMCR_BUILD_TESTS=OFF -DMCR_BUILD_VIEWER=OFF -DMCR_TRUST_ROOT_FILE= -DMCR_UPDATE_URL= >/dev/null
    cmake --build build/package-tool --target mcr_release >/dev/null'
if [ ! -e "$out/root.json" ]; then
    for key in root feed root2 feed2; do run "$tool" keygen "$out/keys/$key"; done
    run "$tool" root --version 1 --purpose fixture --days 400 --root-key "$out/keys/root.pub" \
        --feed-key "$out/keys/feed.pub" --sign "$out/keys/root" --out "$out/root.json"
    run "$tool" root --version 2 --purpose fixture --days 400 --root-key "$out/keys/root2.pub" \
        --feed-key "$out/keys/feed2.pub" --sign "$out/keys/root" --sign "$out/keys/root2" \
        --out "$out/root-2.json"
fi
if [ "$systems" = keys ]; then  # the keys and tool only (make-upgrade-releases.sh)
    cp "$tool" "$out/mcr_release"
    exit 0
fi
for system in $systems; do
    MCR_FIXTURE_OUT=$out/a MCR_GAME_VERSION=0.2.0 MCR_LAUNCHER_VERSION=0.1.0 \
        "$root/packaging/package.sh" "$system"
    MCR_FIXTURE_OUT=$out/b MCR_GAME_VERSION=0.3.0 MCR_LAUNCHER_VERSION=0.2.0 \
        MCR_MIN_LAUNCHER=0.2.0 "$root/packaging/package.sh" "$system"
done
cp "$tool" "$out/mcr_release"
case " $systems " in *" linux "*)
    run gcc -std=gnu17 -O1 -shared -fPIC -I/opt/sdl3/include -o "$out/virtual-gamepad.so" \
        "$root/analysis/qa_harness/virtual_gamepad.c" -ldl ;;
esac
case " $systems " in *" windows "*)
    "$root/packaging/in-container.sh" "${MCR_WINDOWS_IMAGE:-mcr-mingw:24.04}" \
        x86_64-w64-mingw32-gcc -O1 -static -s -o "$out/broken-start.exe" \
        "$root/analysis/qa_harness/broken_start.c" ;;
esac
