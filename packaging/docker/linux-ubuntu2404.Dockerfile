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
# The launcher's HTTPS client, static: libcurl with Mbed TLS, HTTP(S) only.
ARG MBEDTLS=3.6.8
ARG MBEDTLS_SHA256=bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b
ARG CURL=8.24.0
ARG CURL_SHA256=fc2186817a3966cc99567da5d7284bcd5ed0538d654a634f666ebeeeebe4b174
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      curl bzip2 xz-utils && rm -rf /var/lib/apt/lists/* \
    && mkdir -p /src/net && cd /src/net \
    && curl -fsSLo mbedtls.tar.bz2 https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-${MBEDTLS}/mbedtls-${MBEDTLS}.tar.bz2 \
    && curl -fsSLo curl.tar.xz https://github.com/curl/curl/releases/download/curl-$(echo ${CURL} | tr . _)/curl-${CURL}.tar.xz \
    && echo "${MBEDTLS_SHA256}  mbedtls.tar.bz2" | sha256sum -c && echo "${CURL_SHA256}  curl.tar.xz" | sha256sum -c \
    && tar xf mbedtls.tar.bz2 && tar xf curl.tar.xz \
    && cmake -S mbedtls-${MBEDTLS} -B mbedtls -G Ninja -DCMAKE_BUILD_TYPE=Release \
         -DCMAKE_INSTALL_PREFIX=/opt/net -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
         -DENABLE_PROGRAMS=OFF -DENABLE_TESTING=OFF \
    && cmake --build mbedtls && cmake --install mbedtls \
    && cmake -S curl-${CURL} -B curl -G Ninja -DCMAKE_INSTALL_PREFIX=/opt/net -DCMAKE_PREFIX_PATH=/opt/net \
         -DCURL_USE_MBEDTLS=ON -DCURL_USE_OPENSSL=OFF -DCURL_CA_BUNDLE=none -DCURL_CA_PATH=none \
         -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DBUILD_STATIC_LIBS=ON \
         -DBUILD_CURL_EXE=OFF -DBUILD_TESTING=OFF -DBUILD_LIBCURL_DOCS=OFF -DBUILD_MISC_DOCS=OFF \
         -DENABLE_CURL_MANUAL=OFF -DHTTP_ONLY=ON -DCURL_DISABLE_COOKIES=ON -DCURL_DISABLE_NETRC=ON \
         -DCURL_DISABLE_BASIC_AUTH=ON -DCURL_DISABLE_DIGEST_AUTH=ON -DCURL_DISABLE_NEGOTIATE_AUTH=ON \
         -DCURL_DISABLE_NTLM=ON -DCURL_DISABLE_ALTSVC=ON -DCURL_DISABLE_HSTS=ON \
         -DCURL_USE_LIBPSL=OFF -DUSE_LIBIDN2=OFF -DUSE_NGHTTP2=OFF -DCURL_ZLIB=OFF -DCURL_BROTLI=OFF \
         -DCURL_ZSTD=OFF -DCURL_USE_LIBSSH2=OFF \
    && cmake --build curl && cmake --install curl \
    && mkdir -p /opt/net/share/licenses && cp curl-${CURL}/COPYING /opt/net/share/licenses/curl.txt \
    && cp mbedtls-${MBEDTLS}/LICENSE /opt/net/share/licenses/mbedtls.txt \
    && echo "curl ${CURL}, Mbed TLS ${MBEDTLS}" > /opt/net/VERSIONS && rm -rf /src/net
