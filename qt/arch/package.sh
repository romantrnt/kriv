#!/usr/bin/env bash
# Build from a clean Arch checkout and the matching output of qt/package-linux.sh.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
cd "$root"
rev=$(git rev-parse HEAD)
[[ "$rev" == "${GITHUB_SHA:-$rev}" ]]
work=$(realpath "${1:?scratch directory}")
zip=$(realpath "${2:?matching Linux preview zip}")
out="$work/dist"
app_version=$(python "$root/packaging/read_version.py")
stage="$work/kriv-$app_version-arch-x86_64"
mkdir -p "$out"
test ! -e "$stage"
unzip -q "$zip" -d "$stage"
test "$(cat "$stage/REVISION.txt")" = "$rev"
test "$(head -n1 "$stage/BUILD.txt")" = "kriv $app_version"
# The two application-specific LGPL libraries must be independently replaceable.
diff -qr qt/third_party/krita_popup "$stage/sources/krita-popup"
cmp qt/third_party/krita_popup/LICENSE "$stage/licenses/krita-popup/LICENSE"
test -f "$stage/lib/libkriv_krita_popup.so"
diff -qr qt/third_party/krita_triangle "$stage/sources/krita-triangle"
diff -qr qt/third_party/planegcs "$stage/sources/planegcs"
cmp qt/third_party/krita_triangle/LICENSE "$stage/licenses/krita-triangle/LICENSE"
cmp qt/third_party/planegcs/COPYING.LIB "$stage/licenses/planegcs/COPYING.LIB"
test -f "$stage/lib/libkriv_krita_triangle.so"
test -f "$stage/lib/libkriv-planegcs.so"
cycles_sha=21981b16bd43ffe5012c689155d9c470d7ab811c
src="$work/cycles-src"
git init -q "$src"
git -C "$src" fetch --depth 1 https://github.com/blender/cycles.git "$cycles_sha"
git -C "$src" checkout --detach FETCH_HEAD
test "$(git -C "$src" rev-parse HEAD)" = "$cycles_sha"
preview_patch="$root/qt/render/progressive.patch"
if ! git -C "$src" apply --reverse --check "$preview_patch" 2>/dev/null; then
  git -C "$src" apply "$preview_patch"
fi
cmake -S "$src" -B "$work/renderer" -G Ninja \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.10 -DCMAKE_BUILD_TYPE=Release \
  -DWITH_LIBS_PRECOMPILED=OFF \
  -DWITH_CYCLES_STANDALONE_GUI=OFF -DWITH_CYCLES_PUGIXML=ON \
  -DWITH_CYCLES_EMBREE=OFF -DWITH_CYCLES_LOGGING=OFF -DWITH_CYCLES_OPENIMAGEDENOISE=OFF \
  -DWITH_CYCLES_OPENSUBDIV=OFF -DWITH_CYCLES_OPENVDB=OFF -DWITH_CYCLES_NANOVDB=OFF \
  -DWITH_CYCLES_OSL=OFF -DWITH_CYCLES_ALEMBIC=OFF -DWITH_CYCLES_USD=OFF \
  -DWITH_CYCLES_HYDRA_RENDER_DELEGATE=OFF -DWITH_CYCLES_NATIVE_ONLY=OFF \
  -DWITH_CYCLES_DEVICE_CUDA=OFF -DWITH_CYCLES_DEVICE_OPTIX=OFF \
  -DWITH_CYCLES_DEVICE_HIP=OFF -DWITH_CYCLES_DEVICE_ONEAPI=OFF \
  -DCMAKE_INSTALL_PREFIX="$stage/render"
cmake --build "$work/renderer" --parallel 3
cmake --install "$work/renderer"
test -x "$stage/render/cycles"
install -Dm644 "$src/LICENSE" "$stage/licenses/Cycles-Apache-2.0.txt"
git -C "$src" archive --prefix=cycles/ "$cycles_sha" | gzip -n > "$stage/sources/cycles-$cycles_sha.tar.gz"
git archive --prefix=kriv/ "$rev" | gzip -n > "$stage/sources/kriv-$rev.tar.gz"
printf '%s\n' "$cycles_sha" > "$stage/render/SOURCE.txt"
cp "$root/qt/render/progressive.patch" "$stage/sources/cycles-progressive.patch"
printf '%s\n' 'Modified by kriv for opt-in live CPU previews. Apply sources/cycles-progressive.patch to the above revision.' >> "$stage/render/SOURCE.txt"
for app in "$stage/kriv-qt" "$stage/render/cycles"; do
  ldd "$app" | tee -a "$work/runtime.txt"
