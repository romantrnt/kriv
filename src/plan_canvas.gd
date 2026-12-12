extends Control

signal action(point: Vector2, alternate: bool, shift: bool)
signal context_cancel

const Model = preload("res://src/model.gd")
const Floor = preload("res://src/floor_geometry.gd")
const Draft = preload("res://src/cadcraft_drafting.gd")
const PAPER := Color("#e9e3d7")
const INK := Color("#353638")
const ACCENT := Color("#8a5b35")
const FAINT := Color("#746a61")
const ALERT := Color("#a4473f")

var document: Dictionary
var selected_wall := -1
var selected_id := ""
var tool := "select"
var points := PackedVector2Array()
var measurement := PackedVector2Array()
var passage: Array = []
var door_check := -1
var door_clear := true
var door_preview_angle := 0.0
var preview: Dictionary
var ghost_room: Dictionary
var affected_ids: Array[String] = []
var preview_valid := true
var snap_enabled := true
var grid := 0.1
var scale_px := 96.0
var centre := Vector2.ZERO
var pointer := Vector2.ZERO
var has_pointer := false
var snap_hit: Dictionary = {}
var panning := false
var interior: Array[PackedVector2Array] = []
var walls: Array = []
var font: Font

func _ready() -> void:
 clip_contents = true
 mouse_filter = Control.MOUSE_FILTER_STOP
 focus_mode = Control.FOCUS_CLICK
 font = get_theme_default_font()
 mouse_exited.connect(func(): has_pointer = false; queue_redraw())

func set_document(next: Dictionary) -> void:
 document = next
 interior = Floor.interior(document.room)
 walls = Model.walls(document.room)
 queue_redraw()

func fit_room() -> void:
 var bounds := Model.bounds(document.room.points)
 centre = bounds.get_center()
 scale_px = clampf(minf(maxf(size.x - 182, 100) / bounds.size.x, maxf(size.y - 171, 100) / bounds.size.y), 6, 240)
 queue_redraw()

func to_screen(point: Vector2) -> Vector2:
 return size * 0.5 + (point - centre) * scale_px

func to_world(point: Vector2) -> Vector2:
 return centre + (point - size * 0.5) / scale_px

func snap_point(point: Vector2, free: bool = false, orthogonal: bool = false) -> Vector2:
 snap_hit = {}
 if free or not snap_enabled:
  return point
 var segments: Array[PackedVector2Array] = []
 if tool == "draw":
  for index in range(1, points.size()):
   segments.append(PackedVector2Array([points[index - 1], points[index]]))
 else:
  for wall in walls:
   segments.append(PackedVector2Array([Model.v(wall.a), Model.v(wall.b)]))
 var base: Variant = null
 if tool in ["draw", "partition"] and not points.is_empty():
  base = points[-1]
 elif tool == "measure" and measurement.size() == 1:
  base = measurement[0]
 if orthogonal and base is Vector2:
  var d: Vector2 = point - base
  var cross_axis := Vector2.DOWN if absf(d.x) > absf(d.y) else Vector2.RIGHT
  var axis := cross_axis.orthogonal()
  return Draft.grid_snap(point, Vector2(grid, 0.0), base, axis.angle()).slide(cross_axis) + cross_axis * base.dot(cross_axis)
 snap_hit = Draft.segment_snap(segments, point, 11.0 / scale_px, base, tool in ["partition", "measure"])
 if not snap_hit.is_empty() and base is Vector2 and (snap_hit.point as Vector2).is_equal_approx(base):
  snap_hit = {}
 if not snap_hit.is_empty():
  return snap_hit.point
 return Draft.grid_snap(point, Vector2.ONE * grid, Vector2.ZERO, 0.0)

func pick_wall(point: Vector2) -> int:
 var best := -1
 var distance := 14.0 / scale_px + float(document.room.thickness) * 0.5
 for wall in walls:
  var a := Model.v(wall.a)
  var b := Model.v(wall.b)
  var test := point.distance_to(Geometry2D.get_closest_point_to_segment(point, a, b))
  if test < distance:
   best = int(wall.index)
   distance = test
 return best

