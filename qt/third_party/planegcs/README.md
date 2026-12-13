# PlaneGCS for kriv

The shared library contains the complete PlaneGCS directory and the Boost graph compatibility header from FreeCAD 1.1.1, revision `0108fd4b4850cc46e625b60e53cea7a7bbe69f8d`. Copyright Konstantinos Poulios and FreeCAD contributors. The source headers grant LGPL 2.0 or later. This distribution uses LGPL 2.1, included as `COPYING.LIB`.

- [PlaneGCS upstream files](https://github.com/FreeCAD/FreeCAD/tree/0108fd4b4850cc46e625b60e53cea7a7bbe69f8d/src/Mod/Sketcher/App/planegcs)
- [Upstream Boost graph header](https://github.com/FreeCAD/FreeCAD/blob/0108fd4b4850cc46e625b60e53cea7a7bbe69f8d/src/boost_graph_adjacency_list.hpp)
- [Eigen 3.4.0](https://gitlab.com/libeigen/eigen/-/tree/3.4.0)
- [Boost Graph](https://www.boost.org/libs/graph/)

The kriv changes are the relative includes and `compat.hpp` for FreeCAD's export and console facilities, the standalone CMake recipe and the versioned bridge in `bridge.cpp`/`bridge.hpp`. The graph decomposition, equations, DogLeg iterations, residuals and rank-based diagnosis come from upstream. The bridge supplies one shared endpoint per adjacent pair of polygon edges, applies results and reports offending constraint rows. There are no FreeCAD executables or dependencies on its GUI in this library.

Eigen 3.4.0 is built with `EIGEN_MPL2_ONLY`. The archive places its source alongside this directory. Boost Graph headers use the Boost Software License 1.0. The review build used Boost 1.92.0; CI uses the installed Boost headers. The nearby license files apply to these dependencies. A user's ABI-compatible library in `LD_LIBRARY_PATH` takes priority over the bundled `lib/libkriv-planegcs.so`. Reverse engineering for debugging such modifications is allowed.

To build the supplied library from the archive, extract `sources/eigen3_3.4.0.orig.tar.bz2`. Install the Boost development headers and point the build at the extracted Eigen root.

```sh
tar -xf sources/eigen3_3.4.0.orig.tar.bz2
cmake -S sources/planegcs -B build/planegcs -D KRIV_EIGEN_SOURCE_DIR="$PWD/eigen-3.4.0"
cmake --build build/planegcs
LD_LIBRARY_PATH="$PWD/build/planegcs${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" ./run.sh
```