done
! grep -F 'not found' "$work/runtime.txt" || exit 1
pacman -Q qt6-base qt6-svg opencascade openimageio opencolorio pugixml onetbb glibc > "$stage/ARCH-RUNTIME.txt"
python qt/arch/runtime_manifest.py "$stage"
install -m644 qt/arch/make-portable.py "$stage/"
cat > "$stage/START.txt" <<'INFO'
Arch Linux x86-64. Keep this folder together. Run ./run.sh or ./run.sh /path/to/project.kriv.
Uses Arch system libraries. See ARCH-RUNTIME.txt for versions and the package dependencies below.
sudo pacman -S --needed qt6-base qt6-svg opencascade openimageio opencolorio pugixml onetbb
A working OpenGL driver is required. Use F12 for a local CPU render.

Optional personal copy with pinned Qt, CAD and imaging libraries, without root:
python make-portable.py --download ../kriv-personal
This needs Python 3.11+, bsdtar and curl. It checks SHA-256 and uses the local
pacman cache first. Only the explicit --download option requests missing packages
from Arch. The destination must be new. Keep the result for your own use.
On the same Arch desktop baseline you can then run ../kriv-personal/run.sh offline.
The system glibc, GCC runtime, graphics drivers and desktop libraries are still required.
INFO
(cd "$stage" && find . -type f ! -name SHA256SUMS -print0 | sort -z | xargs -0 sha256sum > SHA256SUMS)
tar -C "$work" -czf "$out/kriv-$app_version-arch-x86_64.tar.gz" "$(basename "$stage")"
pkgdir=$(mktemp -d)
trap 'rm -rf -- "$pkgdir"' EXIT
cp "$out"/*.tar.gz "$pkgdir/"
cp qt/arch/PKGBUILD "$pkgdir/"
sed -i "s/@KRIV_VERSION@/$app_version/;s/@ARCHIVE_SHA256@/$(sha256sum "$pkgdir"/*.tar.gz | cut -d' ' -f1)/" "$pkgdir/PKGBUILD"
if (( EUID == 0 )); then
  chown -R nobody "$pkgdir"
  (cd "$pkgdir" && runuser -u nobody -- env HOME="$pkgdir" makepkg --noconfirm)
else
  (cd "$pkgdir" && makepkg --noconfirm)
fi
cp "$pkgdir"/*.pkg.tar.zst "$out/"
cp "$pkgdir/PKGBUILD" "$out/"
mkdir "$work/package-root"
bsdtar -xf "$out"/*.pkg.tar.zst -C "$work/package-root"
(cd "$work/package-root/opt/kriv" && sha256sum --quiet -c SHA256SUMS)
(cd "$out" && printf '%s\n' "$rev" > REVISION.txt && sha256sum *.tar.gz *.pkg.tar.zst REVISION.txt PKGBUILD | tee SHA256SUMS)
cd "$work/package-root/opt/kriv"
export XDG_CONFIG_HOME="$work/kit-profile"
python make-portable.py --download "$work/personal"
(cd "$work/personal" && sha256sum --quiet -c SHA256SUMS)
LD_LIBRARY_PATH="$work/personal/lib" ldd "$work/personal/kriv-qt" > "$work/local-libraries.txt"
for lib in libQt6Core libTKDESTEP libOpenImageIO; do
  grep -F "=> $work/personal/lib/$lib." "$work/local-libraries.txt"
done
xvfb-run -a -s '-screen 0 1920x1080x24' bash -euc '
  test "$(./run.sh --revision)" = "$(cat REVISION.txt)"
  failed=0
  smoke() {
    XDG_CONFIG_HOME="$2/kit-profile-$1" timeout 300 ./run.sh "--verify-$3" "$2/kit-$1" || {
      echo "::error::Extracted Arch package failed $1"
      failed=1
    }
  }
  export KRIV_EXPECT_PROGRESS=1
  smoke render "$1" render
  smoke workspace "$1" workspace
  smoke nodes "$1" object-nodes
  smoke layers "$1" wall-layers
  cd "$1/personal"
  smoke portable "$1" render
  exit "$failed"
' smoke "$work"
