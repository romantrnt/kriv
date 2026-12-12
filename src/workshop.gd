extends Node3D
const Model=preload("res://src/model.gd")
const Furniture=preload("res://src/furniture.gd")
const PlanStudio=preload("res://src/plan_studio.gd")
var studio: PlanStudio
var room_inspector: PanelContainer
var plan_fit_needed := true
var sun: DirectionalLight3D
var fill: DirectionalLight3D
var room_environment: Environment
var document_path := ""
var saved_snapshot: Dictionary
var change_dialog: ConfirmationDialog
var replacement: Callable
var replace_after_save: Callable
var catalog_search: LineEdit
var catalog_scroll: ScrollContainer
var catalog_panel: PanelContainer
var outliner: PanelContainer
var view_strip: PanelContainer
var view_tabs: TabBar
var room_row: TreeItem
var object_rows: Dictionary
var library_button: Button
var properties_requested := false
var compact_properties := false
var library_requested := true
var compact_library := false
var solid_view := false
var last_spatial := "orbit"
var spatial_cutaway := true
var solid_materials: Dictionary
var scale_override := 0.0
const MENU_HEIGHT := 33.0
const TOOL_HEIGHT := 39.0
const STATUS_HEIGHT := 27.0
const LIBRARY_HEIGHT := 118.0
const INSPECTOR_WIDTH := 296.0
var document_dirty: Label
var inside_controls: HBoxContainer
var plan_controls: HBoxContainer
var studio_qa := false
var workbench_qa := false
var dpi_qa := false
var lamp_controls: HBoxContainer
var lamp_brightness: SpinBox
var doc:Dictionary
var undo_stack:Array=[]
var redo_stack:Array=[]
var committed:Dictionary
var selected:String=""
var mode:String="orbit"
var tool:String="grab"
var grid:float=0.1
var snapping:bool=true
var block_collisions:bool=true
var cutaway:bool=true
var sound_enabled:bool=true
var dragging:bool=false
var orbiting:bool=false
var before_drag:Dictionary={}
var drag_offset=Vector2.ZERO
var measure_points:Array=[]
var camera:Camera3D
var orbit_yaw:float=0.64
var orbit_pitch:float=0.47
var orbit_radius:float=9.2
var focus=Vector3(0,0.8,0)
var look_yaw:float=0.0
var look_pitch:float=0.0
var eye=Vector3(0,1.65,1.8)
var architecture:Node3D
var items:Node3D
var guides:Node3D
var walls:Array=[]
var window_visuals:Array=[]
var window_dialog:Window
var window_fields:Dictionary={}
var window_list:ItemList
var editing_window:int=-1
var window_error:Label
var ceiling:Node3D
var objects:Dictionary={}
var status:Label
var title_label:Label
var measure_label:Label
var inspector:PanelContainer
var inspector_name:Label
var validation_label:Label
var offset_label:Label
var gap_wall:OptionButton
var gap_value:SpinBox
var comparison_label:Label
var object_list:Tree
var fields:Dictionary={}
var save_dialog:FileDialog
var open_dialog:FileDialog
var export_dialog:FileDialog
var glb_dialog:FileDialog
var room_dialog:ConfirmationDialog
var room_fields:Dictionary={}
var wall_edit:OptionButton
var wall_fields:Dictionary={}
var room_area:Label
var dimension_labels:Node3D
var polygon_input:TextEdit
var partitions_input:TextEdit
var import_dialog:ConfirmationDialog
var import_scale:SpinBox
var import_scene:CheckBox
var pending_glb:PackedByteArray
var pending_roots:Array=[]
var pending_json:Dictionary={}
var glb_cache:Dictionary={}
var last_passage:Array=[]
var compare_enabled:bool=false
var audio_player:AudioStreamPlayer
var navigation:Control
var axis_view=Vector3.BACK
var scene_input:Control
var scene_container:SubViewportContainer
var scene_viewport:SubViewport
var ui:Control
var footer:HBoxContainer
var cut_button:Button
var collisions_check:CheckBox
var snap_check:CheckBox
var clean_error_count:int=0
var qa_running:bool=false
var catalog_buttons:Dictionary={}
var catalog_candidate:Dictionary={}
var catalog_preview:Node3D
var catalog_guides:Node3D
var catalog_pointer=Vector2.ZERO
var catalog_free:bool=false
var catalog_valid:bool=false
var catalog_was_dragging:bool=false
var catalog_frame:int=0
var evidence_root:String="user://evidence"

func _ready() -> void:
 TranslationServer.set_locale("en")
 studio_qa=OS.get_cmdline_user_args().has("--studio-qa")
 workbench_qa=OS.get_cmdline_user_args().has("--workbench-qa")
 dpi_qa=OS.get_cmdline_user_args().has("--dpi-qa")
 qa_running=studio_qa or workbench_qa or dpi_qa or OS.get_cmdline_user_args().has("--smoke") or OS.get_cmdline_user_args().has("--review") or OS.get_cmdline_user_args().has("--catalog-only")
 if qa_running:Input.use_accumulated_input=false
 get_window().title="kriv"
 DisplayServer.set_icon((load("res://assets/branding/kriv.png") as Texture2D).get_image())
 RenderingServer.set_default_clear_color(Color("#202227"))
 randomize()
 for arg in OS.get_cmdline_user_args():
  if arg.begins_with("--evidence-dir="):evidence_root=arg.trim_prefix("--evidence-dir=")
 DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(evidence_root))
 doc=Model.demo()
 if FileAccess.file_exists("user://autosave.kriv") and not OS.get_cmdline_user_args().has("--demo") and not qa_running:
  var saved=JSON.parse_string(FileAccess.get_file_as_string("user://autosave.kriv"))
  if saved is Dictionary and Model.validate(saved).is_empty():doc=saved
 committed=doc.duplicate(true)
 saved_snapshot=doc.duplicate(true)
 get_tree().auto_accept_quit=false
 get_window().close_requested.connect(func():request_document_replacement(get_tree().quit))
 studio=PlanStudio.new(self)
 for argument in OS.get_cmdline_user_args():
  if argument.begins_with("--ui-scale="):
   scale_override=clampf(argument.trim_prefix("--ui-scale=").to_float(),1.0,3.0)
 _sync_dpi()
 get_window().dpi_changed.connect(_sync_dpi)
 get_window().min_size=Vector2i(780,430)
 _build_environment()
 _build_ui()
 _build_scene_viewport()
 rebuild()
 set_view("orbit",true)
 for arg in OS.get_cmdline_user_args():
  if arg.is_absolute_path() and arg.get_extension().to_lower()=="kriv":
   open_scene(arg)
   break
 if studio_qa:call_deferred("_studio_scenario")
 if workbench_qa:call_deferred("_workbench_scenario")
 if dpi_qa:call_deferred("_dpi_scenario")
 if OS.get_cmdline_user_args().has("--smoke"):call_deferred("native_smoke")
 if OS.get_cmdline_user_args().has("--review"):call_deferred("native_review")
 if OS.get_cmdline_user_args().has("--icon-probe"):call_deferred("native_icon_probe")
 if OS.get_cmdline_user_args().has("--catalog-only"):call_deferred("_catalog_only")

func _build_environment() -> void:
 var world=WorldEnvironment.new();var environment=Environment.new();room_environment=environment
 environment.background_mode=Environment.BG_COLOR;environment.background_color=Color("#37313b")
 environment.ambient_light_source=Environment.AMBIENT_SOURCE_COLOR;environment.ambient_light_color=Color("#b5ced0");environment.ambient_light_energy=0.50
 environment.tonemap_mode=Environment.TONE_MAPPER_FILMIC
 if RenderingServer.get_current_rendering_method()=="forward_plus":
  environment.ssao_enabled=true;environment.ssao_radius=0.35;environment.ssao_intensity=1.05
  environment.ssil_enabled=true;environment.ssil_intensity=0.40
 world.environment=environment;add_child(world)
 sun=DirectionalLight3D.new();sun.name="Late afternoon";sun.rotation_degrees=Vector3(-49,-28,0);sun.light_color=Color("#ffe5bc");sun.light_energy=1.55;sun.shadow_enabled=true;sun.directional_shadow_max_distance=30;sun.shadow_bias=0.04;sun.shadow_normal_bias=0.28;sun.light_angular_distance=1.8;add_child(sun)
 fill=DirectionalLight3D.new();fill.rotation_degrees=Vector3(-25,145,0);fill.light_color=Color("#a9c3d4");fill.light_energy=0.20;add_child(fill)
 camera=Camera3D.new();camera.fov=47;camera.keep_aspect=Camera3D.KEEP_HEIGHT;camera.near=0.05;camera.far=100;add_child(camera);camera.current=true
 architecture=Node3D.new();architecture.name="CompleteArchitecture";add_child(architecture)
 items=Node3D.new();items.name="SeparateFurniture";add_child(items)
 guides=Node3D.new();guides.name="VisualOnlyGuides";add_child(guides)
 audio_player=AudioStreamPlayer.new();add_child(audio_player)

func _clear(node:Node) -> void:
 for child in node.get_children():node.remove_child(child);child.queue_free()

func polygon_mesh(points:Array,y:float,up:bool=true) -> ArrayMesh:
 var poly=Model.polygon(points);var indices=Geometry2D.triangulate_polygon(poly);var st=SurfaceTool.new();st.begin(Mesh.PRIMITIVE_TRIANGLES)
 for i in range(0,indices.size(),3):
  for offset in ([0,1,2] if up else [0,2,1]):
   var p:Vector2=poly[indices[i+offset]];st.set_normal(Vector3.UP if up else Vector3.DOWN);st.set_uv(p);st.add_vertex(Vector3(p.x,y,p.y))
 return st.commit()

func solid_box(parent:Node3D,size:Vector3,pos:Vector3,color:String,role:String,angle:float=0.0,wall_index:int=-1) -> StaticBody3D:
 var body=StaticBody3D.new();body.position=pos;body.rotation.y=angle;body.set_meta("role",role);body.set_meta("wall",wall_index)
 var mesh=MeshInstance3D.new();var box=BoxMesh.new();box.size=size;mesh.mesh=box;mesh.material_override=Furniture.material(color,1 if role=="floor" else 0);body.add_child(mesh)
 var collision=CollisionShape3D.new();var shape=BoxShape3D.new();shape.size=size;collision.shape=shape;body.add_child(collision);parent.add_child(body);return body

func rebuild() -> void:
 _clear(architecture);_clear(items);_clear(guides);walls.clear();window_visuals.clear();objects.clear();last_passage.clear()
 var room:Dictionary=doc.room
 _set_light_preset(clampi(int(room.get("lighting",0)),0,2))
 var floor_body=StaticBody3D.new();floor_body.set_meta("role","floor");architecture.add_child(floor_body)
 var floor_mesh=MeshInstance3D.new();floor_mesh.mesh=polygon_mesh(room.points,0);floor_mesh.material_override=Furniture.material(room.get("floorColor","#795537"),4);floor_body.add_child(floor_mesh)
 var floor_collision=CollisionShape3D.new();floor_collision.shape=floor_mesh.mesh.create_trimesh_shape();floor_body.add_child(floor_collision)
 # Structural plinth and each floor edge, separate from the complete floor surface.
 for w in Model.walls(room).slice(0,room.points.size()):
  var a=Model.v(w.a);var b=Model.v(w.b);var p=(a+b)*0.5
  solid_box(architecture,Vector3(a.distance_to(b)+0.16,0.18,0.18),Vector3(p.x,-0.09,p.y),"#604b39","plinth",-(b-a).angle())
 ceiling=StaticBody3D.new();ceiling.set_meta("role","ceiling");architecture.add_child(ceiling)
 var roof=MeshInstance3D.new();roof.mesh=polygon_mesh(room.points,float(room.height),false);roof.material_override=Furniture.material("#cac9b3");ceiling.add_child(roof)
 var roof_collision=CollisionShape3D.new();roof_collision.shape=roof.mesh.create_trimesh_shape();ceiling.add_child(roof_collision)
 for w in Model.wall_boxes(room):
  var body=solid_box(architecture,Vector3(w.w,w.h,w.d),Vector3(w.x,w.y+w.h*0.5,w.z),room.get("wallColor","#536b6a"),"wall",deg_to_rad(float(w.angle)),int(w.wall));walls.append(body)
  if float(w.y)==0:
   var trim=Furniture.box(body,Vector3(w.w,0.085,w.d+0.016),Vector3(0,-w.h*0.5+0.0425,0),"#c7bea1",1,Vector3.ZERO,0.003)
   trim.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
  if is_equal_approx(float(w.y)+float(w.h),float(room.height)):
   Furniture.box(body,Vector3(w.w,0.05,w.d+0.055),Vector3(0,w.h*0.5-0.03,0),"#cfc8b8",0,Vector3.ZERO,0.008)
 for w in Model.walls(room):
  if not w.door.is_empty():
   var a=Model.v(w.a);var b=Model.v(w.b);var direction=(b-a).normalized();var p=a+direction*float(w.door.offset)
   var threshold=Furniture.box(architecture,Vector3(float(w.door.width),0.012,float(room.thickness)+0.06),Vector3(p.x,0.006,p.y),"#b38a4b",3,Vector3(0,-direction.angle(),0),0.001)
   threshold.set_meta("role","threshold")
 _build_windows()
 _build_door_leaf()
 for o in doc.objects:_build_item(o)
 _update_shading()
 if not objects.has(selected):selected=""
 _build_dimensions()
 _update_ui()
 studio.document_changed()
 _selection_outline()
 if compare_enabled:_draw_comparison()

func _set_light_preset(preset:int) -> void:
 sun.light_energy=[1.52,0.56,0.08][preset]
 sun.light_color=[Color("#ffdab0"),Color("#e5edf8"),Color("#b5bdff")][preset]
 sun.rotation_degrees=[Vector3(-38,-24,0),Vector3(-62,-18,0),Vector3(-32,24,0)][preset]
 fill.light_energy=[0.22,0.36,0.09][preset]
 room_environment.ambient_light_energy=[0.48,0.65,0.26][preset]
 room_environment.background_color=[Color("#343536"),Color("#3a414a"),Color("#252735")][preset]

func _set_workspace_view(index: int) -> void:
 if index == 0:
  set_view("plan")
  return
 solid_view = index == 1
 _update_shading()
 if mode=="plan":
  var restore_cutaway:=spatial_cutaway
  set_view(last_spatial,true)
  cutaway=restore_cutaway
  cut_button.set_pressed_no_signal(cutaway)
 elif view_tabs!=null:
  view_tabs.set_block_signals(true)
  view_tabs.current_tab=index
  view_tabs.set_block_signals(false)

func _update_shading() -> void:
 _set_light_preset(clampi(int(doc.room.get("lighting",0)),0,2))
 if solid_view:
  sun.light_energy = 0.95
  sun.light_color = Color("#f6f4f0")
  sun.rotation_degrees = Vector3(-47,-27,0)
  fill.light_energy = 0.26
  fill.light_color = Color("#adc0ce")
  room_environment.ambient_light_energy = 0.71
  room_environment.ambient_light_color = Color("#cbd1d7")
  room_environment.background_color = Color("#252b31")
 else:
  fill.light_color = Color("#a9c3d4")
  room_environment.ambient_light_color = Color("#b5ced0")
 _shade_tree(architecture)
 _shade_tree(items)
 if is_instance_valid(catalog_preview):
  _shade_tree(catalog_preview, "item")

func _shade_tree(node: Node, inherited_role: String = "") -> void:
 var role: String = node.get_meta("role", inherited_role)
 if node is MeshInstance3D:
  if solid_view:
   if not node.has_meta("material_view"):
    node.set_meta("material_view", [node.material_override])
   node.material_override = _solid_material(role)
  elif node.has_meta("material_view"):
   node.material_override = node.get_meta("material_view")[0]
   node.remove_meta("material_view")
 elif node is Light3D:
  if solid_view and not node.has_meta("rendered_light"):
   node.set_meta("rendered_light", node.visible)
   node.hide()
  elif not solid_view and node.has_meta("rendered_light"):
   node.visible = node.get_meta("rendered_light")
   node.remove_meta("rendered_light")
 for child in node.get_children():
  _shade_tree(child, role)

func _solid_material(role: String) -> StandardMaterial3D:
 if not solid_materials.has(role):
  var mat := StandardMaterial3D.new()
  var palette := {"floor":Color("#92989c"),"wall":Color("#b7bcc0"),"ceiling":Color("#a6aaac"),"item":Color("#c8ccd0"),"door":Color("#858e96"),"plinth":Color("#686f76")}
  mat.albedo_color = palette.get(role,Color("#9aa4ad"))
  mat.roughness = 0.83
  mat.cull_mode = BaseMaterial3D.CULL_DISABLED
  solid_materials[role] = mat
 return solid_materials[role]

func _build_item(o:Dictionary) -> void:
 var body=StaticBody3D.new();body.name="Furniture_"+o.id;body.set_meta("id",o.id);body.set_meta("role","item");body.position=Vector3(o.x,o.y,o.z);body.rotation.y=deg_to_rad(float(o.angle));items.add_child(body)
 var shape=BoxShape3D.new();shape.size=Vector3(o.w,o.h,o.d);var collision=CollisionShape3D.new();collision.shape=shape;collision.position.y=float(o.h)*0.5;body.add_child(collision)
 var visual:Node3D
 if o.kind=="import":visual=_imported_visual(o)
 else:visual=Furniture.create(o)
 visual.name="Visual";body.add_child(visual);objects[o.id]=body

func _imported_visual(o:Dictionary) -> Node3D:
 var wrapper=Node3D.new()
 if not glb_cache.has(o.asset):
  var bytes=Marshalls.base64_to_raw(doc.assets[o.asset]);var state=GLTFState.new();var loader=GLTFDocument.new()
  if loader.append_from_buffer(bytes,"",state)!=OK:return Furniture.create(Model.make_object("block"))
  glb_cache[o.asset]=loader.generate_scene(state)
 var source:Node=glb_cache[o.asset]
 if int(o.node)>=source.get_child_count():return Furniture.create(Model.make_object("block"))
 var model=source.get_child(int(o.node)).duplicate() as Node3D
 wrapper.add_child(model)
 var aabb=Furniture.bounds(wrapper);var size=aabb.size
 if size.x<=0 or size.y<=0 or size.z<=0:return wrapper
 var normalized=Node3D.new();wrapper.remove_child(model);normalized.add_child(model);normalized.position=-Vector3(aabb.get_center().x,aabb.position.y,aabb.get_center().z)
 var scaled=Node3D.new();scaled.add_child(normalized);scaled.scale=Vector3(float(o.w)/size.x,float(o.h)/size.y,float(o.d)/size.z);wrapper.add_child(scaled)
 if o.get("override",false):
  for n in wrapper.find_children("*","MeshInstance3D",true,false):(n as MeshInstance3D).material_override=Furniture.material(o.color)
 return wrapper