func pick_object(point: Vector2) -> String:
 for i in range(document.objects.size() - 1, -1, -1):
  var item: Dictionary = document.objects[i]
  if item.kind != "rug" and Geometry2D.is_point_in_polygon(point, Model.corners(item)):
   return item.id
 return ""

func _gui_input(event: InputEvent) -> void:
 if event is InputEventMouseButton:
  if event.button_index in [MOUSE_BUTTON_MIDDLE, MOUSE_BUTTON_RIGHT]:
   panning = event.pressed
  elif event.pressed and event.button_index in [MOUSE_BUTTON_WHEEL_UP, MOUSE_BUTTON_WHEEL_DOWN]:
   var anchor := to_world(event.position)
   scale_px = clampf(scale_px * (1.12 if event.button_index == MOUSE_BUTTON_WHEEL_UP else 1.0 / 1.12), 6, 430)
   centre += anchor - to_world(event.position)
   pointer = anchor
   queue_redraw()
  elif event.pressed and event.button_index == MOUSE_BUTTON_LEFT:
   grab_focus()
   action.emit(to_world(event.position), event.alt_pressed, event.shift_pressed)
  accept_event()
 elif event is InputEventMouseMotion:
  if panning:
   centre -= event.relative / scale_px
  pointer = snap_point(to_world(event.position), event.alt_pressed, event.shift_pressed)
  has_pointer = true
  queue_redraw()
 elif event is InputEventKey and event.pressed and event.keycode == KEY_ESCAPE:
  context_cancel.emit()
  accept_event()

func _draw() -> void:
 draw_rect(Rect2(Vector2.ZERO, size), PAPER)
 if document.is_empty() or font == null:
  return
 _draw_grid()
 if tool != "draw":
  _draw_room()
 if tool == "draw" or tool == "partition":
  _draw_draft()
 if tool == "measure" or not measurement.is_empty():
  _draw_measurement()
 _draw_scale()
 if has_pointer and not snap_hit.is_empty() and tool != "select":
  _draw_snap()

func _draw_grid() -> void:
 var minor := Draft.adaptive_grid(grid, scale_px, 8.0)
 var low := to_world(Vector2.ZERO)
 var high := to_world(size)
 var horizontal := Draft.grid_index_range(low.x, high.x, minor)
 var vertical := Draft.grid_index_range(low.y, high.y, minor)
 for index in range(horizontal.x,horizontal.y):
  var x := to_screen(Vector2(float(index) * minor, 0)).x
  var color := Color("#b5a99a") if index == 0 else (Color("#c9bca9") if index % 5 == 0 else Color("#dbd2c5"))
  draw_line(Vector2(x, 0), Vector2(x, size.y), color)
 for index in range(vertical.x,vertical.y):
  var y := to_screen(Vector2(0, float(index) * minor)).y
  var color := Color("#b5a99a") if index == 0 else (Color("#c9bca9") if index % 5 == 0 else Color("#dbd2c5"))
  draw_line(Vector2(0, y), Vector2(size.x, y), color)

func _screen_polygon(vertices: PackedVector2Array) -> PackedVector2Array:
 var result := PackedVector2Array()
 for vertex in vertices:
  result.append(to_screen(vertex))
 return result

func _draw_room() -> void:
 var room: Dictionary = document.room
 for contour in interior:
  if Geometry2D.triangulate_polygon(contour).size() > 0:
   draw_colored_polygon(_screen_polygon(contour), Color("#f3ede0"))
 for point: Vector2 in passage:
  draw_circle(to_screen(point), minf(4, scale_px * 0.035), Color("#795a9d70"), true, -1, true)
 var ordered: Array = document.objects.duplicate()
 ordered.sort_custom(func(a: Dictionary, b: Dictionary):
  if (a.kind == "rug") != (b.kind == "rug"):
   return a.kind == "rug"
  return float(a.y) < float(b.y)
 )
 for item in ordered:
  _draw_item(item, item.id == selected_id or affected_ids.has(item.id), affected_ids.has(item.id))
 for wall in walls:
  _draw_wall(wall, float(room.thickness))
 if not ghost_room.is_empty():
  var ghost := _screen_polygon(Model.polygon(ghost_room.points))
  ghost.append(ghost[0])
  draw_polyline(ghost, ACCENT, 2, true)
 if not preview.is_empty():
  _draw_item(preview, true, not preview_valid)

