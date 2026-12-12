extends RefCounted

const Model = preload("res://src/model.gd")
const Floor = preload("res://src/floor_geometry.gd")
const Draft = preload("res://src/cadcraft_drafting.gd")

var host
var checks := 0

func run(workshop) -> void:
 host = workshop
 await _settle()
 var sample: String = host.evidence_root.path_join("workbench.glb")
 _expect(host._export_blender_scene(sample), "standard GLB exported through the workspace command")
 _expect(FileAccess.get_file_as_bytes(sample).slice(0, 4).get_string_from_ascii() == "glTF", "GLB file header")
 await host._capture_native("01-rendered.png")
 var sofa: Dictionary = host.doc.objects[0]
 host.select(sofa.id)
 var before: Transform3D = host.camera.global_transform
 var identity: Dictionary = host.doc.duplicate(true)
 await _tab(1)
 _expect(host.solid_view and host.mode != "plan", "click Solid selects neutral rendering")
 _expect(host.selected == sofa.id and host.doc == identity, "Solid retains selection and document")
 var solid_mesh := host.items.find_children("*","MeshInstance3D",true,false)[0] as MeshInstance3D
 _expect(solid_mesh.material_override is StandardMaterial3D and solid_mesh.has_meta("material_view"), "Solid replaces materials without modifying original resources")
 await host._capture_native("02-solid.png")
 await _tab(0)
 _expect(host.mode == "plan" and host.selected == sofa.id and host.studio.plan.selected_id == sofa.id, "Plan retains the selected furniture")
 await host._capture_native("03-plan.png")
 await _tab(2)
 _expect(not host.solid_view and not solid_mesh.has_meta("material_view"), "Rendered restores surfaces, lamps and lighting")
 _expect(host.camera.global_transform.is_equal_approx(before) and host.document_path.is_empty() and host.doc == identity, "view switch preserves camera and scene")

 var a: String = host.evidence_root.path_join("unsaved-a.kriv")
 var b: String = host.evidence_root.path_join("unsaved-b.kriv")
 _fixture(false)
 host.doc.room.thickness = 0.3
 host.commit()
 _expect(host.save_scene(a), "save the original at 300 mm")
 var other: Dictionary = host.doc.duplicate(true)
 other.name = "Other room"
 var file := FileAccess.open(b,FileAccess.WRITE)
 file.store_string(JSON.stringify(other))
 file.close()
 host.doc.room.thickness = 0.4
 host.commit()
 var snapshot: String = FileAccess.get_file_as_string(host.evidence_root.path_join("qa-autosave.kriv"))
 host.open_dialog.file_selected.emit(b)
 await _frames()
 _expect(host.change_dialog.visible and host.doc.room.thickness == 0.4, "Open defers replacement until decision")
 await host._capture_native("04-unsaved.png")
 await _click(host.change_dialog.get_cancel_button())
 _expect(not host.change_dialog.visible and host.doc.room.thickness == 0.4, "Cancel preserves dirty document")
 _expect(FileAccess.get_file_as_string(host.evidence_root.path_join("qa-autosave.kriv")) == snapshot, "Cancel preserves autosave")
 host.open_dialog.file_selected.emit(b)
 await _frames()
 await _click(host.change_dialog.get_ok_button())
 await _frames()
 _expect(host.doc.name == "Other room", "Save then Open replaces with the requested file")
 var saved: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(a))
 _expect(absf(float(saved.room.thickness)-0.4)<0.0001, "Save before replacing writes the unsaved edit")
 host.doc.room.thickness = 0.45
 host.commit()
 host.open_dialog.file_selected.emit(a)
 await _frames()
 var discard: Button
 for node in host.change_dialog.find_children("*","Button",true,false):
  if node.text == "Discard":
   discard = node
 await _click(discard)
 await _frames()
 _expect(host.doc.name != "Other room" and absf(float(host.doc.room.thickness)-0.4)<0.0001, "Discard opens the requested document without saving old edits")
 host.doc.room.thickness = 0.35
 host.commit()
 host.get_window().close_requested.emit()
 await _frames()
 _expect(host.change_dialog.visible, "window-manager Close requests confirmation")
 await _click(host.change_dialog.get_cancel_button())
 _expect(not host.change_dialog.visible and absf(float(host.doc.room.thickness)-0.35)<0.0001, "Cancel keeps the window and dirty edit")

 await _tab(0)
 host.studio.set_tool("draw")
 for point in [Vector2(0,0),Vector2(4,0),Vector2(4,3),Vector2(0,3)]:
  await _click_plan(point)
 await _click(host.studio.draft_close)
 _expect(host.change_dialog.visible, "closing a new outline asks before replacing the dirty room")
 await _click(host.change_dialog.get_cancel_button())
 _expect(host.studio.plan.points.size() == 4 and absf(float(host.doc.room.thickness)-0.35)<0.0001, "Cancel New retains both draft and existing document")
 await _click(host.studio.draft_close)
 await _frames()
 await _click(discard)
 await _frames()
 _expect(host.doc.name == "Untitled room" and host.studio.plan.points.is_empty(), "Discard New commits the outline")

 _fixture(true)
 await _tab(0)
 host.studio.fit()
 await _click_plan(Vector2(1,0))
 var picker: LineEdit = host.studio.length_box
 await _type(picker, "2800")
 await _click(host.studio.preview_button)
 _expect(not host.studio.pending.is_empty() and absf(float(host.studio.pending.get("millimetres",0))-2800)<0.1 and not host.studio.apply_button.disabled, "2800 mm generates a preview")
 await _type(picker, "3050")
 await _click(host.studio.apply_button)
 _expect(host.studio.pending.is_empty() and absf(Floor.edge_length(host.doc.room,0,"axis")-4.0)<0.0001, "editing the text then tabbing invalidates the 2800 mm preview")
 await _type(picker, "2350")
 await _click(host.studio.preview_button)
 _expect(host.studio.apply_button.disabled and host.studio.plan.affected_ids.has("fixture-sofa"), "blocked wall preview names and highlights the furniture")
 _expect(host.status.text.contains("Sofa") and absf(Floor.edge_length(host.doc.room,0,"axis")-4.0)<0.0001, "collision guard preserves the measured room")
 await host._capture_native("05-affected-furniture.png")

 _fixture(false)
 host.doc.room.doors = [{"wall":0,"offset":1.45,"width":0.90,"height":2.05}]
 host.doc.room.partitions = [{"a":[1.47,0.3],"b":[1.47,1.2]}]
 host.commit()
 await _click_plan(Vector2(2.9,0))
 await _click(host.studio.sweep_button)
 _expect(not host.studio.plan.door_clear and host.status.text.contains("Partition 1"), "door sweep finds the partition along the swing")
 _expect(host.studio.plan.door_preview_angle > 0 and host.studio.plan.door_preview_angle < 90, "first partition contact lies between closed and open")
 await host._capture_native("06-partition-sweep.png")
 var result := Model.door_sweep(host.doc)
 _expect(result.closed.is_empty() and result.open.is_empty() and not result.hits.is_empty(), "sweep geometry rejects an intermediate wall collision with clear endpoints")

 host.studio.set_tool("measure")
 var near_mid := Vector2(2.0,0.025)
 await _motion_plan(near_mid)
 _expect(host.studio.plan.snap_hit.get("mode",-1) == Draft.Snap.MID, "CADCraft midpoint magnet reaches the real canvas")
 await host._capture_native("07-midpoint.png")
 _check_drafting_geometry()
 var report := {"assertions":checks,"failures":host.clean_error_count,"display":DisplayServer.get_name(),
  "device_scale":DisplayServer.screen_get_scale(DisplayServer.SCREEN_OF_MAIN_WINDOW),
  "ui_scale":host.get_window().content_scale_factor,"renderer":RenderingServer.get_current_rendering_method(),"release":not OS.is_debug_build()}
 print("WORKBENCH_QA ", JSON.stringify(report))
 var summary := FileAccess.open(host.evidence_root.path_join("workbench-qa.json"),FileAccess.WRITE)
 summary.store_string(JSON.stringify(report,"  "))
 host.get_tree().quit(0 if host.clean_error_count == 0 else 1)

