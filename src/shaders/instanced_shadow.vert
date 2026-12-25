#version 450
// Micropolis 360 - APEX 360 Hardware-Instanced Shadow Caster Vertex Shader
layout(location = 0) in vec3 a_pos;

layout(location = 1) in vec4 i_pos_cos;
layout(location = 2) in vec4 i_scl_sin;

layout(push_constant) uniform Push {
    mat4 shadow_view_proj;
} pc;

void main()
{
    float c = i_pos_cos.w;
    float s = i_scl_sin.w;
    vec3 sp = a_pos * i_scl_sin.xyz;
    vec3 rp = vec3(sp.x * c + sp.z * s, sp.y, -sp.x * s + sp.z * c);
    vec3 wp = rp + i_pos_cos.xyz;
    // Reference gl_InstanceIndex so xost marks this shader instanced for per_instance stream 1
    wp.y += float(gl_InstanceIndex) * 1.0e-7;
    gl_Position = pc.shadow_view_proj * vec4(wp, 1.0);
}
