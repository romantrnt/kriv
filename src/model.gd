class_name KrivModel
extends RefCounted

const CATALOG = [
 {"kind":"sofa","name":"Sofa","w":2.1,"d":0.9,"h":0.85,"color":"#be674a"},
 {"kind":"table","name":"Table","w":1.2,"d":0.7,"h":0.42,"color":"#a38e55"},
 {"kind":"chair","name":"Armchair","w":0.78,"d":0.8,"h":0.92,"color":"#6b9290"},
 {"kind":"bed","name":"Bed","w":1.6,"d":2.0,"h":0.62,"color":"#b8aa8d"},
 {"kind":"shelf","name":"Bookshelf","w":1.2,"d":0.42,"h":1.7,"color":"#738b80"},
 {"kind":"lamp","name":"Floor lamp","w":0.45,"d":0.45,"h":1.5,"color":"#d9ad58"},
 {"kind":"plant","name":"Plant","w":0.65,"d":0.65,"h":1.25,"color":"#456952"},
 {"kind":"rug","name":"Rug","w":2.4,"d":1.7,"h":0.015,"color":"#9a685b","solid":false},
 {"kind":"desk","name":"Desk","w":1.3,"d":0.65,"h":0.76,"color":"#98704b"},
 {"kind":"cabinet","name":"Sideboard","w":1.5,"d":0.42,"h":0.72,"color":"#987059"},
 {"kind":"side_table","name":"Side table","w":0.50,"d":0.50,"h":0.52,"color":"#87573a"},
 {"kind":"stool","name":"Stool","w":0.42,"d":0.42,"h":0.47,"color":"#68716b"},
 {"kind":"books","name":"Books","w":0.24,"d":0.17,"h":0.065,"color":"#b59e7b"},
 {"kind":"vase","name":"Vase","w":0.18,"d":0.18,"h":0.25,"color":"#567f7a"},
 {"kind":"radio","name":"Radio","w":0.32,"d":0.14,"h":0.20,"color":"#4c5558"},
 {"kind":"picture","name":"Picture","w":0.55,"d":0.045,"h":0.70,"color":"#c09a66"},
 {"kind":"block","name":"Custom block","w":1.0,"d":1.0,"h":1.0,"color":"#9b8a75"}
]
static func uid() -> String:
 return "%s-%s" % [Time.get_ticks_usec(),randi()]
static func make_object(kind:String,x:float=0,z:float=0) -> Dictionary:
 for c in CATALOG:
  if c.kind==kind:
   var o:Dictionary=c.duplicate(true)
   o.merge({"id":uid(),"x":x,"z":z,"y":0.004 if kind=="rug" else 0.0,"angle":0.0,"on":false})
   return o
 return {}
static func demo() -> Dictionary:
 var doc:Dictionary=JSON.parse_string(FileAccess.get_file_as_string("res://assets/demo.kriv"))
 return doc
static func v(p:Array) -> Vector2:
 return Vector2(float(p[0]),float(p[1]))
static func polygon(points:Array) -> PackedVector2Array:
 var result=PackedVector2Array()
 for p in points: result.append(v(p))
 return result
static func area(points:Array) -> float:
 var sum:float=0
 for i in points.size(): sum+=v(points[i]).cross(v(points[(i+1)%points.size()]))
 return absf(sum)*0.5
static func bounds(points:Array) -> Rect2:
 var b=Rect2(v(points[0]),Vector2.ZERO)
 for p in points: b=b.expand(v(p))
 return b
static func corners(o:Dictionary,pad:float=0.0) -> PackedVector2Array:
 var result=PackedVector2Array()
 var a=deg_to_rad(float(o.angle));var c=cos(a);var s=sin(a)
 for p in [Vector2(-1,-1),Vector2(1,-1),Vector2(1,1),Vector2(-1,1)]:
  var x=p.x*(float(o.w)*0.5+pad);var z=p.y*(float(o.d)*0.5+pad)
  result.append(Vector2(float(o.x)+x*c+z*s,float(o.z)-x*s+z*c))
 return result
