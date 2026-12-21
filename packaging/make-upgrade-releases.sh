#!/usr/bin/env bash
# Make the standalone-update test releases: A is the released 0.3.0 source
# (the v0.3.0 tag), B is this checkout. Both use disposable fixture keys, so
# the 0.3.0 launcher's own updater installs B from a local feed
# (analysis/qa_harness/launcher_e2e.py --suite standalone-update).
#
#   packaging/make-upgrade-releases.sh OUTPUT_DIR LEGACY_TREE [linux] [windows]
#
# LEGACY_TREE is a clean checkout of v0.3.0, for example
#   git worktree add build/mcre-01/v030 v0.3.0
# A keeps the tag's versions (game and launcher 0.3.0). B uses this
# checkout's version, and its game requires the launcher of the same
# version, as release.yml packages it. The released 0.3.0 downloads trust
# only the production root, so a local feed cannot be signed for them; see
# docs/RELEASING.md for the release-time check with the real downloads.
# The programs accept only http://127.0.0.1:8765/ and say TEST BUILD.
# Nothing here may be given to players.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
out=$(realpath -m "${1:?output folder}"); shift
legacy=$(realpath "${1:?v0.3.0 checkout}"); shift
systems=${*:-linux windows}
case "$out" in "$root"/build/*) ;; *) echo "use a folder under build/" >&2; exit 2 ;; esac
if [ "$(git -C "$legacy" describe --tags --exact-match 2>/dev/null)" != v0.3.0 ]; then
    echo "$legacy is not a checkout of v0.3.0" >&2; exit 2
fi
if [ -n "$(git -C "$legacy" status --porcelain --untracked-files=no)" ]; then
    echo "$legacy has local changes" >&2; exit 2
fi
current=$(sed -n 's/^project(.* VERSION \([0-9.]*\).*/\1/p' "$root/CMakeLists.txt")
mkdir -p "$out/keys"
# The same disposable keys, trust roots and signing tool as the other tests.
"$root/packaging/make-test-releases.sh" "$out" keys
export MCR_FIXTURE_TRUST=ON MCR_UPDATE_URL=http://127.0.0.1:8765/ MCR_TRUST_ROOT_FILE=$out/root.json
for system in $systems; do
    (cd "$legacy" && MCR_FIXTURE_OUT=$out/a "$legacy/packaging/package.sh" "$system")
    MCR_FIXTURE_OUT=$out/b MCR_GAME_VERSION=$current MCR_LAUNCHER_VERSION=$current \
        MCR_MIN_LAUNCHER=$current "$root/packaging/package.sh" "$system"
done
run() { "$root/packaging/in-container.sh" "${MCR_LINUX_IMAGE:-mcr-linux:24.04}" "$@"; }
case " $systems " in *" linux "*)
    run gcc -std=gnu17 -O1 -shared -fPIC -I/opt/sdl3/include -o "$out/virtual-gamepad.so" \
        "$root/analysis/qa_harness/virtual_gamepad.c" -ldl ;;
esac
case " $systems " in *" windows "*)
    "$root/packaging/in-container.sh" "${MCR_WINDOWS_IMAGE:-mcr-mingw:24.04}" \
        x86_64-w64-mingw32-gcc -O1 -static -s -o "$out/broken-start.exe" \
        "$root/analysis/qa_harness/broken_start.c" ;;
esac
