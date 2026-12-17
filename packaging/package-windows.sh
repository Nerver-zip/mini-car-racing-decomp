#!/usr/bin/env bash
# Build and package the Windows x86-64 player build (MCR-18).
#
#   packaging/package-windows.sh [OUTPUT_DIR]
#
# Builds in the pinned MinGW-w64 container (packaging/docker/
# windows-mingw.Dockerfile, image mcr-mingw:24.04), with the network off,
# then assembles a relocatable folder and a zip under OUTPUT_DIR (default
# dist/). No game data is included. The zip name carries the version and
# commit; BUILD-INFO.txt records the toolchain and SHA-256 of every file.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
out=${1:-$root/dist}
image=${MCR_WINDOWS_IMAGE:-mcr-mingw:24.04}
build=$root/build/package-windows

cd "$root"
revision=$(git rev-parse --short=12 HEAD)
if [ -n "$(git status --porcelain --untracked-files=no)" ]; then
    revision="$revision-dirty"
fi
version=0.1.0-research+$revision
epoch=$(git log -1 --format=%ct)
name=mini-car-racing-${version//+/-}-windows-x86_64

packaging/in-container.sh "$image" bash -c "
    set -euo pipefail
    cmake --fresh -S . -B '$build' -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64-x86_64.cmake \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/opt/mingw-sdl3 \
        -DMCR_BUILD_TESTS=OFF -DCMAKE_CXX_COMPILER_LAUNCHER=\$MCR_LAUNCHER -DMCR_BUILD_REVISION='$revision' >/dev/null
    cmake --build '$build' --target mini-car-racing
    rm -rf '$build/stage' && mkdir -p '$build/stage/data'
    # strip writes the PE time stamp; pin it to the commit time.
    SOURCE_DATE_EPOCH=$epoch \
        x86_64-w64-mingw32-strip -o '$build/stage/mini-car-racing.exe' '$build/mini-car-racing.exe'
    cp /opt/mingw-sdl3/bin/SDL3.dll '$build/stage/'
    {
        echo 'Third-party notices for the Mini Car Racing reconstruction (Windows build)'
        echo
        echo \"== SDL3 \$(cat /opt/mingw-sdl3/SDL_REVISION) (zlib license) ==\"
        cat /opt/mingw-sdl3/share/licenses/SDL3/LICENSE.txt
        echo
        echo '== Khronos OpenGL headers (MIT), used at build time =='
        sed -n '1,/\*\//p' third_party/khronos/include/GL/glcorearb.h | head -40
        echo
        echo '== MinGW-w64 runtime, winpthreads and headers (statically linked) =='
        cat /usr/share/doc/mingw-w64-common/copyright
        echo
        echo '== GCC runtime: libstdc++, libgcc (GPL-3.0 with GCC Runtime Library Exception) =='
        cat /usr/share/doc/gcc-mingw-w64-base/copyright
    } > '$build/stage/NOTICES.txt'
    {
        echo 'version: $version'
        echo 'commit: $(git rev-parse HEAD)'
        echo 'compiler: '\$(x86_64-w64-mingw32-g++-posix --version | head -1)
        echo 'sdl3: release tag from image, revision '\$(cat /opt/mingw-sdl3/SDL_REVISION)
        echo 'image: $image'
        echo 'imports (mini-car-racing.exe):'
        x86_64-w64-mingw32-objdump -p '$build/stage/mini-car-racing.exe' | sed -n 's/^\tDLL Name: /  /p'
        echo 'imports (SDL3.dll):'
        x86_64-w64-mingw32-objdump -p '$build/stage/SDL3.dll' | sed -n 's/^\tDLL Name: /  /p'
    } > '$build/stage/BUILD-INFO.txt'
"

stage=$build/stage
cp packaging/windows/README.txt "$stage/README.txt"
cp packaging/windows/data-README.txt "$stage/data/README.txt"

# Every import must be SDL3.dll or a DLL that ships with Windows.
allowed='^(SDL3\.dll|KERNEL32\.dll|USER32\.dll|GDI32\.dll|SHELL32\.dll|ADVAPI32\.dll|ole32\.dll|OLEAUT32\.dll|IMM32\.dll|VERSION\.dll|SETUPAPI\.dll|WINMM\.dll|msvcrt\.dll|WS2_32\.dll|IPHLPAPI\.DLL|CFGMGR32\.dll|HID\.DLL|OPENGL32\.dll|dwmapi\.dll|UxTheme\.dll|api-ms-win-[a-z0-9-]+\.dll)$'
unexpected=$(sed -n 's/^  //p' "$stage/BUILD-INFO.txt" | sort -u | grep -viE "$allowed" || true)
if [ -n "$unexpected" ]; then
    echo "unexpected DLL imports:" >&2
    echo "$unexpected" >&2
    exit 1
fi
# The UTF-8 code page manifest lets narrow file names carry any character.
if ! grep -aq 'activeCodePage' "$stage/mini-car-racing.exe"; then
    echo "mini-car-racing.exe lacks the UTF-8 code page manifest" >&2
    exit 1
fi

(cd "$stage" && find . -type f ! -name BUILD-INFO.txt -print0 | sort -z | xargs -0 sha256sum |
    sed 's|  \./|  |' | sed 's/^/  /') > "$build/sums"
{ echo 'sha256:'; cat "$build/sums"; } >> "$stage/BUILD-INFO.txt"

mkdir -p "$out"
rm -rf "${out:?}/$name" "$out/$name.zip"
cp -r "$stage" "$out/$name"
python3 - "$out" "$name" <<'EOF'
import os, sys, zipfile
out, name = sys.argv[1], sys.argv[2]
base = os.path.join(out, name)
with zipfile.ZipFile(base + ".zip", "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for folder, dirs, files in os.walk(base):
        dirs.sort()
        for f in sorted(files):
            path = os.path.join(folder, f)
            arc = os.path.join(name, os.path.relpath(path, base)).replace(os.sep, "/")
            info = zipfile.ZipInfo(arc, date_time=(2026, 1, 1, 0, 0, 0))
            info.external_attr = 0o644 << 16
            info.compress_type = zipfile.ZIP_DEFLATED
            with open(path, "rb") as fh:
                z.writestr(info, fh.read())
EOF
(cd "$out" && sha256sum "$name.zip")