func _process(dt:float) -> void:
 if camera==null:return
 if not catalog_candidate.is_empty():
  if get_viewport().gui_is_dragging():catalog_was_dragging=true;_catalog_update(catalog_pointer)
  elif catalog_was_dragging:_catalog_end()
 if mode=="plan":return
 var b=Model.bounds(doc.room.points);var center=Vector3(b.get_center().x,0,b.get_center().y)
 var room_walls=Model.walls(doc.room)
 if mode=="walk":
  var movement=Vector3.ZERO
  if not _text_focused() and not qa_running:
   if Input.is_physical_key_pressed(KEY_W):movement.z-=1
   if Input.is_physical_key_pressed(KEY_S):movement.z+=1
   if Input.is_physical_key_pressed(KEY_A):movement.x-=1
   if Input.is_physical_key_pressed(KEY_D):movement.x+=1
  movement=movement.normalized().rotated(Vector3.UP,look_yaw)*dt*(2.7 if Input.is_physical_key_pressed(KEY_SHIFT) else 1.45)
  if _can_walk(eye+Vector3(movement.x,0,0)):eye.x+=movement.x
  if _can_walk(eye+Vector3(0,0,movement.z)):eye.z+=movement.z
  camera.position=eye;camera.rotation=Vector3(look_pitch,look_yaw,0)
 elif mode=="axis":
  camera.projection=Camera3D.PROJECTION_ORTHOGONAL;camera.size=orbit_radius;camera.position=focus+axis_view*orbit_radius;camera.look_at(focus,Vector3.BACK if axis_view==Vector3.DOWN else Vector3.UP)
 elif mode=="top":
  camera.projection=Camera3D.PROJECTION_ORTHOGONAL;camera.size=orbit_radius;camera.position=Vector3(focus.x,20,focus.z);camera.look_at(Vector3(focus.x,0,focus.z),Vector3.FORWARD)
 else:
  camera.projection=Camera3D.PROJECTION_PERSPECTIVE
  var desired=focus+Vector3(sin(orbit_yaw)*cos(orbit_pitch),sin(orbit_pitch),cos(orbit_yaw)*cos(orbit_pitch))*orbit_radius
  camera.position=camera.position.lerp(desired,1-exp(-dt*13));camera.look_at(focus)
 for wall in walls:
  var index=int(wall.get_meta("wall"));var hide=false
  if cutaway and mode!="walk" and mode!="top" and index<doc.room.points.size():
   var w:Dictionary=room_walls[index];var p=(Model.v(w.a)+Model.v(w.b))*0.5
   hide=Vector2(p.x-center.x,p.y-center.z).dot(Vector2(camera.position.x-center.x,camera.position.z-center.z))>1.0
  wall.set_meta("cutaway",hide)
  for child in wall.get_children():
   if child is MeshInstance3D:
    child.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_SHADOWS_ONLY if hide else GeometryInstance3D.SHADOW_CASTING_SETTING_ON
 if ceiling!=null:
  ceiling.get_child(0).cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_SHADOWS_ONLY if cutaway else GeometryInstance3D.SHADOW_CASTING_SETTING_ON
 for entry in window_visuals:
  var hidden=false
  for wall in walls:
   if int(wall.get_meta("wall"))==int(entry.wall):hidden=wall.get_meta("cutaway",false);break
  entry.node.visible=not hidden
 for id in objects:
  var body:StaticBody3D=objects[id];var o=_object(id)
  if o.is_empty():continue
  body.visible=true
  if o.has("mount_wall") and cutaway and mode!="walk":
   for wall in walls:
    if int(wall.get_meta("wall"))==int(o.mount_wall):body.visible=not wall.get_meta("cutaway",false);break
  var visual=body.get_node("Visual") as Node3D
  var target_lift=0.065 if dragging and id==selected else 0.0
  visual.position=visual.position.lerp(Vector3(0,target_lift,0),1-exp(-dt*26))
 if is_instance_valid(dimension_labels):dimension_labels.visible=mode=="top"

func _object(id:String="") -> Dictionary:
 if id.is_empty():id=selected
 for o in doc.objects:
  if o.id==id:return o
 return {}
func _can_walk(p:Vector3) -> bool:
 return Model.issues(doc,{"id":"walker","name":"walker","x":p.x,"z":p.z,"y":0.02,"w":0.38,"d":0.38,"h":1.75,"angle":0.0}).is_empty()
func _text_focused() -> bool:
 var focused=get_viewport().gui_get_focus_owner()
 return focused is LineEdit or focused is TextEdit
func set_view(view:String,instant:bool=false) -> void:
 var entering_plan := view=="plan" and mode!="plan"
 if entering_plan:
  last_spatial = mode
  spatial_cutaway = cutaway
 if view != "plan":
  last_spatial = view
 mode=view;cutaway=view!="walk"
 if studio.plan!=null:
  studio.switch_view(view=="plan")
  _layout_scene()
  if entering_plan and plan_fit_needed:
   studio.fit()
   plan_fit_needed=false
 if view=="walk":
  if not _can_walk(eye):
   var b=Model.bounds(doc.room.points);var found=false
   for iz in range(1,20):
    for ix in range(1,20):
     var p=Vector3(lerpf(b.position.x,b.end.x,float(ix)/20),1.65,lerpf(b.end.y,b.position.y,float(iz)/20))
     if _can_walk(p):eye=p;found=true;break
    if found:break
  camera.projection=Camera3D.PROJECTION_PERSPECTIVE
 elif view=="top":
  camera.projection=Camera3D.PROJECTION_ORTHOGONAL;camera.size=orbit_radius;camera.position=Vector3(focus.x,20,focus.z);camera.look_at(Vector3(focus.x,0,focus.z),Vector3.FORWARD)
 elif view=="orbit":camera.projection=Camera3D.PROJECTION_PERSPECTIVE
 if instant and view=="orbit":
  camera.position=focus+Vector3(sin(orbit_yaw)*cos(orbit_pitch),sin(orbit_pitch),cos(orbit_yaw)*cos(orbit_pitch))*orbit_radius;camera.look_at(focus)
 if cut_button!=null:cut_button.set_pressed_no_signal(cutaway)
 if view_tabs != null:
  view_tabs.set_block_signals(true)
  view_tabs.current_tab = 0 if view == "plan" else (1 if solid_view else 2)
  view_tabs.set_block_signals(false)
 if plan_controls!=null:
  plan_controls.visible=view=="plan"
  inside_controls.visible=view!="plan"
 _message("Click a wall to edit its dimensions, or drag in furniture." if view=="plan" else "Right-drag to orbit. Scroll to zoom." if view!="walk" else "Right-drag to look. Use W, A, S, D to walk.")

func _ray(screen:Vector2,exclude:Array[RID]=[]) -> Dictionary:
 var query=PhysicsRayQueryParameters3D.create(camera.project_ray_origin(_scene_point(screen)),camera.project_ray_origin(_scene_point(screen))+camera.project_ray_normal(_scene_point(screen))*80)
 var ignored:Array[RID]=exclude.duplicate()
 if ceiling!=null and cutaway:ignored.append((ceiling as StaticBody3D).get_rid())
 for wall in walls:
  if wall.get_meta("cutaway",false):ignored.append((wall as StaticBody3D).get_rid())
 for id in objects:
  if not objects[id].visible:ignored.append(objects[id].get_rid())
 query.exclude=ignored
 return get_world_3d().direct_space_state.intersect_ray(query)
func _floor_point(screen:Vector2,height:float=0.0) -> Variant:
 if mode=="plan":
  var point:Vector2=studio.plan.to_world(_scene_point(screen))
  return Vector3(point.x,height,point.y)
 return Plane(Vector3.UP,height).intersects_ray(camera.project_ray_origin(_scene_point(screen)),camera.project_ray_normal(_scene_point(screen)))
func _input(event:InputEvent) -> void:
 if OS.get_cmdline_user_args().has("--review"):get_viewport().set_input_as_handled();return
 if event is InputEventKey and event.pressed and not event.echo:
  if event.ctrl_pressed and event.keycode==KEY_S:
   _save_command(event.shift_pressed)
   get_viewport().set_input_as_handled()
   return
  if event.ctrl_pressed and event.keycode==KEY_O:
   open_dialog.popup_centered_ratio(0.68)
   get_viewport().set_input_as_handled()
   return
 if event is InputEventMouseMotion:catalog_pointer=event.position;catalog_free=event.alt_pressed
 if not catalog_candidate.is_empty() and event is InputEventKey and event.pressed and event.keycode==KEY_ESCAPE:
  get_viewport().gui_cancel_drag();_catalog_end();get_viewport().set_input_as_handled();return
 if event is InputEventMouseMotion:
  if dragging:_drag_to(event.position,event.alt_pressed)
  elif orbiting:
   if mode=="axis":_navigation_start_orbit()
   if mode=="walk":look_yaw-=event.relative.x*0.0045;look_pitch=clampf(look_pitch-event.relative.y*0.0045,-1.1,1.1)
   elif mode=="orbit":orbit_yaw-=event.relative.x*0.006;orbit_pitch=clampf(orbit_pitch+event.relative.y*0.0048,0.12,1.48)
   elif mode=="top":focus+=Vector3(-event.relative.x,0,-event.relative.y)*orbit_radius/900
 if event is InputEventMouseButton and not event.pressed:
  if event.button_index==MOUSE_BUTTON_LEFT and dragging:_end_drag(false)
  if event.button_index==MOUSE_BUTTON_RIGHT:orbiting=false
 if mode=="plan" and event is InputEventMouseButton and event.pressed and not catalog_candidate.is_empty() and event.button_index in [MOUSE_BUTTON_WHEEL_UP,MOUSE_BUTTON_WHEEL_DOWN]:
  catalog_candidate.angle+=(-1 if event.button_index==MOUSE_BUTTON_WHEEL_UP else 1)*(1 if event.alt_pressed else 15)
  _catalog_update(catalog_pointer)
  get_viewport().set_input_as_handled()
func _unhandled_input(event:InputEvent) -> void:
 if not catalog_candidate.is_empty():
  if event is InputEventMouseButton and event.pressed and event.button_index in [MOUSE_BUTTON_WHEEL_UP,MOUSE_BUTTON_WHEEL_DOWN]:
   catalog_candidate.angle+=(-1 if event.button_index==MOUSE_BUTTON_WHEEL_UP else 1)*(1 if event.alt_pressed else 15);_catalog_update(catalog_pointer)
  elif event is InputEventKey and event.pressed and event.keycode in [KEY_Q,KEY_Z,KEY_E,KEY_X]:
   catalog_candidate.angle+=(-1 if event.keycode in [KEY_Q,KEY_Z] else 1)*(1 if event.alt_pressed else 15);_catalog_update(catalog_pointer)
  return
 if event is InputEventMouseButton and event.pressed:
  if event.button_index==MOUSE_BUTTON_WHEEL_UP or event.button_index==MOUSE_BUTTON_WHEEL_DOWN:
   var delta=-1 if event.button_index==MOUSE_BUTTON_WHEEL_UP else 1
   if dragging:_rotate_selected(delta*(1 if event.alt_pressed else 15))
   else:orbit_radius=clampf(orbit_radius*(1+delta*0.075),3,25)
   return
  if event.button_index==MOUSE_BUTTON_RIGHT:orbiting=true;return
  if event.button_index!=MOUSE_BUTTON_LEFT:return
  if tool=="measure" or tool=="wall":
   var hit=_floor_point(event.position)
   if hit==null:return
   var p=Vector2(hit.x,hit.z)
   if snapping and not event.alt_pressed:p=p.snapped(Vector2.ONE*grid)
   if measure_points.size()==2:measure_points.clear();_clear(guides)
   measure_points.append(p)
   if measure_points.size()==2:
    if tool=="wall":_add_partition(measure_points[0],measure_points[1],not event.shift_pressed)
    else:_measure(measure_points[0],measure_points[1])
   else:_message("First point recorded")
   return
  var hit=_ray(event.position)
  if tool=="paint":
   if hit.is_empty():return
   var role=hit.collider.get_meta("role","")
   if role=="wall":doc.room.wallColor=_paint_color();commit();_message("Wall material applied")
   elif role=="floor":doc.room.floorColor=_paint_color();commit();_message("Floor material applied")
   return
  if hit.has("collider") and hit.collider.has_meta("id"):
   select(hit.collider.get_meta("id"));_begin_drag(event.position)
   if event.double_click:_interact()
  else:orbiting=true
 if event is InputEventKey and event.pressed and not event.echo and not _text_focused():
  if event.keycode==KEY_ESCAPE:
   if dragging:_end_drag(true)
   else:select("")
  if event.ctrl_pressed and event.keycode==KEY_Z:
   if event.shift_pressed:redo()
   else:undo()
  elif event.keycode in [KEY_Q,KEY_Z]:_rotate_selected(-1 if event.alt_pressed else -15)
  elif event.keycode in [KEY_E,KEY_X]:_rotate_selected(1 if event.alt_pressed else 15)
  elif event.keycode in [KEY_1,KEY_2,KEY_3]:_set_workspace_view(event.keycode-KEY_1)
  elif event.keycode==KEY_F:_interact()
  elif event.keycode==KEY_I:_navigation_axis(Vector3.ONE.normalized())
  elif event.keycode==KEY_F3:set_view("walk")
  elif event.keycode==KEY_DELETE:_delete_selected()
  elif event.keycode in [KEY_LEFT,KEY_RIGHT,KEY_UP,KEY_DOWN]:
   var o=_object().duplicate(true)
   if o.is_empty():return
   o.x+=grid*((1 if event.keycode==KEY_RIGHT else -1) if event.keycode in [KEY_LEFT,KEY_RIGHT] else 0)
   o.z+=grid*((1 if event.keycode==KEY_DOWN else -1) if event.keycode in [KEY_UP,KEY_DOWN] else 0)
   _apply_object(o)

func _begin_drag(screen:Vector2) -> void:
 var o=_object();var point=_floor_point(screen,float(o.y))
 if point==null:return
 before_drag=doc.duplicate(true);drag_offset=Vector2(float(o.x)-point.x,float(o.z)-point.z);dragging=true;orbiting=false;_tone(520)
 _selection_outline();_message("Picked up")
func _placement_at(screen:Vector2,o:Dictionary,free:bool,offset:Vector2=Vector2.ZERO,exclude_id:String="") -> Dictionary:
 var p=_floor_point(screen);if p==null:return {}
 var height:float=0.004 if o.kind=="rug" else 0.0
 var excluded:Array[RID]=[]
 if objects.has(exclude_id):excluded.append(objects[exclude_id].get_rid())
 var hit:Dictionary={} if mode=="plan" else _ray(screen,excluded)
 if hit.has("collider") and hit.collider.has_meta("id") and hit.normal.y>0.7:
  var support=_object(hit.collider.get_meta("id"))
  if not support.is_empty() and support.kind in ["table","shelf","desk","cabinet","side_table","block","import"]:
   height=float(support.y)+float(support.h);p=_floor_point(screen,height)
 if p==null:return {}
 var next=o.duplicate(true);next.x=p.x+offset.x;next.z=p.z+offset.y;next.y=height
 if height>0.01:
  var support=_object(hit.collider.get_meta("id"))
  for corner in Model.corners(next):
   if not Geometry2D.is_point_in_polygon(corner,Model.corners(support)):
    p=_floor_point(screen);if p==null:return {}
    next.x=p.x+offset.x;next.z=p.z+offset.y;next.y=0.0;break
 var label="Free"
 if snapping and not free:
  var result=Model.snap(doc,next,grid);next=result.object;label=result.label
 return {"object":next,"label":label}
func _drag_to(screen:Vector2,free:bool=false) -> void:
 var o=_object();if o.is_empty():return
 var placement=_placement_at(screen,o,free,drag_offset,selected);if placement.is_empty():return
 var next:Dictionary=placement.object;var label:String=placement.label;var blocked=false;var block_reason="Collision"
 if block_collisions:
  var proposed=next.duplicate(true);next=Model.sweep(doc,o,next)
  blocked=Vector2(next.x,next.z).distance_to(Vector2(proposed.x,proposed.z))>0.003
  if blocked:
   var errors=Model.issues(doc,proposed);block_reason="Blocked by "+(", ".join(errors) if not errors.is_empty() else "obstacle along move")
  if not Model.issues(doc,next).is_empty():_message("Collision blocked");return
 _replace_object(next);_sync_item(next);_update_inspector();_selection_outline()
 if mode=="plan":studio.plan.queue_redraw()
 _message(block_reason if blocked else "%s · X %.2f · Y %.2f · Z %.2f m" % [label,next.x,next.y,next.z])
func _end_drag(cancelled:bool) -> void:
 dragging=false
 if cancelled:doc=before_drag;rebuild();_message("Move cancelled")
 elif JSON.stringify(doc)!=JSON.stringify(before_drag):commit();_tone(280);_message("Placed")
func _replace_object(next:Dictionary) -> void:
 for i in doc.objects.size():
  if doc.objects[i].id==next.id:doc.objects[i]=next;return
func _sync_item(o:Dictionary) -> void:
 if not objects.has(o.id):return
 var body:Node3D=objects[o.id];var old=body.position;body.position=Vector3(o.x,o.y,o.z);body.rotation.y=deg_to_rad(float(o.angle))
 var visual=body.get_node("Visual") as Node3D;visual.position+=old-body.position
func _apply_object(o:Dictionary) -> bool:
 var errors=Model.issues(doc,o)
 if block_collisions and not errors.is_empty():_message("Placement rejected: "+", ".join(errors));_tone(110);_update_inspector();return false
 _replace_object(o);commit();_tone(280);return true
func _rotate_selected(amount:float) -> void:
 var o=_object().duplicate(true);if o.is_empty():return
 o.angle=float(o.angle)+amount
 if dragging:
  if not block_collisions or Model.issues(doc,o).is_empty():_replace_object(o);_sync_item(o);_update_inspector();_selection_outline()
  else:_message("Rotation blocked by collision");_tone(110)
 else:_apply_object(o)
func select(id:String) -> void:
 if not id.is_empty() and selected!=id:_show_properties()
 selected=id;_update_inspector();_selection_outline()
func _selection_outline() -> void:
 _clear(guides)
 var o=_object();if o.is_empty():return
 var color=Color("#f17a54") if not Model.issues(doc,o).is_empty() else Color("#c7d9a3")
 var cs=Model.corners(o)
 for i in 4:_line(Vector3(cs[i].x,float(o.y)+0.025,cs[i].y),Vector3(cs[(i+1)%4].x,float(o.y)+0.025,cs[(i+1)%4].y),color,0.012)
 if dragging:
  var centre=Vector3(o.x,float(o.y)+0.026,o.z)
  _line(centre-Vector3(0.09,0,0),centre+Vector3(0.09,0,0),color,0.008);_line(centre-Vector3(0,0,0.09),centre+Vector3(0,0,0.09),color,0.008)
func _line(a:Vector3,b:Vector3,color:Color,width:float=0.008,parent:Node3D=null) -> void:
 var mesh=MeshInstance3D.new();var cylinder=CylinderMesh.new();cylinder.top_radius=width;cylinder.bottom_radius=width;cylinder.height=a.distance_to(b);cylinder.radial_segments=8;mesh.mesh=cylinder
 var mat=StandardMaterial3D.new();mat.albedo_color=color;mat.shading_mode=BaseMaterial3D.SHADING_MODE_UNSHADED;mesh.material_override=mat;(guides if parent==null else parent).add_child(mesh);mesh.position=(a+b)*0.5
 if a.distance_to(b)>0.0001:mesh.quaternion=Quaternion(Vector3.UP,(b-a).normalized())
 mesh.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
