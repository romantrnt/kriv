extends RefCounted

const Model = preload("res://src/model.gd")
const Floor = preload("res://src/floor_geometry.gd")
const Plan = preload("res://src/plan_canvas.gd")
const Reading = preload("res://src/measurement_reading.gd")
const MUTED := Color("#acb3b7")

var host
var plan: Plan
var rail: VBoxContainer
var wall_panel: VBoxContainer
var draft_panel: VBoxContainer
var facts: Label
var wall_title: Label
var wall_summary: Label
var length_box: LineEdit
var length_unit: Label
var reference: OptionButton
var thickness: SpinBox
var height: SpinBox
var pending: Dictionary
var selection_revision := 0
var tool_buttons: Dictionary
var draft_length: SpinBox
var draft_direction: OptionButton
var draft_close: Button
var draft_instruction: Label
var door_button: Button
var windows_button: Button
var sweep_button: Button
var remove_partition: Button
var preview_button: Button
var apply_button: Button
var opening: ConfirmationDialog
var opening_fields: Dictionary
var opening_error: Label
var measurement_dialog: ConfirmationDialog
var measurement_input: LineEdit
var measurement_error: Label
var opening_revision: int
var daylight: OptionButton
var draft_thickness := 200.0
var draft_height := 2700.0
var paste_button: Button

func _init(workshop) -> void:
 host = workshop

func build(right: VBoxContainer) -> void:
 rail = right
 host._label("Room", rail, 22)
 facts = host._label("", rail, 14)
 facts.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
 facts.tooltip_text = "Floor between interior wall faces, minus solid partitions. Interior door thresholds count as floor."
 var sizes := GridContainer.new()
 sizes.columns = 2
 sizes.add_theme_constant_override("v_separation", 7)
 rail.add_child(sizes)
 thickness = _row(sizes, "Wall thickness", 60, 500, 200, " mm")
 thickness.value_changed.connect(func(value: float): _set_room_size("thickness", value / 1000))
 height = _row(sizes, "Ceiling height", 2000, 6000, 2700, " mm")
 height.value_changed.connect(func(value: float): _set_room_size("height", value / 1000))
 host._label("Light", sizes, 13, MUTED)
 daylight = OptionButton.new()
 for name in ["Afternoon", "Overcast", "After dark"]:
  daylight.add_item(name)
 sizes.add_child(daylight)
 daylight.item_selected.connect(func(index: int):
  host.doc.room["lighting"] = index
  host.commit()
 )
 host._button("Fit room", fit, rail).tooltip_text = "Frame the entire room in the current view"
 wall_panel = VBoxContainer.new()
 wall_panel.add_theme_constant_override("separation", 7)
 rail.add_child(wall_panel)
 wall_panel.add_child(HSeparator.new())
 wall_title = host._label("Wall", wall_panel, 18)
 wall_summary = host._label("", wall_panel, 12, MUTED)
 var single := HBoxContainer.new()
 wall_panel.add_child(single)
 reference = OptionButton.new()
 reference.add_item("Inside faces")
 reference.add_item("Wall axis")
 reference.size_flags_horizontal = Control.SIZE_EXPAND_FILL
 single.add_child(reference)
 reference.item_selected.connect(func(_index: int): _retarget(); _update_wall())
 length_box = LineEdit.new()
 length_box.alignment = HORIZONTAL_ALIGNMENT_RIGHT
 length_box.max_length = 12
 length_box.size_flags_horizontal = Control.SIZE_EXPAND_FILL
 length_box.tooltip_text = "Wall length in millimetres"
 single.add_child(length_box)
 length_unit = host._label("mm", single, 12, MUTED)
 length_box.text_submitted.connect(func(_text: String): _preview_length())
 length_box.text_changed.connect(func(_text: String): _retarget())
 var controls := HBoxContainer.new()
 wall_panel.add_child(controls)
 preview_button = host._button("Preview", _preview_length, controls)
 apply_button = host._button("Apply", _apply_length, controls)
 paste_button = host._button("Paste reading…", _show_measurement, wall_panel)
 paste_button.tooltip_text = "Stage a measurement for this wall in millimetres"
 var openings := HBoxContainer.new()
 wall_panel.add_child(openings)
 door_button = host._button("Door…", _show_opening, openings)
 windows_button = host._button("Windows…", _show_windows, openings)
 sweep_button = host._button("Sweep", _check_door, openings)
 remove_partition = host._button("Remove partition", _remove_partition, wall_panel)
 draft_panel = VBoxContainer.new()
 draft_panel.add_theme_constant_override("separation", 7)
 rail.add_child(draft_panel)
 draft_panel.add_child(HSeparator.new())
 host._label("Draw a room", draft_panel, 18)
 draft_instruction = host._label("", draft_panel, 13, MUTED)
 draft_instruction.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
 var segment := HBoxContainer.new()
 draft_panel.add_child(segment)
 draft_direction = OptionButton.new()
 for name in ["→ Right", "↓ Down", "← Left", "↑ Up"]:
  draft_direction.add_item(name)
 segment.add_child(draft_direction)
 draft_length = _field(200, 30000, 4000, " mm")
 draft_length.size_flags_horizontal = Control.SIZE_EXPAND_FILL
 segment.add_child(draft_length)
 host._button("Add exact edge", _add_exact_edge, draft_panel)
 var draft_actions := HBoxContainer.new()
 draft_panel.add_child(draft_actions)
 draft_close = host._button("Close outline", _close_outline, draft_actions)
 host._button("Cancel", cancel, draft_actions)
 _build_opening()
 _build_measurement()