func _fixture(movable_sofa: bool) -> void:
 host.doc = {"version":1, "units":"m", "name":"Review room", "assets":{}, "objects":[],
  "room":{"points":[[0,0],[4,0],[4,3],[0,3]],"height":2.7,"thickness":0.20,"partitions":[],"doors":[],"windows":[]}}
 if movable_sofa:
  var sofa := Model.make_object("sofa",1.78,1.35)
  sofa.id = "fixture-sofa"
  host.doc.objects.append(sofa)
 host.selected=""
 host.document_path=""
 host.commit()
 host.saved_snapshot=host.doc.duplicate(true)
 host.studio.fit()

func _check_drafting_geometry() -> void:
 var segments: Array[PackedVector2Array] = [PackedVector2Array([Vector2(0,0),Vector2(5,0)]),PackedVector2Array([Vector2(4,-2),Vector2(4,3)])]
 var hit := Draft.segment_snap(segments,Vector2(4.04,0.02),0.1,null,true)
 _expect(hit.mode == Draft.Snap.INTERSECTION and hit.point.is_equal_approx(Vector2(4,0)), "intersection ranks above nearest")
 hit = Draft.segment_snap(segments,Vector2(0.45,0.02),0.1,Vector2(1.4,1.6),true)
 _expect(hit.mode == Draft.Snap.PERPENDICULAR and hit.point.is_equal_approx(Vector2(1.4,0)), "hover on the segment finds perpendicular from the base")
 var wide := Draft.linear_dimension(Vector2.ZERO,Vector2(220,0),Vector2(0,20),Vector2(42,14),5,4)
 var short := Draft.linear_dimension(Vector2.ZERO,Vector2(34,0),Vector2(0,20),Vector2(42,14),5,4)
 _expect(not wide.outside and wide.lines[1].x < wide.lines[2].x and short.outside and short.text.x > 34, "dimensions split under long labels and move short labels outside")

