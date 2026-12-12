extends RefCounted

const EPSILON := 0.00001

static func interior(room: Dictionary) -> Array[PackedVector2Array]:
 var outline := PackedVector2Array()
 for point in room.points:
  outline.append(Vector2(float(point[0]), float(point[1])))
 if Geometry2D.is_polygon_clockwise(outline):
  outline.reverse()
 return Geometry2D.offset_polygon(outline, -float(room.thickness) * 0.5, Geometry2D.JOIN_MITER)

static func inner_edge(room: Dictionary, index: int) -> PackedVector2Array:
 return offset_edge(room, index, float(room.thickness) * 0.5)

static func offset_edge(room: Dictionary, index: int, distance: float) -> PackedVector2Array:
 var points: Array = room.points
 var count := points.size()
 var a := _point(points[index])
 var b := _point(points[(index + 1) % count])
 var previous := _point(points[posmod(index - 1, count)])
 var following := _point(points[(index + 2) % count])
 var direction := (b - a).normalized()
 var before := (a - previous).normalized()
 var after := (following - b).normalized()
 var half := distance
 if Geometry2D.is_polygon_clockwise(_polygon(points)):
  half = -half
 var offset := direction.orthogonal() * -half
 var start: Variant = Geometry2D.line_intersects_line(a + offset, direction, a - before.orthogonal() * half, before)
 var finish: Variant = Geometry2D.line_intersects_line(b + offset, direction, b - after.orthogonal() * half, after)
 if start == null: start = a + offset
 if finish == null: finish = b + offset
 return PackedVector2Array([start, finish])

static func _point(point: Array) -> Vector2:
 return Vector2(float(point[0]), float(point[1]))

static func _polygon(points: Array) -> PackedVector2Array:
 var polygon := PackedVector2Array()
 for point in points:
  polygon.append(_point(point))
 return polygon

static func partition_footprints(room: Dictionary) -> Array[PackedVector2Array]:
 var footprints: Array[PackedVector2Array] = []
 for wall in room.partitions:
  var a := _point(wall.a)
  var b := _point(wall.b)
  var axis := (b - a).normalized()
  var across := axis.orthogonal() * float(room.thickness) * 0.5
  var spans := [Vector2(0, a.distance_to(b))]
  var door: Dictionary = wall.get("door", {})
  if not door.is_empty():
   var half := float(door.width) * 0.5
   spans = [Vector2(0, float(door.offset) - half), Vector2(float(door.offset) + half, a.distance_to(b))]
  for span: Vector2 in spans:
   var start := a + axis * span.x
   var finish := a + axis * span.y
   footprints.append(PackedVector2Array([start - across, finish - across, finish + across, start + across]))
 return footprints

static func finished_area(room: Dictionary) -> float:
 var floor_contours := interior(room)
 var obstacles := partition_footprints(room)
 if obstacles.is_empty():
  var sum := 0.0
  for contour in floor_contours:
   sum += absf(_signed_area(contour))
  return sum
 # All interval boundaries are linear between vertex and crossing x-coordinates.
 # Integrating their union there avoids double subtraction at wall junctions.
 var segments: Array[PackedVector2Array] = []
 var breaks: Array[float] = []
 for polygon in floor_contours + obstacles:
  for i in polygon.size():
   var a: Vector2 = polygon[i]
   var b: Vector2 = polygon[(i + 1) % polygon.size()]
   breaks.append(a.x)
   if absf(a.x - b.x) > EPSILON:
    segments.append(PackedVector2Array([a, b]))
 for i in segments.size():
  var a := segments[i]
  for j in range(i + 1, segments.size()):
   var b := segments[j]
   if maxf(minf(a[0].x, a[1].x), minf(b[0].x, b[1].x)) >= minf(maxf(a[0].x, a[1].x), maxf(b[0].x, b[1].x)):
    continue
   var crossing: Variant = Geometry2D.segment_intersects_segment(a[0], a[1], b[0], b[1])
   if crossing != null:
    breaks.append(crossing.x)
 breaks.sort()
 var area := 0.0
 for i in range(1, breaks.size()):
  var width := breaks[i] - breaks[i - 1]
  if width <= EPSILON:
   continue
  var midpoint := (breaks[i] + breaks[i - 1]) * 0.5
  var blocked := _intervals(obstacles, midpoint)
  for span in _intervals(floor_contours, midpoint):
   var available := span.y - span.x
   for wall in blocked:
    available -= maxf(0, minf(span.y, wall.y) - maxf(span.x, wall.x))
   area += maxf(0, available) * width
 return area

static func _signed_area(polygon: PackedVector2Array) -> float:
 var result := 0.0
 for i in polygon.size():
  result += polygon[i].cross(polygon[(i + 1) % polygon.size()])
 return result * 0.5

static func _intervals(polygons: Array[PackedVector2Array], x: float) -> Array[Vector2]:
 var result: Array[Vector2] = []
 for polygon in polygons:
  var cuts: Array[float] = []
  for i in polygon.size():
   var a := polygon[i]
   var b := polygon[(i + 1) % polygon.size()]
   if (a.x > x) != (b.x > x):
    cuts.append(lerpf(a.y, b.y, (x - a.x) / (b.x - a.x)))
  cuts.sort()
  for i in range(0, cuts.size() - 1, 2):
   result.append(Vector2(cuts[i], cuts[i + 1]))
 result.sort_custom(func(a: Vector2, b: Vector2): return a.x < b.x)
 var merged: Array[Vector2] = []
 for span in result:
  if merged.is_empty() or span.x > merged.back().y:
   merged.append(span)
  else:
   merged[-1].y = maxf(span.y, merged.back().y)
 return merged

static func edge_length(room: Dictionary, index: int, reference: String) -> float:
 if reference == "inside":
  var edge := inner_edge(room, index)
  return (edge[1] - edge[0]).dot((_point(room.points[(index + 1) % room.points.size()]) - _point(room.points[index])).normalized())
 return _point(room.points[index]).distance_to(_point(room.points[(index + 1) % room.points.size()]))

static func resize_edge(room: Dictionary, index: int, metres: float, reference: String) -> Dictionary:
 if index < 0 or index >= room.points.size() or not is_finite(metres) or metres < 0.2 or metres > 85:
  return {}
 var points: Array = room.points
 var end_index := (index + 1) % points.size()
 var following_index := (index + 2) % points.size()
 var start := _point(points[index])
 var finish := _point(points[end_index])
 var following := _point(points[following_index])
 var direction := (finish - start).normalized()
 var keep_square := points.size() >= 4 and absf((following - finish).normalized().dot(direction)) < 0.0001
 var change := 0.0
 var trial := room.duplicate(true)
 for iteration in 20:
  var error := metres - edge_length(trial, index, reference)
  if absf(error) < 0.00005:
   return trial
  change += error
  if start.distance_to(finish) + change < 0.2:
   break
  var displacement := direction * change
  var point := finish + displacement
  trial.points[end_index] = [point.x, point.y]
  if keep_square:
   point = following + displacement
   trial.points[following_index] = [point.x, point.y]
 return {}
