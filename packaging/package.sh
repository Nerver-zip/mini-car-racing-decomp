#!/usr/bin/env bash
# Build the player downloads for one system.
#
#   packaging/package.sh linux|windows [OUTPUT_DIR]
#
# Writes to OUTPUT_DIR (default dist/):
#   game-VERSION-TARGET.zip, launcher-VERSION-TARGET.zip   update packages
#   assets-NAME-VERSION.zip                                asset packages
#   MiniCarRacing-Setup-VERSION-TARGET.exe or .tar.gz      first installation
#   SHA256SUMS-TARGET, BUILD-INFO-TARGET.txt
#
# Everything is compiled in the pinned images of packaging/docker with the
# network off. docs/RELEASING.md describes the settings:
#   MCR_GAME_VERSION, MCR_LAUNCHER_VERSION, MCR_MIN_LAUNCHER
#   MCR_UPDATE_URL, MCR_TRUST_ROOT_FILE    update service; unset means none
#   MCR_FIXTURE_TRUST=ON                   test packages; needs MCR_FIXTURE_OUT
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
system=${1:?linux or windows}
out=$(realpath -m "${2:-$root/dist}")
cd "$root"

# The default version of both parts lives in CMake; read it there.
project_version=$(sed -n 's/^project(.* VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
game_version=${MCR_GAME_VERSION:-$project_version}
launcher_version=${MCR_LAUNCHER_VERSION:-$project_version}
min_launcher=${MCR_MIN_LAUNCHER:-0.1.0}
url=${MCR_UPDATE_URL:-}
fixture=${MCR_FIXTURE_TRUST:-OFF}

revision=$(git rev-parse --short=12 HEAD)
if [ -n "$(git status --porcelain --untracked-files=no)" ]; then
    revision="$revision-dirty"
fi
epoch=$(git log -1 --format=%ct)

# Test trust must never reach a player download.
if [ "$fixture" = ON ]; then
    out=${MCR_FIXTURE_OUT:?test packages need their own folder in MCR_FIXTURE_OUT}
elif [ -n "${MCR_TRUST_ROOT_FILE:-}" ]; then
    python3 - "$MCR_TRUST_ROOT_FILE" <<'PY'
import base64, json, sys
envelope = json.load(open(sys.argv[1]))
if json.loads(base64.b64decode(envelope["payload"]))["purpose"] != "production":
    sys.exit("refusing to package: the trust root is a test fixture")
PY
    case "$url" in https://*/) ;; *) echo "MCR_UPDATE_URL must be https:// and end in /" >&2; exit 1 ;; esac
fi
work=$root/build/package-$system
mkdir -p "$work"
trust=
if [ -n "${MCR_TRUST_ROOT_FILE:-}" ]; then
    trust=$work/trust-root.json
    cp "$MCR_TRUST_ROOT_FILE" "$trust"
fi
settings=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DMCR_BUILD_TESTS=OFF
    "-DMCR_BUILD_REVISION=$revision" "-DMCR_GAME_VERSION=$game_version"
    "-DMCR_LAUNCHER_VERSION=$launcher_version" "-DMCR_UPDATE_URL=$url"
    "-DMCR_TRUST_ROOT_FILE=$trust" "-DMCR_FIXTURE_TRUST=$fixture")

linux_image=${MCR_LINUX_IMAGE:-mcr-linux:24.04}
case "$system" in
linux)
    image=$linux_image target=linux-x86_64 exe= sdl=/opt/sdl3 net=/opt/net
    settings+=(-DCMAKE_PREFIX_PATH="/opt/sdl3;/opt/net"
        "-DCMAKE_EXE_LINKER_FLAGS=-static-libstdc++ -static-libgcc")
    ;;
windows)
    image=${MCR_WINDOWS_IMAGE:-mcr-mingw:24.04} target=windows-x86_64 exe=.exe
    sdl=/opt/mingw-sdl3 net=/opt/mingw-net
    settings+=(-DCMAKE_PREFIX_PATH="/opt/mingw-sdl3;/opt/mingw-net"
        "-DCMAKE_TOOLCHAIN_FILE=$root/cmake/toolchains/mingw-w64-x86_64.cmake")
    ;;