func commit() -> void:
 var error=Model.validate(doc)
 if not error.is_empty():_message(error);doc=committed.duplicate(true);rebuild();return
 if JSON.stringify(doc)!=JSON.stringify(committed):undo_stack.append(committed.duplicate(true));redo_stack.clear()
 if undo_stack.size()>60:undo_stack.pop_front()
 committed=doc.duplicate(true);rebuild();save_scene(evidence_root.path_join("qa-autosave.kriv") if qa_running else "user://autosave.kriv",false)
func undo() -> void:
 if undo_stack.is_empty():return
 redo_stack.append(committed.duplicate(true));doc=undo_stack.pop_back();committed=doc.duplicate(true);rebuild();save_scene(evidence_root.path_join("qa-autosave.kriv") if qa_running else "user://autosave.kriv",false);_message("Undone")
func redo() -> void:
 if redo_stack.is_empty():return
 undo_stack.append(committed.duplicate(true));doc=redo_stack.pop_back();committed=doc.duplicate(true);rebuild();save_scene(evidence_root.path_join("qa-autosave.kriv") if qa_running else "user://autosave.kriv",false);_message("Redone")
func request_document_replacement(action: Callable) -> void:
 if doc == saved_snapshot:
  action.call()
  return
 replacement = action
 change_dialog.dialog_text = "Save changes to “%s” before continuing?" % doc.name
 change_dialog.popup_centered()

func _build_change_dialog() -> void:
 change_dialog = ConfirmationDialog.new()
 change_dialog.title = "Unsaved changes"
 change_dialog.ok_button_text = "Save"
 change_dialog.cancel_button_text = "Cancel"
 change_dialog.add_button("Discard", true, "discard")
 change_dialog.confirmed.connect(_save_before_replace)
 change_dialog.canceled.connect(func():replacement = Callable())
 change_dialog.custom_action.connect(_discard_before_replace)
 ui.add_child(change_dialog)

func _discard_before_replace(_action: String) -> void:
 change_dialog.hide()
 var action := replacement
 replacement = Callable()
 if action.is_valid():
  action.call_deferred()

func _save_before_replace() -> void:
 var action := replacement
 replacement = Callable()
 if not action.is_valid():
  return
 if document_path.is_empty():
  replace_after_save = action
  _save_command.call_deferred(true)
 elif save_scene(document_path):
  action.call_deferred()

func _save_path_selected(path: String) -> void:
 var action := replace_after_save
 replace_after_save = Callable()
 if save_scene(path) and action.is_valid():
  action.call_deferred()

func _open_path_selected(path: String) -> void:
 request_document_replacement(open_scene.bind(path))

func _load_example() -> void:
 doc = Model.demo()
 saved_snapshot = doc.duplicate(true)
 document_path = ""
 selected = ""
 studio.cancel()
 commit()
 if not qa_running:
  undo_stack.clear()
  redo_stack.clear()
 studio.fit()

func _save_command(force_dialog:bool=false) -> void:
 if document_path.is_empty() or force_dialog:
  save_dialog.popup_centered_ratio(0.65)
 else:
  save_scene(document_path)
func _update_document_identity() -> void:
 if document_dirty==null:return
 var dirty:=doc!=saved_snapshot
 document_dirty.text="●" if dirty else ""
 document_dirty.tooltip_text="Unsaved changes" if dirty else ""
 get_window().title="kriv" if qa_running else "kriv — "+doc.name
func save_scene(path:String,notify:bool=true) -> bool:
 var temp_path=path+".tmp-"+str(OS.get_process_id());var file=FileAccess.open(temp_path,FileAccess.WRITE)
 if file==null:_message("Cannot save file. Choose a writable folder.");return false
 file.store_string(JSON.stringify(doc,"  ",true,true));file.flush();var error=file.get_error();file.close()
 if error!=OK:_message("Cannot finish saving. Check free disk space.");return false
 if DirAccess.rename_absolute(ProjectSettings.globalize_path(temp_path),ProjectSettings.globalize_path(path))!=OK:_message("Cannot replace file. Choose another location.");return false
 if notify:
  document_path=path
  saved_snapshot=doc.duplicate(true)
  _update_document_identity()
  _message("Saved "+path.get_file())
 return true
func open_scene(path:String) -> bool:
 var source:=FileAccess.open(path,FileAccess.READ)
 if source==null:_message("Cannot read this file.");return false
 if source.get_length()>40000000:_message("File exceeds 40 MB");return false
 var next=JSON.parse_string(source.get_as_text())
 if not next is Dictionary:_message("Cannot open file. Choose a valid .kriv scene.");return false
 var error=Model.validate(next)
 if not error.is_empty():_message("Cannot open scene: "+error+". Check the file.");return false
 doc=next;selected="";document_path=path;saved_snapshot=doc.duplicate(true)
 studio.cancel()
 commit()
 plan_fit_needed=mode!="plan"
 studio.fit()
 if not qa_running:
  undo_stack.clear()
  redo_stack.clear()
 _message("Opened %s · %d objects" % [doc.name,doc.objects.size()])
 return true
func _measure(a:Vector2,b:Vector2) -> Dictionary:
 var m=Model.measure(a,b);_clear(guides);_line(Vector3(a.x,0.04,a.y),Vector3(b.x,0.04,b.y),Color("#f6c576"),0.014)
 measure_label.text="%.3f m    ΔX %.2f / ΔZ %.2f m    %.1f°" % [m.distance,m.dx,m.dz,m.angle];_message(measure_label.text);return m
func _add_partition(a:Vector2,b:Vector2,door:bool=true) -> bool:
 var w={"a":[a.x,a.y],"b":[b.x,b.y]}
 if door and a.distance_to(b)>1.2:w["door"]={"offset":a.distance_to(b)*0.5,"width":0.9,"height":2.05}
 var next:Dictionary=doc.duplicate(true);next.room.partitions.append(w);var error=Model.validate_room(next.room)
 if not error.is_empty():_message(error);return false
 doc=next;commit();_message("Partition added · 0.90 m opening" if w.has("door") else "Solid partition added");return true
func _check_passage() -> Dictionary:
 var result=Model.passage(doc,0.8);_clear(guides);last_passage=result.cells
 if mode=="plan":
  studio.plan.passage=result.cells
  studio.plan.queue_redraw()
  var text:="80 cm passage: %d / %d free cells connected to entrance" % [result.cells.size(),result.total]
  _message(text if result.entry else "Entrance blocked or narrower than 80 cm.")
  return result
 for p in result.cells:
  var tile=MeshInstance3D.new();var mesh=PlaneMesh.new();mesh.size=Vector2(0.13,0.13);tile.mesh=mesh;var mat=StandardMaterial3D.new();mat.albedo_color=Color("#64a99c");mat.shading_mode=BaseMaterial3D.SHADING_MODE_UNSHADED;tile.material_override=mat;tile.position=Vector3(p.x,0.025,p.y);tile.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF;guides.add_child(tile)
 var text="Entrance blocked or narrower than 80 cm"
 if result.entry:text="80 cm passage: %d / %d free cells connected to entrance" % [result.cells.size(),result.total]
 measure_label.text=text;_message(text);return result
func _remember_a() -> void:
 doc["reference"]=doc.objects.duplicate(true);commit();_message("Layout A stored")
func _draw_comparison() -> void:
 if not doc.has("reference"):_message("Store layout A first");return
 var changed:Array=[]
 for old in doc.reference:
  var cs=Model.corners(old)
  for i in 4:_line(Vector3(cs[i].x,0.045,cs[i].y),Vector3(cs[(i+1)%4].x,0.045,cs[(i+1)%4].y),Color("#c77c57"),0.008)
  var now=_object(old.id)
  if not now.is_empty():
   var distance=Vector2(now.x,now.z).distance_to(Vector2(old.x,old.z))
   if distance>0.001 or not is_equal_approx(float(now.w),float(old.w)) or not is_equal_approx(float(now.angle),float(old.angle)):
    changed.append("%s: %.2f m · %.2f×%.2f → %.2f×%.2f" % [now.name,distance,old.w,old.d,now.w,now.d])
 comparison_label.text="; ".join(changed) if not changed.is_empty() else "Layout A: dimensions and positions match"
func _tone(frequency:float) -> void:
 if not sound_enabled:return
 var stream=AudioStreamWAV.new();stream.format=AudioStreamWAV.FORMAT_16_BITS;stream.mix_rate=22050;var bytes=PackedByteArray();bytes.resize(3308)
 for i in 1654:
  var t=float(i)/22050;var sample=sin(TAU*frequency*t)*exp(-t*48)*0.08;bytes.encode_s16(i*2,int(sample*32767))
 stream.data=bytes;audio_player.stream=stream;audio_player.play()
func _interact() -> void:
 var o=_object()
 if o.get("kind","")=="lamp":o["on"]=not o.get("on",false);commit();_message("Light on" if o.on else "Light off")
func _paint_color() -> String:return "#"+(ui.find_child("PaletteColor",true,false) as ColorPickerButton).color.to_html(false)
func _message(text:String) -> void:
 if status!=null:status.text=text
 else:print(text)

func _style(color:Color,border:Color=Color.TRANSPARENT,radius:int=0) -> StyleBoxFlat:
 var style=StyleBoxFlat.new();style.bg_color=color;style.border_color=border;style.set_border_width_all(1 if border.a>0 else 0);style.set_corner_radius_all(radius);style.content_margin_left=8;style.content_margin_right=8;style.content_margin_top=5;style.content_margin_bottom=5;return style
func _button(text:String,callback:Callable,parent:Node,toggle:bool=false) -> Button:
 var button=Button.new();button.text=text;button.toggle_mode=toggle;button.focus_mode=Control.FOCUS_ALL;button.custom_minimum_size.y=29;button.size_flags_vertical=Control.SIZE_SHRINK_CENTER;button.pressed.connect(callback);parent.add_child(button);return button
func _label(text:String,parent:Node,size:int=16,color:Color=Color("#dedee2")) -> Label:
 var label=Label.new();label.text=text;label.add_theme_font_size_override("font_size",size);label.add_theme_color_override("font_color",color);parent.add_child(label);return label
func _spin(parent:Node,key:String,value:float,minimum:float=-50,maximum:float=50,step:float=0.01) -> SpinBox:
 var spin=SpinBox.new();spin.min_value=minimum;spin.max_value=maximum;spin.step=step;spin.value=value;spin.custom_minimum_size=Vector2(72,24);spin.size_flags_vertical=Control.SIZE_SHRINK_CENTER;spin.get_line_edit().alignment=HORIZONTAL_ALIGNMENT_CENTER;
 var face=_style(Color("#515358"),Color("#34363b"),4);face.corner_radius_top_right=0;face.corner_radius_bottom_right=0;face.content_margin_top=2;face.content_margin_bottom=2;spin.get_line_edit().add_theme_stylebox_override("normal",face);spin.size_flags_horizontal=Control.SIZE_EXPAND_FILL;parent.add_child(spin);fields[key]=spin;return spin
