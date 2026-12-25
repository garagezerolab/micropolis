#version 450
// Micropolis 360 - APEX 360 ARCHITECT Linear PBR World Shader
// True linear-space lighting, tightened 2-tap PCF, reused water normal (zero trig), MacroVariation, ACES Filmic
layout(location = 0) in vec4 v_color;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec2 v_uv;
layout(location = 3) in vec4 v_world_mat;
layout(location = 4) in vec4 v_shadow_coord;

layout(location = 0) out vec4 o_color;

layout(set = 0, binding = 0) uniform sampler2D u_atlas;
layout(set = 0, binding = 1) uniform sampler2D u_shadow;
layout(set = 0, binding = 2) uniform sampler2D u_normal;
layout(set = 0, binding = 3) uniform sampler2D u_orm;
layout(set = 0, binding = 4) uniform sampler2D u_macro;
layout(set = 0, binding = 5) uniform samplerCube u_env_cube;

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
    vec3 n_geo = normalize(v_normal);
    vec3 pos = v_world_mat.xyz;
    float mat_id = v_world_mat.w;
    float night = pc.sun_dir_night.w;
    float t = pc.cam_pos_time.w;
    float cam_dist = length(pc.cam_pos_time.xyz - pos);

    float is_water    = clamp(1.0 - abs(mat_id - 0.25) * 8.0, 0.0, 1.0);
    float is_window   = clamp(1.0 - abs(mat_id - 0.50) * 8.0, 0.0, 1.0);
    float is_emissive = clamp(1.0 - abs(mat_id - 0.75) * 8.0, 0.0, 1.0);
    float is_unlit    = clamp(1.0 - abs(mat_id - 1.00) * 8.0, 0.0, 1.0);

    vec4 tex = texture(u_atlas, v_uv);
    vec3 orm = texture(u_orm, v_uv).rgb;

    float macro_col = mix(0.84, 1.14, texture(u_macro, pos.xz * 0.042).r);
    float macro_on = 1.0 - clamp(is_unlit + is_emissive + is_window, 0.0, 1.0);

    // Dual triangle-wrapped (mirror-repeat) crossing ripple layers (zero UV mip seams, zero trig!)
    vec2 w_s1 = abs(fract(pos.xz * 0.095 + vec2(t * 0.024, t * 0.016)) * 2.0 - 1.0);
    vec2 w_s2 = abs(fract(pos.xz * 0.145 + vec2(-t * 0.018, t * 0.027)) * 2.0 - 1.0);
    vec2 w_uv1 = vec2(0.016, 0.766) + w_s1 * vec2(0.218, 0.218);
    vec2 w_uv2 = vec2(0.016, 0.766) + w_s2 * vec2(0.218, 0.218);
    vec2 nm1 = texture(u_normal, mix(v_uv, w_uv1, is_water)).rg * 2.0 - 1.0;
    vec2 nm2 = texture(u_normal, w_uv2).rg * 2.0 - 1.0;
    vec2 nm_raw = mix(nm1, 0.52 * (nm1 + nm2), is_water);

    vec3 up_ref = mix(vec3(0.0, 1.0, 0.0), vec3(0.0, 0.0, 1.0), step(0.85, abs(n_geo.y)));
    vec3 t_vec = normalize(cross(up_ref, n_geo));
    vec3 b_vec = cross(n_geo, t_vec);
    vec2 nm_xy = nm_raw * mix(0.82, 0.0, is_unlit + is_emissive);
    vec3 n_surf = normalize(t_vec * nm_xy.x + b_vec * nm_xy.y + n_geo * sqrt(max(0.12, 1.0 - dot(nm_xy, nm_xy))));
    vec3 n_water = normalize(vec3(nm_raw.x * 0.48, 1.0, nm_raw.y * 0.48));
    vec3 n = normalize(mix(n_surf, n_water, is_water));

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

    vec3 srgb_alb = v_color.rgb * tex.rgb * mix(1.0, macro_col, macro_on);
    vec3 albedo = srgb_alb * srgb_alb;
    float ao = clamp(orm.r, 0.65, 1.0);
    float rough = clamp(orm.g + clamp(cam_dist * 0.0025, 0.0, 0.16), 0.16, 0.96);
    float metal = clamp(orm.b, 0.0, 0.80);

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
    float s32 = s16 * s16;

    vec3 f0 = mix(vec3(0.04), albedo, metal);
    vec3 F = F_Schlick_fast(ndv, f0);
    float wrap_ndl = clamp((dot(n, sun_d) + 0.12) / 1.12, 0.0, 1.0);
    vec3 direct = (albedo * (1.0 - metal * 0.35) * 0.90 * wrap_ndl + F * (s16 * ndl * 0.38)) * pc.sun_color_fog.rgb * shadow_vis;

    vec3 refl_dir = reflect(-view_dir, n);
    vec3 cube_raw = texture(u_env_cube, normalize(vec3(refl_dir.x, max(refl_dir.y, 0.02), refl_dir.z))).rgb;
    vec3 cube_lin = cube_raw * cube_raw;
    float hemi = n.y * 0.5 + 0.5;
    vec3 amb_diff = mix(pc.amb_ground.rgb, pc.amb_sky.rgb, hemi) * ao;
    vec3 lit = albedo * amb_diff * (1.0 - metal * 0.30) + direct + cube_lin * F * (1.0 - rough * 0.72) * (1.0 - night * 0.78);

    // Natural flowing river/harbor water: shallow bank turquoise-teal -> deep sapphire-teal, proper moonlight dimming at night!
    vec3 w_base = mix(albedo * 0.58, vec3(0.015, 0.035, 0.068), night);
    vec3 water_deep = w_base * (amb_diff * 2.4 + pc.sun_color_fog.rgb * (0.24 + 0.52 * ndl) * shadow_vis);
    vec3 water_env = mix(vec3(0.06, 0.16, 0.28), cube_lin * 0.95, 0.72) * mix(1.0, 0.12, night);
    float w_fres = 1.0 - ndv;
    vec3 water_col = mix(water_deep, water_env, clamp(0.16 + w_fres * w_fres * 0.66, 0.0, 0.76));
    water_col += pc.sun_color_fog.rgb * ((s32 * s32) * shadow_vis * mix(1.50, 0.45, night));

    float pane = clamp((0.75 - tex.a) * 2.2, 0.0, 1.0);
    vec3 glass_day = cube_lin * 1.05 + pc.sun_color_fog.rgb * (s32 * shadow_vis * 0.90);
    vec3 window_rgb = mix(mix(lit, mix(lit * 0.45, glass_day, 0.80), pane), lit + vec3(1.10, 0.58, 0.18) * (pane * night * 0.85), night);

    vec3 em_lin = (v_color.rgb * tex.rgb);
    em_lin = em_lin * em_lin * (1.25 + 0.80 * night);

    vec3 rgb = mix(lit, water_col, is_water);
    rgb = mix(rgb, window_rgb, is_window);
    rgb = mix(rgb, em_lin, is_emissive);

    float fog_d = max(0.0, cam_dist - pc.fog_color.w) * pc.sun_color_fog.w;
    float fog_t = clamp(fog_d * fog_d * 0.78, 0.0, 0.70) * (1.0 - is_unlit * 0.92) * (1.0 - is_emissive * 0.45);
    vec3 fog_lin = pc.fog_color.rgb * pc.fog_color.rgb;
    rgb = mix(rgb, fog_lin, fog_t);

    vec3 graded = aces_linear_to_srgb(rgb, night);
    vec3 unlit_rgb = v_color.rgb * tex.rgb;
    vec3 final_rgb = mix(graded, unlit_rgb, is_unlit);
    float out_a = mix(1.0, v_color.a * tex.a, step(0.5, is_unlit));
    o_color = vec4(final_rgb, out_a);
}
