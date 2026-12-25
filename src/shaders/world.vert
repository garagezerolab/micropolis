#version 450
// Micropolis 360 - Lit 3D Diorama World Vertex Shader (xost GLSL 450 subset)
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec4 a_color;
layout(location = 2) in vec4 a_norm_mat;
layout(location = 3) in vec2 a_uv;

layout(location = 0) out vec4 v_color;
layout(location = 1) out vec3 v_normal;
layout(location = 2) out vec2 v_uv;
layout(location = 3) out vec4 v_world_mat;    // xyz = world pos, w = material id
layout(location = 4) out vec4 v_shadow_coord; // xy = shadow UV (half-texel centered), z = light depth, w = unused

layout(push_constant) uniform Push {
    mat4 view_proj;
    mat4 shadow_view_proj;
    vec4 cam_pos_time;   // xyz = camera world pos, w = time in [-pi, pi]
    vec4 sun_dir_night;  // xyz = normalized sun dir (toward sun), w = night factor [0..1]
    vec4 sun_color_fog;  // rgb = sun light color, w = fog density
    vec4 amb_sky;        // rgb = sky hemisphere ambient
    vec4 amb_ground;     // rgb = ground bounce ambient
    vec4 fog_color;      // rgb = horizon fog color, w = fog start distance
    vec4 shadow_params;  // xy = (1/SHADOW_W, 1/SHADOW_H), z = receiver normalBias, w = shadow strength
} pc;

void main()
{
    gl_Position = pc.view_proj * vec4(a_pos, 1.0);
    v_color = a_color;
    v_normal = a_norm_mat.xyz;
    v_uv = a_uv;
    v_world_mat = vec4(a_pos, a_norm_mat.w);

    // Patch B: slope-aware normal offset bias eliminates grazing-angle shadow acne without peter panning
    float n_len2 = dot(a_norm_mat.xyz, a_norm_mat.xyz);
    vec3 n_safe = a_norm_mat.xyz * inversesqrt(max(n_len2, 0.0001));
    float cos_s = clamp(dot(n_safe, pc.sun_dir_night.xyz), 0.0, 1.0);
    float sin_s = sqrt(max(0.0, 1.0 - cos_s * cos_s));
    vec3 biased_pos = a_pos + n_safe * (pc.shadow_params.z * (0.30 + 0.70 * sin_s));

    vec4 sc = pc.shadow_view_proj * vec4(biased_pos, 1.0);
    // Map D3D/Xenos clip [-1,1] -> UV [0,1] + exact 0.5-texel Xenos raster center alignment
    float su = sc.x * 0.5 + 0.5 + pc.shadow_params.x * 0.5;
    float sv = 0.5 - sc.y * 0.5 + pc.shadow_params.y * 0.5;
    v_shadow_coord = vec4(su, sv, sc.z, 1.0);
}
