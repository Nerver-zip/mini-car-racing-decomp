#!/usr/bin/env bash
# Run a command inside one of the pinned build images with the checkout
# mounted at the same absolute path, as the invoking user, without network.
# Usage: packaging/in-container.sh IMAGE COMMAND [ARG...]
set -euo pipefail
image=$1; shift
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
exec docker run --rm --network none --user "$(id -u):$(id -g)" \
  -e HOME=/tmp -e CCACHE_DISABLE=1 -v "$root:$root" -w "$root" "$image" "$@"
