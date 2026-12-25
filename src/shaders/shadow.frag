#version 450
// Micropolis 360 - Patch B: Minimal Shadow Pass Fragment Shader (color writes masked off via RB_COLOR_MASK = 0)
layout(location = 0) out vec4 o_color;

void main()
{
    o_color = vec4(0.0);
}