func _build_ui() -> void:
 var layer=CanvasLayer.new();add_child(layer);ui=Control.new();ui.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT);ui.mouse_filter=Control.MOUSE_FILTER_IGNORE;layer.add_child(ui)
 var theme=_workshop_theme()
 ui.theme=theme
 var header := PanelContainer.new()
 header.set_anchors_preset(Control.PRESET_TOP_WIDE)
 header.offset_bottom = MENU_HEIGHT
 ui.add_child(header)
 header.add_theme_stylebox_override("panel",_edge_style(Color("#1c2024"), SIDE_BOTTOM))
 var row := HBoxContainer.new()
 row.add_theme_constant_override("separation",9)
 header.add_child(row)
 var mark := TextureRect.new()
 mark.texture=preload("res://assets/branding/kriv.png")
 mark.custom_minimum_size=Vector2(22,22)
 mark.expand_mode=TextureRect.EXPAND_IGNORE_SIZE
 mark.stretch_mode=TextureRect.STRETCH_KEEP_ASPECT_CENTERED
 row.add_child(mark)
 var word := _label("kriv",row,18,Color("#e9e6e0"))
 word.add_theme_color_override("font_color",Color("#e7bf8b"))
 var menu := MenuBar.new()
 menu.flat=true
 row.add_child(menu)
 _make_menu(menu,"File",[
  ["New room",func():studio.set_tool("draw")],
  ["Open…",func():open_dialog.popup_centered_ratio(0.68)],
  ["Save",_save_command],["Save as…",func():_save_command(true)],[],
  ["Import GLB…",func():glb_dialog.popup_centered_ratio(0.68)],
  ["Export Blender scene…",func():export_dialog.popup_centered_ratio(0.68)],[],
  ["Open example room",func():request_document_replacement(_load_example)],
  ["Quit",func():request_document_replacement(get_tree().quit)]
 ])
 _make_menu(menu,"Edit",[["Undo",undo],["Redo",redo],[],["Duplicate",_duplicate_selected],["Delete",_delete_selected]])
 _make_menu(menu,"View",[
  ["Plan",func():_set_workspace_view(0)],["Solid",func():_set_workspace_view(1)],["Rendered",func():_set_workspace_view(2)],
  ["Walk inside",func():set_view("walk")],["Fit",func():studio.fit()],[],
  ["Toggle library",_toggle_library],["Toggle properties",_toggle_properties]
 ])
 _make_menu(menu,"Help",[["Keyboard and controls",_show_controls]])
 var gap := Control.new()
 gap.size_flags_horizontal=Control.SIZE_EXPAND_FILL
 row.add_child(gap)
 title_label=_label(doc.name,row,12,Color("#bfc4c8"))
 title_label.text_overrun_behavior=TextServer.OVERRUN_TRIM_ELLIPSIS
 title_label.custom_minimum_size.x=146
 title_label.horizontal_alignment=HORIZONTAL_ALIGNMENT_RIGHT
 document_dirty=_label("",row,11,Color("#ebb993"))

 outliner=PanelContainer.new()
 outliner.set_anchors_preset(Control.PRESET_LEFT_WIDE)
 outliner.offset_top=MENU_HEIGHT
 outliner.offset_right=196
 outliner.offset_bottom=-STATUS_HEIGHT
 ui.add_child(outliner)
 outliner.add_theme_stylebox_override("panel",_edge_style(Color("#22272b"),SIDE_RIGHT))
 var scene_rows:=VBoxContainer.new()
 scene_rows.add_theme_constant_override("separation",7)
 outliner.add_child(scene_rows)
 _label("Scene",scene_rows,15,Color("#dedfdc"))
 object_list=Tree.new()
 object_list.hide_root=true
 object_list.size_flags_vertical=Control.SIZE_EXPAND_FILL
 scene_rows.add_child(object_list)
 object_list.item_selected.connect(_select_scene_row)
 object_list.item_activated.connect(_show_properties)

 catalog_panel=PanelContainer.new()
 catalog_panel.set_anchors_preset(Control.PRESET_BOTTOM_WIDE)
 catalog_panel.offset_left=196
 catalog_panel.offset_right=-INSPECTOR_WIDTH
 catalog_panel.offset_top=-STATUS_HEIGHT-LIBRARY_HEIGHT
 catalog_panel.offset_bottom=-STATUS_HEIGHT
 ui.add_child(catalog_panel)
 catalog_panel.add_theme_stylebox_override("panel",_edge_style(Color("#262b30"),SIDE_TOP))
 var catalog:=VBoxContainer.new()
 catalog.add_theme_constant_override("separation",3)
 catalog_panel.add_child(catalog)
 var library_header:=HBoxContainer.new()
 library_header.add_theme_constant_override("separation",10)
 catalog.add_child(library_header)
 _label("Furniture library",library_header,14,Color("#e3e3de"))
 catalog_search=LineEdit.new()
 catalog_search.placeholder_text="Search"
 catalog_search.custom_minimum_size.x=148
 catalog_search.clear_button_enabled=true
 library_header.add_child(catalog_search)
 catalog_scroll=ScrollContainer.new()
 catalog_scroll.horizontal_scroll_mode=ScrollContainer.SCROLL_MODE_AUTO
 catalog_scroll.vertical_scroll_mode=ScrollContainer.SCROLL_MODE_DISABLED
 catalog_scroll.size_flags_vertical=Control.SIZE_EXPAND_FILL
 catalog.add_child(catalog_scroll)
 var inventory:=HBoxContainer.new()
 inventory.add_theme_constant_override("separation",3)
 catalog_scroll.add_child(inventory)
 for c in Model.CATALOG:
  var kind:String=c.kind
  var button=_button(c.name,func():_add_item(kind),inventory)
  button.theme_type_variation="ToolbarButton"
  button.icon_alignment=HORIZONTAL_ALIGNMENT_CENTER
  button.vertical_icon_alignment=VERTICAL_ALIGNMENT_TOP
  button.custom_minimum_size=Vector2(88,57)
  button.size_flags_vertical=Control.SIZE_SHRINK_BEGIN
  button.add_theme_font_size_override("font_size",11)
  button.tooltip_text="%s · %.2f × %.2f m" % [c.name,c.w,c.d]
  catalog_buttons[kind]=button
  button.set_drag_forwarding(func(_point:Vector2):return _catalog_begin(kind),Callable(),Callable())
  button.icon=load("res://assets/icons/"+kind+".svg")
  button.expand_icon=true
  button.add_theme_constant_override("icon_max_width",31)
 catalog_search.text_changed.connect(func(query:String):
  for item in Model.CATALOG:
   catalog_buttons[item.kind].visible=query.strip_edges().is_empty() or item.name.to_lower().contains(query.strip_edges().to_lower())
 )

 room_inspector=PanelContainer.new()
 room_inspector.set_anchors_preset(Control.PRESET_RIGHT_WIDE)
 room_inspector.offset_left=-INSPECTOR_WIDTH
 room_inspector.offset_top=MENU_HEIGHT
 room_inspector.offset_bottom=-STATUS_HEIGHT
 ui.add_child(room_inspector)
 room_inspector.add_theme_stylebox_override("panel",_edge_style(Color("#24292e"),SIDE_LEFT))
 var inset=MarginContainer.new();inset.add_theme_constant_override("margin_left",11);inset.add_theme_constant_override("margin_right",11);inset.add_theme_constant_override("margin_top",12);inset.add_theme_constant_override("margin_bottom",10);room_inspector.add_child(inset)
 var scroll=ScrollContainer.new();scroll.horizontal_scroll_mode=ScrollContainer.SCROLL_MODE_DISABLED;inset.add_child(scroll)
 var rail=VBoxContainer.new();rail.size_flags_horizontal=Control.SIZE_EXPAND_FILL;scroll.add_child(rail)
 var room_rows=VBoxContainer.new();room_rows.add_theme_constant_override("separation",11);rail.add_child(room_rows);studio.build(room_rows)
 inspector=PanelContainer.new();rail.add_child(inspector)
 var detail=VBoxContainer.new();detail.add_theme_constant_override("separation",8);inspector.add_child(detail)
 var selected_row=HBoxContainer.new();detail.add_child(selected_row);inspector_name=_label("Object",selected_row,17);inspector_name.size_flags_horizontal=Control.SIZE_EXPAND_FILL;_button("×",func():select(""),selected_row)
 _label("Position (m)",detail,11,Color("#a9a9b0"));var position_row=HBoxContainer.new();detail.add_child(position_row)
 for key in ["x","y","z"]:
  var field=_spin(position_row,key,0,0 if key=="y" else -50,6 if key=="y" else 50);field.prefix=key.to_upper()
 _label("Dimensions (m)",detail,11,Color("#a9a9b0"));var dimension_row=HBoxContainer.new();detail.add_child(dimension_row)
 for key in ["w","h","d"]:
  var field=_spin(dimension_row,key,1,0.01,30);field.prefix=key
 var angle_row=HBoxContainer.new();detail.add_child(angle_row);_label("Angle °",angle_row,12);_spin(angle_row,"angle",0,-36000,36000,1);_button("+15°",func():_rotate_selected(15),angle_row)
 _button("Apply transform",_apply_fields,detail)
 validation_label=_label("",detail,12);validation_label.autowrap_mode=TextServer.AUTOWRAP_WORD_SMART;validation_label.custom_minimum_size.x=236
 var gap_row=HBoxContainer.new();detail.add_child(gap_row)
 gap_wall=OptionButton.new();gap_wall.custom_minimum_size=Vector2(100,24);gap_wall.tooltip_text="Wall for perpendicular clearance";gap_row.add_child(gap_wall);gap_wall.item_selected.connect(func(_index:int):_update_inspector())
 gap_value=SpinBox.new();gap_value.min_value=0;gap_value.max_value=50;gap_value.step=0.01;gap_value.suffix="m";gap_value.custom_minimum_size=Vector2(110,24);gap_value.size_flags_horizontal=Control.SIZE_EXPAND_FILL;gap_value.get_line_edit().alignment=HORIZONTAL_ALIGNMENT_CENTER;gap_value.tooltip_text="Gap from the object footprint to the inner wall face";gap_row.add_child(gap_value);gap_value.value_changed.connect(_set_wall_gap)
 offset_label=_label("",detail,12,Color("#b8b8c0"));offset_label.autowrap_mode=TextServer.AUTOWRAP_WORD_SMART
 var item_actions=HBoxContainer.new();detail.add_child(item_actions);_button("Duplicate",_duplicate_selected,item_actions);_button("Delete",_delete_selected,item_actions);var light_action=_button("Light",_interact,item_actions);light_action.name="LightAction"
 lamp_controls=HBoxContainer.new()
 detail.add_child(lamp_controls)
 _label("Brightness",lamp_controls,13,Color("#bdb2c1"))
 lamp_brightness=SpinBox.new()
 lamp_brightness.min_value=0;lamp_brightness.max_value=200;lamp_brightness.step=5;lamp_brightness.suffix=" %"
 lamp_brightness.size_flags_horizontal=Control.SIZE_EXPAND_FILL
 lamp_controls.add_child(lamp_brightness)
 lamp_brightness.value_changed.connect(func(value:float):
  var lamp:=_object()
  if not lamp.is_empty() and lamp.kind=="lamp":
   lamp["brightness"]=value/100
   commit()
 )
 var material_row=HBoxContainer.new();detail.add_child(material_row);_label("Material",material_row,12);var item_color=ColorPickerButton.new();item_color.name="SelectionColor";item_color.custom_minimum_size=Vector2(44,28);material_row.add_child(item_color);item_color.color_changed.connect(func(color:Color):var o=_object();if not o.is_empty():o.color="#"+color.to_html(false);o["override"]=true;commit())
 comparison_label=_label("",detail,12,Color("#c7b7a1"));comparison_label.autowrap_mode=TextServer.AUTOWRAP_WORD_SMART;comparison_label.custom_minimum_size.x=236
 view_strip=PanelContainer.new()
 view_strip.set_anchors_preset(Control.PRESET_TOP_WIDE)
 view_strip.offset_left=196
 view_strip.offset_right=-INSPECTOR_WIDTH
 view_strip.offset_top=MENU_HEIGHT
 view_strip.offset_bottom=MENU_HEIGHT+TOOL_HEIGHT
 ui.add_child(view_strip)
 view_strip.add_theme_stylebox_override("panel",_edge_style(Color("#292f35"),SIDE_BOTTOM))
 footer=HBoxContainer.new()
 footer.add_theme_constant_override("separation",6)
 view_strip.add_child(footer)
 plan_controls=HBoxContainer.new()
 footer.add_child(plan_controls)
 studio.build_tools(plan_controls)
 inside_controls=HBoxContainer.new()
 footer.add_child(inside_controls)
 var tool_group=ButtonGroup.new()
 for pair in [["grab","Move"],["paint","Paint"]]:
  var t:String=pair[0]
  var tool_button=_button(pair[1],func():tool=t;measure_points.clear();_selection_outline(),inside_controls,true)
  tool_button.theme_type_variation="ToolbarButton"
  tool_button.button_group=tool_group
  tool_button.button_pressed=t==tool
 var palette=ColorPickerButton.new()
 palette.name="PaletteColor"
 palette.custom_minimum_size=Vector2(20,20)
 palette.color=Color("#b3b7ab")
 inside_controls.add_child(palette)
 cut_button=_button("Cutaway",func():cutaway=not cutaway,inside_controls,true)
 cut_button.theme_type_variation="ToolbarButton"
 cut_button.button_pressed=true
 var space=Control.new()
 space.size_flags_horizontal=Control.SIZE_EXPAND_FILL
 footer.add_child(space)
 view_tabs=TabBar.new()
 view_tabs.custom_minimum_size.x=207
 view_tabs.clip_tabs=false
 view_tabs.add_tab("Plan")
 view_tabs.add_tab("Solid")
 view_tabs.add_tab("Rendered")
 view_tabs.tab_changed.connect(_set_workspace_view)
 footer.add_child(view_tabs)
 var status_strip=PanelContainer.new();status_strip.set_anchors_preset(Control.PRESET_BOTTOM_WIDE);status_strip.offset_top=-STATUS_HEIGHT;ui.add_child(status_strip)
 status_strip.add_theme_stylebox_override("panel",_edge_style(Color("#1d2226"),SIDE_TOP))
 var status_margin=MarginContainer.new();status_margin.add_theme_constant_override("margin_left",12);status_margin.add_theme_constant_override("margin_right",12);status_strip.add_child(status_margin)
 var bottom=HBoxContainer.new();status_margin.add_child(bottom)
 library_button=_button("Library",_toggle_library,bottom,true)
 library_button.theme_type_variation="ToolbarButton"
 library_button.custom_minimum_size.y=20
 library_button.button_pressed=true
 var properties_button=_button("Properties",_toggle_properties,bottom)
 properties_button.theme_type_variation="ToolbarButton"
 properties_button.custom_minimum_size.y=20
 var checks=MenuButton.new()
 checks.text="Checks"
 bottom.add_child(checks)
 var commands=checks.get_popup()
 _fill_menu(commands,[
  ["Passage (80 cm)",_check_passage],["First door sweep",_check_door],[],
  ["Numeric room editor…",_show_room],["Windows…",_show_windows],[],
  ["Store layout",_remember_a],["Show or hide comparison",_toggle_comparison],["Sound on/off",func():sound_enabled=not sound_enabled]
 ])
 status=_label("",bottom,12,Color("#e0d2dc"));status.size_flags_horizontal=Control.SIZE_EXPAND_FILL;status.text_overrun_behavior=TextServer.OVERRUN_TRIM_ELLIPSIS;status.clip_text=true
 snap_check=CheckBox.new();snap_check.text="Snap";snap_check.button_pressed=true;bottom.add_child(snap_check);snap_check.toggled.connect(func(on:bool):snapping=on;studio.plan.snap_enabled=on)
 collisions_check=CheckBox.new();collisions_check.text="Collision";collisions_check.button_pressed=true;bottom.add_child(collisions_check);collisions_check.toggled.connect(func(on:bool):block_collisions=on)
 measure_label=_label("",ui,12,Color("#c4c4cc"));measure_label.hide()
 save_dialog=_file_dialog(FileDialog.FILE_MODE_SAVE_FILE,"Save room",PackedStringArray(["*.kriv ; kriv room"]));save_dialog.current_file="room.kriv";save_dialog.file_selected.connect(_save_path_selected);save_dialog.canceled.connect(func():replace_after_save=Callable())
 open_dialog=_file_dialog(FileDialog.FILE_MODE_OPEN_FILE,"Open room",PackedStringArray(["*.kriv,*.json ; kriv room"]));open_dialog.file_selected.connect(_open_path_selected)
 glb_dialog=_file_dialog(FileDialog.FILE_MODE_OPEN_FILE,"Import GLB",PackedStringArray(["*.glb ; GLB 2.0"]));glb_dialog.file_selected.connect(_prepare_import)
 _build_room_dialog();_build_import_dialog();_build_window_dialog();_build_change_dialog()
 export_dialog=_file_dialog(FileDialog.FILE_MODE_SAVE_FILE,"Export for Blender",PackedStringArray(["*.glb ; glTF binary"]))
 export_dialog.current_file="room.glb"
 export_dialog.file_selected.connect(_export_blender_scene)

func _make_menu(bar: MenuBar, title: String, actions: Array) -> void:
 var popup := PopupMenu.new()
 popup.name = title
 bar.add_child(popup)
 _fill_menu(popup,actions)

func _fill_menu(popup: PopupMenu, actions: Array) -> void:
 for index in actions.size():
  var action: Array = actions[index]
  if action.is_empty():
   popup.add_separator()
  else:
   popup.add_item(action[0],index)
 popup.id_pressed.connect(func(id: int):
  var action: Callable = actions[id][1]
  action.call()
 )

func _toggle_comparison() -> void:
 compare_enabled=not compare_enabled
 _selection_outline()
 if compare_enabled:_draw_comparison()

func _show_properties() -> void:
 properties_requested=true
 if get_viewport().get_visible_rect().size.x<660:
  compact_properties=true
 _layout_scene()

func _toggle_properties() -> void:
 if get_viewport().get_visible_rect().size.x<660:
  compact_properties=not compact_properties
 else:
  properties_requested=not properties_requested
 _layout_scene()

func _toggle_library() -> void:
 if get_viewport().get_visible_rect().size.y<364:
  compact_library=not compact_library
 else:
  library_requested=not library_requested
 _layout_scene()

func _edge_style(color: Color, edge: Side) -> StyleBoxFlat:
 var box := _style(color,Color.TRANSPARENT)
 box.border_color=Color("#3b4349")
 box.set_border_width(edge,1)
 box.content_margin_left=8
 box.content_margin_right=8
 box.content_margin_top=2
 box.content_margin_bottom=2
 return box

func _select_scene_row() -> void:
 var row:=object_list.get_selected()
 if row==null:return
 select(str(row.get_metadata(0)))
 _show_properties()

func _sync_dpi() -> void:
 var platform_scale := maxf(1.0, DisplayServer.screen_get_scale(DisplayServer.SCREEN_OF_MAIN_WINDOW))
 var window := get_window()
 window.content_scale_mode=Window.CONTENT_SCALE_MODE_CANVAS_ITEMS
 window.content_scale_size=Vector2i.ZERO
 window.content_scale_factor=scale_override if scale_override>0 else platform_scale
 if scene_container!=null:_layout_scene.call_deferred()

func _show_controls() -> void:
 var dialog=AcceptDialog.new();dialog.title="Controls";dialog.dialog_text="Plan: click corners to draw a room, or click a wall to edit its length. Shift draws square edges. Scroll zooms at the pointer and right-drag pans.\nAdd: drag from the furniture catalog into the room, or click a catalog item. Move: drag a furniture object. Right-drag: orbit or look. Wheel: zoom.\nNavigation gizmo: click an axis for an orthographic view; drag to orbit. I: isometric view. Y is vertical.\nWhile holding an object, wheel, Z/X or Q/E rotates by 15°. Alt enables free placement and 1° rotation.\nKeys 1–3 switch between Plan, Solid and Rendered. F3 switches to walking view. F toggles a selected lamp.\nInside view: WASD moves; Shift walks faster. Escape cancels a move.\nMeasure: click two floor points. Partition: click two endpoints; Shift creates a solid wall.\nMaterial: choose a colour and click a surface.\nUse the inspector for exact metric position, size and angle. Select a wall beside the gap field and enter the clearance in metres.\nCtrl+Z: undo. Ctrl+Shift+Z: redo. Delete: remove selection.\nPassage checks an 80 cm route on a conservative grid. Door sweep checks all intermediate poses.\nGLB: embedded resources, separate roots, explicit metres per unit. All scenes stay local."
 dialog.dialog_text+="\n\nRenderer: %s · %s" % [RenderingServer.get_current_rendering_method(),RenderingServer.get_video_adapter_name()]
 dialog.min_size=Vector2i(720,350);ui.add_child(dialog);dialog.confirmed.connect(dialog.queue_free);dialog.canceled.connect(dialog.queue_free);dialog.popup_centered()

func _file_dialog(file_mode:FileDialog.FileMode,title:String,filters:PackedStringArray) -> FileDialog:
 var dialog=FileDialog.new();dialog.theme=ui.theme;dialog.title=title;dialog.file_mode=file_mode;dialog.access=FileDialog.ACCESS_FILESYSTEM;dialog.filters=filters;dialog.use_native_dialog=not qa_running;dialog.min_size=Vector2i(650,450);ui.add_child(dialog);return dialog
func _update_ui() -> void:
 if title_label==null:return
 title_label.text=doc.name
 title_label.tooltip_text=doc.name
 _update_document_identity()
 object_list.clear()
 object_rows.clear()
 var scene_root:=object_list.create_item()
 room_row=object_list.create_item(scene_root)
 room_row.set_text(0,"Room")
 room_row.set_metadata(0,"")
 var group:=object_list.create_item(scene_root)
 group.set_text(0,"Furniture  %d" % doc.objects.size())
 group.set_selectable(0,false)
 var invalid:int=0
 for o in doc.objects:
  var row:=object_list.create_item(group)
  row.set_text(0,o.name)
  row.set_metadata(0,o.id)
  var icon_path:="res://assets/icons/"+str(o.kind)+".svg"
  if ResourceLoader.exists(icon_path):
   row.set_icon(0,load(icon_path))
   row.set_icon_max_width(0,16)
  object_rows[o.id]=row
  if not Model.issues(doc,o).is_empty():invalid+=1
 measure_label.text="%d overlapping objects" % invalid if invalid>0 else "%.2f m² · height %.2f m" % [Model.area(doc.room.points),doc.room.height]
 _update_inspector()
func _update_inspector() -> void:
 if inspector==null:return
 var o=_object();inspector.visible=not o.is_empty()
 if is_instance_valid(room_row):
  var row: TreeItem=object_rows.get(selected,room_row if room_inspector.visible else null)
  if object_list.get_selected()!=row:
   object_list.set_block_signals(true)
   if row:
    row.select(0)
   else:
    object_list.deselect_all()
   object_list.set_block_signals(false)
 studio.update_selection()
 if o.is_empty():return
 inspector_name.text=o.name
 var light_action=ui.find_child("LightAction",true,false) as Button
 if light_action!=null:
  light_action.visible=o.kind=="lamp"
  light_action.text="Turn off" if o.get("on",false) else "Turn on"
 lamp_controls.visible=o.kind=="lamp"
 lamp_brightness.set_value_no_signal(float(o.get("brightness",1.0))*100)
 var picker=ui.find_child("SelectionColor",true,false) as ColorPickerButton
 if picker!=null:picker.color=Color(o.color)
 for key in fields:fields[key].set_value_no_signal(float(o[key]))
 var errors=Model.issues(doc,o);validation_label.text="Clear" if errors.is_empty() else "Collision: "+", ".join(errors)
 validation_label.add_theme_color_override("font_color",Color("#c8b9d2") if errors.is_empty() else Color("#ec9a73"))
 if gap_wall.item_count!=doc.room.points.size():
  var previous=gap_wall.selected;gap_wall.clear()
  for i in doc.room.points.size():gap_wall.add_item("Wall %d gap" % [i+1])
  gap_wall.select(clampi(previous,0,gap_wall.item_count-1))
 var offsets=Model.offsets(doc,o);gap_value.set_value_no_signal(float(offsets[gap_wall.selected]));var parts:Array=[]
 for i in offsets.size():parts.append("Wall %d: %.2f m" % [i+1,offsets[i]])
 offset_label.text="  ·  ".join(parts)
func _set_wall_gap(value:float) -> void:
 var o=_object();if o.is_empty():return
 var result=Model.with_wall_gap(doc,o,gap_wall.selected,value)
 if not result.error.is_empty():_message(result.error);_tone(110);_update_inspector();return
 if _apply_object(result.object):_message("Wall %d gap: %.2f m" % [gap_wall.selected+1,value])
func _apply_fields() -> void:
 var o=_object().duplicate(true);if o.is_empty():return
 for key in fields:o[key]=fields[key].value
 _apply_object(o)
func _add_item(kind:String) -> Dictionary:
 var o=Model.find_space(doc,Model.make_object(kind))
 if o.is_empty():_message("No free space. Change the room or object dimensions.");return {}
 doc.objects.append(o);selected=o.id;commit();_tone(520);_message("Added: "+o.name);return o
func _delete_selected() -> void:
 if selected.is_empty():return
 for i in doc.objects.size():
  if doc.objects[i].id==selected:doc.objects.remove_at(i);selected="";commit();_tone(160);return
func _duplicate_selected() -> void:
 var o=_object().duplicate(true);if o.is_empty():return
 o.id=Model.uid();o.name+=" · copy";o=Model.find_space(doc,o)
 if o.is_empty():_message("No free space for a duplicate");return
 doc.objects.append(o);selected=o.id;commit()
