# Linux x86-64 package baseline (MCR-18): Ubuntu 24.04 LTS, glibc 2.39, GCC 13.
# Build: docker build -f packaging/docker/linux-ubuntu2404.Dockerfile -t mcr-linux:24.04 packaging/docker
FROM ubuntu:24.04
ARG SDL_TAG=release-3.4.22
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      g++ cmake ninja-build git ca-certificates python3 file ccache pkg-config patchelf \
      libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev \
      libxkbcommon-dev libwayland-dev wayland-protocols libdecor-0-dev libegl-dev libgl-dev \
      libgles-dev libpulse-dev libasound2-dev libpipewire-0.3-dev libdbus-1-dev libudev-dev \
      libdrm-dev libgbm-dev libibus-1.0-dev libxtst-dev libxrender-dev libxinerama-dev \
      libusb-1.0-0-dev libsndio-dev libjack-jackd2-dev liburing-dev \
    && rm -rf /var/lib/apt/lists/*
RUN git clone --depth 1 --branch ${SDL_TAG} https://github.com/libsdl-org/SDL.git /src/SDL \
    && cmake -S /src/SDL -B /src/SDL/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
         -DCMAKE_INSTALL_PREFIX=/opt/sdl3 -DSDL_SHARED=ON -DSDL_STATIC=OFF \
         -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF \
    && cmake --build /src/SDL/build && cmake --install /src/SDL/build \
    && git -C /src/SDL rev-parse HEAD > /opt/sdl3/SDL_REVISION \
    && rm -rf /src/SDL
