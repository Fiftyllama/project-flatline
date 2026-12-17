shader_type canvas_item;
uniform sampler2D frame : hint_screen_texture, repeat_disable, filter_linear_mipmap;
uniform float severity = 0.0;
void fragment() {
    float d = length(SCREEN_UV - vec2(0.5));
    float tunnel = smoothstep(0.64 - severity * 0.62, 0.84 - severity * 0.66, d);
    vec3 scene = textureLod(frame, SCREEN_UV, 3.4 * severity).rgb;
    COLOR = vec4(scene * (1.0 - tunnel) * (1.0 - smoothstep(0.93,1.0,severity)),1.0);
}
