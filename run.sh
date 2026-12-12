#!/usr/bin/env sh
set -eu
KRIV_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec "$KRIV_DIR/KRIV-Room.x86_64" "$@"
