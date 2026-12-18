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
# The launcher's HTTPS client, static: libcurl with the system's Schannel.
ARG CURL=8.24.0
ARG CURL_SHA256=fc2186817a3966cc99567da5d7284bcd5ed0538d654a634f666ebeeeebe4b174
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      curl xz-utils && rm -rf /var/lib/apt/lists/* \
    && mkdir -p /src/net && cd /src/net \
    && curl -fsSLo curl.tar.xz https://github.com/curl/curl/releases/download/curl-$(echo ${CURL} | tr . _)/curl-${CURL}.tar.xz \
    && echo "${CURL_SHA256}  curl.tar.xz" | sha256sum -c && tar xf curl.tar.xz \
    && cmake -S curl-${CURL} -B curl -G Ninja -DCMAKE_INSTALL_PREFIX=/opt/mingw-net \
         -DCMAKE_TOOLCHAIN_FILE=/opt/toolchains/mingw-w64-x86_64.cmake -DCURL_USE_SCHANNEL=ON \
         -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DBUILD_STATIC_LIBS=ON \
         -DBUILD_CURL_EXE=OFF -DBUILD_TESTING=OFF -DBUILD_LIBCURL_DOCS=OFF -DBUILD_MISC_DOCS=OFF \
         -DENABLE_CURL_MANUAL=OFF -DHTTP_ONLY=ON -DCURL_DISABLE_LDAP=ON -DCURL_DISABLE_LDAPS=ON -DCURL_DISABLE_COOKIES=ON -DCURL_DISABLE_NETRC=ON \
         -DCURL_DISABLE_BASIC_AUTH=ON -DCURL_DISABLE_DIGEST_AUTH=ON -DCURL_DISABLE_NEGOTIATE_AUTH=ON \
         -DCURL_DISABLE_NTLM=ON -DCURL_DISABLE_ALTSVC=ON -DCURL_DISABLE_HSTS=ON \
         -DCURL_USE_LIBPSL=OFF -DUSE_LIBIDN2=OFF -DUSE_NGHTTP2=OFF -DCURL_ZLIB=OFF -DCURL_BROTLI=OFF \
         -DCURL_ZSTD=OFF -DCURL_USE_LIBSSH2=OFF \
    && cmake --build curl && cmake --install curl \
    && mkdir -p /opt/mingw-net/share/licenses && cp curl-${CURL}/COPYING /opt/mingw-net/share/licenses/curl.txt \
    && echo "curl ${CURL} (Schannel)" > /opt/mingw-net/VERSIONS && rm -rf /src/net
