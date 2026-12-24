shader_type canvas_item;
uniform float pain=0.0;
uniform float pressure=0.0;
void fragment(){
	vec2 p = abs(UV*2.0-1.0);
	float edge=smoothstep(.4,1.0,max(p.x,p.y));
	COLOR=vec4(mix(vec3(.045,.05,.06),vec3(.72,.08,.04),pain),min(.88,edge*(.75*pressure+.95*pain)+pain*.09));
}
