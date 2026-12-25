#version 450
// Micropolis 360 - Single-Pass Quarter-Res Bloom Extract + 4-Tap Tent Pre-Blur
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;

layout(set = 0, binding = 0) uniform sampler2D u_scene;

layout(push_constant) uniform Push {
    vec4 params; // x = 1/W, y = 1/H, z = threshold, w = mask boost
} pc;

void main()
{
    vec2 px = pc.params.xy * 2.2;
    vec4 s0 = texture(u_scene, v_uv + vec2(-px.x, -px.y));
    vec4 s1 = texture(u_scene, v_uv + vec2( px.x, -px.y));
    vec4 s2 = texture(u_scene, v_uv + vec2(-px.x,  px.y));
    vec4 s3 = texture(u_scene, v_uv + vec2( px.x,  px.y));
    vec4 avg = (s0 + s1 + s2 + s3) * 0.25;

    float luma = dot(avg.rgb, vec3(0.299, 0.587, 0.114));
    float soft = smoothstep(pc.params.z - 0.18, pc.params.z + 0.28, luma);
    float mask = max(soft, avg.a * pc.params.w);
    o_color = vec4(avg.rgb * mask, 1.0);
}
