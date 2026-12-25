#version 450
// Micropolis 360 - APEX 360 Hardware-Instanced Real 3D Model Vertex Shader (ZERO trig per vertex!)
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec3 a_norm;
layout(location = 2) in vec3 a_uvao; // xy = UV, z = baked vertex AO

// Per-instance stream 1 (48 bytes/instance)
layout(location = 3) in vec4 i_pos_cos;  // xyz = world pos, w = cos(yaw)
layout(location = 4) in vec4 i_scl_sin;  // xyz = scale, w = sin(yaw)
layout(location = 5) in vec4 i_tint_em;  // rgb = tint, w = emissive/flag code

layout(location = 0) out vec4 v_tint_em;
layout(location = 1) out vec3 v_normal;
layout(location = 2) out vec3 v_uvao;
layout(location = 3) out vec3 v_world_pos;
layout(location = 4) out vec4 v_shadow_coord;

layout(push_constant) uniform Push {
    mat4 view_proj;
    mat4 shadow_view_proj;
    vec4 cam_pos_time;
    vec4 sun_dir_night;
    vec4 sun_color_fog;
    vec4 amb_sky;
    vec4 amb_ground;
    vec4 fog_color;
    vec4 shadow_params;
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

    // Approximate inverse-transpose scale for non-uniform buildings
    vec3 sn = a_norm / max(i_scl_sin.xyz, vec3(0.05));
    vec3 rn = normalize(vec3(sn.x * c + sn.z * s, sn.y, -sn.x * s + sn.z * c));

    gl_Position = pc.view_proj * vec4(wp, 1.0);
    v_tint_em = i_tint_em;
    v_normal = rn;
    v_uvao = a_uvao;
    v_world_pos = wp;

    float cos_s = clamp(dot(rn, pc.sun_dir_night.xyz), 0.0, 1.0);
    float sin_s = sqrt(max(0.0, 1.0 - cos_s * cos_s));
    vec3 biased_pos = wp + rn * (pc.shadow_params.z * (0.28 + 0.72 * sin_s));
    vec4 sc = pc.shadow_view_proj * vec4(biased_pos, 1.0);
    float su = sc.x * 0.5 + 0.5 + pc.shadow_params.x * 0.5;
    float sv = 0.5 - sc.y * 0.5 + pc.shadow_params.y * 0.5;
    v_shadow_coord = vec4(su, sv, sc.z, 1.0);
}
