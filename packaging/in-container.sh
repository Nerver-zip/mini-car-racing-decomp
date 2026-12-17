#!/usr/bin/env bash
# Run a command inside one of the pinned build images with the checkout
# mounted at the same absolute path, as the invoking user, without network.
# Usage: packaging/in-container.sh IMAGE COMMAND [ARG...]
# Set MCR_CCACHE_DIR to an absolute directory to compile through ccache
# (CI does); the command then sees MCR_LAUNCHER=ccache. Otherwise ccache is
# off and MCR_LAUNCHER is empty.
set -euo pipefail
image=$1; shift
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
cache=(-e CCACHE_DISABLE=1 -e MCR_LAUNCHER=)
if [ -n "${MCR_CCACHE_DIR:-}" ]; then
    mkdir -p "$MCR_CCACHE_DIR"
    cache=(-v "$MCR_CCACHE_DIR:$MCR_CCACHE_DIR" -e "CCACHE_DIR=$MCR_CCACHE_DIR"
           -e "CCACHE_BASEDIR=$root" -e CCACHE_COMPILERCHECK=content
           -e CCACHE_MAXSIZE=1G -e MCR_LAUNCHER=ccache)
fi
exec docker run --rm --network none --user "$(id -u):$(id -g)" \
  -e HOME=/tmp "${cache[@]}" -v "$root:$root" -w "$root" "$image" "$@"