*) echo "unknown system: $system" >&2; exit 2 ;;
esac

# The packing tool runs here, whichever system the programs are for.
tool=$root/build/package-tool-$system
packaging/in-container.sh "$linux_image" bash -euo pipefail -c '
    tool=$1; shift
    cmake --fresh -S . -B "$tool" "$@" -DMCR_BUILD_VIEWER=OFF \
        -DCMAKE_CXX_COMPILER_LAUNCHER="$MCR_LAUNCHER" >/dev/null
    cmake --build "$tool" --target mcr_release' - "$tool" \
    -G Ninja -DCMAKE_BUILD_TYPE=Release -DMCR_BUILD_TESTS=OFF \
    "-DMCR_BUILD_REVISION=$revision" "-DMCR_GAME_VERSION=$game_version" \
    "-DMCR_LAUNCHER_VERSION=$launcher_version" "-DMCR_FIXTURE_TRUST=$fixture"

rm -rf "$work/stage"
mkdir -p "$work/stage/game" "$work/stage/launcher"
packaging/in-container.sh "$image" bash -euo pipefail -c '
    work=$1 exe=$2 sdl=$3 net=$4 epoch=$5; shift 5
    cmake --fresh -S . -B "$work/build" "$@" \
        -DCMAKE_CXX_COMPILER_LAUNCHER="$MCR_LAUNCHER" >/dev/null
    cmake --build "$work/build" --target mini-car-racing mini-car-racing-launcher mini-car-racing-start
    stage=$work/stage
    export SOURCE_DATE_EPOCH=$epoch # strip writes the PE time stamp
    strip=strip
    [ -z "$exe" ] || strip=x86_64-w64-mingw32-strip
    $strip -o "$stage/game/mini-car-racing$exe" "$work/build/mini-car-racing$exe"
    $strip -o "$stage/launcher/mini-car-racing-launcher$exe" "$work/build/mini-car-racing-launcher$exe"
    $strip -o "$stage/launcher/MiniCarRacing$exe" "$work/build/MiniCarRacing$exe"
    for part in game launcher; do
        if [ -z "$exe" ]; then
            mkdir -p "$stage/$part/lib"
            strip -o "$stage/$part/lib/libSDL3.so.0" "$(readlink -f $sdl/lib/libSDL3.so.0)"
        else
            cp $sdl/bin/SDL3.dll "$stage/$part/"
        fi
    done
    if [ -z "$exe" ]; then
        for f in game/mini-car-racing launcher/mini-car-racing-launcher; do
            patchelf --set-rpath "\$ORIGIN/lib" "$stage/$f"
        done
        patchelf --remove-rpath "$stage/launcher/MiniCarRacing"
    fi
    section() { printf "\n== %s ==\n" "$1"; }
    common() {
        section "SDL3 $(cat $sdl/SDL_REVISION) (zlib license)"
        cat $sdl/share/licenses/SDL3/LICENSE.txt
        if [ -z "$exe" ]; then
            section "GCC runtime: libstdc++, libgcc (GPL-3.0 with GCC Runtime Library Exception), statically linked"
            cat /usr/share/doc/libstdc++6/copyright 2>/dev/null || cat /usr/share/doc/gcc-14-base/copyright
        else
            section "MinGW-w64 runtime, winpthreads and headers (statically linked)"
            cat /usr/share/doc/mingw-w64-common/copyright
            section "GCC runtime: libstdc++, libgcc (GPL-3.0 with GCC Runtime Library Exception)"
            cat /usr/share/doc/gcc-mingw-w64-base/copyright
        fi
    }
    {
        echo "Notices for Mini Car Racing, the game"
        section "JSON for Modern C++ (MIT)"; cat third_party/nlohmann/LICENSE.MIT
        section "Real-ESRGAN network weights (BSD-3-Clause)"; cat third_party/real-esrgan/LICENSE
        section "stb_image (MIT)"; cat third_party/stb/LICENSE
        section "Mini Car Racing (MIT); the original game is not covered"; cat LICENSE
        section "Khronos OpenGL headers (MIT), used at build time"
        sed -n "1,/\*\//p" third_party/khronos/include/GL/glcorearb.h | head -40
        common
    } > "$stage/game/NOTICES.txt"
    {
        echo "Notices for Mini Car Racing, the launcher"
        section "Mini Car Racing (MIT); the original game is not covered"; cat LICENSE
        section "Dear ImGui (MIT)"; cat third_party/imgui/LICENSE.txt
        section "miniz (MIT)"; cat third_party/miniz/LICENSE
        section "Monocypher (CC0-1.0 or BSD-2-Clause)"; cat third_party/monocypher/LICENCE.txt
        section "JSON for Modern C++ (MIT)"; cat third_party/nlohmann/LICENSE.MIT
        section "Barlow fonts (SIL Open Font License 1.1)"; cat third_party/barlow/OFL.txt
        for f in $net/share/licenses/*.txt; do
            section "$(basename "$f" .txt), from $(cat $net/VERSIONS)"; cat "$f"
        done
        common
    } > "$stage/launcher/NOTICES.txt"
    {
        echo "compiler: $(if [ -z "$exe" ]; then g++ --version; else x86_64-w64-mingw32-g++-posix --version; fi | head -1)"
        echo "sdl3: revision $(cat $sdl/SDL_REVISION)"
        echo "https client: $(cat $net/VERSIONS)"
        for f in $(cd "$stage" && find . -name "*.so.0" -o -name "*.dll" -o -name "mini-car-racing*" -o -name "MiniCarRacing*" | sort); do
            echo "needs (${f#./}):"
            if [ -z "$exe" ]; then
                readelf -d "$stage/$f" | sed -n "s/.*(NEEDED).*\[\(.*\)\]/  \1/p"
                echo "glibc (${f#./}): $(objdump -T "$stage/$f" | grep -o "GLIBC_[0-9.]*" | sort -uV | tail -1)"
            else
                x86_64-w64-mingw32-objdump -p "$stage/$f" | sed -n "s/^\tDLL Name: /  /p"
            fi
        done
    } > "$work/toolchain.txt"' - "$work" "$exe" "$sdl" "$net" "$epoch" "${settings[@]}"

# Only system libraries and the bundled SDL3 may be needed.
if [ "$system" = linux ]; then
    glibc_floor=2.39
    newest=$(sed -n 's/^glibc.*GLIBC_//p' "$work/toolchain.txt" | sort -V | tail -1)
    if [ "$(printf '%s\n%s\n' "$newest" "$glibc_floor" | sort -V | tail -1)" != "$glibc_floor" ]; then
        echo "requires GLIBC_$newest, above the $glibc_floor floor" >&2
        exit 1
    fi
    allowed='^(libSDL3\.so\.0|libc\.so\.6|libm\.so\.6|ld-linux-x86-64\.so\.2|libpthread\.so\.0|libdl\.so\.2|librt\.so\.1)$'
else
    allowed='^(SDL3|KERNEL32|USER32|GDI32|SHELL32|ADVAPI32|ole32|OLEAUT32|IMM32|VERSION|SETUPAPI|WINMM|msvcrt|WS2_32|IPHLPAPI|CFGMGR32|HID|OPENGL32|dwmapi|UxTheme|CRYPT32|bcrypt|Secur32|api-ms-win-[a-z0-9-]+)\.dll$'
    for program in "$work"/stage/*/*.exe; do
        # The UTF-8 code page manifest lets narrow file names carry any character.
        grep -aq activeCodePage "$program" || { echo "$program lacks the UTF-8 manifest" >&2; exit 1; }
    done
fi
unexpected=$(sed -n 's/^  //p' "$work/toolchain.txt" | sort -u | grep -viE "$allowed" || true)
if [ -n "$unexpected" ]; then
    printf 'unexpected libraries:\n%s\n' "$unexpected" >&2
    exit 1
fi

cp packaging/README-GAME.txt "$work/stage/game/README.txt"
cp packaging/README-LAUNCHER.txt "$work/stage/launcher/README.txt"
cp packaging/icon/mini-car-racing.png "$work/stage/launcher/"

# Exactly these files; anything else is a mistake.
if [ "$system" = linux ]; then library=lib/libSDL3.so.0; else library=SDL3.dll; fi
expected=$(printf '%s\n' game/{NOTICES.txt,README.txt,"mini-car-racing$exe","$library"} \
    launcher/{NOTICES.txt,README.txt,mini-car-racing.png,"MiniCarRacing$exe","mini-car-racing-launcher$exe","$library"} | LC_ALL=C sort)
found=$(cd "$work/stage" && find . ! -type d | sed 's|^\./||' | LC_ALL=C sort)
if [ "$expected" != "$found" ]; then
    diff <(echo "$expected") <(echo "$found") >&2 || true
    exit 1
fi
if [ "$fixture" != ON ] && grep -rl fixture-trust-enabled "$work/stage" | grep -q .; then
    echo "a player program contains the test-trust interface" >&2
    exit 1
fi

mkdir -p "$out"
run() { packaging/in-container.sh "$linux_image" "$tool/mcr_release" "$@"; }
for part in game launcher; do
    version=$game_version needs=$min_launcher
    if [ $part = launcher ]; then version=$launcher_version needs=0.0.0; fi
    rm -f "$work/$part-$version-$target.zip"
    run package --component $part --version "$version" --target $target --min-launcher "$needs" \
        --out "$work/$part-$version-$target.zip" "$work/stage/$part" >/dev/null
done
game=game-$game_version-$target.zip launcher=launcher-$launcher_version-$target.zip
# The project's own art, with versions of its own (formats/ASSET-PACKAGES.md).
assets=()
for manifest in assets/*/manifest.json; do
    package=$(python3 -c 'import json, sys; m = json.load(open(sys.argv[1]))
print("assets-{name}-{version}.zip".format(**m))' "$manifest")
    rm -f "$work/$package"
    run package --component assets --out "$work/$package" "$(dirname "$manifest")" >/dev/null
    assets+=("$package")
done
setup=MiniCarRacing-Setup-$game_version-$target
run setup --start "$work/stage/launcher/MiniCarRacing$exe" --out "$work/$setup$exe" \
    "$work/$launcher" "$work/$game" "${assets[@]/#/$work/}" >/dev/null
if [ "$system" = linux ]; then
    chmod 755 "$work/$setup"
    rm -rf "$work/tar" && mkdir -p "$work/tar/$setup"
    mv "$work/$setup" "$work/tar/$setup/MiniCarRacing-Setup"
    cp packaging/README-LAUNCHER.txt "$work/tar/$setup/README.txt"
    tar --sort=name --owner=0 --group=0 --numeric-owner --mtime="@$epoch" \
        -C "$work/tar" -cf - "$setup" | gzip -n > "$work/$setup.tar.gz"
    setup=$setup.tar.gz
else
    setup=$setup.exe
fi
cp "$work/$game" "$work/$launcher" "${assets[@]/#/$work/}" "$work/$setup" "$out/"
(cd "$out" && sha256sum "$setup" "$game" "$launcher" "${assets[@]}" | tee "SHA256SUMS-$target")
{
    echo "game: $game_version"
    echo "launcher: $launcher_version"
    echo "commit: $(git rev-parse HEAD)${revision#"${revision%-dirty}"}"
    echo "updates: ${url:-none}$([ "$fixture" = ON ] && echo ' (TEST TRUST)' || true)"
    echo "image: $image"
    cat "$work/toolchain.txt"
    echo "sha256:"
    (cd "$work/stage" && find . -type f -print0 | LC_ALL=C sort -z | xargs -0 sha256sum | sed 's|  \./|  |; s/^/  /')
} > "$out/BUILD-INFO-$target.txt"
