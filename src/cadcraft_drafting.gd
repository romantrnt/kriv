extends RefCounted
## SPDX-License-Identifier: MIT
## Copyright (c) 2026 ArtCraft Team and the CADCraft contributors.
## GDScript adaptations of CADCraft 8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0.
## Engine: snap.rs (finish, snap_score, grid_snap, and perpendicular dispatch).
## Renderer: dim/linear.rs (prepare_linear, position_linear_text, draw_linear_lines).
## Canvas: ui-egui/src/canvas/grid.rs (adaptive and grid_index_ranges).
## Straight segments, aligned dimensions and horizontal text used by kriv.

enum Snap { END, MID, INTERSECTION, PERPENDICULAR, NEAREST }

static func snap_score(mode: Snap, point: Vector2, cursor: Vector2, aperture: float) -> float:
 return point.distance_to(cursor) - (aperture * 0.15 if mode in [Snap.INTERSECTION, Snap.END] else 0.0)

static func grid_snap(point: Vector2, unit: Vector2, origin: Vector2, angle: float) -> Vector2:
 if not is_finite(angle):
  angle = 0.0
 var local := (point - origin).rotated(-angle)
 var x := roundf(local.x / unit.x) * unit.x if unit.x > 1.0e-12 else local.x
 var y := roundf(local.y / unit.y) * unit.y if unit.y > 1.0e-12 else local.y
 var snapped := origin + Vector2(x, y).rotated(angle)
 return snapped if snapped.is_finite() else point

static func segment_snap(segments: Array[PackedVector2Array], cursor: Vector2, aperture: float, base: Variant, allow_nearest: bool) -> Dictionary:
 var points: Array[Dictionary] = []
 var nearby: Array[PackedVector2Array] = []
 var feet: Array[Dictionary] = []
 var nearest: Dictionary = {}
 var nearest_distance := INF
 for segment in segments:
  var a := segment[0]
  var b := segment[1]
  points.append({"mode": Snap.END, "point": a})
  points.append({"mode": Snap.END, "point": b})
  points.append({"mode": Snap.MID, "point": a.lerp(b, 0.5)})
  var on_line := Geometry2D.get_closest_point_to_segment(cursor, a, b)
  var distance := on_line.distance_to(cursor)
  if distance > aperture:
   continue
  nearby.append(segment)
  if allow_nearest and distance < nearest_distance:
   nearest_distance = distance
   nearest = {"mode": Snap.NEAREST, "point": on_line}
  if base is Vector2:
   var foot := Geometry2D.get_closest_point_to_segment_uncapped(base, a, b)
   if (foot - a).dot(foot - b) < -0.000001:
    var candidate := {"mode": Snap.PERPENDICULAR, "point": foot, "distance": distance}
    points.append(candidate)
    feet.append(candidate)
 for i in nearby.size():
  var first := nearby[i]
  for j in range(i + 1, nearby.size()):
   var second := nearby[j]
   var crossing: Variant = Geometry2D.segment_intersects_segment(first[0], first[1], second[0], second[1])
   if crossing is Vector2:
    points.append({"mode": Snap.INTERSECTION, "point": crossing})
 # CADCraft's point tier, then object-under-pointer perpendicular, then Nearest.
 var best: Dictionary = {}
 var best_score := INF
 for candidate in points:
  var point: Vector2 = candidate.point
  if not point.is_finite() or point.distance_to(cursor) > aperture:
   continue
  var score := snap_score(candidate.mode, point, cursor, aperture)
  if score < best_score:
   best = candidate
   best_score = score
 if not best.is_empty():
  return best
 for candidate in feet:
  if candidate.distance < best_score:
   best = candidate
   best_score = candidate.distance
 return best if not best.is_empty() else nearest

static func linear_dimension(a: Vector2, b: Vector2, on: Vector2, text_size: Vector2, gap: float, tick_size: float) -> Dictionary:
 var axis := (b - a).normalized()
 if axis == Vector2.ZERO:
  return {}
 # Aligned dimension feet projected onto the line through the definition point.
 var first := on + axis * (a - on).dot(axis)
 var last := on + axis * (b - on).dot(axis)
 var length := first.distance_to(last)
 var half_extent := (text_size.x * absf(axis.x) + text_size.y * absf(axis.y)) / 2.0
 var text_need := 2.0 * (half_extent + gap)
 var outside := text_size.x > 0 and length < text_need
 var middle := first.lerp(last, 0.5)
 var lines := PackedVector2Array()
 if not outside:
  var half := half_extent + gap
  lines.append_array([first, middle - axis * half, middle + axis * half, last])
 else:
  middle = last + axis * (2.0 * tick_size + gap + half_extent)
  var to_text := middle - axis * (half_extent + gap)
  lines.append_array([first, last, last, to_text])
 return {"first": first, "last": last, "text": middle, "lines": lines, "outside": outside}

static func adaptive_grid(unit: float, scale_px: float, min_px: float) -> float:
 var spacing := maxf(unit, 1.0e-12)
 var guard := 0
 while spacing * scale_px < min_px and guard < 40:
  spacing *= 5.0
  guard += 1
 return spacing

static func grid_index_range(low: float, high: float, spacing: float) -> Vector2i:
 if not is_finite(low) or not is_finite(high) or not is_finite(spacing) or spacing <= 0:
  return Vector2i.ZERO
 var first := floorf(low / spacing)
 var last := ceilf(high / spacing)
 if last - first >= 2000 or absf(first) > 2000000000 or absf(last) > 2000000000:
  return Vector2i.ZERO
 return Vector2i(int(first), int(last) + 1)
