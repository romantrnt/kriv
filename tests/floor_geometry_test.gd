extends SceneTree

const Floor = preload("res://src/floor_geometry.gd")
const Model = preload("res://src/model.gd")
const Reading = preload("res://src/measurement_reading.gd")

var errors := 0
var checks := 0

func _check(ok: bool, message: String) -> void:
 checks += 1
 if not ok:
  errors += 1
  push_error(message)

func _near(actual: float, expected: float, name: String) -> void:
 _check(absf(actual - expected) < 0.00025, "%s: expected %.5f, got %.5f" % [name, expected, actual])

func _init() -> void:
 var room := {"points": [[0,0],[4,0],[4,3],[0,3]], "height": 2.7, "thickness": 0.2, "doors": [], "windows": [], "partitions": []}
 _near(Floor.finished_area(room), 10.64, "finished area at 200 mm")
 _near(Floor.edge_length(room, 0, "inside"), 3.8, "finished width")
 _near(Floor.edge_length(room, 1, "inside"), 2.8, "finished depth")
 room.thickness = 0.3
 _near(Floor.finished_area(room), 9.99, "finished area at 300 mm")
 _near(Floor.edge_length(room, 0, "inside"), 3.7, "thickness preserves axes")
 var resized := Floor.resize_edge(room, 0, 4.15, "inside")
 _check(not resized.is_empty() and Model.validate_room(resized).is_empty(), "metric resize yields valid room")
 if not resized.is_empty():
  _near(Floor.edge_length(resized, 0, "inside"), 4.15, "exact 4150 mm")
  _near(Floor.edge_length(resized, 1, "axis"), 3.0, "right angle resize preserves adjacent dimension")
 room.thickness = 0.2
 room.points.reverse()
 _near(Floor.finished_area(room), 10.64, "reverse winding")
 room.points.reverse()
 room.partitions = [{"a": [2,0], "b": [2,3]}]
 _near(Floor.finished_area(room), 10.08, "partition footprint")
 room.partitions.append(room.partitions[0].duplicate(true))
 _near(Floor.finished_area(room), 10.08, "overlapping partitions deducted once")
 room.partitions.append({"a": [0,1.5], "b": [4,1.5]})
 _near(Floor.finished_area(room), 9.36, "crossing partitions")
 room.partitions = [{"a": [2,0], "b": [2,3], "door": {"offset": 1.5, "width": 0.9, "height": 2.05}}]
 _near(Floor.finished_area(room), 10.26, "door threshold counts as finished floor")
 room.partitions = []
 room.points = [[0,0],[4,0],[4,2],[3,2],[3,3],[0,3]]
 _near(Floor.finished_area(room), 9.64, "concave outline")
 room.points = [[0,0],[6,0],[6,6],[0,6]]
 room.partitions = [
  {"a": [2,2], "b": [4,2]}, {"a": [4,2], "b": [4,4]},
  {"a": [4,4], "b": [2,4]}, {"a": [2,4], "b": [2,2]}
 ]
 _near(Floor.finished_area(room), 32.08, "floor retained inside closed partition island")
 room.partitions.reverse()
 _near(Floor.finished_area(room), 32.08, "partition order does not matter")
 var reading := Reading.reading('{"millimetres":4150}', 2, 13, "inside")
 _check(Reading.applies(reading, 2, 13, "inside"), "same wall and revision accept reading")
 _check(not Reading.applies(reading, 3, 13, "inside"), "next wall rejects a late reading")
 _check(not Reading.applies(reading, 2, 14, "inside"), "same wall after a document change rejects late reading")
 _check(not Reading.applies(reading, 2, 13, "axis"), "changed measurement reference rejects a late reading")
 _check(Reading.reading("NaN", 2, 13, "inside").is_empty(), "invalid readings rejected")
 _check(Reading.reading('{"millimetres":[]}', 2, 13, "inside").is_empty(), "wrong JSON type rejected")
 _check(Model.validate(Model.demo()).is_empty(), "public v0.4.2 sample remains valid")
 print("Floor geometry: %d checks, %d failures" % [checks, errors])
 quit(0 if errors == 0 else 1)
