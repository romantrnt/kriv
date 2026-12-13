#!/usr/bin/env bash
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/../.." && pwd)
build=$(cd "${1:?Build directory required}" && pwd)
out=$(cd "${2:?Output directory required}" && pwd)
app_version=$(python "$root/packaging/read_version.py")
stage="$out/kriv-$app_version-windows-x64"
[[ ! -e $stage ]] || { echo 'Use a fresh output directory' >&2; exit 2; }
cmake --install "$build/app" --prefix "$(cygpath -am "$stage")"
mkdir -p "$stage/render" "$stage/licenses/windows" "$stage/sources"
cp -a "$build/cycles-install/." "$stage/render/"
# This upstream installs cycles at the prefix root. Refuse an incomplete runtime.
test -f "$stage/render/cycles.exe"
test "$(head -n1 "$stage/BUILD.txt" | tr -d '\r')" = "kriv $app_version"
revision=$(git -C "$root" rev-parse HEAD)
test "$(tr -d '\r\n' < "$stage/REVISION.txt")" = "$revision"
git -C "$root" archive --format=tar "$revision" | gzip -n > "$stage/sources/kriv-$revision.tar.gz"
cp "$build/deps/eigen3_3.4.0.orig.tar.bz2" "$stage/sources/"
cp "$build/deps/cycles/LICENSE" "$stage/licenses/windows/Cycles-Apache-2.0.txt"
printf '%s\n' 'https://github.com/blender/cycles.git 21981b16bd43ffe5012c689155d9c470d7ab811c' > "$stage/render/SOURCE.txt"
cp "$root/qt/render/progressive.patch" "$stage/sources/cycles-progressive.patch"
printf '%s\n' 'Modified by kriv for opt-in live CPU previews. Apply sources/cycles-progressive.patch to the above revision.' >> "$stage/render/SOURCE.txt"
deploy=$(command -v windeployqt6 || command -v windeployqt)
"$deploy" --release --no-patchqt --no-translations --no-compiler-runtime "$(cygpath -am "$stage/kriv-qt.exe")"
printf '[Paths]\nPrefix=.\nPlugins=.\nTranslations=translations\n' > "$stage/qt.conf"
offscreen=$(pacman -Qlq mingw-w64-ucrt-x86_64-qt6-base | grep '/platforms/qoffscreen.dll$')
test -f "$offscreen"
install -Dm644 "$offscreen" "$stage/platforms/qoffscreen.dll"
export KRIV_WINDOWS_BUILD="$(cygpath -am "$build")"
python "$root/qt/windows/runtime_deps.py" "$(cygpath -am "$stage")" "$(cygpath -am /ucrt64)"
sed "s/@VERSION@/$app_version/g" "$root/qt/windows/README-Windows.txt" > "$stage/README-Windows.txt"
cp "$root/qt/windows/verify.ps1" "$stage/verify.ps1"
test -f /ucrt64/share/qt6/translations/qtbase_ru.qm && {
    mkdir -p "$stage/translations"
    cp /ucrt64/share/qt6/translations/qtbase_ru.qm "$stage/translations/"
}
pacman -Q > "$stage/DEPENDENCIES-msys2.txt"
# Keep exact dependency notices for every copied MSYS2 binary's owner.
python "$root/qt/windows/runtime_deps.py" --notices "$(cygpath -am "$stage")" "$(cygpath -am /ucrt64)"
export QT_QPA_PLATFORM=offscreen
export QT_PLUGIN_PATH="$(cygpath -am "$stage")"
isolated_path="$stage:$stage/render:/c/Windows/System32"
[[ $(PATH="$isolated_path" "$stage/kriv-qt.exe" --revision | tr -d '\r\n') == "$(tr -d '\r\n' < "$stage/REVISION.txt")" ]]
PATH="$isolated_path" "$stage/kriv-qt.exe" --roundtrip-to "$(cygpath -am "$out/public-copy.kriv")" "$(cygpath -am "$stage/measured-room.kriv")"
python - "$(cygpath -am "$stage/measured-room.kriv")" "$(cygpath -am "$out/public-copy.kriv")" <<'PY'
import json,sys
assert json.load(open(sys.argv[1],encoding='utf-8'))==json.load(open(sys.argv[2],encoding='utf-8'))
PY
# Fail closed for missing notices, non-PE binaries, unresolved DLLs or private material.
python "$root/qt/windows/runtime_deps.py" --audit "$(cygpath -am "$stage")" "$(cygpath -am /ucrt64)"
(cd "$out" && /usr/bin/zip -qr kriv-$app_version-windows-x64.zip kriv-$app_version-windows-x64)
/usr/bin/unzip -tq "$out/kriv-$app_version-windows-x64.zip"
(cd "$out" && sha256sum kriv-$app_version-windows-x64.zip > kriv-$app_version-windows-x64.zip.sha256)
