#!/usr/bin/env bash
# Run from an MSYS2 UCRT64 shell. No global installs are performed here.
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/../.." && pwd)
build=${1:?Usage: build.sh BUILD_DIR OUTPUT_DIR [JOBS]}
out=${2:?Missing output directory}
jobs=${3:-2}
[[ ${MSYSTEM:-} == UCRT64 ]] || { echo 'MSYS2 UCRT64 required' >&2; exit 2; }
mkdir -p "$build" "$out"
build=$(cd "$build" && pwd)
out=$(cd "$out" && pwd)
rev=$(git -C "$root" rev-parse HEAD)
[[ -z $(git -C "$root" status --porcelain --untracked-files=no) ]] || { echo 'Source must be clean' >&2; exit 2; }
[[ -z ${KRIV_EXPECTED_SHA:-} || $rev == "$KRIV_EXPECTED_SHA" ]] || { echo 'Linux/Windows source SHA mismatch' >&2; exit 2; }
mkdir -p "$build/deps"
eigen=eigen3_3.4.0.orig.tar.bz2
curl -fLsS "https://deb.debian.org/debian/pool/main/e/eigen3/$eigen" -o "$build/deps/$eigen"
printf '%s  %s\n' b4c198460eba6f28d34894e3a5710998818515104d6e74e5cc331ce31e46e626 "$build/deps/$eigen" | sha256sum -c
tar -xjf "$build/deps/$eigen" -C "$build/deps"
cmake -S "$root/qt" -B "$build/app" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$(cygpath -am /ucrt64)" \
  -DKRIV_EIGEN_SOURCE_DIR="$(cygpath -am "$build/deps/eigen-3.4.0")"
cmake --build "$build/app" --parallel "$jobs"
# The exact upstream CPU renderer used by the Linux development runtime.
cycles_sha=21981b16bd43ffe5012c689155d9c470d7ab811c
if [[ ! -d "$build/deps/cycles/.git" ]]; then git clone --no-checkout https://github.com/blender/cycles.git "$build/deps/cycles"; fi
git -C "$build/deps/cycles" checkout --detach "$cycles_sha"
[[ $(git -C "$build/deps/cycles" rev-parse HEAD) == "$cycles_sha" ]]
preview_patch="$root/qt/render/progressive.patch"
if ! git -C "$build/deps/cycles" apply --reverse --check "$preview_patch" 2>/dev/null; then
  git -C "$build/deps/cycles" apply "$preview_patch"
fi
# UCRT64 uses MinGW GCC. Select Cycles' GNU alignment and SIMD code paths.
# The MSVC __declspec(align) form is ignored by GCC, breaking kernel layouts.
prefix=$(cygpath -am /ucrt64)
test -f /ucrt64/lib/libtbb12.dll.a
test -f /ucrt64/include/tbb/tbb.h
cmake -S "$build/deps/cycles" -B "$build/cycles" -G Ninja \
  -DCMAKE_CXX_FLAGS="-DFREE_WINDOWS -DFREE_WINDOWS64" \
  -DTBB_LIBRARY:FILEPATH="$prefix/lib/libtbb12.dll.a" \
  -DTBB_INCLUDE_DIR:PATH="$prefix/include" \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.10 -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$(cygpath -am /ucrt64)" -DWITH_LIBS_PRECOMPILED=OFF \
  -DWITH_CYCLES_STANDALONE_GUI=OFF -DWITH_CYCLES_PUGIXML=ON \
  -DWITH_CYCLES_EMBREE=OFF -DWITH_CYCLES_LOGGING=OFF -DWITH_CYCLES_OPENIMAGEDENOISE=OFF \
  -DWITH_CYCLES_OPENSUBDIV=OFF -DWITH_CYCLES_OPENVDB=OFF -DWITH_CYCLES_NANOVDB=OFF \
  -DWITH_CYCLES_OSL=OFF -DWITH_CYCLES_ALEMBIC=OFF -DWITH_CYCLES_USD=OFF \
  -DWITH_CYCLES_HYDRA_RENDER_DELEGATE=OFF -DWITH_CYCLES_NATIVE_ONLY=OFF \
  -DWITH_CYCLES_DEVICE_CUDA=OFF -DWITH_CYCLES_DEVICE_OPTIX=OFF \
  -DWITH_CYCLES_DEVICE_HIP=OFF -DWITH_CYCLES_DEVICE_ONEAPI=OFF \
  -DCMAKE_INSTALL_PREFIX="$(cygpath -am "$build/cycles-install")"
cmake --build "$build/cycles" --parallel "$jobs"
cmake --install "$build/cycles"
"$root/qt/windows/package.sh" "$build" "$out"
