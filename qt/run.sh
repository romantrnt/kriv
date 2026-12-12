#!/usr/bin/env sh
set -eu
KRIV_APP=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec "$KRIV_APP/kriv-qt" "$@"