func _draw_wall(wall: Dictionary, thickness: float) -> void:
 var a := Model.v(wall.a)
 var b := Model.v(wall.b)
 var axis := (b - a).normalized()
 var normal := axis.orthogonal()
 var length := a.distance_to(b)
 var width := maxf(2, thickness * scale_px)
 var exterior: bool = int(wall.index) < document.room.points.size()
 var inner := PackedVector2Array([a - normal * thickness * 0.5, b - normal * thickness * 0.5])
 var outer := PackedVector2Array([a + normal * thickness * 0.5, b + normal * thickness * 0.5])
 if exterior:
  var half := thickness * 0.5
  inner = Floor.offset_edge(document.room, wall.index, half)
  outer = Floor.offset_edge(document.room, wall.index, -half)
  if maxf(inner[0].distance_to(a), inner[1].distance_to(b)) > thickness * 2:
   inner = PackedVector2Array([a - normal * half, b - normal * half])
   outer = PackedVector2Array([a + normal * half, b + normal * half])
 var highlighted := int(wall.index) == selected_wall
 var color := ACCENT if highlighted else INK
 # Windows remain at the wall plane but use a light inset, while doors interrupt it.
 var door: Dictionary = wall.door
 if door.is_empty():
  _wall_face(inner[0], inner[1], outer[1], outer[0], color)
 else:
  var hinge := a + axis * (float(door.offset) - float(door.width) * 0.5)
  var end := hinge + axis * float(door.width)
  var inside_normal := (inner[0] - outer[0] - axis * (inner[0] - outer[0]).dot(axis)).normalized() * thickness * 0.5
  _wall_face(inner[0], hinge + inside_normal, hinge - inside_normal, outer[0], color)
  _wall_face(end + inside_normal, inner[1], outer[1], end - inside_normal, color)
  var door_color := ALERT if door_check == int(wall.index) and not door_clear else ACCENT
  var arc := PackedVector2Array()
  for i in 25:
   var geometry := Model.door_leaf(document.room, int(wall.index), door, float(i) * 90.0 / 24)
   arc.append(to_screen(hinge + geometry.direction * float(door.width)))
  draw_polyline(arc, door_color, 1.25, true)
  var angle := door_preview_angle if door_check == int(wall.index) else float(door.get("angle", 0))
  var pose := Model.door_leaf(document.room, int(wall.index), door, angle)
  draw_line(to_screen(hinge), to_screen(hinge + pose.direction * float(door.width)), door_color, 2, true)
 for window in wall.get("windows", []):
  var middle := a + axis * float(window.offset)
  var start := to_screen(middle - axis * float(window.width) * 0.5)
  var end := to_screen(middle + axis * float(window.width) * 0.5)
  draw_line(start, end, Color("#aaa9bf"), maxf(2, width - 3), true)
  draw_line(start, end, PAPER, 1.4, true)
 if int(wall.index) >= document.room.points.size() and not highlighted:
  return
 var offset := -normal
 if Geometry2D.is_point_in_polygon((a + b) * 0.5 + offset * 0.04, Model.polygon(document.room.points)):
  offset = normal
 var label := "%.2f m" % length
 var start := a
 var finish := b
 if exterior:
  label = "%.2f m" % Floor.edge_length(document.room, wall.index, "inside")
  if highlighted:
   label = "%.3f m inside" % Floor.edge_length(document.room, wall.index, "inside")
  start = inner[0]
  finish = inner[1]
 _dimension(to_screen(start), to_screen(finish), offset * (width + 21 if exterior else width * 0.5 + 20), label, color if highlighted else FAINT)
 if highlighted:
  for point in [a, b]:
   draw_circle(to_screen(point), 4.5, PAPER, true, -1, true)
   draw_circle(to_screen(point), 4.5, ACCENT, false, 1.5, true)

func _wall_face(a: Vector2, b: Vector2, c: Vector2, d: Vector2, color: Color) -> void:
 var face := PackedVector2Array([a, b, c, d])
 if Geometry2D.triangulate_polygon(face).size() > 0:
  draw_colored_polygon(_screen_polygon(face), color)