static func overlap(a:Dictionary,b:Dictionary) -> bool:
 var pa=corners(a);var pb=corners(b)
 for p in [pa,pb]:
  for i in 2:
   var edge:Vector2=p[i+1]-p[i];var n=Vector2(-edge.y,edge.x)
   var amin:float=INF;var amax:float=-INF;var bmin:float=INF;var bmax:float=-INF
   for q in pa: amin=minf(amin,q.dot(n));amax=maxf(amax,q.dot(n))
   for q in pb: bmin=minf(bmin,q.dot(n));bmax=maxf(bmax,q.dot(n))
   if amax<=bmin+0.000001 or bmax<=amin+0.000001: return false
 return true
static func walls(room:Dictionary) -> Array:
 var result:Array=[]
 for i in room.points.size():
  var d:Dictionary={}
  for door in room.doors:
   if int(door.wall)==i:d=door
  result.append({"a":room.points[i],"b":room.points[(i+1)%room.points.size()],"door":d,"windows":room.get("windows",[]).filter(func(w):return int(w.wall)==i),"index":i})
 for w in room.partitions:
  var n:Dictionary=w.duplicate(true);n["index"]=result.size()
  if not n.has("door"):n["door"]={}
  result.append(n)
 return result
static func wall_boxes(room:Dictionary) -> Array:
 var result:Array=[]
 for wall in walls(room):
  var a=v(wall.a);var b=v(wall.b);var length=a.distance_to(b);var direction=(b-a)/length
  var openings:Array=[]
  if not wall.door.is_empty():openings.append({"offset":wall.door.offset,"width":wall.door.width,"sill":0.0,"height":wall.door.height})
  openings.append_array(wall.get("windows",[]))
  var cuts:Array=[0.0,length]
  for hole in openings:cuts.append(float(hole.offset)-float(hole.width)*0.5);cuts.append(float(hole.offset)+float(hole.width)*0.5)
  cuts.sort()
  for i in range(cuts.size()-1):
   var x0:float=cuts[i];var x1:float=cuts[i+1]
   if x1-x0<0.001:continue
   var mid:float=(x0+x1)*0.5;var spans:Array=[[0.0,float(room.height)]]
   for hole in openings:
    if mid<float(hole.offset)-float(hole.width)*0.5 or mid>float(hole.offset)+float(hole.width)*0.5:continue
    var next:Array=[];var low=float(hole.get("sill",0));var high=low+float(hole.height)
    for span in spans:
     if low>span[0]:next.append([span[0],minf(low,span[1])])
     if high<span[1]:next.append([maxf(high,span[0]),span[1]])
    spans=next
   for span in spans:
    if float(span[1])-float(span[0])<0.001:continue
    var pos=a+direction*mid
    result.append({"x":pos.x,"z":pos.y,"w":x1-x0+0.002,"d":float(room.thickness),"h":float(span[1])-float(span[0]),"y":span[0],"angle":-rad_to_deg(direction.angle()),"wall":wall.index})
 return result
static func issues(doc:Dictionary,o:Dictionary) -> Array:
 var result:Array=[];var room:Dictionary=doc.room;var poly=polygon(room.points);var cs=corners(o)
 if float(o.y)<-0.0001 or float(o.y)+float(o.h)>float(room.height)+0.001:result.append("Floor or ceiling")
 for p in cs:
  if not Geometry2D.is_point_in_polygon(p,poly):result.append("Outside the room");break
 for i in cs.size():
  for j in poly.size():
   var hit=Geometry2D.segment_intersects_segment(cs[i],cs[(i+1)%4],poly[j],poly[(j+1)%poly.size()])
   if hit!=null and not result.has("Outside the room"):result.append("Outside the room")
 if not o.get("solid",true):return result
 for w in wall_boxes(room):
  if float(o.y)<float(w.y)+float(w.h)-0.0001 and float(o.y)+float(o.h)>float(w.y)+0.0001 and overlap(o,w):
   result.append("Wall or opening");break
 for other in doc.objects:
  if other.id==o.id or not other.get("solid",true):continue
  if float(o.y)<float(other.y)+float(other.h)-0.0001 and float(o.y)+float(o.h)>float(other.y)+0.0001 and overlap(o,other):result.append(other.name)
 return result
