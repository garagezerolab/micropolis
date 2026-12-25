#version 450
// Micropolis 360 - APEX 360 ARCHITECT Linear PBR Shader for High-Res 512px Props (24..43)
// Vehicles, aircraft, ship, locomotive, trees, street/traffic lights
layout(location = 0) in vec4 v_tint_em;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec3 v_uvao;
layout(location = 3) in vec3 v_world_pos;
layout(location = 4) in vec4 v_shadow_coord;

layout(location = 0) out vec4 o_color;

layout(set = 0, binding = 0) uniform sampler2D u_albedo;
layout(set = 0, binding = 1) uniform sampler2D u_shadow;
layout(set = 0, binding = 2) uniform sampler2D u_orm;
layout(set = 0, binding = 3) uniform samplerCube u_env_cube;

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

vec3 F_Schlick_fast(float cos_t, vec3 f0) {
    float p = 1.0 - clamp(cos_t, 0.0, 1.0);
    float p2 = p * p;
    return f0 + (vec3(1.0) - f0) * (p2 * p2);
}

vec3 aces_linear_to_srgb(vec3 lin, float night) {
    vec3 c = max(lin * 1.12, vec3(0.0));
    vec3 mapped = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
    vec3 srgb = sqrt(clamp(mapped, 0.0, 1.0));
    float luma = dot(srgb, vec3(0.299, 0.587, 0.114));
    srgb = clamp(mix(vec3(luma), srgb, mix(1.16, 1.06, night)), 0.0, 1.0);
    vec3 sh = mix(vec3(0.97, 0.99, 1.03), vec3(0.94, 0.97, 1.04), night);
    vec3 hi = mix(vec3(1.03, 1.01, 0.97), vec3(1.04, 0.98, 0.93), night);
    return clamp(srgb * mix(sh, hi, smoothstep(0.22, 0.72, luma)), 0.0, 1.0);
}

void main()
{
    vec3 n = normalize(v_normal);
    vec3 pos = v_world_pos;
    float night = pc.sun_dir_night.w;
    float cam_dist = length(pc.cam_pos_time.xyz - pos);
    float em_flag = v_tint_em.w;

    vec3 tex_alb = texture(u_albedo, v_uvao.xy).rgb;
    vec3 orm = texture(u_orm, v_uvao.xy).rgb;

    // Tightened 2-tap diagonal PCF
    vec2 suv = v_shadow_coord.xy;
    float sref = v_shadow_coord.z - 0.00020;
    vec2 stx = pc.shadow_params.xy * 0.75;
    float pcf = 0.5 * (
        step(sref, texture(u_shadow, suv - stx).r) +
        step(sref, texture(u_shadow, suv + stx).r)
    );
    vec2 edge = abs(suv * 2.0 - 1.0);
    float in_box = step(max(edge.x, edge.y), 0.96) * step(0.001, v_shadow_coord.z) * step(v_shadow_coord.z, 0.996);
    float shadow_vis = mix(1.0, pcf, in_box * pc.shadow_params.w);

    vec3 srgb_alb = tex_alb * v_tint_em.rgb;
    vec3 albedo = srgb_alb * srgb_alb;
    float is_car = clamp(1.0 - abs(em_flag - 0.5) * 4.0, 0.0, 1.0);
    float is_lamp = clamp(1.0 - abs(em_flag - 2.0) * 2.0, 0.0, 1.0);
    float kaiju_charge = clamp(em_flag - 2.8, 0.0, 1.2);

    float rough = clamp(mix(orm.g, min(orm.g, 0.26), is_car * 0.75), 0.14, 0.96);
    float metal = clamp(mix(orm.b, max(orm.b, 0.52), is_car * 0.45), 0.0, 0.85);
    float ao = clamp(v_uvao.z * mix(0.68, 1.0, orm.r), 0.52, 1.0);

    vec3 sun_d = pc.sun_dir_night.xyz;
    vec3 view_dir = normalize(pc.cam_pos_time.xyz - pos);
    vec3 half_v = normalize(sun_d + view_dir);
    float ndl = max(dot(n, sun_d), 0.0);
    float ndv = max(dot(n, view_dir), 0.001);
    float ndh = max(dot(n, half_v), 0.0);

    float s2 = ndh * ndh;
    float s4 = s2 * s2;
    float s8 = s4 * s4;
    float s16 = s8 * s8;
    float spec_lobe = mix(s8, s16 * s16, clamp(1.0 - rough, 0.0, 1.0));

    vec3 f0 = mix(vec3(0.04), albedo, metal);
    vec3 F_ibl = F_Schlick_fast(ndv, f0);
    float wrap_ndl = clamp((dot(n, sun_d) + 0.22) / 1.22, 0.0, 1.0);
    vec3 direct = (albedo * (1.0 - metal * 0.35) * 0.92 * wrap_ndl + F_ibl * (spec_lobe * ndl * 0.85)) * pc.sun_color_fog.rgb * shadow_vis;

    vec3 refl_dir = reflect(-view_dir, n);
    vec3 cube_raw = texture(u_env_cube, normalize(vec3(refl_dir.x, max(refl_dir.y, 0.02), refl_dir.z))).rgb;
    vec3 cube_lin = cube_raw * cube_raw;
    vec3 ibl_spec = cube_lin * (1.0 - night * 0.84) * (F_ibl * (1.0 - rough * 0.65) * 0.85);

    float hemi = n.y * 0.5 + 0.5;
    vec3 amb_diff = mix(pc.amb_ground.rgb, pc.amb_sky.rgb, hemi) * ao;
    vec3 rgb = albedo * amb_diff * (1.0 - metal * 0.30) + direct + ibl_spec;

    float luma_t = dot(tex_alb, vec3(0.299, 0.587, 0.114));
    rgb += vec3(1.15, 0.84, 0.38) * (is_lamp * smoothstep(0.45, 0.75, luma_t) * (0.35 + 1.50 * night));
    // Godzilla Cherenkov electric blue dorsal spine glow when charging/firing Atomic Breath!
    float dorsal_blue = smoothstep(0.10, 0.30, tex_alb.b - tex_alb.r);
    rgb += vec3(0.18, 0.78, 2.60) * (dorsal_blue * kaiju_charge * 1.45);

    float fog_d = max(0.0, cam_dist - pc.fog_color.w) * pc.sun_color_fog.w;
    float fog_t = clamp(fog_d * fog_d * 0.78, 0.0, 0.70);
    vec3 fog_lin = pc.fog_color.rgb * pc.fog_color.rgb;
    rgb = mix(rgb, fog_lin, fog_t);

    o_color = vec4(aces_linear_to_srgb(rgb, night), 1.0);
}