func _build_room_dialog() -> void:
 room_dialog=ConfirmationDialog.new();room_dialog.theme=ui.theme;room_dialog.title="Room geometry · metres";room_dialog.size=Vector2i(650,780);room_dialog.ok_button_text="Create empty room";ui.add_child(room_dialog)
 var rows=VBoxContainer.new();room_dialog.add_child(rows)
 var grid_rows=GridContainer.new();grid_rows.columns=2;rows.add_child(grid_rows)
 for spec in [["width","Width",7,2,25],["depth","Depth",5.8,2,25],["height","Height",2.8,2,6],["door_wall","Door wall (starting at 1)",3,1,24],["door_offset","Door centre from wall start",2,0.3,25],["door_width","Door width",0.95,0.5,3]]:
  _label(spec[1],grid_rows,14);var spin=SpinBox.new();spin.min_value=spec[3];spin.max_value=spec[4];spin.step=1 if spec[0]=="door_wall" else 0.01;spin.value=spec[2];grid_rows.add_child(spin);room_fields[spec[0]]=spin
 _label("Custom outline: [[x,z],...] — leave blank for a rectangle",rows,14);polygon_input=TextEdit.new();polygon_input.custom_minimum_size=Vector2(590,65);rows.add_child(polygon_input)
 _label("Partitions: endpoints and optional door",rows,14);partitions_input=TextEdit.new();partitions_input.custom_minimum_size=Vector2(590,48);partitions_input.text="[]";rows.add_child(partitions_input)
 wall_edit=OptionButton.new();rows.add_child(wall_edit);wall_edit.item_selected.connect(func(_index:int):_refresh_wall_editor())
 var endpoints=GridContainer.new();endpoints.columns=4;rows.add_child(endpoints)
 for pair in [["x1","Start X"],["z1","Start Z"],["x2","End X"],["z2","End Z"]]:
  _label(pair[1],endpoints,12);var field=SpinBox.new();field.min_value=-100;field.max_value=100;field.step=0.01;field.custom_minimum_size=Vector2(110,24);endpoints.add_child(field);wall_fields[pair[0]]=field;field.value_changed.connect(func(_value:float):_wall_coordinates_changed())
 var polar=HBoxContainer.new();rows.add_child(polar)
 for pair in [["length","Length (m)",0.1,100],["angle","Angle °",-360,360]]:
  _label(pair[1],polar,12);var field=SpinBox.new();field.min_value=pair[2];field.max_value=pair[3];field.step=0.01;field.custom_minimum_size=Vector2(120,24);polar.add_child(field);wall_fields[pair[0]]=field;field.value_changed.connect(func(_value:float):_wall_polar_changed())
 room_area=_label("",rows,13);room_area.tooltip_text="Area inside the outline at wall centre lines; wall thickness and partitions are not deducted."
 polygon_input.text_changed.connect(_refresh_wall_editor)
 for key in ["width","depth"]:room_fields[key].value_changed.connect(func(_value:float):_resize_outline())
 var apply=room_dialog.add_button("Apply geometry",false,"apply");apply.tooltip_text="Keep furniture and openings; reject geometry that intersects them";room_dialog.custom_action.connect(func(action:String):if action=="apply" and _update_room_geometry():room_dialog.hide())
 _label("Apply geometry keeps furniture. Create empty room clears it. Undo restores either change.",rows,12,Color("#b6b6bd"));room_dialog.confirmed.connect(_create_room)
func _show_room() -> void:
 var b=Model.bounds(doc.room.points);room_fields.width.set_value_no_signal(b.size.x);room_fields.depth.set_value_no_signal(b.size.y);room_fields.height.value=doc.room.height
 if not doc.room.doors.is_empty():
  var door:Dictionary=doc.room.doors[0];room_fields.door_wall.value=int(door.wall)+1;room_fields.door_offset.value=door.offset;room_fields.door_width.value=door.width
 polygon_input.text=JSON.stringify(doc.room.points);partitions_input.text=JSON.stringify(doc.room.partitions);_refresh_wall_editor();room_dialog.popup_centered()
func _refresh_wall_editor() -> void:
 var points=JSON.parse_string(polygon_input.text)
 if not points is Array or points.size()<3:return
 if wall_edit.item_count!=points.size():
  var selected_wall=wall_edit.selected;wall_edit.clear()
  for i in points.size():wall_edit.add_item("Wall %d" % [i+1])
  wall_edit.select(clampi(selected_wall,0,points.size()-1))
 var i=wall_edit.selected;var a=Model.v(points[i]);var b=Model.v(points[(i+1)%points.size()])
 for pair in [["x1",a.x],["z1",a.y],["x2",b.x],["z2",b.y],["length",a.distance_to(b)],["angle",rad_to_deg((b-a).angle())]]:wall_fields[pair[0]].set_value_no_signal(pair[1])
 var bounds=Model.bounds(points);room_fields.width.set_value_no_signal(bounds.size.x);room_fields.depth.set_value_no_signal(bounds.size.y);room_area.text="Outline area: %.2f m²" % Model.area(points)
func _wall_coordinates_changed() -> void:
 var points=JSON.parse_string(polygon_input.text)
 if not points is Array or wall_edit.selected<0:return
 var i=wall_edit.selected;points[i]=[wall_fields.x1.value,wall_fields.z1.value];points[(i+1)%points.size()]=[wall_fields.x2.value,wall_fields.z2.value];polygon_input.text=JSON.stringify(points);_refresh_wall_editor()
func _wall_polar_changed() -> void:
 var points=JSON.parse_string(polygon_input.text)
 if not points is Array or wall_edit.selected<0:return
 var i=wall_edit.selected;var a=Model.v(points[i]);var b=a+Vector2.RIGHT.rotated(deg_to_rad(wall_fields.angle.value))*wall_fields.length.value;points[(i+1)%points.size()]=[b.x,b.y];polygon_input.text=JSON.stringify(points);_refresh_wall_editor()
func _resize_outline() -> void:
 var points=JSON.parse_string(polygon_input.text)
 if not points is Array or points.size()<3:return
 var bounds=Model.bounds(points)
 if bounds.size.x<0.001 or bounds.size.y<0.001:return
 for i in points.size():points[i]=[bounds.position.x+(float(points[i][0])-bounds.position.x)*room_fields.width.value/bounds.size.x,bounds.position.y+(float(points[i][1])-bounds.position.y)*room_fields.depth.value/bounds.size.y]
 polygon_input.text=JSON.stringify(points);_refresh_wall_editor()
func _update_room_geometry() -> bool:
 var points=JSON.parse_string(polygon_input.text);var parts=JSON.parse_string(partitions_input.text)
 if not points is Array or not parts is Array:_message("Invalid outline or partitions. Use coordinate arrays.");return false
 var next=doc.duplicate(true);next.room.points=points;next.room.partitions=parts;next.room.height=room_fields.height.value
 if not next.room.doors.is_empty():
  next.room.doors[0].wall=int(room_fields.door_wall.value)-1;next.room.doors[0].offset=room_fields.door_offset.value;next.room.doors[0].width=room_fields.door_width.value
 var error=Model.validate(next)
 if not error.is_empty():_message(error);return false
 for o in next.objects:
  var issues=Model.issues(next,o)
  for issue in ["Outside the room","Wall or opening","Floor or ceiling"]:
   if issues.has(issue):_message("Geometry intersects "+o.name+". Move the object first.");return false
 doc=next;commit();_message("Room geometry updated");return true
func create_room(width:float,depth:float,height:float,points:Array=[],partitions:Array=[]) -> bool:
 var room:Dictionary=doc.room.duplicate(true)
 room.points=points if not points.is_empty() else [[-width*0.5,-depth*0.5],[width*0.5,-depth*0.5],[width*0.5,depth*0.5],[-width*0.5,depth*0.5]]
 room.height=height;room.partitions=partitions;room.windows=[]
 room.doors=[{"wall":int(room_fields.door_wall.value)-1,"offset":room_fields.door_offset.value,"width":room_fields.door_width.value,"height":2.05}]
 var error=Model.validate_room(room)
 if not error.is_empty():_message(error);return false
 doc={"version":1,"units":"m","name":"My room","room":room,"objects":[],"assets":{}};document_path="";selected="";var centre=Model.bounds(room.points).get_center();focus=Vector3(centre.x,0.8,centre.y);orbit_radius=maxf(width,depth)*1.7;commit();return true
func _create_room() -> void:
 var points:Array=[];var parts:Array=[]
 if not polygon_input.text.strip_edges().is_empty():
  var parsed=JSON.parse_string(polygon_input.text)
  if not parsed is Array:_message("Outline must be a JSON array of [x,z]");return
  points=parsed
 var parsed_parts=JSON.parse_string(partitions_input.text)
 if not parsed_parts is Array:_message("Partitions must be a JSON array");return
 parts=parsed_parts
 request_document_replacement(create_room.bind(room_fields.width.value,room_fields.depth.value,room_fields.height.value,points,parts))
func _build_import_dialog() -> void:
 import_dialog=ConfirmationDialog.new();import_dialog.theme=ui.theme;import_dialog.title="Import GLB";import_dialog.size=Vector2i(580,250);import_dialog.ok_button_text="Import";ui.add_child(import_dialog)
 var rows=VBoxContainer.new();import_dialog.add_child(rows);_label("Metres per unit: 1 = m; 0.01 = cm; 0.001 = mm",rows,15)
 import_scale=SpinBox.new();import_scale.min_value=0.001;import_scale.max_value=1000;import_scale.step=0.001;import_scale.value=1;rows.add_child(import_scale)
 import_scene=CheckBox.new();import_scene.text="Full scene: retain positions and import krivRoom metadata";rows.add_child(import_scene)
 _label("Separate mesh roots become separate objects.",rows,13);import_dialog.confirmed.connect(func():_do_import())
func _parse_glb(bytes:PackedByteArray) -> Dictionary:
 if bytes.size()<20 or bytes.size()>20000000:return {}
 if bytes.decode_u32(0)!=0x46546c67 or bytes.decode_u32(4)!=2 or bytes.decode_u32(8)!=bytes.size():return {}
 var length=bytes.decode_u32(12)
 if length>bytes.size()-20:return {}
 var json=JSON.parse_string(bytes.slice(20,20+length).get_string_from_utf8())
 if not json is Dictionary:return {}
 for key in ["images","buffers"]:
  for resource in json.get(key,[]):
   if resource.has("uri") and not str(resource.uri).begins_with("data:"):return {}
 return json
func _prepare_import(path:String) -> bool:
 pending_glb=FileAccess.get_file_as_bytes(path);pending_json=_parse_glb(pending_glb)
 if pending_json.is_empty():_message("Cannot import GLB. Choose an embedded GLB 2.0 file up to 20 MB.");return false
 var state=GLTFState.new();var loader=GLTFDocument.new()
 if loader.append_from_buffer(pending_glb,"",state)!=OK:_message("Cannot read GLB. Export the model again as GLB 2.0.");return false
 var scene=loader.generate_scene(state);pending_roots.clear()
 if scene==null:_message("Cannot create GLB scene. Re-export the model.");return false
 var roots:Array=scene.get_children()
 for i in roots.size():
  var node=roots[i]
  if not node is Node3D:continue
  var wrapper=Node3D.new();var copy=node.duplicate() as Node3D;wrapper.add_child(copy);var aabb=Furniture.bounds(wrapper);wrapper.free()
  if aabb.size.x<=0 or aabb.size.y<=0 or aabb.size.z<=0:continue
  pending_roots.append({"node":i,"name":str(node.name),"w":aabb.size.x,"d":aabb.size.z,"h":aabb.size.y,"x":aabb.get_center().x,"z":aabb.get_center().z,"y":aabb.position.y})
 scene.free()
 if pending_roots.is_empty():_message("No mesh objects found. Export separate mesh roots.");return false
 import_dialog.popup_centered();return true
func _do_import() -> bool:
 var scale=import_scale.value;var asset=Model.uid();var next:Dictionary=doc.duplicate(true);var scene_mode=import_scene.button_pressed
 if scene_mode:
  var scenes:Array=pending_json.get("scenes",[]);var index=int(pending_json.get("scene",0))
  if index<scenes.size() and scenes[index].get("extras",{}).has("krivRoom"):
   var room:Dictionary=scenes[index].extras.krivRoom.duplicate(true)
   for p in room.points:p[0]*=scale;p[1]*=scale
   room.height*=scale;room.thickness*=scale
   for window in room.get("windows",[]):
    for key in ["offset","width","sill","height"]:window[key]*=scale
   for d in room.doors:
    for key in ["offset","width","height"]:d[key]*=scale
   for w in room.partitions:
    for p in [w.a,w.b]:p[0]*=scale;p[1]*=scale
    if w.has("door"):
     for key in ["offset","width","height"]:w.door[key]*=scale
   var error=Model.validate_room(room)
   if not error.is_empty():_message(error);return false
   next.room=room
 next.assets[asset]=Marshalls.raw_to_base64(pending_glb)
 var added:int=0
 for root in pending_roots:
  var source_scenes:Array=pending_json.get("scenes",[])
  var source_roots:Array=source_scenes[int(pending_json.get("scene",0))].get("nodes",[]) if not source_scenes.is_empty() else []
  if int(root.node)<source_roots.size():
   var json_node:Dictionary=pending_json.get("nodes",[])[int(source_roots[int(root.node)])]
   if json_node.get("extras",{}).get("krivRole","")=="architecture":continue
  var o=Model.make_object("block");o.kind="import";o.name=root.name;o["asset"]=asset;o["node"]=root.node
  for key in ["x","y","z","w","h","d"]:o[key]=float(root[key])*scale
  o.y=maxf(0,float(o.y))
  if not scene_mode:o.y=0.0;o=Model.find_space(next,o)
  if o.is_empty():_message("No free space. Change the scale or room dimensions.");return false
  next.objects.append(o);added+=1
 var error=Model.validate(next)
 if not error.is_empty():_message(error);return false
 if JSON.stringify(next).to_utf8_buffer().size()>40000000:_message("Scene exceeds 40 MB. Remove unused imports or use smaller GLBs.");return false
 doc=next;selected=doc.objects.back().id;commit();import_dialog.hide();_message("Imported %d separate objects · scale %.3f" % [added,scale]);return true

func _build_door_leaf() -> void:
 for wall in Model.walls(doc.room):
  var door:Dictionary=wall.door
  if door.is_empty():continue
  var leaf:=Model.door_leaf(doc.room,int(wall.index),door,float(door.get("angle",0)))
  var body:=solid_box(architecture,Vector3(leaf.w,leaf.h,leaf.d),Vector3(leaf.x,leaf.h*0.5,leaf.z),"#96714b","door",deg_to_rad(float(leaf.angle)),int(wall.index))
  walls.append(body)
  var trim:=Furniture.box(body,Vector3(float(leaf.w)-0.12,float(leaf.h)-0.20,0.010),Vector3(0,0,0.023),"#ac8c5d",1,Vector3.ZERO,0.01)
  trim.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
  Furniture.cylinder(body,0.025,0.025,0.10,Vector3(float(leaf.w)*0.36,0.03,0.075),"#b3a37b",3).rotation.x=PI*0.5
func _check_door() -> Dictionary:
 var result=Model.door_sweep(doc)
 if doc.room.doors.is_empty():_message("No exterior door is defined");return result
 var preview_angle:float=90.0 if result.clear else float(result.hits[0].angle)
 doc.room.doors[0]["angle"]=preview_angle
 commit()
 if result.clear:_message("Door: entire 0–90° sweep clear (conservative check)")
 else:
  var first:Dictionary=result.hits[0]
  if not _object(first.id).is_empty():select(first.id)
  _message("Door touches %s at %.1f°. Closed: %d hits; open: %d hits." % [first.name,first.angle,result.closed.size(),result.open.size()])
 return result

func _require(ok:bool,label:String) -> void:
 if ok:print("PASS ",label)
 else:clean_error_count+=1;push_error("FAIL "+label)
