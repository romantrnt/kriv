class_name KrivFurniture
extends RefCounted
const SURFACE=preload("res://src/surface.gdshader")
static var materials:Dictionary={}
static func material(color:String,kind:int=0) -> ShaderMaterial:
 var key=color+str(kind)
 if not materials.has(key):
  var m=ShaderMaterial.new();m.shader=SURFACE;m.set_shader_parameter("tint",Color(color));m.set_shader_parameter("surface_kind",kind);m.set_shader_parameter("rough",0.35 if kind==3 else 0.78);materials[key]=m
 return materials[key]
static func rounded_mesh(size:Vector3,radius:float=0.035) -> ArrayMesh:
 var st=SurfaceTool.new();st.begin(Mesh.PRIMITIVE_TRIANGLES)
 var r=minf(radius,minf(size.x,minf(size.y,size.z))*0.45);var half=size*0.5;var inner=half-Vector3.ONE*r
 var axes=[ [Vector3.RIGHT,Vector3.BACK,Vector3.UP], [Vector3.LEFT,Vector3.FORWARD,Vector3.UP], [Vector3.UP,Vector3.RIGHT,Vector3.BACK], [Vector3.DOWN,Vector3.RIGHT,Vector3.FORWARD], [Vector3.BACK,Vector3.LEFT,Vector3.UP], [Vector3.FORWARD,Vector3.RIGHT,Vector3.UP] ]
 for face in axes:
  var normal:Vector3=face[0];var u:Vector3=face[1];var v:Vector3=face[2];var hu=absf(u.dot(half));var hv=absf(v.dot(half))
  var us=[-hu,-hu+r*0.5858,-hu+r,0.0,hu-r,hu-r*0.5858,hu]
  var vs=[-hv,-hv+r*0.5858,-hv+r,0.0,hv-r,hv-r*0.5858,hv]
  for iy in 6:
   for ix in 6:
    for delta in [Vector2i(0,0),Vector2i(1,1),Vector2i(1,0),Vector2i(0,0),Vector2i(0,1),Vector2i(1,1)]:
     var x:float=us[ix+delta.x];var y:float=vs[iy+delta.y];var p:Vector3=normal*half+u*x+v*y
     var q=Vector3(clampf(p.x,-inner.x,inner.x),clampf(p.y,-inner.y,inner.y),clampf(p.z,-inner.z,inner.z));var n=(p-q).normalized()
     st.set_normal(n);st.set_uv(Vector2(x/(2*hu)+0.5,y/(2*hv)+0.5));st.add_vertex(q+n*r)
 return st.commit()
static func box(parent:Node3D,size:Vector3,pos:Vector3,color:String,kind:int=0,rotation:Vector3=Vector3.ZERO,radius:float=0.025) -> MeshInstance3D:
 var node=MeshInstance3D.new();node.mesh=rounded_mesh(size,radius);node.material_override=material(color,kind);node.position=pos;node.rotation=rotation;parent.add_child(node);return node
static func cylinder(parent:Node3D,rt:float,rb:float,height:float,pos:Vector3,color:String,kind:int=0) -> MeshInstance3D:
 var node=MeshInstance3D.new();var mesh=CylinderMesh.new();mesh.top_radius=rt;mesh.bottom_radius=rb;mesh.height=height;mesh.radial_segments=24;node.mesh=mesh;node.material_override=material(color,kind);node.position=pos;parent.add_child(node);return node
static func cushion(parent:Node3D,size:Vector3,pos:Vector3,color:String,rotation:Vector3=Vector3.ZERO) -> MeshInstance3D:
 var node=MeshInstance3D.new();var mesh=SphereMesh.new();mesh.radius=0.5;mesh.height=1.0;mesh.radial_segments=28;mesh.rings=16;node.mesh=mesh;node.scale=size;node.position=pos;node.rotation=rotation;node.material_override=material(color,2);parent.add_child(node);return node
