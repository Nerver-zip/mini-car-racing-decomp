# A desktop without any build tool, for end-to-end checks of the packages:
# X11 with a window manager, a headless Wayland compositor and input tools.
# BASE selects the distribution: ubuntu:24.04 is the glibc 2.39 floor.
ARG BASE=ubuntu:24.04
FROM ${BASE}
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update \
 && apt-get install -y --no-install-recommends \
      ca-certificates dbus openbox xvfb xauth xdotool x11-utils x11-xserver-utils imagemagick \
      sway grim wtype xwayland libegl1 libgl1 libgl1-mesa-dri libgles2 libxkbcommon0 \
      libx11-6 libx11-xcb1 libxext6 libxcursor1 libxi6 libxrandr2 libxss1 libxfixes3 \
      libwayland-client0 libwayland-cursor0 libwayland-egl1 libdecor-0-0 \
      python3 python3-minimal strace iproute2 zenity \
 && rm -rf /var/lib/apt/lists/*
# --build-arg WINE=1 (Debian) adds Wine for the Windows packages.
ARG WINE=
RUN if [ -n "$WINE" ]; then apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends wine wine64 \
 && rm -rf /var/lib/apt/lists/*; fi
# Ubuntu's image has its own user 1000.
RUN if id -u ubuntu >/dev/null 2>&1; then userdel --remove ubuntu; fi \
 && useradd --create-home --uid 1000 player
