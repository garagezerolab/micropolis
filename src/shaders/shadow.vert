#version 450
// Micropolis 360 - Patch B: Depth-only Orthographic Shadow Map Vertex Shader (xost GLSL 450)
layout(location = 0) in vec3 a_pos;

layout(push_constant) uniform Push {
    mat4 light_view_proj;
} pc;

void main()
{
    gl_Position = pc.light_view_proj * vec4(a_pos, 1.0);
}