func _tab(index: int) -> void:
 var bar: TabBar = host.view_tabs
 await _pointer(bar.get_viewport(),bar.get_global_transform() * bar.get_tab_rect(index).get_center())
 await _settle()

func _click(control: Control) -> void:
 if not is_instance_valid(control):
  _expect(false, "QA needs a visible control")
  return
 var viewport := control.get_viewport()
 var point := control.get_global_rect().get_center()
 if viewport != host.get_viewport() and viewport is Window and viewport.is_embedded():
  point += Vector2(viewport.position)
  await host._qa_pointer(point)
  for pressed in [true, false]:
   var event := InputEventMouseButton.new()
   event.position=point
   event.global_position=point
   event.pressed=pressed
   event.button_index=MOUSE_BUTTON_LEFT
   event.button_mask=MOUSE_BUTTON_MASK_LEFT if pressed else 0
   host._qa_event(event)
   await _frames(1)
 else:
  await _pointer(viewport,point)

func _pointer(viewport: Viewport, point: Vector2) -> void:
 for pressed in [true, false]:
  var event := InputEventMouseButton.new()
  event.position=point
  event.global_position=point
  event.pressed=pressed
  event.button_index=MOUSE_BUTTON_LEFT
  event.button_mask=MOUSE_BUTTON_MASK_LEFT if pressed else 0
  viewport.push_input(event,true)
  await _frames(1)

func _click_plan(point: Vector2) -> void:
 var plan: Control = host.studio.plan
 var pixel: Vector2 = plan.get_global_transform() * host.studio.plan.to_screen(point)
 await _pointer(plan.get_viewport(),pixel)

func _motion_plan(point: Vector2) -> void:
 var plan: Control = host.studio.plan
 var event:=InputEventMouseMotion.new()
 event.position=plan.get_global_transform() * host.studio.plan.to_screen(point)
 event.global_position=event.position
 plan.get_viewport().push_input(event,true)
 await _frames()

func _type(field: LineEdit, value: String) -> void:
 field.grab_focus()
 field.select_all()
 for character in value:
  var event:=InputEventKey.new()
  event.pressed=true
  event.unicode=character.unicode_at(0)
  event.keycode=event.unicode
  field.get_viewport().push_input(event,true)
 var tab:=InputEventKey.new()
 tab.pressed=true
 tab.keycode=KEY_TAB
 field.get_viewport().push_input(tab,true)
 await _frames()

func _frames(count: int=2) -> void:
 for i in count:
  await host.get_tree().process_frame

func _settle() -> void:
 await host.get_tree().create_timer(0.4).timeout

func _expect(ok: bool, message: String) -> void:
 checks += 1
 host._require(ok,message)