func build_plan(parent: Control) -> void:
 plan = Plan.new()
 parent.add_child(plan)
 plan.action.connect(_click)
 plan.context_cancel.connect(cancel)
 plan.set_drag_forwarding(Callable(), host._catalog_can_drop, host._catalog_drop)
 plan.hide()

func build_tools(parent: HBoxContainer) -> void:
 for item in [["select", "Select"], ["draw", "Draw"], ["partition", "Partition"], ["measure", "Measure"]]:
  var id: String = item[0]
  var button: Button = host._button(item[1], func(): set_tool(id), parent, true)
  button.theme_type_variation = "ToolbarButton"
  tool_buttons[id] = button

func _field(minimum: float, maximum: float, value: float, suffix: String) -> SpinBox:
 var spin := SpinBox.new()
 spin.min_value = minimum
 spin.max_value = maximum
 spin.step = 1
 spin.value = value
 spin.suffix = suffix
 spin.custom_minimum_size.x = 88
 spin.get_line_edit().alignment = HORIZONTAL_ALIGNMENT_RIGHT
 return spin

func _row(parent: GridContainer, name: String, minimum: float, maximum: float, value: float, suffix: String) -> SpinBox:
 host._label(name, parent, 13, MUTED)
 var spin := _field(minimum, maximum, value, suffix)
 spin.size_flags_horizontal = Control.SIZE_EXPAND_FILL
 parent.add_child(spin)
 return spin

func switch_view(is_plan: bool) -> void:
 if plan == null:
  return
 plan.visible = is_plan
 if not is_plan and plan.tool != "select":
  cancel()
 for button in tool_buttons.values():
  button.visible = is_plan
 update_selection()

func fit() -> void:
 if host.mode == "plan":
  plan.fit_room()
  return
 var bounds := Model.bounds(host.doc.room.points)
 var center := bounds.get_center()
 host.focus = Vector3(center.x, 0.65, center.y)
 host.orbit_radius = maxf(bounds.size.x, bounds.size.y) * 1.48
 if host.mode == "walk":
  host.set_view("orbit", true)