static func snap(doc:Dictionary,o:Dictionary,step:float=0.1) -> Dictionary:
 var n:Dictionary=o.duplicate(true);n.x=snappedf(float(n.x),step);n.z=snappedf(float(n.z),step)
 var best:float=0.13;var label="Grid %.2f m" % step
 for wall in walls(doc.room):
  var a=v(wall.a);var b=v(wall.b);var dir=(b-a).normalized();var normal=Vector2(-dir.y,dir.x)
  var p=Vector2(n.x,n.z);var t=(p-a).dot(dir)
  if t<0 or t>a.distance_to(b):continue
  var extent:float=0.0
  for c in corners(n):extent=maxf(extent,absf((c-p).dot(normal)))
  var distance=(p-a).dot(normal);var delta=signf(distance)*(extent+float(doc.room.thickness)*0.5)-distance
  if absf(delta)<best:
   var candidate:Dictionary=n.duplicate(true);var q=p+normal*delta;candidate.x=q.x;candidate.z=q.y
   if issues(doc,candidate).is_empty():n=candidate;best=absf(delta);label="Wall edge · 0 m"
 return {"object":n,"label":label}
static func sweep(doc:Dictionary,start:Dictionary,target:Dictionary) -> Dictionary:
 if not issues(doc,start).is_empty():return target
 var distance=Vector2(start.x,start.z).distance_to(Vector2(target.x,target.z))
 var steps=mini(400,maxi(1,maxi(ceili(distance/0.04),ceili(absf(float(target.angle)-float(start.angle))/4.0))))
 var last:Dictionary=start
 for i in range(1,steps+1):
  var t=float(i)/steps;var n:Dictionary=target.duplicate(true)
  n.x=lerpf(float(start.x),float(target.x),t);n.z=lerpf(float(start.z),float(target.z),t)
  n.angle=lerpf(float(start.angle),float(target.angle),t);n.y=maxf(float(start.y),float(target.y))
  if not issues(doc,n).is_empty():return last
  last=n
 return target if issues(doc,target).is_empty() else last
static func find_space(doc:Dictionary,o:Dictionary) -> Dictionary:
 var b=bounds(doc.room.points)
 var z=b.position.y+0.5
 while z<b.end.y:
  var x=b.position.x+0.5
  while x<b.end.x:
   var n:Dictionary=o.duplicate(true);n.x=x;n.z=z
   if issues(doc,n).is_empty():return n
   x+=0.25
  z+=0.25
 return {}
static func offsets(doc:Dictionary,o:Dictionary) -> Array:
 var result:Array=[];var cs=corners(o)
 for wall in walls(doc.room).slice(0,doc.room.points.size()):
  var a=v(wall.a);var b=v(wall.b);var distance:float=INF
  for p in cs:distance=minf(distance,p.distance_to(Geometry2D.get_closest_point_to_segment(p,a,b)))
  for i in 4:
   distance=minf(distance,a.distance_to(Geometry2D.get_closest_point_to_segment(a,cs[i],cs[(i+1)%4])))
   distance=minf(distance,b.distance_to(Geometry2D.get_closest_point_to_segment(b,cs[i],cs[(i+1)%4])))
  result.append(maxf(0,distance-float(doc.room.thickness)*0.5))
 return result
static func with_wall_gap(doc:Dictionary,o:Dictionary,index:int,gap:float) -> Dictionary:
 if index<0 or index>=doc.room.points.size() or gap<0:return {"error":"Choose a wall and a non-negative gap"}
 var wall:Dictionary=walls(doc.room)[index];var a=v(wall.a);var b=v(wall.b);var direction=(b-a).normalized();var normal=Vector2(-direction.y,direction.x)
 if not Geometry2D.is_point_in_polygon((a+b)*0.5+normal*0.01,polygon(doc.room.points)):normal=-normal
 var nearest:float=INF
 for point in corners(o):nearest=minf(nearest,(point-a).dot(normal))
 var delta=gap+float(doc.room.thickness)*0.5-nearest
 var next:Dictionary=o.duplicate(true);next.x=float(o.x)+normal.x*delta;next.z=float(o.z)+normal.y*delta
 if absf(float(offsets(doc,next)[index])-gap)>0.001:return {"error":"Object is beyond this wall. Choose another wall"}
 var errors=issues(doc,next)
 if not errors.is_empty():return {"error":"Blocked by "+", ".join(errors)}
 return {"object":next,"error":""}
static func measure(a:Vector2,b:Vector2) -> Dictionary:
 return {"distance":a.distance_to(b),"dx":b.x-a.x,"dz":b.y-a.y,"angle":rad_to_deg((b-a).angle())}
