extends Control
signal axis_activated(direction:Vector3)
signal orbit_started
signal orbit_dragged(delta:Vector2)
var camera:Camera3D
var tracking=false
var dragging=false
var travel=Vector2.ZERO
var candidate=Vector3.ZERO
var pointer=Vector2(-100,-100)
const AXES=[Vector3.RIGHT,Vector3.UP,Vector3.BACK]
const COLORS=[Color("#d77578"),Color("#83b87b"),Color("#799ee0")]
func _ready() -> void:
 mouse_filter=Control.MOUSE_FILTER_STOP;custom_minimum_size=Vector2(92,92);size=Vector2(92,92)
 mouse_exited.connect(func():pointer=Vector2(-100,-100);queue_redraw())
func _process(_dt:float) -> void:queue_redraw()
func tips() -> Array:
 var result:Array=[]
 if camera==null:return result
 var view=camera.global_basis.inverse();var center=size*0.5
 for i in 3:
  for sign_value in [-1,1]:
   var direction:Vector3=AXES[i]*sign_value;var v:Vector3=view*direction
   result.append({"direction":direction,"position":center+Vector2(v.x,-v.y)*28.0,"depth":v.z,"color":COLORS[i],"letter":["X","Y","Z"][i],"positive":sign_value==1})
 result.sort_custom(func(a,b):return a.depth<b.depth)
 return result
func point_for(direction:Vector3) -> Vector2:
 for tip in tips():
  if tip.direction==direction:return tip.position
 return size*0.5
func _hit(point:Vector2) -> Vector3:
 var list=tips();list.reverse()
 for tip in list:
  if point.distance_to(tip.position)<(10 if tip.positive else 7):return tip.direction
 return Vector3.ZERO
func _gui_input(event:InputEvent) -> void:
 if event is InputEventMouseButton and event.button_index==MOUSE_BUTTON_LEFT:
  if event.pressed:tracking=true;dragging=false;travel=Vector2.ZERO;candidate=_hit(event.position)
  elif tracking:
   if not dragging and candidate!=Vector3.ZERO:axis_activated.emit(candidate)
   tracking=false;dragging=false
  accept_event()
 if event is InputEventMouseMotion:
  pointer=event.position
  if tracking:
   travel+=event.relative
   if not dragging and travel.length()>4:dragging=true;orbit_started.emit()
   if dragging:orbit_dragged.emit(event.relative)
   accept_event()
func _draw() -> void:
 if camera==null:return
 var center=size*0.5;var hovered=_hit(pointer)
 for tip in tips():
  var color:Color=tip.color;var positive:bool=tip.positive;var pos:Vector2=tip.position
  draw_line(center,pos,Color(color,0.85 if positive else 0.35),1.6,true)
  if positive:
   draw_circle(pos,8.5,color,true,-1,true)
   var font=get_theme_default_font();var measure=font.get_string_size(tip.letter,HORIZONTAL_ALIGNMENT_LEFT,-1,11)
   draw_string(font,pos-Vector2(measure.x*0.5,-measure.y*0.27),tip.letter,HORIZONTAL_ALIGNMENT_LEFT,-1,11,Color("#20252c"))
  else:
   draw_circle(pos,5.0,Color("#2b3037"),true,-1,true);draw_circle(pos,5.0,Color(color,0.75),false,1.2,true)
  if hovered==tip.direction:draw_circle(pos,10 if positive else 6.5,Color("#dce2ec"),false,1.2,true)