func set_tool(id: String) -> void:
 if host.mode != "plan":
  host.set_view("plan")
 plan.tool = id
 plan.points.clear()
 plan.measurement.clear()
 plan.passage.clear()
 plan.door_check = -1
 _select_wall(-1)
 host.select("")
 for key in tool_buttons:
  tool_buttons[key].set_pressed_no_signal(key == id)
 match id:
  "draw":
   host._show_properties()
   draft_thickness = 200
   draft_height = 2700
   host._message("Click corners. Hold Shift for square edges. Click the first corner to close.")
  "partition":
   host._message("Click two endpoints. Walls snap at their ends and along existing walls.")
  "measure":
   host._message("Click two points. Hold Alt to bypass snapping.")
  _:
   host._message("Select a wall or drag furniture into the plan.")
 update_selection()

func cancel() -> void:
 if plan == null:
  return
 if host.dragging:
  host._end_drag(true)
 if plan.tool != "select" or not plan.points.is_empty() or not plan.measurement.is_empty():
  plan.tool = "select"
  plan.points.clear()
  plan.measurement.clear()
  for key in tool_buttons:
   tool_buttons[key].set_pressed_no_signal(key == "select")
 _select_wall(-1)
 host.select("")
 update_selection()

func document_changed() -> void:
 if plan == null:
  return
 _retarget()
 if plan.selected_wall >= Model.walls(host.doc.room).size():
  plan.selected_wall = -1
 plan.passage.clear()
 plan.door_check = -1
 plan.set_document(host.doc)
 facts.text = "%.2f m² finished floor" % Floor.finished_area(host.doc.room)
 thickness.set_value_no_signal(float(host.doc.room.thickness) * 1000)
 height.set_value_no_signal(float(host.doc.room.height) * 1000)
 daylight.select(clampi(int(host.doc.room.get("lighting", 0)), 0, 2))
 update_selection()

func update_selection() -> void:
 if plan == null or rail == null or plan.document.is_empty():
  return
 plan.selected_id = host.selected
 var plan_mode: bool = host.mode == "plan"
 var drafting: bool = plan_mode and plan.tool == "draw"
 rail.visible = host.selected.is_empty() or drafting
 wall_panel.visible = rail.visible and plan_mode and plan.tool == "select" and plan.selected_wall >= 0
 draft_panel.visible = drafting
 daylight.disabled = drafting
 facts.visible = not drafting
 if drafting:
  thickness.set_value_no_signal(draft_thickness)
  height.set_value_no_signal(draft_height)
  draft_instruction.text = "Click the first corner on the grid." if plan.points.is_empty() else "%d corners. Click the first point to close, or add an exact edge." % plan.points.size()
  draft_close.disabled = plan.points.size() < 3
 else:
  thickness.set_value_no_signal(float(host.doc.room.thickness) * 1000)
  height.set_value_no_signal(float(host.doc.room.height) * 1000)
 _update_wall()
 plan.queue_redraw()

func _set_room_size(key: String, value: float) -> void:
 if plan.tool == "draw":
  if key == "thickness":
   draft_thickness = value * 1000
  else:
   draft_height = value * 1000
  return
 var trial: Dictionary = host.doc.room.duplicate(true)
 trial[key] = value
 if _accept_room(trial):
  host._message("Wall thickness updated" if key == "thickness" else "Ceiling height updated")
 else:
  thickness.set_value_no_signal(float(host.doc.room.thickness) * 1000)
  height.set_value_no_signal(float(host.doc.room.height) * 1000)

func _click(point: Vector2, free: bool, shift: bool) -> void:
 var snapped: Vector2 = plan.snap_point(point, free, shift)
 match plan.tool:
  "draw":
   if plan.points.size() >= 3 and point.distance_to(plan.points[0]) <= 12.0 / plan.scale_px:
    _close_outline()
   else:
    _add_corner(snapped)
  "partition":
   if plan.points.is_empty():
    plan.points.append(snapped)
   elif host._add_partition(plan.points[0], snapped, false):
    plan.points.clear()
  "measure":
   if plan.measurement.size() == 2:
    plan.measurement.clear()
   plan.measurement.append(snapped)
   if plan.measurement.size() == 2:
    host._message("%.3f m between points" % plan.measurement[0].distance_to(plan.measurement[1]))
  _:
   var item: String = plan.pick_object(point)
   _select_wall(-1 if not item.is_empty() else plan.pick_wall(point))
   if plan.selected_wall >= 0:
    host._show_properties()
   host.select(item)
   if not item.is_empty():
    host._begin_drag(plan.get_global_transform() * plan.to_screen(point))
 update_selection()