func _draw_item(item: Dictionary, active: bool, blocked: bool = false) -> void:
 var polygon := _screen_polygon(Model.corners(item))
 var accent := ALERT if blocked else ACCENT
 var tint := Color(item.color).lerp(PAPER, 0.75 if item.kind == "rug" else 0.49)
 draw_colored_polygon(polygon, tint)
 polygon.append(polygon[0])
 draw_polyline(polygon, accent if active else Color("#756570"), 2.0 if active else 1.1, true)
 if minf(float(item.w), float(item.d)) * scale_px > 41:
  _caption(item.name, to_screen(Vector2(item.x, item.z)), INK, 11, tint)

func _draw_draft() -> void:
 for i in points.size():
  var pos := to_screen(points[i])
  draw_circle(pos, 5 if i == 0 else 3.5, ACCENT, true, -1, true)
  if i > 0:
   var previous := to_screen(points[i - 1])
   draw_line(previous, pos, ACCENT, 2.5, true)
   _dimension(previous, pos, (pos - previous).normalized().orthogonal() * 19, "%.3f m" % points[i].distance_to(points[i - 1]), ACCENT)
 if not has_pointer:
  return
 var target := to_screen(pointer)
 draw_circle(target, 5, ACCENT, false, 1.5, true)
 if not points.is_empty():
  var start := to_screen(points[-1])
  draw_dashed_line(start, target, ACCENT, 2, 6, true, true)
  _dimension(start, target, (target - start).normalized().orthogonal() * 19, "%.3f m" % points[-1].distance_to(pointer), ACCENT)

func _draw_measurement() -> void:
 if measurement.is_empty():
  return
 var start := to_screen(measurement[0])
 var end := to_screen(measurement[1] if measurement.size() == 2 else pointer)
 if measurement.size() == 1 and not has_pointer:
  return
 _dimension(start, end, Vector2.ZERO, "%.3f m" % (start.distance_to(end) / scale_px), ACCENT)

func _draw_snap() -> void:
 var p := to_screen(snap_hit.point)
 var names := ["Endpoint", "Midpoint", "Intersection", "Perpendicular", "Nearest"]
 draw_rect(Rect2(p - Vector2.ONE * 5, Vector2.ONE * 10), ACCENT, false, 1.5)
 _caption(names[snap_hit.mode], p + Vector2(0, -15), ACCENT, 11, PAPER)

func _dimension(a: Vector2, b: Vector2, offset: Vector2, value: String, color: Color) -> void:
 var text_size := font.get_string_size(value, HORIZONTAL_ALIGNMENT_LEFT, -1, 12)
 var drawing := Draft.linear_dimension(a, b, a + offset, text_size, 5.0, 4.0)
 if drawing.is_empty():
  return
 var first: Vector2 = drawing.first
 var last: Vector2 = drawing.last
 var tick := (b - a).normalized().rotated(0.75) * 4
 var extension := offset.normalized()
 if offset.length_squared() > 30:
  draw_line(a + extension * 4, first + extension * 4, Color(color, 0.45), 1, true)
  draw_line(b + extension * 4, last + extension * 4, Color(color, 0.45), 1, true)
 draw_line(first - tick, first + tick, color, 1, true)
 draw_line(last - tick, last + tick, color, 1, true)
 draw_multiline(drawing.lines, color, 1, true)
 _caption(value, drawing.text, color, 12, PAPER)

func _caption(value: String, middle: Vector2, color: Color, font_size: int, backing: Color) -> void:
 var width := font.get_string_size(value, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size).x
 var half := width * 0.5 + 4
 if middle.x < -half or middle.x > size.x + half or middle.y < -9 or middle.y > size.y + 9:
  return
 middle = middle.clamp(Vector2(half + 3, 13), size - Vector2(half + 3, 13))
 draw_rect(Rect2(middle - Vector2(width * 0.5 + 4, 9), Vector2(width + 8, 18)), backing)
 draw_string(font, middle + Vector2(-width * 0.5, 4), value, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, color)

func _draw_scale() -> void:
 var distance := 1.0 if scale_px >= 45.0 else (5.0 if scale_px >= 12.0 else 10.0)
 var start := Vector2(22, size.y - 23)
 var end := start + Vector2(distance * scale_px, 0)
 _dimension(start, end, Vector2.ZERO, "%d m" % int(distance), INK)
