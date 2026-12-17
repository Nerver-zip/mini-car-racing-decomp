# User-mode ARM64 emulation for static Android (bionic) test executables.
# Runs `qemu-aarch64 ./test` without registering binfmt handlers on the host.
FROM ubuntu:24.04
RUN apt-get update \
    && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends qemu-user file \
    && rm -rf /var/lib/apt/lists/*