func native_smoke() -> void:
 # Runs through the normal main scene, renderer, physics picking and UI callbacks.
 # Headless mode validates behavior, but never claims a rendered screenshot.
 await get_tree().process_frame
 _require(Model.validate(doc).is_empty(),"document/metres")
 await _navigation_smoke()
 if DisplayServer.get_name()=="headless":await _catalog_logic_smoke()
 else:await _catalog_smoke()
 _require(create_room(6,5,2.7),"create complete room 6x5x2.7")
 _require(ceiling!=null and walls.size()>=6,"floor/ceiling/walls/door lintel exist")
 var sofa=_add_item("sofa");_require(not sofa.is_empty(),"add separate sofa")
 var table=_add_item("table");_require(not table.is_empty(),"add separate table")
 select(sofa.id);var moved=_object().duplicate(true);moved.x=-1.2;moved.z=-0.8
 _require(_apply_object(moved),"move sofa in metres")
 _rotate_selected(15);_require(is_equal_approx(float(_object().angle),15),"rotate sofa 15 degrees")
 set_view("top",true)
 await get_tree().physics_frame
 await get_tree().process_frame
 var original_x=float(_object().x)
 var picked=_window_point(camera.unproject_position(Vector3(float(_object().x),float(_object().y)+0.4,float(_object().z))))
 await _qa_pointer(picked)
 var press=InputEventMouseButton.new();press.device=0;press.button_index=MOUSE_BUTTON_LEFT;press.pressed=true;press.position=picked;press.global_position=picked;_qa_event(press)
 await get_tree().process_frame
 _require(dragging,"native mouse input picks and grabs sofa")
 var motion=InputEventMouseMotion.new();motion.device=0;motion.position=_window_point(camera.unproject_position(Vector3(float(_object().x)+0.24,float(_object().y)+0.4,float(_object().z)+0.08)));motion.global_position=motion.position;motion.relative=Vector2(28,10);motion.button_mask=MOUSE_BUTTON_MASK_LEFT;_qa_event(motion)
 await get_tree().process_frame
 var release=InputEventMouseButton.new();release.device=0;release.button_index=MOUSE_BUTTON_LEFT;release.pressed=false;release.position=motion.position;release.global_position=motion.position;_qa_event(release)
 await get_tree().process_frame
 _require(not dragging and absf(float(_object().x)-original_x)>0.05,"native mouse input moves, snaps and releases sofa")
 var undo_count=undo_stack.size();var after_drag=JSON.stringify(_object());undo();_require(is_equal_approx(float(_object().x),original_x) and undo_stack.size()==undo_count-1,"one undo restores complete mouse drag");redo();_require(JSON.stringify(_object())==after_drag,"redo restores complete mouse drag")
 await get_tree().physics_frame
 var cancelled_doc=JSON.stringify(doc);picked=_window_point(camera.unproject_position(Vector3(float(_object().x),float(_object().y)+0.4,float(_object().z))))
 await _qa_pointer(picked)
 press.position=picked;press.global_position=picked;_qa_event(press);await get_tree().process_frame
 motion.position=picked+Vector2(35,-12);motion.global_position=motion.position;_qa_event(motion);await get_tree().process_frame
 _require(dragging and guides.get_child_count()>=6,"held furniture has footprint and support point before release")
 var escape=InputEventKey.new();escape.device=0;escape.keycode=KEY_ESCAPE;escape.pressed=true;_qa_event(escape);await get_tree().process_frame
 _require(not dragging and JSON.stringify(doc)==cancelled_doc,"Escape cancels unfinished mouse grab without changing scene")
 release.position=motion.position;release.global_position=release.position;_qa_event(release)
 var bad=_object().duplicate(true);bad.x=2.95
 _require(not _apply_object(bad),"wall collision is rejected")
 cutaway=true
 _require(not _apply_object(bad),"visually hidden wall still collides")
 select(table.id);var moved_table=_object().duplicate(true);moved_table.x=1.2;moved_table.z=0
 _require(_apply_object(moved_table),"place table")
 _remember_a();moved_table=_object().duplicate(true);moved_table.w=1.5;_require(_apply_object(moved_table),"resize table 1.2 to 1.5")
 compare_enabled=true;_draw_comparison();_require(doc.reference.size()==2,"comparison A retained")
 var m=_measure(Vector2.ZERO,Vector2(1,0));_require(is_equal_approx(float(m.distance),1),"ruler exactly 1 metre")
 var passage=_check_passage();_require(passage.entry and passage.cells.size()>0,"80cm passage from door")
 var lamp=_add_item("lamp");select(lamp.id);var supported=lamp.duplicate(true);supported.x=1.2;supported.z=0;supported.y=0.42
 _require(_apply_object(supported),"place lamp on table at Y .42")
 undo();_require(is_zero_approx(float(_object().y)),"undo surface placement")
 redo();_require(is_equal_approx(float(_object().y),0.42),"redo surface placement")
 var saved=doc.duplicate(true)
 _require(save_scene("user://native-roundtrip.kriv"),"save native .kriv")
 doc=Model.demo();rebuild();_require(open_scene("user://native-roundtrip.kriv"),"open native .kriv")
 _require(JSON.stringify(doc)==JSON.stringify(JSON.parse_string(JSON.stringify(saved))),"save/open preserves full room and furniture")
 _require(_prepare_import("res://assets/furniture-cm.bin"),"load actual GLB")
 import_scale.value=0.01;import_scene.button_pressed=false;_require(_do_import(),"import centimetre GLB as separate furniture")
 var imports:Array=[]
 for o in doc.objects:
  if o.kind=="import":imports.append(o)
 _require(imports.size()==2,"two independent GLB roots")
 if imports.size()>0:_require(is_equal_approx(float(imports[0].w),2.1),"GLB scale 210cm to 2.1m")
 _require(save_scene("user://native-import.kriv"),"save embedded GLB")
 doc=Model.demo();rebuild();_require(open_scene("user://native-import.kriv"),"open embedded GLB without source file")
 _require(doc.assets.size()==1,"embedded GLB asset retained")
 await _gap_smoke()
 _require(create_room(6,5,2.7),"clear current room before complete GLB import")
 _require(_prepare_import("res://assets/complete-room.bin"),"load complete-room GLB")
 import_scale.value=1.0;import_scene.button_pressed=true
 _require(_do_import(),"import measured room metadata and root furniture")
 _require(is_equal_approx(Model.area(doc.room.points),40.6) and is_equal_approx(float(doc.room.height),2.8) and doc.objects.size()==2 and ceiling!=null,"complete GLB restores floor walls ceiling door and independent objects")
 await _window_smoke()
 # Requested hinge example: local +X to +Z (the floor's +Y in a 2D diagram).
 doc=Model.demo();doc.room.points=[[-0.2,0],[2.5,0],[2.5,2.5],[-0.2,2.5]];doc.room.partitions=[];doc.room.windows=[];doc.room.doors=[{"wall":0,"offset":0.65,"width":0.9,"height":2.05}];doc.objects=[Model.make_object("block",0.55,0.55)];doc.assets={};doc.erase("reference")
 var obstruction:Dictionary=doc.objects[0];obstruction.w=0.1;obstruction.d=0.1;obstruction.h=0.6;obstruction.name="Door sweep obstacle";obstruction.color="#ba684e";selected=obstruction.id;commit()
 var swing=_check_door();save_scene(evidence_root.path_join("native-door-blocked.kriv"),false);_require(swing.closed.is_empty(),"door closed 0deg clear")
 _require(swing.open.is_empty(),"door fully open 90deg clear")
 _require(not swing.clear and not swing.hits.is_empty(),"door intermediate sweep detects collision")
 focus=Vector3(1.15,0.5,1.25);orbit_radius=4.6;set_view("orbit",true)
 await _capture_native("native-door-blocked.png")
 var middle=Model.door_geometry(doc.room,doc.room.doors[0],45);_require(Model.overlap(obstruction,middle),"door intersects specifically at 45deg")
 obstruction=_object().duplicate(true);obstruction.x=1.05;_require(_apply_object(obstruction),"move obstacle x50-60cm to100-110cm")
 var clear_swing=_check_door();_require(clear_swing.clear,"entire continuous door sweep is clear after move")
 await _capture_native("native-door-clear.png")
 _require(save_scene("user://native-door-clear.kriv"),"save clear swing")
 doc=Model.demo();rebuild();_require(open_scene("user://native-door-clear.kriv"),"reopen clear swing")
 _require(Model.door_sweep(doc).clear,"clear sweep survives save/open")
 _require(is_equal_approx(float(doc.room.doors[0].angle),90.0),"door pose survives save/open")
 var door_case={"hinge_xz":[0,0],"closed_axis":"+X","open_axis":"+Z (+Y in floor plan)","leaf_width_m":0.9,"before":{"x":[0.5,0.6],"z":[0.5,0.6],"closed_hit":not swing.closed.is_empty(),"open_hit":not swing.open.is_empty(),"sweep_hit":not swing.clear,"hits":swing.hits},"after":{"x":[1.0,1.1],"z":[0.5,0.6],"sweep_clear":clear_swing.clear,"reopened_clear":Model.door_sweep(doc).clear},"maximum_inter_sample_displacement_m":clear_swing.bound}
 var case_file=FileAccess.open(evidence_root.path_join("door-sweep-case.json"),FileAccess.WRITE);case_file.store_string(JSON.stringify(door_case,"  "));case_file.close()
 save_scene(evidence_root.path_join("native-door-clear.kriv"),false)
 # Return to own full synthetic room for the native visual demonstration.
 doc=Model.demo();selected="";committed=doc.duplicate(true);focus=Vector3(0,0.8,0);orbit_radius=9.2;rebuild();set_view("orbit",true)
 await get_tree().process_frame
 await get_tree().process_frame
 if DisplayServer.get_name()!="headless":
  await get_tree().create_timer(1.2).timeout
  await RenderingServer.frame_post_draw
  var image=get_viewport().get_texture().get_image();var error=image.save_png(evidence_root.path_join("native-workshop.png"))
  _require(error==OK and not image.is_empty(),"capture actual native viewport")
  set_view("top",true);await get_tree().process_frame;await RenderingServer.frame_post_draw;get_viewport().get_texture().get_image().save_png(evidence_root.path_join("native-plan.png"))
  set_view("walk",true);await get_tree().process_frame;await RenderingServer.frame_post_draw;get_viewport().get_texture().get_image().save_png(evidence_root.path_join("native-inside.png"))
 else:print("UNVERIFIED: native graphics — headless dummy display, no screenshot/GPU claim")
 var report={"engine":Engine.get_version_info().string,"debug_build":OS.is_debug_build(),"window_title":get_window().title,"display":DisplayServer.get_name(),"renderer":RenderingServer.get_current_rendering_method(),"gpu":RenderingServer.get_video_adapter_name(),"failures":clean_error_count,"door_sweep_bound_m":clear_swing.bound,"native_graphics_verified":DisplayServer.get_name()!="headless"}
 var file=FileAccess.open(evidence_root.path_join("native-smoke.json"),FileAccess.WRITE);file.store_string(JSON.stringify(report,"  "));file.close()
 print("NATIVE_SMOKE ",JSON.stringify(report))
 get_tree().quit(0 if clean_error_count==0 else 1)

func _exit_tree() -> void:
 for source in glb_cache.values():
  if is_instance_valid(source):source.free()
 glb_cache.clear()
 Furniture.materials.clear()

func _capture_native(filename:String) -> void:
 if DisplayServer.get_name()=="headless":return
 await get_tree().process_frame
 await RenderingServer.frame_post_draw
 var image=get_viewport().get_texture().get_image()
 image.save_png(evidence_root.path_join(filename))

func native_review() -> void:
 await get_tree().create_timer(3.0).timeout
 doc=Model.demo();committed=doc.duplicate(true);orbit_yaw=0.64;orbit_pitch=0.47;orbit_radius=9.2;focus=Vector3(0,0.8,0);rebuild();set_view("orbit",true);select("");await get_tree().process_frame;await get_tree().process_frame
 await _capture_native("native-cold-start.png")
 await RenderingServer.frame_post_draw
 scene_viewport.get_texture().get_image().save_png(evidence_root.path_join("native-room.png"))
 var start_aspect=float(scene_viewport.size.x)/scene_viewport.size.y
 for o in doc.objects:
  if o.kind=="sofa":select(o.id);break
 await get_tree().create_timer(0.5).timeout
 await _capture_native("native-selected.png")
 _show_properties()
 await get_tree().process_frame
 var controls=get_viewport().get_texture().get_image().get_region(Rect2i(Vector2i(room_inspector.position),Vector2i(286,400)));controls.resize(576,800,Image.INTERPOLATE_NEAREST);controls.save_png(evidence_root.path_join("native-controls.png"))
 var dock_clear=scene_container.get_global_rect().end.x<=room_inspector.global_position.x
 save_dialog.popup_centered_ratio(0.65);await get_tree().create_timer(0.15).timeout;await _capture_native("native-save-dialog.png");save_dialog.hide()
 var unchanged=JSON.stringify(doc)
 _require(_prepare_import("res://assets/furniture-cm.bin"),"review import dialog")
 await _capture_native("native-import-dialog.png");import_dialog.hide()
 _require(not _prepare_import("res://assets/demo.kriv") and JSON.stringify(doc)==unchanged,"review failed import preserves scene")
 await _capture_native("native-import-error.png")
 _navigation_axis(Vector3.ONE.normalized());await get_tree().process_frame;await _capture_native("native-isometric.png")
 _navigation_axis(Vector3.RIGHT);await get_tree().process_frame;await _capture_native("native-axis-x.png");set_view("orbit",true)
 var full_focus=focus;var full_radius=orbit_radius;var full_pitch=orbit_pitch
 select("");focus=Vector3(-1.25,0.9,0.25);orbit_radius=5.6;orbit_pitch=0.39;set_view("orbit",true);await get_tree().create_timer(0.5).timeout;await _capture_native("native-corner.png");scene_viewport.get_texture().get_image().save_png(evidence_root.path_join("native-corner-3d.png"))
 focus=Vector3(1.2,1.0,-1.3);orbit_radius=4.8;set_view("orbit",true);await get_tree().create_timer(0.5).timeout;await _capture_native("native-desk.png")
 focus=full_focus;orbit_radius=full_radius;orbit_pitch=full_pitch;set_view("orbit",true)
 var saved=save_scene("user://review-scene.kriv")
 await _capture_native("native-saved.png")
 var report={"display":DisplayServer.get_name(),"renderer":RenderingServer.get_current_rendering_method(),"gpu":RenderingServer.get_video_adapter_name(),"selected":selected,"english_ui":true,"debug_build":OS.is_debug_build(),"window_title":get_window().title,"camera_fov_axis":"vertical","camera_fov":camera.fov,"camera_pitch_degrees":rad_to_deg(orbit_pitch),"start_viewport_aspect":start_aspect,"selected_viewport_aspect":float(scene_viewport.size.x)/scene_viewport.size.y,"inspector_outside_scene":dock_clear,"save_completed":saved,"failures":clean_error_count}
 var file=FileAccess.open(evidence_root.path_join("native-review.json"),FileAccess.WRITE);file.store_string(JSON.stringify(report,"  "));file.close()
 print("NATIVE_REVIEW ",JSON.stringify(report))
 get_tree().quit(0 if saved and dock_clear and clean_error_count==0 else 1)

func _build_windows() -> void:
 for window in doc.room.get("windows",[]):
  var wall:Dictionary=Model.walls(doc.room)[int(window.wall)];var a=Model.v(wall.a);var direction=(Model.v(wall.b)-a).normalized();var mid=a+direction*float(window.offset)
  var node=Node3D.new();node.name="WindowOpening";node.position=Vector3(mid.x,float(window.sill),mid.y);node.rotation.y=-direction.angle();architecture.add_child(node);window_visuals.append({"node":node,"wall":window.wall})
  var width=float(window.width);var height=float(window.height);var frame=str(window.get("frameColor","#e2d4b6"));var casing=str(window.get("trimColor","#d4c8b1"));var thickness=float(doc.room.thickness)
  for x in [-width*0.5,width*0.5]:Furniture.box(node,Vector3(0.055,height+0.09,thickness+0.055),Vector3(x,height*0.5,0),frame,1,Vector3.ZERO,0.009)
  for y in [0,height]:Furniture.box(node,Vector3(width+0.08,0.055,thickness+0.055),Vector3(0,y,0),frame,1,Vector3.ZERO,0.009)
  Furniture.box(node,Vector3(0.04,height,0.055),Vector3(0,height*0.5,0),frame,1,Vector3.ZERO,0.006)
  if window.get("crossbar",true):Furniture.box(node,Vector3(width,0.035,0.05),Vector3(0,height*0.64,0),frame,1,Vector3.ZERO,0.005)
  for x in [-width*0.5-0.045,width*0.5+0.045]:
   Furniture.box(node,Vector3(0.105,height+0.20,0.045),Vector3(x,height*0.5,thickness*0.5+0.025),casing,1,Vector3.ZERO,0.012)
   Furniture.box(node,Vector3(0.018,height+0.18,0.014),Vector3(x+signf(x)*0.025,height*0.5,thickness*0.5+0.055),frame,1,Vector3.ZERO,0.005)
  Furniture.box(node,Vector3(width+0.19,0.105,0.045),Vector3(0,height+0.045,thickness*0.5+0.025),casing,1,Vector3.ZERO,0.012)
  Furniture.box(node,Vector3(width+0.25,0.055,thickness+0.24),Vector3(0,-0.0275,0.07),casing,1,Vector3.ZERO,0.012)
  Furniture.box(node,Vector3(width+0.11,0.07,0.035),Vector3(0,-0.09,thickness*0.5+0.03),casing,1,Vector3.ZERO,0.008)
  var sky=MeshInstance3D.new();var quad=QuadMesh.new();quad.size=Vector2(width+0.25,height+0.25);sky.mesh=quad;sky.position=Vector3(0,height*0.5,-0.34);var sky_mat=StandardMaterial3D.new();sky_mat.shading_mode=BaseMaterial3D.SHADING_MODE_UNSHADED;sky_mat.albedo_color=[Color("#d5e1dc"),Color("#afb9c9"),Color("#323958")][clampi(int(doc.room.get("lighting",0)),0,2)];sky_mat.cull_mode=BaseMaterial3D.CULL_DISABLED;sky.material_override=sky_mat;sky.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF;node.add_child(sky)
  _window_curtains(node,width,height)
  # Pale exterior bounce through real wall holes; no opaque billboard across them.
  var bounce=OmniLight3D.new();bounce.position=Vector3(0,height*0.60,0);bounce.light_color=Color("#d7e8eb");bounce.light_energy=[0.22,0.18,0.018][clampi(int(doc.room.get("lighting",0)),0,2)];bounce.omni_range=2.5;bounce.shadow_enabled=true;node.add_child(bounce)

func _build_window_dialog() -> void:
 window_dialog=Window.new();window_dialog.visible=false;window_dialog.theme=ui.theme;window_dialog.title="Window openings · metres";window_dialog.size=Vector2i(680,390);window_dialog.transient=true;window_dialog.exclusive=true;ui.add_child(window_dialog);window_dialog.close_requested.connect(window_dialog.hide)
 var margin=MarginContainer.new();margin.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT);margin.add_theme_constant_override("margin_left",16);margin.add_theme_constant_override("margin_right",16);margin.add_theme_constant_override("margin_top",16);margin.add_theme_constant_override("margin_bottom",16);window_dialog.add_child(margin)
 var rows=VBoxContainer.new();margin.add_child(rows)
 window_list=ItemList.new();window_list.custom_minimum_size.y=130;rows.add_child(window_list);window_list.item_selected.connect(_select_window)
 var labels=HBoxContainer.new();rows.add_child(labels)
 for pair in [["wall","Wall (1…)",1,1,24],["offset","Centre",1.8,0.1,60],["width","Width",1.4,0.2,12],["sill","Sill",0.85,0.1,5],["height","Height",1.55,0.2,5]]:
  var col=VBoxContainer.new();col.size_flags_horizontal=Control.SIZE_EXPAND_FILL;labels.add_child(col);_label(pair[1],col,12);var field=SpinBox.new();field.min_value=pair[3];field.max_value=pair[4];field.step=1 if pair[0]=="wall" else 0.01;field.value=pair[2];field.custom_minimum_size.x=110;col.add_child(field);window_fields[pair[0]]=field
 var buttons=HBoxContainer.new();rows.add_child(buttons);_button("Add window",func():_edit_window(false),buttons);_button("Apply selected",func():_edit_window(true),buttons);_button("Delete selected",_delete_window,buttons);_button("Close",window_dialog.hide,buttons)
 window_error=_label("",rows,13,Color("#d8b49b"));window_error.autowrap_mode=TextServer.AUTOWRAP_WORD_SMART
func _show_windows() -> void:
 editing_window=-1;_refresh_windows();window_dialog.popup_centered()
func _refresh_windows() -> void:
 window_list.clear()
 for i in doc.room.get("windows",[]).size():
  var w:Dictionary=doc.room.windows[i];window_list.add_item("%d   Wall %d · centre %.2f · %.2f × %.2f m · sill %.2f" % [i+1,int(w.wall)+1,w.offset,w.width,w.height,w.sill])
 window_error.text="No windows yet" if window_list.item_count==0 else ""
func _select_window(index:int) -> void:
 editing_window=index;var w:Dictionary=doc.room.windows[index]
 for key in window_fields:window_fields[key].value=float(w[key])+(1 if key=="wall" else 0)
func _edit_window(existing:bool) -> bool:
 if existing and (editing_window<0 or editing_window>=doc.room.get("windows",[]).size()):window_error.text="Select a window first";return false
 var w:Dictionary={}
 for key in window_fields:w[key]=window_fields[key].value-(1 if key=="wall" else 0)
 var next:Dictionary=doc.duplicate(true)
 if not next.room.has("windows"):next.room.windows=[]
 if existing:next.room.windows[editing_window]=w
 else:next.room.windows.append(w)
 var error=Model.validate_room(next.room)
 if not error.is_empty():window_error.text=error+". Change the opening dimensions or wall.";return false
 doc=next;commit();editing_window=-1;_refresh_windows();_message("Window opening updated" if existing else "Window opening added");return true
func _delete_window() -> void:
 if editing_window<0 or editing_window>=doc.room.get("windows",[]).size():window_error.text="Select a window first";return
 doc.room.windows.remove_at(editing_window);editing_window=-1;commit();_refresh_windows();_message("Window opening removed")

func _scene_point(point:Vector2) -> Vector2:
 return point-scene_container.position if scene_container!=null else point
func _window_point(point:Vector2) -> Vector2:
 return point+scene_container.position if scene_container!=null else point
func _build_scene_viewport() -> void:
 var layer=CanvasLayer.new();layer.layer=-1;add_child(layer)
 scene_container=SubViewportContainer.new();scene_container.stretch=true;scene_container.mouse_filter=Control.MOUSE_FILTER_IGNORE;layer.add_child(scene_container)
 scene_viewport=SubViewport.new();scene_viewport.world_3d=get_world_3d();scene_viewport.render_target_update_mode=SubViewport.UPDATE_ALWAYS;scene_viewport.msaa_3d=Viewport.MSAA_4X;scene_viewport.use_taa=RenderingServer.get_current_rendering_method()=="forward_plus";scene_container.add_child(scene_viewport);camera.reparent(scene_viewport);camera.current=true
 scene_input=Control.new();scene_input.mouse_filter=Control.MOUSE_FILTER_STOP;ui.add_child(scene_input);scene_input.set_drag_forwarding(Callable(),_catalog_can_drop,_catalog_drop)
 scene_input.gui_input.connect(func(event:InputEvent):
  if event is InputEventMouseButton and event.pressed:
   var routed=event.duplicate();routed.position+=scene_container.position;_unhandled_input(routed)
 )
 navigation=preload("res://src/navigation_gizmo.gd").new();navigation.camera=camera;ui.add_child(navigation);navigation.axis_activated.connect(_navigation_axis);navigation.orbit_started.connect(_navigation_start_orbit);navigation.orbit_dragged.connect(_navigation_drag)
 studio.build_plan(ui)
 get_viewport().size_changed.connect(_layout_scene);_layout_scene()
