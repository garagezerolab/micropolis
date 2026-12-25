#version 450
// Micropolis 360 - Sky Backdrop Vertex Shader
layout(location = 0) in vec2 a_pos;
layout(location = 0) out vec2 v_ndc;

void main()
{
    gl_Position = vec4(a_pos, 0.9999, 1.0);
    v_ndc = a_pos;
}
