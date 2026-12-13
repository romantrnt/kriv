#!/usr/bin/env sh
set -eu
if [ "$#" -lt 2 ] || [ "$#" -gt 3 ]; then
    printf '%s\n' 'Usage: qt/package-linux.sh BUILD_DIR OUTPUT_DIR [JOBS]' >&2
    exit 2
fi
source_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
output_dir=$2
mkdir -p "$1"
build_dir=$(CDPATH= cd -- "$1" && pwd)
dependency_dir="$build_dir/third-party"
eigen=eigen3_3.4.0.orig.tar.bz2
eigen_sha=b4c198460eba6f28d34894e3a5710998818515104d6e74e5cc331ce31e46e626
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
mkdir -p "$dependency_dir"
if [ -n "${KRIV_EIGEN_SOURCE:-}" ]; then
    cp "$KRIV_EIGEN_SOURCE" "$scratch/$eigen"
elif [ -r "$dependency_dir/$eigen" ]; then
    cp "$dependency_dir/$eigen" "$scratch/$eigen"
else
    curl --fail --silent --show-error --location "https://deb.debian.org/debian/pool/main/e/eigen3/$eigen" -o "$scratch/$eigen"
fi
(cd "$scratch" && printf '%s  %s\n' "$eigen_sha" "$eigen" | sha256sum -c)
install -m644 "$scratch/$eigen" "$dependency_dir/$eigen"
tar -xjf "$scratch/$eigen" -C "$dependency_dir"
cmake -S "$source_dir" -B "$build_dir" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DKRIV_EIGEN_SOURCE_DIR="$dependency_dir/eigen-3.4.0"
cmake --build "$build_dir" --parallel "${3:-2}"
cmake --install "$build_dir" --prefix "$scratch/payload"
install -Dm644 "$scratch/$eigen" "$scratch/payload/sources/$eigen"
if [ -n "${KRIV_OCCT_BUNDLE:-}" ]; then
    dependency_root=$(CDPATH= cd -- "$KRIV_OCCT_BUNDLE" && pwd)
    runtime="$dependency_root/prefix/usr/lib"
    notices="$dependency_root/prefix/usr/share/licenses/opencascade"
    upstream=OCCT-V7_9_3.tar.gz
    recipe=Arch-opencascade-1-7.9.3-3.tar.gz
    (
        cd "$dependency_root"
        printf '%s  %s\n' 5ecf094ec6b12d5413dfb851d8c3590c354058aee556e32e408bdfbf8c357d57 "$upstream" \
            5f383ee8a4da6c4edd8f0b24fe225e6821249741a710f45452606b1a8816af7d "$recipe" | sha256sum -c
    )
    mkdir -p "$scratch/payload/lib" "$scratch/payload/licenses/OCCT" "$scratch/payload/sources"
    LD_LIBRARY_PATH="$runtime" ldd "$scratch/payload/kriv-qt" > "$scratch/runtime-dependencies.txt"
    test -z "$(awk '/not found/ {print}' "$scratch/runtime-dependencies.txt")"
    awk '/^[[:space:]]*libTK[^[:space:]]*\.so\./ {print $1}' "$scratch/runtime-dependencies.txt" > "$scratch/occt-sonames.txt"
    test -s "$scratch/occt-sonames.txt"
    while IFS= read -r soname; do
        install -m644 "$runtime/$soname" "$scratch/payload/lib/$soname"
    done < "$scratch/occt-sonames.txt"
    install -m644 "$notices/LICENSE_LGPL_21.txt" "$notices/OCCT_LGPL_EXCEPTION.txt" "$scratch/payload/licenses/OCCT/"
    install -m644 "$dependency_root/$upstream" "$dependency_root/$recipe" "$scratch/payload/sources/"
fi
(cd "$scratch/payload" && zip -qr ../kriv-qt-linux-x86_64.zip .)
unzip -tq "$scratch/kriv-qt-linux-x86_64.zip"
mkdir -p "$output_dir"
mv "$scratch/kriv-qt-linux-x86_64.zip" "$output_dir/kriv-qt-linux-x86_64.zip"