static func validate_room(room:Dictionary) -> String:
 if not room.has_all(["points","height","thickness","doors","partitions"]):return "Missing outline, height or doors"
 if not room.doors is Array or not room.partitions is Array:return "Expected arrays for doors and partitions"
 if not numeric(room.height) or not numeric(room.thickness):return "Invalid height or thickness"
 if not room.points is Array or room.points.size()<3 or room.points.size()>24:return "Expected 3–24 vertices"
 if float(room.height)<2 or float(room.height)>6:return "Height must be 2–6 m"
 if float(room.thickness)<0.06 or float(room.thickness)>0.5:return "Wall thickness must be 6–50 cm"
 for p in room.points:
  if not p is Array or p.size()!=2:return "A vertex must be [x,z]"
  if not numeric(p[0]) or not numeric(p[1]):return "Invalid vertex coordinate"
  if absf(float(p[0]))>30 or absf(float(p[1]))>30:return "Vertices must be within ±30 m"
 if area(room.points)<1:return "Floor area must be at least 1 m²"
 var door_walls: Dictionary = {}
 for door in room.doors:
  if not door is Dictionary or not door.has_all(["wall","offset","width","height"]):return "Incomplete door"
  if not numeric(door.wall) or int(door.wall)!=float(door.wall) or int(door.wall)<0 or int(door.wall)>=room.points.size():return "Door wall index is out of range"
  if door_walls.has(int(door.wall)):return "A wall supports one hinged door"
  for key in ["offset","width","height"]:
   if not numeric(door[key]):return "Invalid door dimension"
  door_walls[int(door.wall)] = true
 if not room.get("windows",[]) is Array:return "Windows must be an array"
 if room.get("windows",[]).size()>32:return "Maximum 32 windows"
 for window in room.get("windows",[]):
  if not window is Dictionary or not window.has_all(["wall","offset","width","sill","height"]):return "Window needs wall, offset, width, sill and height"
  for key in ["wall","offset","width","sill","height"]:
   if not numeric(window[key]):return "Invalid window number"
  if float(window.wall)!=int(window.wall) or int(window.wall)<0 or int(window.wall)>=room.points.size():return "Window wall index is out of range"
  var length=v(room.points[int(window.wall)]).distance_to(v(room.points[(int(window.wall)+1)%room.points.size()]))
  if float(window.width)<0.2 or float(window.height)<0.2 or float(window.sill)<0.1 or float(window.sill)+float(window.height)>float(room.height)-0.1:return "Window dimensions exceed wall height"
  if float(window.offset)-float(window.width)*0.5<0.1 or float(window.offset)+float(window.width)*0.5>length-0.1:return "Window extends beyond wall ends"
 for index in room.get("windows", []).size():
  var window: Dictionary = room.windows[index]
  var same:Array=room.windows.slice(index + 1)
  for door in room.doors:same.append({"wall":door.wall,"offset":door.offset,"width":door.width,"sill":0.0,"height":door.height})
  for other in same:
   if int(other.wall)==int(window.wall) and absf(float(other.offset)-float(window.offset))<(float(other.width)+float(window.width))*0.5-0.0001 and float(window.sill)<float(other.get("sill",0))+float(other.height)-0.0001 and float(window.sill)+float(window.height)>float(other.get("sill",0))+0.0001:return "Window overlaps another opening"
 var poly=polygon(room.points)
 for w in room.partitions:
  if not w is Dictionary or not w.has_all(["a","b"]) or not w.a is Array or not w.b is Array or w.a.size()!=2 or w.b.size()!=2:return "Partition endpoints a and b must be [x,z]"
  for entry in w.a + w.b:
   if not numeric(entry) or absf(float(entry))>30:return "Partition coordinates must be within ±30 m"
  if w.has("door") and not w.door is Dictionary:return "Incomplete partition door"
  var length=v(w.a).distance_to(v(w.b))
  if length<0.2:return "Partition must be at least 20 cm"
  for step in range(ceili(length/0.1)+1):
   var p=v(w.a).lerp(v(w.b),float(step)/ceili(length/0.1));var on_boundary=false
   for i in poly.size():
    if p.distance_to(Geometry2D.get_closest_point_to_segment(p,poly[i],poly[(i+1)%poly.size()]))<0.002:on_boundary=true;break
   if not on_boundary and not Geometry2D.is_point_in_polygon(p,poly):return "Partition extends outside the room"
 for i in poly.size():
  if poly[i].distance_to(poly[(i+1)%poly.size()])<0.2:return "Wall is too short"
  for j in range(i+1,poly.size()):
   if j==i+1 or i==0 and j==poly.size()-1:continue
   if Geometry2D.segment_intersects_segment(poly[i],poly[(i+1)%poly.size()],poly[j],poly[(j+1)%poly.size()])!=null:return "Room outline intersects itself"
 for wall in walls(room):
  var length=v(wall.a).distance_to(v(wall.b))
  if length<0.2:return "Partition must be at least 20 cm"
  if not wall.door.is_empty():
   var d:Dictionary=wall.door
   if not d.has_all(["width","height","offset"]):return "Door dimensions are missing"
   for key in ["width", "height", "offset"]:
    if not numeric(d[key]):return "Invalid door dimension"
   if d.has("angle") and not numeric(d.angle):return "Invalid door angle"
   if float(d.width)<0.5 or float(d.height)<1.8 or float(d.height)>float(room.height):return "Invalid door"
   if float(d.offset)-float(d.width)*0.5<0.05 or float(d.offset)+float(d.width)*0.5>length-0.05:return "Door extends beyond the wall"
 return ""
