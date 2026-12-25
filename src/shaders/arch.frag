#version 450
// Micropolis 360 - APEX 360 ARCHITECT Dedicated Linear PBR Shader for AAA Buildings (00..23)
// Real tangent-aligned DXN normal mapping, glass-alpha-masked HDRI reflections & night windows,
// tightened 2-tap PCF, true linear-space lighting + ACES Filmic!
layout(location = 0) in vec4 v_tint_em;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec3 v_uvao;
layout(location = 3) in vec3 v_world_pos;
layout(location = 4) in vec4 v_shadow_coord;

layout(location = 0) out vec4 o_color;

layout(set = 0, binding = 0) uniform sampler2D u_arch_alb;
layout(set = 0, binding = 1) uniform sampler2D u_shadow;
layout(set = 0, binding = 2) uniform sampler2D u_arch_nrm;
layout(set = 0, binding = 3) uniform sampler2D u_arch_orm;
layout(set = 0, binding = 4) uniform samplerCube u_env_cube;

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
    vec3 pos = v_world_pos;
    float night = pc.sun_dir_night.w;
    float cam_dist = length(pc.cam_pos_time.xyz - pos);

    vec4 tex = texture(u_arch_alb, v_uvao.xy);
    vec3 orm = texture(u_arch_orm, v_uvao.xy).rgb;
    float glass = clamp((0.72 - tex.a) * 2.2, 0.0, 1.0) * step(abs(n_geo.y), 0.55);

    // Analytic tangent frame matches BuildAAABuildings horizontal +U / vertical +V 1:1!
    vec3 up_ref = mix(vec3(0.0, 1.0, 0.0), vec3(0.0, 0.0, 1.0), step(0.85, abs(n_geo.y)));
    vec3 t_vec = normalize(cross(up_ref, n_geo));
    vec3 b_vec = cross(n_geo, t_vec);
    vec2 nm_xy = (texture(u_arch_nrm, v_uvao.xy).rg * 2.0 - 1.0) * mix(0.82, 0.18, glass);
    vec3 n = normalize(t_vec * nm_xy.x + b_vec * nm_xy.y + n_geo * sqrt(max(0.15, 1.0 - dot(nm_xy, nm_xy))));

    // Tightened 2-tap diagonal PCF (eliminates peter panning!)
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

    // True linear-space albedo
    vec3 srgb_alb = tex.rgb * v_tint_em.rgb;
    vec3 albedo = srgb_alb * srgb_alb;
    float rough = clamp(mix(orm.g, 0.10, glass * 0.85) + clamp(cam_dist * 0.002, 0.0, 0.14), 0.10, 0.96);
    float metal = clamp(mix(orm.b, 0.25, glass * 0.5), 0.0, 0.85);
    float ao = clamp(v_uvao.z * mix(0.62, 1.0, orm.r), 0.42, 1.0);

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
    float spec_lobe = mix(s8, s32, clamp(1.0 - rough, 0.0, 1.0));

    vec3 f0 = mix(vec3(0.04), albedo, metal);
    vec3 F = F_Schlick_fast(ndv, f0);
    float wrap_ndl = clamp((dot(n, sun_d) + 0.12) / 1.12, 0.0, 1.0);
    vec3 direct = (albedo * (1.0 - metal * 0.40) * 0.92 * wrap_ndl + F * (spec_lobe * ndl * (0.45 + 0.85 * glass))) * pc.sun_color_fog.rgb * shadow_vis;

    // Linear Poly Haven HDRI cubemap reflections (crisp architectural sky reflections on glass panes!)
    vec3 refl_dir = reflect(-view_dir, n);
    vec3 cube_raw = texture(u_env_cube, normalize(vec3(refl_dir.x, max(refl_dir.y, 0.02), refl_dir.z))).rgb;
    vec3 cube_lin = cube_raw * cube_raw;
    vec3 sky_tint = mix(cube_lin * 0.85, vec3(0.26, 0.48, 0.78), 0.25) * (1.0 - night * 0.84);
    vec3 ibl_spec = sky_tint * (F * (1.0 - rough * 0.70) * 0.65 + glass * (0.35 + 0.45 * F.r));

    float hemi = n.y * 0.5 + 0.5;
    vec3 amb_diff = mix(pc.amb_ground.rgb, pc.amb_sky.rgb, hemi) * ao;
    vec3 rgb = albedo * amb_diff * (1.0 - glass * 0.52) * (1.0 - metal * 0.30) + direct + ibl_spec;

    // Fine architectural office/apartment bays with horizontal floor-slab mullions & varied luminance
    vec3 gp = pos * vec3(6.8, 8.2, 6.8);
    vec3 cell_id = floor(gp);
    float fy = fract(gp.y);
    float floor_band = smoothstep(0.10, 0.24, fy) * smoothstep(0.94, 0.78, fy);
    vec3 hp = fract(cell_id * vec3(0.1031, 0.1030, 0.0973));
    hp += dot(hp, hp.yzx + 33.33);
    float room_h = fract((hp.x + hp.y) * hp.z);
    float room_var = 0.35 + 0.65 * fract(room_h * 19.37);
    float lit_room = smoothstep(0.66, 0.74, room_h) * floor_band * glass * night;
    vec3 win_col = mix(vec3(0.62, 0.34, 0.11), vec3(0.30, 0.46, 0.68), step(0.86, room_h));
    rgb += win_col * mix(vec3(1.0), tex.rgb * 1.75, 0.35) * (lit_room * room_var * 0.78);
    // Subtle warm streetlamp bounce glow along ground-level facades at night
    rgb += albedo * vec3(0.28, 0.18, 0.08) * (night * (1.0 - smoothstep(0.0, 0.90, pos.y)) * (1.0 - glass));

    // Linear quadratic aerial haze
    float fog_d = max(0.0, cam_dist - pc.fog_color.w) * pc.sun_color_fog.w;
    float fog_t = clamp(fog_d * fog_d * 0.78, 0.0, 0.70);
    vec3 fog_lin = pc.fog_color.rgb * pc.fog_color.rgb;
    rgb = mix(rgb, fog_lin, fog_t);

    o_color = vec4(aces_linear_to_srgb(rgb, night), 1.0);
}
