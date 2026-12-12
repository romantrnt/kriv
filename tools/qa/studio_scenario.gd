extends RefCounted

const Model = preload("res://src/model.gd")
const Floor = preload("res://src/floor_geometry.gd")

var host
var assertions := 0

func run(workshop) -> void:
 host = workshop
 await host.get_tree().create_timer(0.8).timeout
 await host._capture_native("01-afternoon.png")
 host.studio.set_tool("draw")
 await host.get_tree().process_frame
 var corners := [Vector2(-2,-1.5), Vector2(2,-1.5), Vector2(2,1.5), Vector2(-2,1.5)]
 for corner in corners:
  await _click_plan(corner)
 _check(host.studio.plan.points.size() == 4, "native plan pointer draws four snapped corners")
 await host._capture_native("02-drawing.png")
 await _click_plan(corners[0])
 _check(host.studio.plan.points.is_empty() and host.doc.objects.is_empty(), "close outline creates one empty room")
 _check(host.studio.facts.text.contains("10.64"), "finished floor reads 10.64 m² for a 4 × 3 m room")
 host.studio.thickness.value = 300
 _check(host.studio.facts.text.contains("9.99") and absf(Model.area(host.doc.room.points) - 12) < 0.00025, "300 mm walls preserve axes and reduce the floor to 9.99 m²")
 host.studio.thickness.value = 200
 await _click_plan(Vector2(0,-1.5))
 _check(host.studio.plan.selected_wall == 0, "click selects the active wall")
 var prior: Dictionary = host.doc.room.duplicate(true)
 var history: int = host.undo_stack.size()
 host.studio._show_measurement()
 host.studio.measurement_input.text = "4000 mm"
 host.studio._import_measurement()
 _check(not host.studio.pending.is_empty() and host.doc.room == prior, "pasted inside-face length stages a visual preview")
 await host._capture_native("03-measurement-preview.png")
 host.studio._apply_length()
 _check(absf(Floor.edge_length(host.doc.room, 0, "inside") - 4) < 0.00025 and host.undo_stack.size() == history + 1, "apply commits exact length and one undo state")
 host.undo()
 _check(host.doc.room == prior, "undo restores the outline and dimensions")
 host.redo()
 _check(absf(Floor.edge_length(host.doc.room, 0, "inside") - 4) < 0.00025, "redo restores exact measured length")
 host.studio._show_opening()
 host.studio.opening_fields.offset.value = 1050
 host.studio._store_opening(false)
 _check(host.doc.room.doors.size() == 1, "door opening goes on the active wall")
 host.studio._check_door()
 _check(host.studio.plan.door_clear, "clear door sweep on the plan")
 host.studio._show_windows()
 host.window_fields.wall.value = 3
 host.window_fields.offset.value = 2.00
 host.window_fields.width.value = 1.10
 _check(host._edit_window(false), "opening editor creates a window on the far wall")
 host.window_dialog.hide()
 var point := Vector2(1.1,0.55)
 var target: Vector2 = host.studio.plan.get_global_transform() * host.studio.plan.to_screen(point)
 if DisplayServer.get_name() == "headless":
  var data: Dictionary = host._catalog_begin("lamp")
  host._catalog_update(target)
  host._catalog_drop(host._scene_point(target), data)
 else:
  await host._catalog_test_begin("lamp", target)
  _check(host.get_viewport().gui_is_dragging() and host.studio.plan.preview_valid, "native catalog drag produces a valid plan preview")
  await host._capture_native("04-catalog-drag.png")
  await host._catalog_test_release(target)
 _check(host.doc.objects.size() == 1 and host._object().get("kind") == "lamp", "lamp drop commits furniture to the measured plan")
 if not host._object().is_empty():
  host._interact()
  _check(host._object().get("on", false), "lamp turns on")
  host.lamp_brightness.value = 135
  _check(absf(float(host._object().get("brightness",0)) - 1.35) < 0.00001, "lamp brightness is editable")
 var route: Dictionary = host._check_passage()
 _check(route.entry and not route.cells.is_empty(), "80 cm passage reaches the room from the entrance")
 await host._capture_native("05-passage.png")
 host.select("")
 host.set_view("orbit", true)
 host.studio.fit()
 host.orbit_yaw=2.30
 host.set_view("orbit",true)
 host.doc.room["lighting"] = 2
 host.commit()
 await host.get_tree().create_timer(0.65).timeout
 await host._capture_native("06-after-dark.png")
 var sample: String = host.evidence_root.path_join("measured-studio.kriv")
 var expected: Variant = JSON.parse_string(JSON.stringify(host.doc, "", true, true))
 _check(host.save_scene(sample) and host.open_scene(sample), "save and open through the main scene")
 _check(host.doc == expected, "geometry, openings, furnishing and lighting survive reopening")
 _check(host.room_inspector.global_position.x >= host.scene_container.get_global_rect().end.x, "inspector never covers the canvas")
 var report := {
  "assertions": assertions, "failures": host.clean_error_count, "display": DisplayServer.get_name(),
  "renderer": RenderingServer.get_current_rendering_method(), "gpu": RenderingServer.get_video_adapter_name(),
  "window_pixels": str(host.get_viewport().size), "display_scale": DisplayServer.screen_get_scale(),
  "release_build": not OS.is_debug_build(), "sample": sample
 }
 var file := FileAccess.open(host.evidence_root.path_join("studio-qa.json"), FileAccess.WRITE)
 if file != null:
  file.store_string(JSON.stringify(report, "  "))
 print("STUDIO_QA ", JSON.stringify(report))
 host.get_tree().quit(0 if host.clean_error_count == 0 and file != null else 1)

func _check(ok: bool, label: String) -> void:
 assertions += 1
 host._require(ok, label)

func _click_plan(world_point: Vector2) -> void:
 var point: Vector2 = host.studio.plan.get_global_transform() * host.studio.plan.to_screen(world_point)
 await host._qa_pointer(point)
 for down in [true, false]:
  var event := InputEventMouseButton.new()
  event.position = point
  event.global_position = point
  event.button_index = MOUSE_BUTTON_LEFT
  event.button_mask = MOUSE_BUTTON_MASK_LEFT if down else 0
  event.pressed = down
  host._qa_event(event)
  await host.get_tree().process_frame