static func numeric(value:Variant) -> bool:
 return (value is int or value is float) and is_finite(float(value))
static func validate(doc:Dictionary) -> String:
 if doc.get("version",0)!=1 or doc.get("units","")!="m":return "Expected a version 1 scene in metres"
 if not doc.has_all(["room","objects","assets","name"]):return "Incomplete document"
 if not doc.room is Dictionary or not doc.objects is Array or not doc.assets is Dictionary or not doc.name is String:return "Invalid document fields"
 var error=validate_room(doc.room)
 if not error.is_empty():return error
 if doc.objects.size()>300:return "Maximum 300 objects"
 var ids:Dictionary={}
 for o in doc.objects:
  if not o is Dictionary or not o.has_all(["id","kind","name","x","y","z","w","d","h","angle","color"]):return "Incomplete object"
  for key in ["id","kind","name","color"]:
   if not o[key] is String:return "Invalid object field"
  if o.has("brightness") and not numeric(o.brightness):return "Invalid lamp brightness"
  if ids.has(o.id):return "Duplicate object ID"
  ids[o.id]=true
  for k in ["x","y","z","w","d","h","angle"]:
   if not numeric(o[k]):return "Invalid number"
  for k in ["w","d","h"]:
   if float(o[k])<0.001 or float(o[k])>30:return "Dimensions are out of range"
  if o.kind=="import" and not doc.assets.has(o.get("asset","")):return "Embedded GLB is missing"
 return ""
static func passage(doc:Dictionary,width:float=0.8) -> Dictionary:
 var b=bounds(doc.room.points);var step:float=0.15;var cells:Dictionary={};var ws=wall_boxes(doc.room)
 for iz in ceili(b.size.y/step):
  for ix in ceili(b.size.x/step):
   var o={"id":"walker","name":"walker","x":b.position.x+(ix+0.5)*step,"z":b.position.y+(iz+0.5)*step,"y":0.0,"w":width,"d":width,"h":1.8,"angle":0.0}
   var blocked=false
   for p in corners(o):
    if not Geometry2D.is_point_in_polygon(p,polygon(doc.room.points)):blocked=true;break
   if blocked:continue
   for w in ws:
    if float(w.y)<1.8 and overlap(o,w):blocked=true;break
   if blocked:continue
   for f in doc.objects:
    if f.get("solid",true) and float(f.y)<1.8 and overlap(o,f):blocked=true;break
   if not blocked:cells[Vector2i(ix,iz)]=Vector2(o.x,o.z)
 if doc.room.doors.is_empty():return {"entry":false,"total":cells.size(),"cells":[]}
 var door:Dictionary=doc.room.doors[0];var wall:Dictionary=walls(doc.room)[int(door.wall)]
 var a=v(wall.a);var direction=(v(wall.b)-a).normalized();var p=a+direction*float(door.offset)
 var nearest=Vector2i(-999,-999);var distance:float=INF
 for key in cells:
  var d:float=cells[key].distance_to(p)
  if d<distance:distance=d;nearest=key
 if float(door.width)<width or distance>width*0.5+0.3:return {"entry":false,"total":cells.size(),"cells":[]}
 var queue:Array=[nearest];var seen:Dictionary={nearest:true};var n:int=0
 while n<queue.size():
  var cell:Vector2i=queue[n];n+=1
  for delta in [Vector2i(1,0),Vector2i(-1,0),Vector2i(0,1),Vector2i(0,-1)]:
   var next:Vector2i=cell+delta
   if cells.has(next) and not seen.has(next):seen[next]=true;queue.append(next)
 var points:Array=[]
 for key in queue:points.append(cells[key])
 return {"entry":true,"total":cells.size(),"cells":points}

