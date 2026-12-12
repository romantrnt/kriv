#!/usr/bin/env sh
set -eu
if [ "$#" -lt 2 ] || [ "$#" -gt 3 ]; then
    printf '%s\n' 'Usage: qt/package-linux.sh BUILD_DIR OUTPUT_DIR [JOBS]' >&2
    exit 2
fi
source_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
output_dir=$2
cmake -S "$source_dir" -B "$1" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$1" --parallel "${3:-4}"
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
cmake --install "$1" --prefix "$scratch/payload"
(cd "$scratch/payload" && zip -qr ../kriv-qt-linux-x86_64.zip .)
unzip -tq "$scratch/kriv-qt-linux-x86_64.zip"
mkdir -p "$output_dir"
mv "$scratch/kriv-qt-linux-x86_64.zip" "$output_dir/kriv-qt-linux-x86_64.zip"
