#!/usr/bin/env sh
set -eu
KRIV_APP=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
KRIV_OCCT_LIBS="${KRIV_OCCT_LIBRARY_DIR:-$KRIV_APP/lib}"
if [ -d "$KRIV_OCCT_LIBS" ]; then
    LD_LIBRARY_PATH="$KRIV_OCCT_LIBS${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
    export LD_LIBRARY_PATH
fi
exec "$KRIV_APP/kriv-qt" "$@"