func _layout_scene() -> void:
 if scene_container==null:return
 var size=get_viewport().get_visible_rect().size
 var left := 196.0 if size.x >= 920 else 0.0
 var narrow: bool = size.x<660
 var right := INSPECTOR_WIDTH if properties_requested and not narrow else 0.0
 var show_overlay: bool = narrow and compact_properties
 outliner.visible=left>0
 room_inspector.visible=right>0 or show_overlay
 if show_overlay:room_inspector.move_to_front()
 view_strip.offset_left=left
 view_strip.offset_right=-right
 catalog_panel.offset_left=left
 catalog_panel.offset_right=-right
 var shelf := LIBRARY_HEIGHT if (library_requested and size.y>=364) or (compact_library and size.y<364) else 0.0
 catalog_panel.visible=shelf>0
 catalog_panel.offset_top=-STATUS_HEIGHT-shelf
 library_button.set_pressed_no_signal(shelf>0)
 scene_container.position=Vector2(left,MENU_HEIGHT+TOOL_HEIGHT)
 scene_container.size=Vector2(maxf(110,size.x-left-right),maxf(100,size.y-MENU_HEIGHT-TOOL_HEIGHT-STATUS_HEIGHT-shelf))
 var is_plan:=mode=="plan"
 scene_viewport.render_target_update_mode=SubViewport.UPDATE_DISABLED if is_plan else SubViewport.UPDATE_ALWAYS
 scene_container.visible=not is_plan
 if navigation!=null:
  navigation.position=scene_container.position+Vector2(scene_container.size.x-94,4)
  navigation.visible=not is_plan
 if scene_input!=null:
  scene_input.position=scene_container.position
  scene_input.size=scene_container.size
  scene_input.visible=not is_plan
 if studio.plan!=null:
  studio.plan.position=scene_container.position
  studio.plan.size=scene_container.size
  studio.plan.visible=is_plan

func _workshop_theme() -> Theme:
 var theme=Theme.new();theme.default_font_size=13
 var fonts=SystemFont.new();fonts.font_names=PackedStringArray(["Inter","Noto Sans","DejaVu Sans"]);theme.default_font=fonts
 var empty=StyleBoxEmpty.new();empty.content_margin_left=6;empty.content_margin_right=6;empty.content_margin_top=4;empty.content_margin_bottom=4
 theme.set_stylebox("normal","Button",_style(Color("#353c42"),Color.TRANSPARENT,3))
 theme.set_type_variation("ToolbarButton","Button")
 theme.set_stylebox("normal","ToolbarButton",_style(Color.TRANSPARENT))
 theme.set_stylebox("hover","ToolbarButton",_style(Color("#39434a"),Color.TRANSPARENT,3))
 theme.set_stylebox("pressed","ToolbarButton",_style(Color("#46413a"),Color.TRANSPARENT,3))
 theme.set_color("font_pressed_color","ToolbarButton",Color("#f0ba76"))
 theme.set_stylebox("tab_unselected","TabBar",_style(Color.TRANSPARENT))
 theme.set_stylebox("tab_hovered","TabBar",_style(Color("#39434a")))
 var active_tab:=_style(Color("#1e2328"))
 active_tab.border_color=Color("#d7a365")
 active_tab.border_width_bottom=2
 theme.set_stylebox("tab_selected","TabBar",active_tab)
 theme.set_color("font_selected_color","TabBar",Color("#f3c78f"))
 theme.set_stylebox("panel","Tree",_style(Color("#22272b")))
 theme.set_stylebox("selected","Tree",_style(Color("#3b4248")))
 theme.set_stylebox("selected_focus","Tree",_style(Color("#4b443a")))
 theme.set_constant("v_separation","Tree",4)
 theme.set_stylebox("hover","Button",_style(Color("#465058"),Color.TRANSPARENT,4))
 theme.set_stylebox("pressed","Button",_style(Color("#51463b"),Color.TRANSPARENT,4))
 theme.set_stylebox("focus","Button",_style(Color.TRANSPARENT,Color("#e8b16e"),4))
 theme.set_stylebox("disabled","Button",_style(Color("#2d2931"),Color.TRANSPARENT,4))
 for key in ["normal","hover","pressed","disabled","focus"]:
  theme.set_stylebox(key,"OptionButton",theme.get_stylebox(key,"Button"))
 theme.set_color("font_color","Button",Color("#d4d6dc"));theme.set_color("font_pressed_color","Button",Color("#edf1f5"));theme.set_color("font_disabled_color","Button",Color("#787b84"))
 theme.set_stylebox("panel","PanelContainer",_style(Color("#24292e"),Color.TRANSPARENT,0));theme.set_stylebox("panel","PopupPanel",_style(Color("#282a30"),Color("#52565f"),0));theme.set_stylebox("panel","AcceptDialog",_style(Color("#282a30"),Color.TRANSPARENT,0))
 for key in ["embedded_border","embedded_unfocused_border"]:
  var frame=ThemeDB.get_default_theme().get_stylebox(key,"Window").duplicate() as StyleBoxFlat
  frame.bg_color=Color("#292c32");frame.border_color=Color("#515862");frame.set_corner_radius_all(0);theme.set_stylebox(key,"Window",frame)
 theme.set_color("title_color","Window",Color("#d6dce5"));theme.set_color("title_outline_modulate","Window",Color.TRANSPARENT)

 theme.set_stylebox("normal","LineEdit",_style(Color("#32353a"),Color("#22252a"),4));theme.set_stylebox("focus","LineEdit",_style(Color.TRANSPARENT,Color("#7d9abd"),4));theme.set_color("font_color","LineEdit",Color("#d4d7df"));theme.set_color("font_color","Label",Color("#cbd0d9"));theme.set_color("font_color","TextEdit",Color("#d4d7df"));theme.set_stylebox("normal","TextEdit",_style(Color("#32353a"),Color("#22252a"),4))
 theme.set_stylebox("panel","ItemList",_style(Color("#202227"),Color.TRANSPARENT,0));theme.set_stylebox("selected","ItemList",_style(Color("#485866"),Color.TRANSPARENT,0));theme.set_color("font_color","ItemList",Color("#d4d7df"))
 for state in ["normal","pressed","focus","disabled"]:theme.set_stylebox(state,"CheckBox",empty)
 theme.set_stylebox("hover","CheckBox",_style(Color("#3b3f46"),Color.TRANSPARENT,0));theme.set_stylebox("hover_pressed","CheckBox",_style(Color("#3b3f46"),Color.TRANSPARENT,0));theme.set_color("font_color","CheckBox",Color("#afb7c2"));theme.set_color("font_pressed_color","CheckBox",Color("#d6e0eb"))
 for key in ["up_background","down_background","up_background_hovered","down_background_hovered","up_background_pressed","down_background_pressed"]:
  var bg=_style(Color("#4c4f54") if "hover" not in key else Color("#5c6067"),Color("#34363b"),0);bg.set_border_width_all(0);bg.border_width_right=1;bg.content_margin_left=0;bg.content_margin_right=0;bg.content_margin_top=0;bg.content_margin_bottom=0
  if key.begins_with("up"):bg.corner_radius_top_right=4;bg.border_width_top=1
  else:bg.corner_radius_bottom_right=4;bg.border_width_bottom=1
  theme.set_stylebox(key,"SpinBox",bg)
 for state in ["","_hover","_pressed","_disabled"]:
  theme.set_icon("up"+state,"SpinBox",load("res://assets/ui/spin-up.svg"));theme.set_icon("down"+state,"SpinBox",load("res://assets/ui/spin-down.svg"))
 theme.set_constant("buttons_width","SpinBox",12);theme.set_constant("set_min_buttons_width_from_icons","SpinBox",0);theme.set_constant("field_and_buttons_separation","SpinBox",0);theme.set_constant("buttons_vertical_separation","SpinBox",0);theme.set_stylebox("field_and_buttons_separator","SpinBox",StyleBoxEmpty.new());theme.set_stylebox("up_down_buttons_separator","SpinBox",StyleBoxEmpty.new())
 theme.set_icon("checked","CheckBox",load("res://assets/icons/check.svg"));theme.set_icon("unchecked","CheckBox",load("res://assets/icons/uncheck.svg"));theme.set_constant("h_separation","CheckBox",5)
 theme.set_stylebox("normal","ColorPickerButton",_style(Color("#303339"),Color.TRANSPARENT,0));theme.set_stylebox("hover","ColorPickerButton",_style(Color("#444952"),Color.TRANSPARENT,0))
 return theme

func _window_smoke() -> void:
 room_fields.door_wall.value=6
 var points:Array=[[-3,-2.5],[3,-2.5],[3,0.5],[1.8,0.5],[1.8,2.5],[-3,2.5]]
 _require(create_room(6,5,2.7,points),"create irregular six-vertex room")
 for pair in [["wall",1],["offset",1.5],["width",1.4],["sill",0.85],["height",1.55]]:window_fields[pair[0]].value=pair[1]
 _require(_edit_window(false),"add editable physical window opening")
 var saved=doc.duplicate(true)
 _require(not _edit_window(false) and JSON.stringify(doc)==JSON.stringify(saved),"overlapping window rejected without altering room")
 await get_tree().physics_frame
 await get_tree().physics_frame
 var space=get_world_3d().direct_space_state
 var opening=space.intersect_ray(PhysicsRayQueryParameters3D.create(Vector3(-1.5,1.5,-3),Vector3(-1.5,1.5,-2)))
 var sill=space.intersect_ray(PhysicsRayQueryParameters3D.create(Vector3(-1.5,0.4,-3),Vector3(-1.5,0.4,-2)))
 var lintel=space.intersect_ray(PhysicsRayQueryParameters3D.create(Vector3(-1.5,2.6,-3),Vector3(-1.5,2.6,-2)))
 _require(opening.is_empty(),"native physics ray crosses actual window void")
 _require(not sill.is_empty() and not lintel.is_empty(),"native physics retains sill and lintel")
 _select_window(0);window_fields.width.value=1.8;_require(_edit_window(true),"edit existing window width")
 undo();_require(is_equal_approx(float(doc.room.windows[0].width),1.4),"undo window edit")
 redo();_require(is_equal_approx(float(doc.room.windows[0].width),1.8),"redo window edit")
 _require(save_scene("user://window-room.kriv",false) and open_scene("user://window-room.kriv"),"save/open irregular room and windows")
 _require(doc.room.points.size()==6 and is_equal_approx(float(doc.room.windows[0].width),1.8),"irregular outline and window dimensions retained")
 _select_window(0);_delete_window();_require(doc.room.windows.is_empty(),"delete window restores solid wall")
 undo();_require(doc.room.windows.size()==1,"undo window deletion restores opening")
 _show_windows();_select_window(0);await _capture_native("native-windows.png");window_dialog.hide()
 var original=JSON.stringify(doc);var bad_path="user://broken-import.glb";var bad=FileAccess.open(bad_path,FileAccess.WRITE);bad.store_buffer(PackedByteArray([1,2,3,4]));bad.close()
 _require(not _prepare_import(bad_path) and JSON.stringify(doc)==original,"failed import preserves current work")
 var source_path="user://temporary-furniture.glb";var source=FileAccess.open(source_path,FileAccess.WRITE);source.store_buffer(FileAccess.get_file_as_bytes("res://assets/furniture-cm.bin"));source.close()
 _require(_prepare_import(source_path),"valid import works after malformed GLB")
 import_scale.value=0.01;import_scene.button_pressed=false;_require(_do_import(),"place own GLB furniture in irregular room")
 _require(save_scene("user://recovery-room.kriv",false),"save room after import recovery")
 DirAccess.remove_absolute(ProjectSettings.globalize_path(source_path));doc=Model.demo();rebuild()
 _require(open_scene("user://recovery-room.kriv") and doc.assets.size()==1 and doc.room.points.size()==6 and doc.room.windows.size()==1,"reopen without original GLB retains furniture and window")
 room_fields.door_wall.value=3
 _require(create_room(6,5,2.7) and _prepare_import("res://assets/window-room-cm.bin"),"load complete room GLB in centimetres")
 import_scale.value=0.01;import_scene.button_pressed=true;_require(_do_import(),"import scaled window room metadata")
 _require(doc.room.windows.size()==1 and is_equal_approx(float(doc.room.windows[0].width),1.4) and is_equal_approx(float(doc.room.windows[0].sill),0.85),"window width and sill convert cm to metres")
 _require(save_scene("user://imported-window-room.kriv",false) and open_scene("user://imported-window-room.kriv"),"imported window room survives save/open")
 _require(Model.door_sweep(doc).clear and Model.passage(doc,0.8).entry,"door and passage checks work after scaled room import")

func _window_curtains(parent:Node3D,width:float,height:float) -> void:
 Furniture.cylinder(parent,0.016,0.016,width+0.54,Vector3(0,height+0.16,0.14),"#765c43",3).rotation.z=PI/2
 for side in [-1,1]:
  var st=SurfaceTool.new();st.begin(Mesh.PRIMITIVE_TRIANGLES)
  for iy in 12:
   for ix in 18:
    for delta in [Vector2i(0,0),Vector2i(1,1),Vector2i(1,0),Vector2i(0,0),Vector2i(0,1),Vector2i(1,1)]:
     var u=float(ix+delta.x)/18;var v=float(iy+delta.y)/12
     var x=side*(width*0.5+0.10)+(u-0.5)*0.28;var y=height+0.12-v*(height+0.33);var z=0.14+sin(u*TAU*3.0)*0.035*(0.70+v*0.30)
     st.set_uv(Vector2(u,v));st.add_vertex(Vector3(x,y+sin(u*TAU*3)*0.008*v,z))
  st.generate_normals();var cloth=MeshInstance3D.new();cloth.mesh=st.commit();var mat=StandardMaterial3D.new();mat.albedo_color=Color("#c9c5ae");mat.roughness=0.94;mat.cull_mode=BaseMaterial3D.CULL_DISABLED;cloth.material_override=mat;parent.add_child(cloth)

func _navigation_axis(direction:Vector3) -> void:
 axis_view=direction
 set_view("top" if direction==Vector3.UP else "axis")
 if direction!=Vector3.UP:
  camera.projection=Camera3D.PROJECTION_ORTHOGONAL;camera.size=orbit_radius;camera.position=focus+direction*orbit_radius;camera.look_at(focus,Vector3.BACK if direction==Vector3.DOWN else Vector3.UP)
func _navigation_start_orbit() -> void:
 var direction=camera.global_basis.z.normalized();orbit_yaw=atan2(direction.x,direction.z);orbit_pitch=asin(clampf(direction.y,-1,1));set_view("orbit")
func _navigation_drag(delta:Vector2) -> void:
 orbit_yaw-=delta.x*0.006;orbit_pitch=clampf(orbit_pitch+delta.y*0.0048,-1.48,1.48)
func _navigation_event(point:Vector2,delta:Vector2=Vector2.ZERO) -> void:
 var p=navigation.global_position+point
 var press=InputEventMouseButton.new();press.device=0;press.button_index=MOUSE_BUTTON_LEFT;press.pressed=true;press.position=p;press.global_position=p;_qa_event(press)
 if delta!=Vector2.ZERO:
  var motion=InputEventMouseMotion.new();motion.device=0;motion.position=p+delta;motion.global_position=motion.position;motion.relative=delta;motion.button_mask=MOUSE_BUTTON_MASK_LEFT;_qa_event(motion)
 var release=InputEventMouseButton.new();release.device=0;release.button_index=MOUSE_BUTTON_LEFT;release.pressed=false;release.position=p+delta;release.global_position=release.position;_qa_event(release)
func _navigation_smoke() -> void:
 var original=JSON.stringify(doc);var previous=selected
 for direction in [Vector3.RIGHT,Vector3.LEFT,Vector3.UP,Vector3.DOWN,Vector3.BACK,Vector3.FORWARD]:
  orbit_yaw=0.64;orbit_pitch=0.47;set_view("orbit",true);await get_tree().process_frame
  _navigation_event(navigation.point_for(direction));await get_tree().process_frame
  _require(camera.projection==Camera3D.PROJECTION_ORTHOGONAL and camera.global_basis.z.dot(direction)>0.999,"gizmo click axis "+str(direction))
 var iso=InputEventKey.new();iso.device=0;iso.keycode=KEY_I;iso.pressed=true;_qa_event(iso);await get_tree().process_frame
 _require(camera.projection==Camera3D.PROJECTION_ORTHOGONAL and camera.global_basis.z.dot(Vector3.ONE.normalized())>0.999,"isometric shortcut uses an orthographic diagonal view")
 _require(JSON.stringify(doc)==original and selected==previous and not dragging,"gizmo never picks or moves furniture")
 _navigation_axis(Vector3.BACK);await get_tree().process_frame
 _require(camera.unproject_position(focus+Vector3.RIGHT).x>camera.unproject_position(focus).x and camera.unproject_position(focus+Vector3.UP).y<camera.unproject_position(focus).y,"front view X right and Y up")
 set_view("top",true);await get_tree().process_frame
 _require(camera.unproject_position(focus+Vector3.RIGHT).x>camera.unproject_position(focus).x and camera.unproject_position(focus+Vector3.FORWARD).y<camera.unproject_position(focus).y,"plan view X right and minus Z up")
 _navigation_event(Vector2(46,46),Vector2(12,-14));await get_tree().process_frame
 _require(mode=="orbit" and not navigation.dragging,"gizmo drag from Plan returns to Room view")
 set_view("walk",true);await get_tree().process_frame
 _navigation_event(navigation.point_for(Vector3.RIGHT));await get_tree().process_frame
 _require(mode=="axis" and camera.global_basis.z.dot(Vector3.RIGHT)>0.999,"gizmo axis click exits Inside correctly")
 orbit_yaw=0.64;orbit_pitch=0.47;set_view("orbit",true)

func native_icon_probe() -> void:
 await get_tree().process_frame
 var file=FileAccess.open(evidence_root.path_join("window-icon.json"),FileAccess.WRITE)
 file.store_string(JSON.stringify({"window_id":DisplayServer.window_get_native_handle(DisplayServer.WINDOW_HANDLE),"pid":OS.get_process_id(),"display":DisplayServer.get_name(),"icon_size":(load("res://assets/branding/kriv.png") as Texture2D).get_size(),"title":get_window().title,"debug_build":OS.is_debug_build()}));file.close()
 await get_tree().create_timer(12).timeout
 get_tree().quit()

