#!/usr/bin/env bash
# Create a directory of shims named like a Linux build directory, each
# running the matching Windows executable through an isolated Wine prefix.
# Harness scripts that take --build DIR can then exercise the Windows build.
# Usage: packaging/wine-shims.sh WINDOWS_BUILD_DIR SHIM_DIR [WINEPREFIX]
set -euo pipefail
src=$(cd "$1" && pwd); out=$2; prefix=${3:-$src/../wine-tests}
mkdir -p "$out"; prefix=$(mkdir -p "$prefix" && cd "$prefix" && pwd)
for exe in "$src"/*.exe; do
  name=$(basename "$exe" .exe)
  cat > "$out/$name" <<SHIM
#!/usr/bin/env bash
set -o pipefail
export WINEPREFIX="$prefix" WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml,winepulse.drv,winealsa.drv,wineoss.drv=" SDL_AUDIO_DRIVER=dummy
unset DISPLAY WAYLAND_DISPLAY
wine "$exe" "\$@" | tr -d '\r'
SHIM
  chmod +x "$out/$name"
done
