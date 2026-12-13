#pragma once
#include "glb.hpp"

namespace kriv {
// Four alternating 690 mm blocks form an even, repeating tile in world space.
inline constexpr float floorTileMetres=2.76f;
const SurfaceMaterial &floorMaterial();
}