func _gap_smoke() -> void:
 var imported:Dictionary={}
 for o in doc.objects:
  if o.kind=="import":imported=o;break
 _require(not imported.is_empty(),"imported furniture available for precise gap input")
 if imported.is_empty():return
 select(imported.id)
 var chosen:int=-1
 for wall in doc.room.points.size():
  var candidate=Model.with_wall_gap(doc,imported,wall,0.23)
  if candidate.error.is_empty():chosen=wall;break
 _require(chosen>=0,"imported footprint has a valid wall clearance target")
 if chosen<0:return
 gap_wall.select(chosen);_update_inspector();var before=doc.duplicate(true);var undo_count=undo_stack.size()
 await _native_enter_spin(gap_value,"0.23")
 _require(absf(float(Model.offsets(doc,_object())[chosen])-0.23)<0.001,"keyboard commits exact 23cm wall gap for imported GLB")
 _require(undo_stack.size()==undo_count+1,"numeric wall gap is one logical undo action")
 var after=doc.duplicate(true);undo();_require(JSON.stringify(doc)==JSON.stringify(before),"undo restores previous imported furniture position");redo()
 _require(JSON.stringify(doc)==JSON.stringify(after),"redo restores exact wall gap")
 _require(save_scene("user://precise-gap.kriv",false) and open_scene("user://precise-gap.kriv"),"save/open precisely placed embedded furniture")
 select(imported.id);_require(absf(float(Model.offsets(doc,_object())[chosen])-0.23)<0.001,"exact gap survives save/open")
 var unchanged=JSON.stringify(doc);gap_wall.select(chosen);_set_wall_gap(49.0);_require(JSON.stringify(doc)==unchanged,"invalid exact gap leaves document unchanged")
 await _capture_native("native-exact-gap.png")

func _catalog_begin(kind:String) -> Dictionary:
 if dragging or (mode=="plan" and studio.plan.tool!="select"):return {}
 _catalog_end();catalog_candidate=Model.make_object(kind);catalog_preview=Furniture.create(catalog_candidate);catalog_preview.name="CatalogPreview";add_child(catalog_preview);catalog_preview.visible=false
 if solid_view:_shade_tree(catalog_preview,"item")
 catalog_guides=Node3D.new();add_child(catalog_guides);catalog_was_dragging=false;orbiting=false;_clear(guides);_tone(520)
 return {"kriv_kind":kind}
func _catalog_update(point:Vector2) -> void:
 if catalog_candidate.is_empty():return
 catalog_pointer=point;catalog_valid=false
 if not scene_container.get_global_rect().has_point(point):
  catalog_preview.visible=false;_clear(catalog_guides);_message("Drop in the room")
  studio.plan.preview={}
  studio.plan.queue_redraw()
  return
 var placement=_placement_at(point,catalog_candidate,catalog_free)
 if placement.is_empty():catalog_preview.visible=false;return
 catalog_candidate=placement.object;var errors=Model.issues(doc,catalog_candidate);catalog_valid=not block_collisions or errors.is_empty()
 if mode=="plan":
  catalog_preview.hide()
  studio.plan.preview=catalog_candidate
  studio.plan.preview_valid=catalog_valid
  studio.plan.queue_redraw()
  _message("%s · %.2f × %.2f m" % [placement.label,catalog_candidate.w,catalog_candidate.d] if catalog_valid else "Blocked by "+", ".join(errors))
  return
 catalog_preview.visible=true;catalog_preview.position=Vector3(catalog_candidate.x,float(catalog_candidate.y)+0.065,catalog_candidate.z);catalog_preview.rotation.y=deg_to_rad(float(catalog_candidate.angle))
 _clear(catalog_guides);var color=Color("#d4b8ea") if catalog_valid else Color("#ef806a");var cs=Model.corners(catalog_candidate);var y=float(catalog_candidate.y)+0.025
 for i in 4:_line(Vector3(cs[i].x,y,cs[i].y),Vector3(cs[(i+1)%4].x,y,cs[(i+1)%4].y),color,0.012,catalog_guides)
 var centre=Vector3(catalog_candidate.x,y,catalog_candidate.z);_line(centre-Vector3(0.09,0,0),centre+Vector3(0.09,0,0),color,0.008,catalog_guides);_line(centre-Vector3(0,0,0.09),centre+Vector3(0,0,0.09),color,0.008,catalog_guides)
 _message("%s · %.2f × %.2f m" % [placement.label,catalog_candidate.w,catalog_candidate.d] if catalog_valid else "Blocked by "+", ".join(errors))
func _catalog_can_drop(at:Vector2,data:Variant) -> bool:
 if not data is Dictionary or not data.has("kriv_kind") or catalog_candidate.is_empty():return false
 if OS.get_cmdline_user_args().has("--trace-catalog"):print("CAT_CAN ",at," window ",_window_point(at))
 _catalog_update(_window_point(at));return catalog_valid
func _catalog_drop(at:Vector2,data:Variant) -> void:
 if OS.get_cmdline_user_args().has("--trace-catalog"):print("CAT_DROP ",at)
 if not _catalog_can_drop(at,data):return
 var placed=catalog_candidate.duplicate(true);_catalog_end();doc.objects.append(placed);selected=placed.id;commit();_tone(280);_message("Added: "+placed.name)
func _catalog_end() -> void:
 if is_instance_valid(catalog_preview):catalog_preview.queue_free()
 if is_instance_valid(catalog_guides):catalog_guides.queue_free()
 catalog_candidate={};catalog_valid=false;catalog_was_dragging=false
 if studio.plan!=null:studio.plan.preview={};studio.plan.queue_redraw()
 if guides!=null:_selection_outline()
func _catalog_record() -> void:
 if DisplayServer.get_name()=="headless":return
 await _capture_native("catalog-%04d.png" % catalog_frame);catalog_frame+=1
func _catalog_test_motion(point:Vector2,relative:Vector2=Vector2.ZERO) -> void:
 if DisplayServer.get_name()!="headless":Input.warp_mouse(point)
 var event=InputEventMouseMotion.new();event.device=0;event.position=point;event.global_position=point;event.relative=relative;event.button_mask=MOUSE_BUTTON_MASK_LEFT;_qa_event(event);await get_tree().process_frame
func _catalog_test_begin(kind:String,target:Vector2) -> void:
 var start:Vector2=catalog_buttons[kind].get_global_rect().get_center()
 if DisplayServer.get_name()!="headless":Input.warp_mouse(start)
 var event=InputEventMouseButton.new();event.device=0;event.button_index=MOUSE_BUTTON_LEFT;event.pressed=true;event.position=start;event.global_position=start;_qa_event(event);await get_tree().process_frame
 await _catalog_test_motion(start+Vector2(18,0),Vector2(18,0))
 for i in range(1,13):
  var point=start.lerp(target,float(i)/12.0);await _catalog_test_motion(point,(target-start)/12.0);await _catalog_record()
func _catalog_test_release(point:Vector2) -> void:
 if DisplayServer.get_name()!="headless":Input.warp_mouse(point)
 if OS.get_cmdline_user_args().has("--trace-catalog"):print("CAT_RELEASE ",point," current ",catalog_pointer," candidate ",catalog_candidate)
 var event=InputEventMouseButton.new();event.device=0;event.button_index=MOUSE_BUTTON_LEFT;event.position=point;event.global_position=point;event.pressed=false;_qa_event(event);await get_tree().process_frame;await get_tree().process_frame
func _catalog_smoke() -> void:
 await _outline_smoke()
 select("");set_view("orbit",true);await get_tree().physics_frame;await get_tree().process_frame
 var initial=JSON.stringify(doc);var count=doc.objects.size();var history=undo_stack.size();var target=_window_point(camera.unproject_position(Vector3(1.5,0,1.4)))
 await _catalog_test_begin("sofa",target)
 _require(get_viewport().gui_is_dragging() and not catalog_candidate.is_empty(),"native drag crosses catalog and 3D viewport")
 _require(JSON.stringify(doc)==initial and catalog_valid and is_instance_valid(catalog_preview),"catalog preview uses one temporary mesh without altering document")
 await _capture_native("native-catalog-preview.png")
 await _catalog_test_release(target)
 _require(doc.objects.size()==count+1 and not selected.is_empty() and _object().kind=="sofa","one native drop adds one selected sofa")
 _require(undo_stack.size()==history+1,"catalog drop is one undo action")
 var placed=doc.duplicate(true);undo();_require(JSON.stringify(doc)==initial,"undo removes whole catalog drop");redo();_require(JSON.stringify(doc)==JSON.stringify(placed),"redo restores dropped furniture")
 _require(save_scene("user://catalog-drop.kriv",false) and open_scene("user://catalog-drop.kriv"),"catalog furniture survives save/reopen")
 await get_tree().physics_frame;await get_tree().process_frame
 var unchanged=JSON.stringify(doc);var unchanged_history=undo_stack.size();target=_window_point(camera.unproject_position(Vector3(1.5,0,1.4)))
 await _catalog_test_begin("chair",target);_require(not catalog_valid and status.text.begins_with("Blocked by"),"invalid catalog hover explains footprint collision before release")
 collisions_check.button_pressed=false;_catalog_update(target);_require(catalog_valid,"catalog preview respects the shared collision toggle");collisions_check.button_pressed=true;_catalog_update(target)
 await _capture_native("native-catalog-invalid.png");await _catalog_test_release(target);_require(JSON.stringify(doc)==unchanged and undo_stack.size()==unchanged_history,"invalid drop creates no object or undo step")
 await _catalog_test_begin("chair",Vector2(190,600));await _catalog_test_release(Vector2(190,600));_require(JSON.stringify(doc)==unchanged and undo_stack.size()==unchanged_history,"drop outside viewport creates no object or undo step")
 target=_window_point(camera.unproject_position(Vector3(0.7,0,2.5)));await _catalog_test_begin("chair",target)
 var escape=InputEventKey.new();escape.device=0;escape.keycode=KEY_ESCAPE;escape.pressed=true;_qa_event(escape);await get_tree().process_frame
 await _catalog_test_release(target);_require(catalog_candidate.is_empty() and JSON.stringify(doc)==unchanged and undo_stack.size()==unchanged_history,"Escape cancels catalog drag without undo step")
 # Same scene, same catalog: a floor light can be placed, moved and switched.
 target=_window_point(camera.unproject_position(Vector3(3.4,0,0.6)));await _catalog_test_begin("lamp",target);await _catalog_test_release(target)
 _require(_object().kind=="lamp" and not _object().on,"drop a floor lamp from catalog")
 var lamp_id=selected;var light=_object().duplicate(true);light.z=1.1;_require(_apply_object(light),"move placed floor lamp")
 await _capture_native("native-light-off.png")
 var toggle=InputEventKey.new();toggle.device=0;toggle.keycode=KEY_F;toggle.pressed=true;_qa_event(toggle);await get_tree().process_frame
 _require(_object().on and objects[selected].find_children("*","OmniLight3D",true,false).size()>0,"keyboard interaction enables local floor light")
 await get_tree().create_timer(0.3).timeout;await _capture_native("native-light-on.png")
 _require(save_scene("user://catalog-light.kriv",false) and open_scene("user://catalog-light.kriv"),"save/open placed floor light")
 select(lamp_id);_require(_object().on,"local light state survives save/open")
 await _catalog_record()

func _catalog_only() -> void:
 await get_tree().process_frame
 await _catalog_smoke()
 print("CATALOG_ONLY failures=",clean_error_count)
 get_tree().quit(0 if clean_error_count==0 else 1)

func _build_dimensions() -> void:
 if is_instance_valid(dimension_labels):dimension_labels.queue_free()
 dimension_labels=Node3D.new();dimension_labels.name="OutlineDimensions";add_child(dimension_labels);dimension_labels.visible=mode=="top"
 for wall in Model.walls(doc.room):
  var a=Model.v(wall.a);var b=Model.v(wall.b);var direction=(b-a).normalized();var normal=Vector2(-direction.y,direction.x)
  if not Geometry2D.is_point_in_polygon((a+b)*0.5+normal*0.05,Model.polygon(doc.room.points)):normal=-normal
  var mid=(a+b)*0.5+normal*0.22;var label=Label3D.new();label.name="Wall%d" % int(wall.index);label.text="%.2f m" % a.distance_to(b);label.position=Vector3(mid.x,0.06,mid.y);label.billboard=BaseMaterial3D.BILLBOARD_ENABLED;label.font_size=42;label.pixel_size=0.0035;label.no_depth_test=true;label.outline_size=5;label.modulate=Color("#e4e1d5");label.outline_modulate=Color("#25262b");dimension_labels.add_child(label)
func _outline_smoke() -> void:
 room_fields.door_wall.value=1;room_fields.door_offset.value=1.0
 var points:Array=[[0,0],[4,0],[4,2],[3,2],[3,3],[0,3]]
 _require(create_room(4,3,2.7,points),"create L outline fixture")
 _require(is_equal_approx(Model.area(doc.room.points),11.0),"outline geometry and area label initially 11.00 square metres")
 _show_room();wall_edit.select(2);_refresh_wall_editor()
 await _native_enter_spin(wall_fields.z1,"1.80");await _native_enter_spin(wall_fields.z2,"1.80")
 _require(room_area.text.contains("10.80"),"numeric wall edits update draft area")
 _require(_update_room_geometry(),"apply notch wall from Z2.00 to1.80")
 room_dialog.hide();_require(is_equal_approx(Model.area(doc.room.points),10.8),"geometry and visible area update to10.80")
 _require(is_equal_approx(Model.v(doc.room.points[3]).distance_to(Model.v(doc.room.points[4])),1.2) and dimension_labels.get_node("Wall3").text=="1.20 m","associated plan length updates to1.20m")
 undo();_require(is_equal_approx(Model.area(doc.room.points),11.0) and dimension_labels.get_node("Wall3").text=="1.00 m","undo restores area and associated wall length")
 redo();_require(is_equal_approx(Model.area(doc.room.points),10.8) and dimension_labels.get_node("Wall3").text=="1.20 m","redo updates area and associated wall length")
 _require(save_scene("user://outline-10-80.kriv",false) and open_scene("user://outline-10-80.kriv"),"save/open edited L outline")
 _require(is_equal_approx(Model.area(doc.room.points),10.8) and dimension_labels.get_node("Wall3").text=="1.20 m","area and dimensions reconstructed from saved geometry")
 set_view("top",true);await get_tree().process_frame;await _capture_native("native-outline-10-80.png")
 room_fields.door_wall.value=3

func _native_enter_spin(field:SpinBox,value:String) -> void:
 field.get_line_edit().grab_focus();field.get_line_edit().text=value
 var enter=InputEventKey.new();enter.keycode=KEY_ENTER;enter.pressed=true;_qa_event(enter);await get_tree().process_frame
 enter.pressed=false;_qa_event(enter);field.get_line_edit().release_focus();await get_tree().process_frame

func _qa_pointer(point:Vector2) -> void:
 if DisplayServer.get_name()!="headless":Input.warp_mouse(point)
 var event=InputEventMouseMotion.new();event.position=point;event.global_position=point;_qa_event(event);await get_tree().process_frame

func _qa_event(event:InputEvent) -> void:
 if DisplayServer.get_name()=="headless":get_viewport().push_input(event,true)
 else:Input.parse_input_event(event)
func _catalog_logic_smoke() -> void:
 print("UNVERIFIED: headless catalog checks exercise placement callbacks, not the native pointer")
 await _outline_smoke();set_view("orbit",true);await get_tree().process_frame;await get_tree().process_frame
 var before=JSON.stringify(doc);var history=undo_stack.size();var point=_window_point(camera.unproject_position(Vector3(1.5,0,1.4)));var data=_catalog_begin("sofa")
 _catalog_update(point);_require(catalog_valid and JSON.stringify(doc)==before,"catalog logical preview preserves document")
 _catalog_drop(_scene_point(point),data);_require(doc.objects.size()==1 and undo_stack.size()==history+1,"catalog logical drop commits one object and undo step")
 undo();_require(JSON.stringify(doc)==before,"catalog logical undo restores document");redo()
 before=JSON.stringify(doc);history=undo_stack.size();data=_catalog_begin("chair");_catalog_update(point)
 _require(not catalog_valid and status.text.begins_with("Blocked by"),"catalog logical invalid hover explains collision")
 _catalog_drop(_scene_point(point),data);_catalog_end();_require(JSON.stringify(doc)==before and undo_stack.size()==history,"catalog logical invalid drop has no history effect")
 data=_catalog_begin("chair");_catalog_update(Vector2(190,600));_require(not catalog_valid,"catalog logical outside viewport is invalid");_catalog_end();_require(JSON.stringify(doc)==before and undo_stack.size()==history,"catalog logical cancellation preserves document")
 point=_window_point(camera.unproject_position(Vector3(3.4,0,0.6)));data=_catalog_begin("lamp");_catalog_update(point);_catalog_drop(_scene_point(point),data)
 _require(not _object().is_empty() and _object().kind=="lamp","catalog logical floor light placement")
 _interact();var id=selected;_require(_object().on,"catalog logical light interaction")
 _require(save_scene("user://headless-catalog.kriv",false) and open_scene("user://headless-catalog.kriv"),"catalog logical save/open")
 select(id);_require(_object().on,"catalog logical light state persists")

func _studio_scenario() -> void:
 var scenario=preload("res://tools/qa/studio_scenario.gd").new()
 await scenario.run(self)

func _export_blender_scene(path: String) -> bool:
 var display_solid := solid_view
 if display_solid:
  solid_view=false
  _update_shading()
 var bridge=preload("res://src/blender_scene.gd")
 var result: Error=bridge.write(path,architecture,items,camera,sun,fill,cutaway)
 if display_solid:
  solid_view=true
  _update_shading()
 if result!=OK:
  _message("Could not export the Blender scene: "+error_string(result))
  return false
 _message("Exported "+path.get_file())
 return true

func _workbench_scenario() -> void:
 var scenario=preload("res://tools/qa/workbench_scenario.gd").new()
 await scenario.run(self)

func _dpi_scenario() -> void:
 await get_tree().create_timer(0.6).timeout
 _set_workspace_view(0)
 await get_tree().process_frame
 await _capture_native("dpi-plan.png")
 var display_scale := DisplayServer.screen_get_scale(DisplayServer.SCREEN_OF_MAIN_WINDOW)
 var logical := get_viewport().get_visible_rect().size
 var actual := get_window().size
 var canvas_scale := ui.get_viewport_transform().get_scale()
 var info := {"display":DisplayServer.get_name(),"monitor_scale":display_scale,
  "ui_scale":get_window().content_scale_factor,"input_transform_scale":str(canvas_scale),
  "logical":str(logical),"window_buffer":str(actual),"canvas":str(scene_container.size)}
 print("KRIV_DPI ",JSON.stringify(info))
 var result:=FileAccess.open(evidence_root.path_join("dpi-qa.json"),FileAccess.WRITE)
 result.store_string(JSON.stringify(info,"  "))
 _require(display_scale>=1.99 and get_window().content_scale_factor>=1.99 and canvas_scale.x>=1.99, "Wayland 200% input and canvas use logical units")
 _require(scene_container.size.x>=420 and scene_container.size.y>=160, "compact high-DPI mode keeps a usable canvas")
 get_tree().quit(0 if clean_error_count==0 else 1)