static func door_geometry(room:Dictionary,door:Dictionary,angle:float) -> Dictionary:
 return door_leaf(room, int(door.wall), door, angle)
static func door_leaf(room:Dictionary, index:int, door:Dictionary, angle:float) -> Dictionary:
 var wall:Dictionary
 if index < room.points.size():
  wall = {"a": room.points[index], "b": room.points[(index + 1) % room.points.size()]}
 else:
  wall = room.partitions[index - room.points.size()]
 var a=v(wall.a);var direction=(v(wall.b)-a).normalized();var hinge=a+direction*(float(door.offset)-float(door.width)*0.5)
 var normal=Vector2(-direction.y,direction.x)
 var inside=index >= room.points.size() or Geometry2D.is_point_in_polygon(a.lerp(v(wall.b),0.5)+normal*0.01,polygon(room.points))
 var sign_open:float=1.0 if inside else -1.0
 var current=direction.rotated(deg_to_rad(angle)*sign_open);var center=hinge+current*float(door.width)*0.5
 return {"hinge":hinge,"direction":current,"x":center.x,"z":center.y,"y":0.0,"w":float(door.width),"d":0.035,"h":float(door.height),"angle":-rad_to_deg(current.angle())}
static func door_sweep(doc:Dictionary,door_index:int=0) -> Dictionary:
 if doc.room.doors.is_empty():return {"clear":true,"closed":[],"open":[],"hits":[],"bound":0.0}
 var door:Dictionary=doc.room.doors[door_index]
 return door_sweep_at(doc, int(door.wall), door)
static func door_sweep_at(doc:Dictionary, wall:int, door:Dictionary) -> Dictionary:
 var hit_ids:Dictionary={};var hits:Array=[];var endpoints:Array=[[],[]]
 var obstacles: Array = doc.objects.duplicate()
 # The simplified pivot is on the opening edge, so its own jamb is ignored.
 # All other wall solids, including interrupted partition courses, participate.
 for box in wall_boxes(doc.room):
  if int(box.wall) == wall:
   continue
  var index := int(box.wall)
  var outline_count: int = doc.room.points.size()
  box.id = "wall-%d" % index
  box.name = "Wall %d" % (index + 1) if index < outline_count else "Partition %d" % (index - outline_count + 1)
  obstacles.append(box)
 # Nearest sample is <=0.25 degrees away. Inflation by the maximum chord
 # displacement covers every intermediate position, not only the 181 samples.
 var pad:float=float(door.width)*2.0*sin(deg_to_rad(0.25)*0.5)+0.0001
 for i in 181:
  var angle=float(i)*0.5;var leaf=door_leaf(doc.room,wall,door,angle)
  for o in obstacles:
   if not o.get("solid",true) or float(o.y)>=float(door.height) or float(o.y)+float(o.h)<=0:continue
   if i==0 and overlap(o,leaf):endpoints[0].append(o.id)
   if i==180 and overlap(o,leaf):endpoints[1].append(o.id)
   var envelope:Dictionary=leaf.duplicate(true);envelope.w+=pad*2.0;envelope.d+=pad*2.0
   if overlap(o,envelope) and not hit_ids.has(o.id):hit_ids[o.id]=true;hits.append({"id":o.id,"name":o.name,"angle":angle})
 return {"clear":hits.is_empty(),"closed":endpoints[0],"open":endpoints[1],"hits":hits,"bound":pad,"sweep_degrees":90,"step_degrees":0.5}
