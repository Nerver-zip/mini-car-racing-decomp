# Clean Ubuntu 24.04 runtime for testing the Linux package (MCR-18).
# Desktop runtime libraries, Mesa software GL, Xvfb and Python for the
# smoke driver only. No compiler, SDK or SDL is installed.
FROM ubuntu:24.04
RUN apt-get update \
    && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        xvfb xauth libgl1 libegl1 libgl1-mesa-dri libx11-6 libxext6 libxcursor1 \
        libxi6 libxfixes3 libxrandr2 libxss1 libxtst6 libxkbcommon0 libwayland-client0 \
        libpulse0 libasound2t64 python3 python3-pil \
    && rm -rf /var/lib/apt/lists/*
