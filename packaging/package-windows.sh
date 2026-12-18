#!/bin/sh
# See packaging/package.sh.
exec "$(dirname "$0")/package.sh" windows "$@"
