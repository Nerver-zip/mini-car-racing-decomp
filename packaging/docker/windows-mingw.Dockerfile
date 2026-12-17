# MinGW-w64 cross toolchain for the Windows x86-64 package (MCR-18).
# Build: docker build -f packaging/docker/windows-mingw.Dockerfile -t mcr-mingw:24.04 packaging/docker
FROM ubuntu:24.04
ARG SDL_TAG=release-3.4.22
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      g++-mingw-w64-x86-64-posix gcc-mingw-w64-x86-64-posix binutils-mingw-w64-x86-64 \
      cmake ninja-build git ca-certificates python3 file ccache \
    && rm -rf /var/lib/apt/lists/*
COPY mingw-w64-x86_64.cmake /opt/toolchains/mingw-w64-x86_64.cmake
RUN git clone --depth 1 --branch ${SDL_TAG} https://github.com/libsdl-org/SDL.git /src/SDL \
    && cmake -S /src/SDL -B /src/SDL/build -G Ninja \
         -DCMAKE_TOOLCHAIN_FILE=/opt/toolchains/mingw-w64-x86_64.cmake \
         -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/opt/mingw-sdl3 \
         -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF \
    && cmake --build /src/SDL/build && cmake --install /src/SDL/build \
    && git -C /src/SDL rev-parse HEAD > /opt/mingw-sdl3/SDL_REVISION \
    && rm -rf /src/SDL
