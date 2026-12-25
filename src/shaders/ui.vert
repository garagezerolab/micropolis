#version 450
// Micropolis 360 - Crisp 720p UI Quad Vertex Shader
layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec4 a_color;
layout(location = 2) in vec2 a_uv;

layout(location = 0) out vec4 v_color;
layout(location = 1) out vec2 v_uv;

layout(push_constant) uniform Push {
    vec4 screen_scale; // xy = (2/W, -2/H), zw = (-1, 1)
} pc;

void main()
{
    vec2 clip = a_pos * pc.screen_scale.xy + pc.screen_scale.zw;
    gl_Position = vec4(clip, 0.0, 1.0);
    v_color = a_color;
    v_uv = a_uv;
}