func _add_corner(point: Vector2) -> void:
 if plan.points.size() == 24:
  host._message("Close the outline at 24 corners.")
  return
 if not plan.points.is_empty() and point.distance_to(plan.points[-1]) < 0.2:
  host._message("Edges need at least 200 mm.")
  return
 plan.points.append(point)
 update_selection()

func _add_exact_edge() -> void:
 if plan.points.is_empty():
  host._message("Place the first corner on the plan.")
  return
 var axis: Vector2 = [Vector2.RIGHT, Vector2.DOWN, Vector2.LEFT, Vector2.UP][draft_direction.selected]
 _add_corner(plan.points[-1] + axis * draft_length.value / 1000)

func _close_outline() -> void:
 if plan.points.size() < 3:
  return
 var points: Array = []
 for point: Vector2 in plan.points:
  points.append([snappedf(point.x, 0.00001), snappedf(point.y, 0.00001)])
 var room := {"points": points, "height": draft_height / 1000, "thickness": draft_thickness / 1000,
  "partitions": [], "doors": [], "windows": [], "wallColor": "#c5b6a4", "floorColor": "#8f6344"}
 var error := Model.validate_room(room)
 if not error.is_empty() or Floor.interior(room).is_empty():
  host._message(error if not error.is_empty() else "The walls leave no finished floor.")
  return
 host.request_document_replacement(_create_document.bind(room))

func _create_document(room: Dictionary) -> void:
 host.doc = {"version": 1, "name": "Untitled room", "units": "m", "room": room, "objects": [], "assets": {}}
 host.document_path = ""
 host.selected = ""
 plan.points.clear()
 plan.tool = "select"
 host.commit()
 set_tool("select")
 fit()
 host._message("Outline closed. Select a wall to add openings or set a measured length.")

func _retarget() -> void:
 selection_revision += 1
 pending.clear()
 if plan != null:
  plan.ghost_room = {}
  plan.affected_ids.clear()
  plan.queue_redraw()
 if apply_button != null:
  apply_button.disabled = true

func _select_wall(index: int) -> void:
 if index != plan.selected_wall:
  _retarget()
 plan.selected_wall = index
 _update_wall()

func _current_wall() -> Dictionary:
 if plan.selected_wall < 0:
  return {}
 return Model.walls(host.doc.room)[plan.selected_wall]

func _reference() -> String:
 return "inside" if reference.selected == 0 else "axis"

func _update_wall() -> void:
 if plan.selected_wall < 0 or not wall_panel.visible:
  return
 var wall: Dictionary = _current_wall()
 if wall.is_empty():
  return
 var partition: bool = plan.selected_wall >= host.doc.room.points.size()
 wall_title.text = "Partition %d" % (plan.selected_wall - host.doc.room.points.size() + 1) if partition else "Wall %d" % (plan.selected_wall + 1)
 var length := Model.v(wall.a).distance_to(Model.v(wall.b))
 wall_summary.text = "%.3f m along wall axis" % length
 if not partition:
  wall_summary.text += "\n%.3f m between inside faces" % Floor.edge_length(host.doc.room, plan.selected_wall, "inside")
  length = Floor.edge_length(host.doc.room, plan.selected_wall, _reference())
 if pending.is_empty() and not length_box.has_focus():
  length_box.text = "%.0f" % (length * 1000)
 reference.visible = not partition
 length_box.visible = not partition
 length_unit.visible = not partition
 preview_button.visible = not partition
 apply_button.visible = not partition
 paste_button.visible = not partition
 windows_button.visible = not partition
 sweep_button.visible = not wall.door.is_empty()
 door_button.text = "Edit door…" if not wall.door.is_empty() else "Add door…"
 remove_partition.visible = partition

