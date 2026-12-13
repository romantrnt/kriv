#!/usr/bin/env bash
set -euo pipefail
root="$PWD"
build="$PWD/build/krita-provenance-build"
stage="$PWD/build/krita-provenance-stage"
probe="$PWD/build/krita-provenance-source"
mkdir -p "$build" "$stage" "$probe"
git fetch --no-tags --depth=1 origin "$GITHUB_SHA"
for file in CMakeLists.txt probe.cpp verify.py; do
  git show "$GITHUB_SHA:.github/windows-ci/krita-probe/$file" > "$probe/$file"
done
git show "$GITHUB_SHA:.github/windows-ci/runtime_deps.py" > "$probe/runtime_deps.py"
cmake -S "$probe" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$(cygpath -am /ucrt64)" -DKRIV_SOURCE_ROOT="$(cygpath -am "$root")"
cmake --build "$build" --parallel 2
cmake --install "$build" --prefix "$(cygpath -am "$stage")"
cp "$build/dependency-probe.exe" "$stage/"
git rev-parse HEAD > "$stage/REVISION.txt"
export KRIV_WINDOWS_APP_BUILD="$(cygpath -am "$build")"
export KRIV_WINDOWS_SOURCE_ROOT="$(cygpath -am "$root")"
python "$probe/verify.py" "$(cygpath -am "$build")" "$(cygpath -am "$stage")" \
  "$(cygpath -am /ucrt64)" "$(cygpath -am "$probe/runtime_deps.py")"
