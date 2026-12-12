extends RefCounted

static func write(path: String, architecture: Node3D, items: Node3D, camera: Camera3D, sun: DirectionalLight3D, fill: DirectionalLight3D, cutaway: bool) -> Error:
 var output := Node3D.new()
 output.name = "kriv"
 for group in [architecture, items]:
  for child: Node3D in group.get_children():
   var role := str(child.get_meta("role", "furniture" if group == items else "architecture"))
   var hide: bool = cutaway and (role == "ceiling" or child.get_meta("cutaway", false) or (child.name == "WindowOpening" and not child.visible))
   var name_prefix := "Cutaway_" if hide else ""
   var destination := Node3D.new()
   destination.name = name_prefix + String(child.name)
   output.add_child(destination,true)
   for node in child.find_children("*", "MeshInstance3D", true, false):
    _copy_mesh(node, destination, name_prefix, role)
   for node in child.find_children("*", "Light3D", true, false):
    _copy_light(node, destination, name_prefix)
 for light in [sun, fill]:
  _copy_light(light, output, "")
 var view := Camera3D.new()
 view.name = "kriv_View"
 view.transform = camera.global_transform
 view.fov = camera.fov
 view.keep_aspect = camera.keep_aspect
 view.projection = camera.projection
 view.size = camera.size
 view.near = camera.near
 view.far = camera.far
 output.add_child(view)
 var exporter := GLTFDocument.new()
 var state := GLTFState.new()
 var error := exporter.append_from_scene(output,state)
 if error == OK:
  error = exporter.write_to_filesystem(state,path)
 output.free()
 return error

static func _copy_mesh(source: MeshInstance3D, destination: Node3D, prefix: String, role: String) -> void:
 if source.mesh == null:
  return
 var instance := MeshInstance3D.new()
 instance.name = prefix + role.capitalize() + "_" + String(source.name)
 instance.mesh = source.mesh
 instance.transform = source.global_transform
 var mat: Material = source.get_meta("material_view", [source.material_override])[0]
 if mat is ShaderMaterial:
  var simplified := StandardMaterial3D.new()
  simplified.albedo_color = mat.get_shader_parameter("tint")
  simplified.roughness = float(mat.get_shader_parameter("rough"))
  var glow: Variant = mat.get_shader_parameter("glow")
  if glow is float and glow > 0:
   simplified.emission_enabled = true
   simplified.emission = simplified.albedo_color
   simplified.emission_energy_multiplier = glow
  instance.material_override = simplified
 else:
  instance.material_override = mat
 destination.add_child(instance,true)

static func _copy_light(source: Light3D, destination: Node3D, prefix: String) -> void:
 var original_visibility: bool = source.get_meta("rendered_light", source.visible)
 if not original_visibility:
  return
 var light := source.duplicate() as Light3D
 light.name = prefix + String(source.name)
 light.visible = true
 light.transform = source.global_transform
 destination.add_child(light,true)
