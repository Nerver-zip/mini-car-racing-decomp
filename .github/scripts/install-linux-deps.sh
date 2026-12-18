#!/bin/sh
# Install the build, headless graphics and Python dependencies of the dev
# and core presets inside a CI distribution container, then print the
# installed versions. Usage: install-linux-deps.sh debian|fedora
# The same script reproduces a CI leg locally, for example:
#   docker run --rm -v "$PWD:/src" -w /src fedora:43 sh -c \
#     '.github/scripts/install-linux-deps.sh fedora && cmake --preset dev && ...'
set -eu

case "${1:?family}" in
debian)
    export DEBIAN_FRONTEND=noninteractive
    apt-get -o Acquire::Retries=3 update
    apt-get -o Acquire::Retries=3 install --yes --no-install-recommends \
        build-essential ca-certificates ccache cmake git libcurl4-openssl-dev libgl-dev \
        libgl1-mesa-dri libglx-mesa0 libsdl3-dev mesa-utils ninja-build \
        openssl python3 python3-numpy python3-pil python3-xlib xauth \
        xserver-xorg-core xvfb zstd
    dpkg-query -W -f='${Package} ${Version}\n' \
        build-essential ccache cmake git libgl-dev libgl1-mesa-dri \
        libglx-mesa0 libsdl3-dev mesa-utils ninja-build python3 \
        python3-numpy python3-pil xvfb
    ;;
fedora)
    dnf -y --setopt=install_weak_deps=False install \
        ccache cmake gcc-c++ git-core glx-utils libcurl-devel mesa-dri-drivers \
        mesa-libGL-devel ninja-build python3 python3-numpy python3-pillow \
        SDL3-devel openssl python3-xlib tar which xorg-x11-server-Xvfb xorg-x11-xauth zstd
    rpm -q ccache cmake gcc-c++ git-core glx-utils mesa-dri-drivers \
        mesa-libGL-devel ninja-build python3 python3-numpy python3-pillow \
        SDL3-devel xorg-x11-server-Xvfb
    ;;
*)
    echo "unknown distribution family: $1" >&2
    exit 2
    ;;
esac

cmake --version | sed -n '1p'
c++ --version | sed -n '1p'
python3 -c "import numpy, PIL; print(f'NumPy {numpy.__version__}, Pillow {PIL.__version__}')"
# Fail before configure if a tool is absent; CMake would otherwise warn
# and silently omit the headless renderer tests.
command -v ccache glxinfo xvfb-run
