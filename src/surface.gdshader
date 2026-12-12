shader_type spatial;
render_mode diffuse_burley, specular_schlick_ggx;
uniform vec4 tint : source_color = vec4(0.5,0.4,0.3,1.0);
uniform int surface_kind = 0;
uniform float rough = 0.75;
uniform float glow = 0.0;
varying vec3 world_pos;
float hash(vec3 p){return fract(sin(dot(p,vec3(127.1,311.7,74.7)))*43758.5453);}
void vertex(){world_pos=(MODEL_MATRIX*vec4(VERTEX,1.0)).xyz;}
void fragment(){
 float footprint=max(max(fwidth(world_pos.x),fwidth(world_pos.y)),fwidth(world_pos.z))*320.0;
 float n=mix(0.5,hash(floor(world_pos*320.0)),clamp(1.0-footprint,0.0,1.0));
 float f=0.95+n*0.10;
 if(surface_kind==1){
  float grain=sin(UV.y*110.0+sin(UV.x*8.0)*1.8+sin(UV.y*9.0)*0.3);
  float board=0.0;
  f=0.96+grain*0.025+n*0.025;
 }
 if(surface_kind==2){float thread=sin(UV.x*320.0)*sin(UV.y*320.0);f=0.97+n*0.025+thread*0.012;}
 if(surface_kind==4){
  vec2 cell=floor(world_pos.xz/0.72);
  vec2 local=mod(world_pos.xz,0.72);
  bool turned=mod(cell.x+cell.y,2.0)>0.5;
  vec2 q=turned?local.yx:local;
  float board=floor(q.x/0.18);
  vec2 boardUV=vec2(fract(q.x/0.18),q.y/0.72);
  float seam=step(boardUV.x,0.018)+step(0.982,boardUV.x)+step(boardUV.y,0.006)+step(0.994,boardUV.y);
  float variation=hash(vec3(cell,board));
  float grain=sin(q.y*180.0+sin(q.x*21.0)*2.0+variation*8.0);
  f=(0.79+variation*0.25+grain*0.035+n*0.025)*(1.0-min(seam,1.0)*0.28);
 }
 vec3 pigment=tint.rgb;
 if(surface_kind==5){
  vec2 q=UV;float edge=min(min(q.x,1.0-q.x),min(q.y,1.0-q.y));float border=step(edge,0.065)*step(0.025,edge);
  vec2 tile=abs(fract(q*vec2(7.0,5.0))-0.5);
  float diamond=1.0-smoothstep(0.20,0.24,tile.x+tile.y);
  pigment=mix(pigment,vec3(0.58,0.61,0.53),border*0.72);
  pigment=mix(pigment,vec3(0.73,0.61,0.43),diamond*0.07);f=0.96+n*0.035;
 }

 if(surface_kind==6){
  // Original geometric print, no external image or game texture.
  vec2 q=UV;float arch=step(abs(q.x-0.5),0.28)*step(q.y,0.70);
  float sun=1.0-step(0.16,length(q-vec2(0.64,0.30)));
  pigment=mix(vec3(0.16,0.29,0.30),vec3(0.76,0.48,0.25),arch);
  pigment=mix(pigment,vec3(0.86,0.75,0.48),sun);
  pigment=mix(pigment,vec3(0.43,0.54,0.45),step(q.y,0.18+sin(q.x*8.0)*0.04));
 }
 ALBEDO=pigment*f;
 EMISSION=pigment*glow;
 ROUGHNESS=surface_kind==4?0.72:(surface_kind==1?0.60:(surface_kind==2||surface_kind==5?0.90:rough));
 METALLIC=surface_kind==3?0.65:0.0;
}
