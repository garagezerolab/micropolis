#version 450
// Micropolis 360 - Dual Kawase 5-Tap Tent Bloom Blur (silky wide cinematic glow, ultra-fast on Xenos)
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;

layout(set = 0, binding = 0) uniform sampler2D u_src;

layout(push_constant) uniform Push {
    vec4 params; // x = offset_x, y = offset_y, z = gain, w = unused
} pc;

void main()
{
    vec2 o = pc.params.xy;
    vec3 sum = texture(u_src, v_uv).rgb * 0.25;
    sum += texture(u_src, v_uv + vec2(-o.x, -o.y)).rgb * 0.1875;
    sum += texture(u_src, v_uv + vec2( o.x, -o.y)).rgb * 0.1875;
    sum += texture(u_src, v_uv + vec2(-o.x,  o.y)).rgb * 0.1875;
    sum += texture(u_src, v_uv + vec2( o.x,  o.y)).rgb * 0.1875;
    o_color = vec4(sum * pc.params.z, 1.0);
}