static func create(o:Dictionary) -> Node3D:
 var root=Node3D.new();var c:String=o.color;var dark="#252e2d";var wood="#725039"
 match o.kind:
  "sofa":
   box(root,Vector3(2.04,0.20,0.82),Vector3(0,0.27,0),c,2)
   box(root,Vector3(2.0,0.40,0.17),Vector3(0,0.65,-0.335),c,2,Vector3(0.05,0,0.015),0.07)
   for x in [-0.94,0.94]:cushion(root,Vector3(0.22,0.42,0.88),Vector3(x,0.50,0),c,Vector3(0,0,x*0.016))
   for x in [-0.44,0.44]:
    box(root,Vector3(0.86,0.16,0.65),Vector3(x,0.43,0.045),"#cb7858",2,Vector3(0,0,x*0.01),0.06)
    box(root,Vector3(0.84,0.32,0.14),Vector3(x,0.64,-0.22),c,2,Vector3(0.12,0,x*0.02),0.05)
   box(root,Vector3(0.34,0.31,0.13),Vector3(-0.62,0.68,-0.08),"#929f9b",2,Vector3(0.08,0.1,-0.18),0.055)
   for x in [-0.83,0.83]:
    for z in [-0.30,0.30]:cylinder(root,0.025,0.02,0.19,Vector3(x,0.095,z),dark,3)
  "table":
   box(root,Vector3(1.19,0.055,0.69),Vector3(0,0.392,0),c,1,Vector3(0,0.025,0),0.06)
   for p in [Vector2(-0.43,-0.22),Vector2(0.43,-0.22),Vector2(0,0.24)]:box(root,Vector3(0.045,0.37,0.055),Vector3(p.x,0.185,p.y),wood,1,Vector3(0.02,0,-p.x*0.12))
  "chair":
   box(root,Vector3(0.64,0.15,0.60),Vector3(0,0.35,0),c,2,Vector3.ZERO,0.07)
   box(root,Vector3(0.70,0.22,0.66),Vector3(0,0.45,0.03),c,2,Vector3.ZERO,0.09)
   box(root,Vector3(0.69,0.65,0.18),Vector3(0,0.59,-0.25),c,2,Vector3(-0.12,0,0.02),0.08)
   for x in [-0.33,0.33]:box(root,Vector3(0.16,0.30,0.72),Vector3(x,0.51,0.0),c,2,Vector3(0.04,0,-x*0.03),0.07)
   for x in [-0.25,0.25]:
    for z in [-0.24,0.24]:box(root,Vector3(0.045,0.27,0.05),Vector3(x,0.135,z),wood,1,Vector3(0.03,0,-x*0.14))
  "desk":
   box(root,Vector3(1.3,0.045,0.65),Vector3(0,0.7375,0),c,1,Vector3.ZERO,0.022)
   for x in [-0.53,0.53]:
    for z in [-0.23,0.23]:box(root,Vector3(0.045,0.71,0.045),Vector3(x,0.355,z),wood,1,Vector3(0.02,0,-x*0.04))
   box(root,Vector3(0.42,0.10,0.46),Vector3(0.35,0.66,0),c,1)
   box(root,Vector3(0.12,0.014,0.025),Vector3(0.35,0.65,0.245),dark,3)
  "cabinet":
   box(root,Vector3(1.46,0.46,0.40),Vector3(0,0.43,0),c,1)
   box(root,Vector3(1.5,0.045,0.42),Vector3(0,0.6975,0),c,1,Vector3.ZERO,0.035)
   for x in [-0.49,0,0.49]:
    box(root,Vector3(0.47,0.40,0.025),Vector3(x,0.43,0.212),"#a77759",1)
    cylinder(root,0.012,0.012,0.028,Vector3(x+0.15,0.43,0.24),dark,3).rotation.x=PI/2
   for x in [-0.60,0.60]:
    for z in [-0.13,0.13]:box(root,Vector3(0.055,0.20,0.055),Vector3(x,0.10,z),wood,1,Vector3(0.02,0,x*0.1))
  "side_table":
   cylinder(root,0.25,0.25,0.035,Vector3(0,0.5025,0),c,1)
   for i in 3:
    var a=float(i)*TAU/3.0;box(root,Vector3(0.035,0.49,0.045),Vector3(cos(a)*0.16,0.245,sin(a)*0.16),wood,1,Vector3(0.06,0,-cos(a)*0.08))
  "stool":
   cylinder(root,0.21,0.19,0.065,Vector3(0,0.4375,0),c,2)
   for x in [-0.13,0.13]:
    for z in [-0.13,0.13]:box(root,Vector3(0.035,0.40,0.035),Vector3(x,0.20,z),wood,1,Vector3(z*0.25,0,-x*0.25))
   box(root,Vector3(0.29,0.024,0.024),Vector3(0,0.16,0.13),wood,1)
  "books":
   for i in 3:
    var col=["#887d60","#52777d",c][i];var y=0.010+i*0.021
    box(root,Vector3(0.23,0.018,0.16),Vector3(i*0.004,y,0),col,0,Vector3(0,(i-1)*0.08,0),0.002)
    box(root,Vector3(0.219,0.012,0.157),Vector3(i*0.004,y+0.001,0.003),"#d1c7ad",0,Vector3(0,(i-1)*0.08,0),0.001)
  "vase":
   cylinder(root,0.038,0.045,0.045,Vector3(0,0.0225,0),c)
   cylinder(root,0.09,0.045,0.10,Vector3(0,0.095,0),c)
   cylinder(root,0.035,0.09,0.09,Vector3(0,0.19,0),c)
   cylinder(root,0.041,0.035,0.015,Vector3(0,0.2425,0),c)
   cylinder(root,0.029,0.029,0.001,Vector3(0,0.2501,0),"#303f3e")
  "radio":
   box(root,Vector3(0.32,0.20,0.14),Vector3(0,0.10,0),c,0,Vector3.ZERO,0.035)
   box(root,Vector3(0.17,0.13,0.009),Vector3(-0.055,0.095,0.073),"#282e2e",2,Vector3.ZERO,0.004)
   for y in [0.055,0.075,0.095,0.115,0.135]:box(root,Vector3(0.145,0.004,0.002),Vector3(-0.055,y,0.079),"#626762",3,Vector3.ZERO,0.001)
   for x in [0.073,0.122]:cylinder(root,0.012,0.012,0.014,Vector3(x,0.10,0.083),"#c1b590",3).rotation.x=PI/2
   box(root,Vector3(0.12,0.02,0.009),Vector3(0.075,0.152,0.075),"#aaab83")
  "picture":
   box(root,Vector3(0.55,0.70,0.045),Vector3(0,0.35,0),wood,1,Vector3.ZERO,0.008)
   box(root,Vector3(0.50,0.65,0.004),Vector3(0,0.35,0.025),"#cfb996",0,Vector3.ZERO,0.001)
   var art=box(root,Vector3(0.43,0.58,0.002),Vector3(0,0.35,0.029),c,6,Vector3.ZERO,0.001);art.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
  "bed":
   box(root,Vector3(1.57,0.20,1.98),Vector3(0,0.18,0),wood,1)
   box(root,Vector3(1.55,0.20,1.94),Vector3(0,0.37,0),"#d8cfb8",2,Vector3.ZERO,0.07)
   box(root,Vector3(1.58,0.11,1.22),Vector3(0,0.50,0.33),c,2,Vector3(0,0,-0.005),0.04)
   box(root,Vector3(1.59,0.55,0.065),Vector3(0,0.32,-0.965),wood,1)
   for x in [-0.37,0.37]:box(root,Vector3(0.58,0.13,0.36),Vector3(x,0.515,-0.64),"#ddd4c0",2,Vector3(0,x*0.1,x*0.018),0.07)
   for i in 8:box(root,Vector3(0.014,0.004,1.15),Vector3(-0.66+i*0.19,0.557,0.33),"#786b57",2,Vector3.ZERO,0.001)
  "shelf":
   for x in [-0.565,0.565]:box(root,Vector3(0.065,1.68,0.4),Vector3(x,0.85,0),c,1)
   box(root,Vector3(1.16,1.65,0.035),Vector3(0,0.85,-0.19),c,1)
   for y in [0.08,0.51,1.03,1.66]:box(root,Vector3(1.19,0.045,0.42),Vector3(0,y,0),c,1)
   for i in 6:box(root,Vector3(0.085,0.35,0.27),Vector3(-0.43+i*0.14,0.71,-0.01),["#bd7650","#b1b48f","#53666d","#caad6a","#968587","#c9bea4"][i],0,Vector3(0,0,(i-2)*0.025))
   for x in [-0.28,0.28]:box(root,Vector3(0.55,0.38,0.035),Vector3(x,0.29,0.205),c,1)
   for x in [-0.07,0.07]:box(root,Vector3(0.012,0.065,0.025),Vector3(x,0.31,0.235),dark,3)
  "lamp":
   cylinder(root,0.20,0.22,0.035,Vector3(0,0.02,0),dark,3)
   cylinder(root,0.014,0.014,1.12,Vector3(0,0.59,0),dark,3)
   var shade := cylinder(root,0.12,0.225,0.30,Vector3(0,1.345,0),c,2)
   if o.get("on",false):
    var brightness := clampf(float(o.get("brightness",1.0)),0,2)
    var fabric := material(c,2).duplicate() as ShaderMaterial
    fabric.set_shader_parameter("glow",0.45*brightness)
    shade.material_override=fabric
    shade.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
    var light := OmniLight3D.new()
    light.position=Vector3(0,1.215,0)
    light.light_color=Color("#ffd4a3")
    light.light_energy=1.15*brightness
    light.omni_range=4.0
    light.shadow_enabled=true
    light.shadow_blur=2.2
    root.add_child(light)
  "plant":
   cylinder(root,0.19,0.14,0.32,Vector3(0,0.16,0),"#a66143")
   cylinder(root,0.18,0.18,0.025,Vector3(0,0.327,0),"#342f25")
   for i in 9:
    var a=i*2.399;var leaf=MeshInstance3D.new();var mesh=SphereMesh.new();mesh.height=0.45;mesh.radius=0.16;leaf.mesh=mesh;leaf.material_override=material(c);leaf.scale=Vector3(0.65,1,0.30);leaf.position=Vector3(cos(a)*0.21,0.60+i*0.055,sin(a)*0.21);leaf.rotation=Vector3(0.4,a,cos(a)*0.65);root.add_child(leaf)
    cylinder(root,0.008,0.01,0.75,Vector3(cos(a)*0.055,0.62,sin(a)*0.055),"#4e6040")
  "rug":
   box(root,Vector3(2.4,0.014,1.7),Vector3(0,0.007,0),c,5,Vector3.ZERO,0.005)
  _:
   box(root,Vector3(float(o.w),float(o.h),float(o.d)),Vector3(0,float(o.h)*0.5,0),c,1)
 var aabb=bounds(root)
 var size=aabb.size
 if size.x>0 and size.y>0 and size.z>0:
  var normalization=Node3D.new()
  for child in root.get_children():root.remove_child(child);normalization.add_child(child)
  normalization.position=Vector3(-aabb.get_center().x,-aabb.position.y,-aabb.get_center().z)
  var scaled=Node3D.new();scaled.add_child(normalization);scaled.scale=Vector3(float(o.w)/size.x,float(o.h)/size.y,float(o.d)/size.z);root.add_child(scaled)
 return root
static func bounds(root:Node3D) -> AABB:
 var result=AABB();var initialized=false
 var stack:Array=[root]
 while not stack.is_empty():
  var node:Node=stack.pop_back()
  if node is MeshInstance3D:
   var transform=Transform3D.IDENTITY;var n:Node3D=node
   while n!=root and n!=null:transform=n.transform*transform;n=n.get_parent() as Node3D
   var box_aabb: AABB=transform*(node as MeshInstance3D).get_aabb()
   result=box_aabb if not initialized else result.merge(box_aabb);initialized=true
  for child in node.get_children():stack.append(child)
 return result
