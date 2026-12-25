#version 450
// Micropolis 360 - Patch C: Fullscreen post-process triangle (FXAA + ACES) vertex shader
layout(location = 0) in vec2 a_pos;
layout(location = 0) out vec2 v_uv;

void main()
{
    // Half-pixel shift (1/1280, 1/720 in NDC) aligns texels 1:1 with screen pixels on Xenos
    gl_Position = vec4(a_pos.x - 0.00078125, a_pos.y + 0.00138889, 0.0, 1.0);
    v_uv = vec2(a_pos.x * 0.5 + 0.5, 0.5 - a_pos.y * 0.5);
}
