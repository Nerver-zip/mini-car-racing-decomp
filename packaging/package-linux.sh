#!/usr/bin/env bash
# Build and package the Linux x86-64 player build (MCR-18).
#
#   packaging/package-linux.sh [OUTPUT_DIR]
#
# Builds in the pinned Ubuntu 24.04 container (packaging/docker/
# linux-ubuntu2404.Dockerfile, image mcr-linux:24.04) with the network off.
# The binary links libstdc++ and libgcc statically, needs glibc 2.39 or
# newer, and loads the bundled libSDL3.so.0 from lib/ through
# RUNPATH=$ORIGIN/lib. SDL loads X11 or Wayland, OpenGL and the audio
# server from the system at run time. No game data is included.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
out=${1:-$root/dist}
image=${MCR_LINUX_IMAGE:-mcr-linux:24.04}
build=$root/build/package-linux
glibc_floor=2.39

cd "$root"
revision=$(git rev-parse --short=12 HEAD)
if [ -n "$(git status --porcelain --untracked-files=no)" ]; then
    revision="$revision-dirty"
fi
version=0.1.0-research+$revision
name=mini-car-racing-${version//+/-}-linux-x86_64

packaging/in-container.sh "$image" bash -c "
    set -euo pipefail
    cmake --fresh -S . -B '$build' -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_PREFIX_PATH=/opt/sdl3 -DMCR_BUILD_TESTS=OFF -DCMAKE_CXX_COMPILER_LAUNCHER=\$MCR_LAUNCHER \
        -DCMAKE_EXE_LINKER_FLAGS='-static-libstdc++ -static-libgcc' \
        -DMCR_BUILD_REVISION='$revision' >/dev/null
    cmake --build '$build' --target mini-car-racing
    rm -rf '$build/stage' && mkdir -p '$build/stage/data' '$build/stage/lib'
    strip -o '$build/stage/mini-car-racing' '$build/mini-car-racing'
    patchelf --set-rpath '\$ORIGIN/lib' '$build/stage/mini-car-racing'
    sdl=\$(readlink -f /opt/sdl3/lib/libSDL3.so.0)
    strip -o '$build/stage/lib/libSDL3.so.0' \"\$sdl\"
    {
        echo 'Third-party notices for the Mini Car Racing reconstruction (Linux build)'
        echo
        echo \"== SDL3 \$(cat /opt/sdl3/SDL_REVISION) (zlib license) ==\"
        cat /opt/sdl3/share/licenses/SDL3/LICENSE.txt
        echo
        echo '== Khronos OpenGL headers (MIT), used at build time =='
        sed -n '1,/\*\//p' third_party/khronos/include/GL/glcorearb.h | head -40
        echo
        echo '== GCC runtime: libstdc++, libgcc (GPL-3.0 with GCC Runtime Library Exception), statically linked =='
        cat /usr/share/doc/libstdc++6/copyright 2>/dev/null || cat /usr/share/doc/gcc-14-base/copyright
    } > '$build/stage/NOTICES.txt'
    {
        echo 'version: $version'
        echo 'commit: $(git rev-parse HEAD)'
        echo 'compiler: '\$(g++ --version | head -1)
        echo 'sdl3: revision '\$(cat /opt/sdl3/SDL_REVISION)
        echo 'image: $image (glibc '\$(ldd --version | head -1 | awk '{print \$NF}')')'
        for f in mini-car-racing lib/libSDL3.so.0; do
            echo \"needed (\$f):\"
            readelf -d '$build/stage/'\$f | sed -n 's/.*(NEEDED).*\[\(.*\)\]/  \1/p'
            echo \"runpath (\$f): \"\$(readelf -d '$build/stage/'\$f | sed -n 's/.*(RUNPATH).*\[\(.*\)\]/\1/p')
            echo \"glibc versions (\$f): \"\$(objdump -T '$build/stage/'\$f | grep -o 'GLIBC_[0-9.]*' | sort -uV | tr '\n' ' ')
        done
    } > '$build/stage/BUILD-INFO.txt'
"

stage=$build/stage
cp packaging/linux/README.txt "$stage/README.txt"
cp packaging/windows/data-README.txt "$stage/data/README.txt"

# Reject any symbol version above the declared glibc floor, and any
# library outside glibc, libm and the bundled SDL3.
newest=$(sed -n 's/^glibc versions[^:]*: //p' "$stage/BUILD-INFO.txt" | tr ' ' '\n' |
    sed -n 's/^GLIBC_//p' | sort -V | tail -1)
if [ "$(printf '%s\n%s\n' "$newest" "$glibc_floor" | sort -V | tail -1)" != "$glibc_floor" ]; then
    echo "requires GLIBC_$newest, above the $glibc_floor floor" >&2
    exit 1
fi
unexpected=$(sed -n 's/^  //p' "$stage/BUILD-INFO.txt" | sort -u |
    grep -vE '^(libSDL3\.so\.0|libc\.so\.6|libm\.so\.6|ld-linux-x86-64\.so\.2|libpthread\.so\.0|libdl\.so\.2|librt\.so\.1)$' || true)
if [ -n "$unexpected" ]; then
    echo "unexpected shared libraries:" >&2
    echo "$unexpected" >&2
    exit 1
fi

(cd "$stage" && find . -type f ! -name BUILD-INFO.txt -print0 | sort -z | xargs -0 sha256sum |
    sed 's|  \./|  |' | sed 's/^/  /') > "$build/sums"
{ echo 'sha256:'; cat "$build/sums"; } >> "$stage/BUILD-INFO.txt"

mkdir -p "$out"
rm -rf "${out:?}/$name" "$out/$name.tar.gz"
cp -r "$stage" "$out/$name"
tar --sort=name --owner=0 --group=0 --numeric-owner --mtime=2026-01-01 \
    -C "$out" -czf "$out/$name.tar.gz" "$name"
(cd "$out" && sha256sum "$name.tar.gz")