func _preview_length() -> void:
 if plan.selected_wall < 0 or plan.selected_wall >= host.doc.room.points.size():
  return
 var number := length_box.text.strip_edges()
 if not number.is_valid_float() or not is_finite(number.to_float()):
  _retarget()
  host._message("Enter the length in millimetres.")
  return
 _stage_length(number.to_float() / 1000)

func _stage_length(metres: float) -> bool:
 _retarget()
 var trial := Floor.resize_edge(host.doc.room, plan.selected_wall, metres, _reference())
 if trial.is_empty():
  host._message("This measurement can’t be fitted to that edge.")
  return false
 var error := _room_error(trial)
 if not error.is_empty():
  host._message(error)
  return false
 var impacted := _impacted_objects(trial)
 plan.ghost_room = trial
 for item in impacted:
  plan.affected_ids.append(item.id)
 plan.queue_redraw()
 if not impacted.is_empty():
  var report := _impact_text(impacted)
  if host.block_collisions:
   host._message(report + " Move them first or turn Collision off.")
   return true
  host._message(report + " Apply to keep the change.")
 else:
  host._message("Preview: %.3f m %s. Apply to keep it." % [metres, "between inside faces" if _reference() == "inside" else "along the axis"])
 pending = {"room": trial, "revision": selection_revision, "millimetres": metres * 1000}
 apply_button.disabled = false
 return true

func _apply_length() -> void:
 if pending.is_empty() or pending.revision != selection_revision:
  return
 var number := length_box.text.strip_edges()
 if not number.is_valid_float() or absf(number.to_float() - float(pending.millimetres)) > 0.05:
  _retarget()
  host._message("Preview the edited length before applying.")
  return
 var trial: Dictionary = pending.room.duplicate(true)
 if _accept_room(trial):
  host._message("Wall measurement applied. Undo restores the previous outline.")

func _room_error(trial: Dictionary) -> String:
 var error := Model.validate_room(trial)
 if not error.is_empty():
  return error
 if Floor.interior(trial).is_empty():
  return "The walls leave no finished floor."
 return ""

func _impacted_objects(trial: Dictionary) -> Array[Dictionary]:
 var result: Array[Dictionary] = []
 var before: Dictionary = host.doc
 var after := {"room": trial, "objects": []}
 for item: Dictionary in before.objects:
  var issue_before := Model.issues({"room": before.room, "objects": []}, item)
  var issue_after := Model.issues(after, item)
  if issue_after.any(func(problem): return not issue_before.has(problem)):
   result.append(item)
 return result

func _impact_text(items: Array[Dictionary]) -> String:
 var names := PackedStringArray()
 for item in items.slice(0, 3):
  names.append(item.name)
 if items.size() > 3:
  names.append("and %d more" % (items.size() - 3))
 return "Touches " + ", ".join(names) + "."

func _accept_room(trial: Dictionary) -> bool:
 var error := _room_error(trial)
 if not error.is_empty():
  host._message(error)
  return false
 var impacted := _impacted_objects(trial)
 if host.block_collisions and not impacted.is_empty():
  host._message(_impact_text(impacted) + " Move them first or turn Collision off.")
  return false
 host.doc.room = trial
 host.commit()
 return true

func _remove_partition() -> void:
 var trial: Dictionary = host.doc.room.duplicate(true)
 trial.partitions.remove_at(plan.selected_wall - trial.points.size())
 _select_wall(-1)
 _accept_room(trial)

func _build_measurement() -> void:
 measurement_dialog = ConfirmationDialog.new()
 measurement_dialog.title = "Paste a wall measurement"
 measurement_dialog.ok_button_text = "Preview measurement"
 measurement_dialog.dialog_hide_on_ok = false
 host.ui.add_child(measurement_dialog)
 var content := VBoxContainer.new()
 measurement_dialog.add_child(content)
 host._label("Paste millimetres, for example 3800 mm.", content, 14)
 measurement_input = LineEdit.new()
 measurement_input.placeholder_text = "3800 mm"
 measurement_input.custom_minimum_size.x = 375
 content.add_child(measurement_input)
 measurement_error = host._label("", content, 12, Color("#f4b397"))
 measurement_dialog.confirmed.connect(_import_measurement)
 measurement_input.text_submitted.connect(func(_text: String): _import_measurement())

func _show_measurement() -> void:
 opening_revision = selection_revision
 measurement_input.clear()
 measurement_error.text = ""
 measurement_dialog.popup_centered()
 measurement_input.grab_focus()

func _import_measurement() -> void:
 var sample := Reading.reading(measurement_input.text, plan.selected_wall, opening_revision, _reference())
 if sample.is_empty():
  measurement_error.text = "Enter a measurement between 200 and 85,000 mm."
 elif not Reading.applies(sample, plan.selected_wall, selection_revision, _reference()):
  measurement_error.text = "The active edge changed. Pick the wall and try again."
 elif _stage_length(sample.metres):
  length_box.text = str(sample.metres * 1000)
  measurement_dialog.hide()
 else:
  measurement_error.text = host.status.text

func _build_opening() -> void:
 opening = ConfirmationDialog.new()
 opening.title = "Door opening"
 opening.ok_button_text = "Apply opening"
 opening.dialog_hide_on_ok = false
 host.ui.add_child(opening)
 var box := VBoxContainer.new()
 opening.add_child(box)
 var rows := GridContainer.new()
 rows.columns = 2
 box.add_child(rows)
 opening_fields.offset = _row(rows, "Centre from wall start", 0, 85000, 1000, " mm")
 opening_fields.width = _row(rows, "Opening width", 500, 5000, 900, " mm")
 opening_fields.height = _row(rows, "Opening height", 1800, 6000, 2050, " mm")
 opening_error = host._label("", box, 12, Color("#f4b397"))
 opening.custom_action.connect(func(_action: String): _store_opening(true))
 opening.add_button("Remove door", true, "remove")
 opening.confirmed.connect(func(): _store_opening(false))

func _show_opening() -> void:
 var wall := _current_wall()
 if wall.is_empty():
  return
 var length := Model.v(wall.a).distance_to(Model.v(wall.b))
 var door: Dictionary = wall.door
 opening_fields.offset.value = float(door.get("offset", length / 2)) * 1000
 opening_fields.width.value = float(door.get("width", 0.9)) * 1000
 opening_fields.height.value = float(door.get("height", 2.05)) * 1000
 opening.title = ("Add door" if door.is_empty() else "Edit door") + " / " + wall_title.text
 opening_error.text = ""
 opening.popup_centered()

func _store_opening(remove: bool) -> void:
 if plan.selected_wall < 0:
  return
 var trial: Dictionary = host.doc.room.duplicate(true)
 var index: int = plan.selected_wall
 var door: Dictionary = {"offset": opening_fields.offset.value / 1000, "width": opening_fields.width.value / 1000,
  "height": opening_fields.height.value / 1000, "angle": float(_current_wall().door.get("angle", 0))}
 if index < trial.points.size():
  trial.doors = trial.doors.filter(func(item): return int(item.wall) != index)
  if not remove:
   door.wall = index
   trial.doors.append(door)
 else:
  var partition: Dictionary = trial.partitions[index - trial.points.size()]
  if remove:
   partition.erase("door")
  else:
   partition.door = door
 if _accept_room(trial):
  opening.hide()
  host._message("Door removed" if remove else "Door opening updated")
 else:
  opening_error.text = host.status.text

func _show_windows() -> void:
 host._show_windows()
 host.window_fields.wall.value = plan.selected_wall + 1

func _check_door() -> void:
 var wall := _current_wall()
 var result := Model.door_sweep_at(host.doc, int(wall.index), wall.door)
 plan.door_check = wall.index
 plan.door_clear = result.clear
 plan.door_preview_angle = 90.0 if result.clear else float(result.hits[0].angle)
 plan.queue_redraw()
 if result.clear:
  host._message("Door swings freely through 90°.")
 else:
  host._message("Door touches %s at %.1f°." % [result.hits[0].name, result.hits[0].angle])
