#pragma once
// Micropolis 360 - Windows Portable Direct3D 11 HLSL SM 5.0 Shaders
// Exact 1:1 port of the upgraded Xbox 360 SimCity 2013 Diorama GLSL shaders.

static const char *const HLSL_SHADOW_VS = R"HLSL(
cbuffer ShadowCB : register(b0) {
    column_major float4x4 light_view_proj;
};
float4 main(float3 a_pos : POSITION) : SV_Position {
    return mul(light_view_proj, float4(a_pos, 1.0));
}
)HLSL";

static const char *const HLSL_INST_SHADOW_VS = R"HLSL(
cbuffer ShadowCB : register(b0) {
    column_major float4x4 shadow_view_proj;
};
struct VSIn {
    float3 a_pos     : POSITION;
    float4 i_pos_cos : COLOR0;
    float4 i_scl_sin : TEXCOORD0;
};
float4 main(VSIn i) : SV_Position {
    float c = i.i_pos_cos.w;
    float s = i.i_scl_sin.w;
    float3 sp = i.a_pos * i.i_scl_sin.xyz;
    float3 rp = float3(sp.x * c + sp.z * s, sp.y, -sp.x * s + sp.z * c);
    float3 wp = rp + i.i_pos_cos.xyz;
    return mul(shadow_view_proj, float4(wp, 1.0));
}
)HLSL";

static const char *const HLSL_WORLD_VS = R"HLSL(
cbuffer WorldCB : register(b0) {
    column_major float4x4 view_proj;
    column_major float4x4 shadow_view_proj;
    float4 cam_pos_time;
    float4 sun_dir_night;
    float4 sun_color_fog;
    float4 amb_sky;
    float4 amb_ground;
    float4 fog_color;
    float4 shadow_params;
};
struct VSIn {
    float3 a_pos      : POSITION;
    float4 a_color    : COLOR0;
    float4 a_norm_mat : TEXCOORD0;
    float2 a_uv       : TEXCOORD1;
};
struct VSOut {
    float4 pos          : SV_Position;
    float4 v_color      : COLOR0;
    float3 v_normal     : TEXCOORD0;
    float2 v_uv         : TEXCOORD1;
    float4 v_world_mat  : TEXCOORD2;
    float4 v_shadow     : TEXCOORD3;
};
VSOut main(VSIn i) {
    VSOut o;
    o.pos = mul(view_proj, float4(i.a_pos, 1.0));
    o.v_color = i.a_color;
    o.v_normal = i.a_norm_mat.xyz;
    o.v_uv = i.a_uv;
    o.v_world_mat = float4(i.a_pos, i.a_norm_mat.w);

    float n_len2 = dot(i.a_norm_mat.xyz, i.a_norm_mat.xyz);
    float3 n_safe = i.a_norm_mat.xyz * rsqrt(max(n_len2, 0.0001));
    float cos_s = clamp(dot(n_safe, sun_dir_night.xyz), 0.0, 1.0);
    float sin_s = sqrt(max(0.0, 1.0 - cos_s * cos_s));
    float3 biased_pos = i.a_pos + n_safe * (shadow_params.z * (0.30 + 0.70 * sin_s));
    float4 sc = mul(shadow_view_proj, float4(biased_pos, 1.0));
    o.v_shadow = float4(sc.x * 0.5 + 0.5, 0.5 - sc.y * 0.5, sc.z, 1.0);
    return o;
}
)HLSL";

static const char *const HLSL_WORLD_PS = R"HLSL(
cbuffer WorldCB : register(b0) {
    column_major float4x4 view_proj;
    column_major float4x4 shadow_view_proj;
    float4 cam_pos_time;
    float4 sun_dir_night;
    float4 sun_color_fog;
    float4 amb_sky;
    float4 amb_ground;
    float4 fog_color;
    float4 shadow_params;
};
Texture2D u_atlas    : register(t0);
Texture2D u_shadow   : register(t1);
Texture2D u_normal   : register(t2);
Texture2D u_orm      : register(t3);
Texture2D u_macro    : register(t4);
TextureCube u_env    : register(t5);
SamplerState s_world : register(s0);
SamplerState s_shad  : register(s1);
SamplerState s_norm  : register(s2);
SamplerState s_orm   : register(s3);
SamplerState s_macro : register(s4);
SamplerState s_cube  : register(s5);

struct PSIn {
    float4 pos          : SV_Position;
    float4 v_color      : COLOR0;
    float3 v_normal     : TEXCOORD0;
    float2 v_uv         : TEXCOORD1;
    float4 v_world_mat  : TEXCOORD2;
    float4 v_shadow     : TEXCOORD3;
};

float3 F_Schlick_fast(float cos_t, float3 f0) {
    float p = 1.0 - clamp(cos_t, 0.0, 1.0);
    float p2 = p * p;
    return f0 + (float3(1.0, 1.0, 1.0) - f0) * (p2 * p2);
}

float3 aces_linear_to_srgb(float3 lin, float night) {
    float3 c = max(lin * 1.12, float3(0.0, 0.0, 0.0));
    float3 mapped = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
    float3 srgb = sqrt(clamp(mapped, 0.0, 1.0));
    float luma = dot(srgb, float3(0.299, 0.587, 0.114));
    srgb = clamp(lerp(float3(luma, luma, luma), srgb, lerp(1.16, 1.06, night)), 0.0, 1.0);
    float3 sh = lerp(float3(0.97, 0.99, 1.03), float3(0.94, 0.97, 1.04), night);
    float3 hi = lerp(float3(1.03, 1.01, 0.97), float3(1.04, 0.98, 0.93), night);
    return clamp(srgb * lerp(sh, hi, smoothstep(0.22, 0.72, luma)), 0.0, 1.0);
}

float4 main(PSIn i) : SV_Target {
    float3 n_geo = normalize(i.v_normal);
    float3 pos = i.v_world_mat.xyz;
    float mat_id = i.v_world_mat.w;
    float night = sun_dir_night.w;
    float t = cam_pos_time.w;
    float cam_dist = length(cam_pos_time.xyz - pos);

    float is_water    = clamp(1.0 - abs(mat_id - 0.25) * 8.0, 0.0, 1.0);
    float is_window   = clamp(1.0 - abs(mat_id - 0.50) * 8.0, 0.0, 1.0);
    float is_emissive = clamp(1.0 - abs(mat_id - 0.75) * 8.0, 0.0, 1.0);
    float is_unlit    = clamp(1.0 - abs(mat_id - 1.00) * 8.0, 0.0, 1.0);

    float4 tex = u_atlas.Sample(s_world, i.v_uv);
    float3 orm = u_orm.Sample(s_orm, i.v_uv).rgb;

    float macro_col = lerp(0.84, 1.14, u_macro.Sample(s_macro, pos.xz * 0.042).r);
    float macro_on = 1.0 - clamp(is_unlit + is_emissive + is_window, 0.0, 1.0);

    // Dual mirror-repeat crossing river ripples (zero UV seams!)
    float2 w_s1 = abs(frac(pos.xz * 0.095 + float2(t * 0.024, t * 0.016)) * 2.0 - 1.0);
    float2 w_s2 = abs(frac(pos.xz * 0.145 + float2(-t * 0.018, t * 0.027)) * 2.0 - 1.0);
    float2 w_uv1 = float2(0.016, 0.766) + w_s1 * float2(0.218, 0.218);
    float2 w_uv2 = float2(0.016, 0.766) + w_s2 * float2(0.218, 0.218);
    float2 nm1 = u_normal.Sample(s_norm, lerp(i.v_uv, w_uv1, is_water)).rg * 2.0 - 1.0;
    float2 nm2 = u_normal.Sample(s_norm, w_uv2).rg * 2.0 - 1.0;
    float2 nm_raw = lerp(nm1, 0.52 * (nm1 + nm2), is_water);

    float3 up_ref = lerp(float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0), step(0.85, abs(n_geo.y)));
    float3 t_vec = normalize(cross(up_ref, n_geo));
    float3 b_vec = cross(n_geo, t_vec);
    float2 nm_xy = nm_raw * lerp(0.82, 0.0, is_unlit + is_emissive);
    float3 n_surf = normalize(t_vec * nm_xy.x + b_vec * nm_xy.y + n_geo * sqrt(max(0.12, 1.0 - dot(nm_xy, nm_xy))));
    float3 n_water = normalize(float3(nm_raw.x * 0.48, 1.0, nm_raw.y * 0.48));
    float3 n = normalize(lerp(n_surf, n_water, is_water));

    float2 suv = i.v_shadow.xy;
    float sref = i.v_shadow.z - 0.00020;
    float2 stx = shadow_params.xy * 0.75;
    float pcf = 0.5 * (
        step(sref, u_shadow.Sample(s_shad, suv - stx).r) +
        step(sref, u_shadow.Sample(s_shad, suv + stx).r)
    );
    float2 edge = abs(suv * 2.0 - 1.0);
    float in_box = step(max(edge.x, edge.y), 0.96) * step(0.001, i.v_shadow.z) * step(i.v_shadow.z, 0.996);
    float shadow_vis = lerp(1.0, pcf, in_box * shadow_params.w);

    float3 srgb_alb = i.v_color.rgb * tex.rgb * lerp(1.0, macro_col, macro_on);
    float3 albedo = srgb_alb * srgb_alb;
    float ao = clamp(orm.r, 0.65, 1.0);
    float rough = clamp(orm.g + clamp(cam_dist * 0.0025, 0.0, 0.16), 0.16, 0.96);
    float metal = clamp(orm.b, 0.0, 0.80);

    float3 sun_d = sun_dir_night.xyz;
    float3 view_dir = normalize(cam_pos_time.xyz - pos);
    float3 half_v = normalize(sun_d + view_dir);
    float ndl = max(dot(n, sun_d), 0.0);
    float ndv = max(dot(n, view_dir), 0.001);
    float ndh = max(dot(n, half_v), 0.0);

    float s2 = ndh * ndh;
    float s4 = s2 * s2;
    float s8 = s4 * s4;
    float s16 = s8 * s8;
    float s32 = s16 * s16;

    float3 f0 = lerp(float3(0.04, 0.04, 0.04), albedo, metal);
    float3 F = F_Schlick_fast(ndv, f0);
    float wrap_ndl = clamp((dot(n, sun_d) + 0.12) / 1.12, 0.0, 1.0);
    float3 direct = (albedo * (1.0 - metal * 0.35) * 0.90 * wrap_ndl + F * (s16 * ndl * 0.38)) * sun_color_fog.rgb * shadow_vis;

    float3 refl_dir = reflect(-view_dir, n);
    float3 cube_raw = u_env.Sample(s_cube, normalize(float3(refl_dir.x, max(refl_dir.y, 0.02), refl_dir.z))).rgb;
    float3 cube_lin = cube_raw * cube_raw;
    float hemi = n.y * 0.5 + 0.5;
    float3 amb_diff = lerp(amb_ground.rgb, amb_sky.rgb, hemi) * ao;
    float3 lit = albedo * amb_diff * (1.0 - metal * 0.30) + direct + cube_lin * F * (1.0 - rough * 0.72) * (1.0 - night * 0.78);

    float3 w_base = lerp(albedo * 0.58, float3(0.015, 0.035, 0.068), night);
    float3 water_deep = w_base * (amb_diff * 2.4 + sun_color_fog.rgb * (0.24 + 0.52 * ndl) * shadow_vis);
    float3 water_env = lerp(float3(0.06, 0.16, 0.28), cube_lin * 0.95, 0.72) * lerp(1.0, 0.12, night);
    float w_fres = 1.0 - ndv;
    float3 water_col = lerp(water_deep, water_env, clamp(0.16 + w_fres * w_fres * 0.66, 0.0, 0.76));
    water_col += sun_color_fog.rgb * ((s32 * s32) * shadow_vis * lerp(1.50, 0.45, night));

    float pane = clamp((0.75 - tex.a) * 2.2, 0.0, 1.0);
    float3 glass_day = cube_lin * 1.05 + sun_color_fog.rgb * (s32 * shadow_vis * 0.90);
    float3 window_rgb = lerp(lerp(lit, lerp(lit * 0.45, glass_day, 0.80), pane), lit + float3(1.10, 0.58, 0.18) * (pane * night * 0.85), night);

    float3 em_lin = i.v_color.rgb * tex.rgb;
    em_lin = em_lin * em_lin * (1.25 + 0.80 * night);

    float3 rgb = lerp(lit, water_col, is_water);
    rgb = lerp(rgb, window_rgb, is_window);
    rgb = lerp(rgb, em_lin, is_emissive);

    float fog_d = max(0.0, cam_dist - fog_color.w) * sun_color_fog.w;
    float fog_t = clamp(fog_d * fog_d * 0.78, 0.0, 0.70) * (1.0 - is_unlit * 0.92) * (1.0 - is_emissive * 0.45);
    float3 fog_lin = fog_color.rgb * fog_color.rgb;
    rgb = lerp(rgb, fog_lin, fog_t);

    float3 graded = aces_linear_to_srgb(rgb, night);
    float3 unlit_rgb = i.v_color.rgb * tex.rgb;
    float3 final_rgb = lerp(graded, unlit_rgb, is_unlit);
    float out_a = lerp(1.0, i.v_color.a * tex.a, step(0.5, is_unlit));
    return float4(final_rgb, out_a);
}
)HLSL";

static const char *const HLSL_INST_VS = R"HLSL(
cbuffer WorldCB : register(b0) {
    column_major float4x4 view_proj;
    column_major float4x4 shadow_view_proj;
    float4 cam_pos_time;
    float4 sun_dir_night;
    float4 sun_color_fog;
    float4 amb_sky;
    float4 amb_ground;
    float4 fog_color;
    float4 shadow_params;
};
struct VSIn {
    float3 a_pos     : POSITION;
    float3 a_norm    : COLOR0;
    float3 a_uvao    : TEXCOORD0;
    float4 i_pos_cos : TEXCOORD1;
    float4 i_scl_sin : TEXCOORD2;
    float4 i_tint_em : TEXCOORD3;
};
struct VSOut {
    float4 pos       : SV_Position;
    float4 v_tint_em : COLOR0;
    float3 v_normal  : TEXCOORD0;
    float3 v_uvao    : TEXCOORD1;
    float3 v_wpos    : TEXCOORD2;
    float4 v_shadow  : TEXCOORD3;
};
VSOut main(VSIn i) {
    float c = i.i_pos_cos.w;
    float s = i.i_scl_sin.w;
    float3 sp = i.a_pos * i.i_scl_sin.xyz;
    float3 rp = float3(sp.x * c + sp.z * s, sp.y, -sp.x * s + sp.z * c);
    float3 wp = rp + i.i_pos_cos.xyz;

    float3 sn = i.a_norm / max(i.i_scl_sin.xyz, float3(0.05, 0.05, 0.05));
    float3 rn = normalize(float3(sn.x * c + sn.z * s, sn.y, -sn.x * s + sn.z * c));

    VSOut o;
    o.pos = mul(view_proj, float4(wp, 1.0));
    o.v_tint_em = i.i_tint_em;
    o.v_normal = rn;
    o.v_uvao = i.a_uvao;
    o.v_wpos = wp;

    float cos_s = clamp(dot(rn, sun_dir_night.xyz), 0.0, 1.0);
    float sin_s = sqrt(max(0.0, 1.0 - cos_s * cos_s));
    float3 biased_pos = wp + rn * (shadow_params.z * (0.28 + 0.72 * sin_s));
    float4 sc = mul(shadow_view_proj, float4(biased_pos, 1.0));
    o.v_shadow = float4(sc.x * 0.5 + 0.5, 0.5 - sc.y * 0.5, sc.z, 1.0);
    return o;
}
)HLSL";

static const char *const HLSL_ARCH_PS = R"HLSL(
cbuffer WorldCB : register(b0) {
    column_major float4x4 view_proj;
    column_major float4x4 shadow_view_proj;
    float4 cam_pos_time;
    float4 sun_dir_night;
    float4 sun_color_fog;
    float4 amb_sky;
    float4 amb_ground;
    float4 fog_color;
    float4 shadow_params;
};
Texture2D u_arch_alb : register(t0);
Texture2D u_shadow   : register(t1);
Texture2D u_arch_nrm : register(t2);
Texture2D u_arch_orm : register(t3);
TextureCube u_env    : register(t4);
SamplerState s_alb   : register(s0);
SamplerState s_shad  : register(s1);
SamplerState s_nrm   : register(s2);
SamplerState s_orm   : register(s3);
SamplerState s_cube  : register(s4);

struct PSIn {
    float4 pos       : SV_Position;
    float4 v_tint_em : COLOR0;
    float3 v_normal  : TEXCOORD0;
    float3 v_uvao    : TEXCOORD1;
    float3 v_wpos    : TEXCOORD2;
    float4 v_shadow  : TEXCOORD3;
};

float3 F_Schlick_fast(float cos_t, float3 f0) {
    float p = 1.0 - clamp(cos_t, 0.0, 1.0);
    float p2 = p * p;
    return f0 + (float3(1.0, 1.0, 1.0) - f0) * (p2 * p2);
}

float3 aces_linear_to_srgb(float3 lin, float night) {
    float3 c = max(lin * 1.12, float3(0.0, 0.0, 0.0));
    float3 mapped = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
    float3 srgb = sqrt(clamp(mapped, 0.0, 1.0));
    float luma = dot(srgb, float3(0.299, 0.587, 0.114));
    srgb = clamp(lerp(float3(luma, luma, luma), srgb, lerp(1.16, 1.06, night)), 0.0, 1.0);
    float3 sh = lerp(float3(0.97, 0.99, 1.03), float3(0.94, 0.97, 1.04), night);
    float3 hi = lerp(float3(1.03, 1.01, 0.97), float3(1.04, 0.98, 0.93), night);
    return clamp(srgb * lerp(sh, hi, smoothstep(0.22, 0.72, luma)), 0.0, 1.0);
}

float4 main(PSIn i) : SV_Target {
    float3 n_geo = normalize(i.v_normal);
    float3 pos = i.v_wpos;
    float night = sun_dir_night.w;
    float cam_dist = length(cam_pos_time.xyz - pos);

    float4 tex = u_arch_alb.Sample(s_alb, i.v_uvao.xy);
    float3 orm = u_arch_orm.Sample(s_orm, i.v_uvao.xy).rgb;
    float glass = clamp((0.72 - tex.a) * 2.2, 0.0, 1.0) * step(abs(n_geo.y), 0.55);

    float3 up_ref = lerp(float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0), step(0.85, abs(n_geo.y)));
    float3 t_vec = normalize(cross(up_ref, n_geo));
    float3 b_vec = cross(n_geo, t_vec);
    float2 nm_xy = (u_arch_nrm.Sample(s_nrm, i.v_uvao.xy).rg * 2.0 - 1.0) * lerp(0.82, 0.18, glass);
    float3 n = normalize(t_vec * nm_xy.x + b_vec * nm_xy.y + n_geo * sqrt(max(0.15, 1.0 - dot(nm_xy, nm_xy))));

    float2 suv = i.v_shadow.xy;
    float sref = i.v_shadow.z - 0.00020;
    float2 stx = shadow_params.xy * 0.75;
    float pcf = 0.5 * (
        step(sref, u_shadow.Sample(s_shad, suv - stx).r) +
        step(sref, u_shadow.Sample(s_shad, suv + stx).r)
    );
    float2 edge = abs(suv * 2.0 - 1.0);
    float in_box = step(max(edge.x, edge.y), 0.96) * step(0.001, i.v_shadow.z) * step(i.v_shadow.z, 0.996);
    float shadow_vis = lerp(1.0, pcf, in_box * shadow_params.w);

    float3 srgb_alb = tex.rgb * i.v_tint_em.rgb;
    float3 albedo = srgb_alb * srgb_alb;
    float rough = clamp(lerp(orm.g, 0.10, glass * 0.85) + clamp(cam_dist * 0.002, 0.0, 0.14), 0.10, 0.96);
    float metal = clamp(lerp(orm.b, 0.25, glass * 0.5), 0.0, 0.85);
    float ao = clamp(i.v_uvao.z * lerp(0.62, 1.0, orm.r), 0.42, 1.0);

    float3 sun_d = sun_dir_night.xyz;
    float3 view_dir = normalize(cam_pos_time.xyz - pos);
    float3 half_v = normalize(sun_d + view_dir);
    float ndl = max(dot(n, sun_d), 0.0);
    float ndv = max(dot(n, view_dir), 0.001);
    float ndh = max(dot(n, half_v), 0.0);

    float s2 = ndh * ndh;
    float s4 = s2 * s2;
    float s8 = s4 * s4;
    float s16 = s8 * s8;
    float s32 = s16 * s16;
    float spec_lobe = lerp(s8, s32, clamp(1.0 - rough, 0.0, 1.0));

    float3 f0 = lerp(float3(0.04, 0.04, 0.04), albedo, metal);
    float3 F = F_Schlick_fast(ndv, f0);
    float wrap_ndl = clamp((dot(n, sun_d) + 0.12) / 1.12, 0.0, 1.0);
    float3 direct = (albedo * (1.0 - metal * 0.40) * 0.92 * wrap_ndl + F * (spec_lobe * ndl * (0.45 + 0.85 * glass))) * sun_color_fog.rgb * shadow_vis;

    float3 refl_dir = reflect(-view_dir, n);
    float3 cube_raw = u_env.Sample(s_cube, normalize(float3(refl_dir.x, max(refl_dir.y, 0.02), refl_dir.z))).rgb;
    float3 cube_lin = cube_raw * cube_raw;
    float3 sky_tint = lerp(cube_lin * 0.85, float3(0.26, 0.48, 0.78), 0.25) * (1.0 - night * 0.84);
    float3 ibl_spec = sky_tint * (F * (1.0 - rough * 0.70) * 0.65 + glass * (0.35 + 0.45 * F.r));

    float hemi = n.y * 0.5 + 0.5;
    float3 amb_diff = lerp(amb_ground.rgb, amb_sky.rgb, hemi) * ao;
    float3 rgb = albedo * amb_diff * (1.0 - glass * 0.52) * (1.0 - metal * 0.30) + direct + ibl_spec;

    float3 gp = pos * float3(6.8, 8.2, 6.8);
    float3 cell_id = floor(gp);
    float fy = frac(gp.y);
    float floor_band = smoothstep(0.10, 0.24, fy) * (1.0 - smoothstep(0.78, 0.94, fy));
    float3 hp = frac(cell_id * float3(0.1031, 0.1030, 0.0973));
    hp += dot(hp, hp.yzx + 33.33);
    float room_h = frac((hp.x + hp.y) * hp.z);
    float room_var = 0.35 + 0.65 * frac(room_h * 19.37);
    float lit_room = smoothstep(0.66, 0.74, room_h) * floor_band * glass * night;
    float3 win_col = lerp(float3(0.62, 0.34, 0.11), float3(0.30, 0.46, 0.68), step(0.86, room_h));
    rgb += win_col * lerp(float3(1.0, 1.0, 1.0), tex.rgb * 1.75, 0.35) * (lit_room * room_var * 0.78);
    rgb += albedo * float3(0.28, 0.18, 0.08) * (night * (1.0 - smoothstep(0.0, 0.90, pos.y)) * (1.0 - glass));

    float fog_d = max(0.0, cam_dist - fog_color.w) * sun_color_fog.w;
    float fog_t = clamp(fog_d * fog_d * 0.78, 0.0, 0.70);
    float3 fog_lin = fog_color.rgb * fog_color.rgb;
    rgb = lerp(rgb, fog_lin, fog_t);

    return float4(aces_linear_to_srgb(rgb, night), 1.0);
}
)HLSL";

static const char *const HLSL_INST_PS = R"HLSL(
cbuffer WorldCB : register(b0) {
    column_major float4x4 view_proj;
    column_major float4x4 shadow_view_proj;
    float4 cam_pos_time;
    float4 sun_dir_night;
    float4 sun_color_fog;
    float4 amb_sky;
    float4 amb_ground;
    float4 fog_color;
    float4 shadow_params;
};
Texture2D u_albedo  : register(t0);
Texture2D u_shadow  : register(t1);
Texture2D u_orm     : register(t2);
TextureCube u_env   : register(t3);
SamplerState s_alb  : register(s0);
SamplerState s_shad : register(s1);
SamplerState s_orm  : register(s2);
SamplerState s_cube : register(s3);

struct PSIn {
    float4 pos       : SV_Position;
    float4 v_tint_em : COLOR0;
    float3 v_normal  : TEXCOORD0;
    float3 v_uvao    : TEXCOORD1;
    float3 v_wpos    : TEXCOORD2;
    float4 v_shadow  : TEXCOORD3;
};

float3 F_Schlick_fast(float cos_t, float3 f0) {
    float p = 1.0 - clamp(cos_t, 0.0, 1.0);
    float p2 = p * p;
    return f0 + (float3(1.0, 1.0, 1.0) - f0) * (p2 * p2);
}

float3 aces_linear_to_srgb(float3 lin, float night) {
    float3 c = max(lin * 1.12, float3(0.0, 0.0, 0.0));
    float3 mapped = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
    float3 srgb = sqrt(clamp(mapped, 0.0, 1.0));
    float luma = dot(srgb, float3(0.299, 0.587, 0.114));
    srgb = clamp(lerp(float3(luma, luma, luma), srgb, lerp(1.16, 1.06, night)), 0.0, 1.0);
    float3 sh = lerp(float3(0.97, 0.99, 1.03), float3(0.94, 0.97, 1.04), night);
    float3 hi = lerp(float3(1.03, 1.01, 0.97), float3(1.04, 0.98, 0.93), night);
    return clamp(srgb * lerp(sh, hi, smoothstep(0.22, 0.72, luma)), 0.0, 1.0);
}

float4 main(PSIn i) : SV_Target {
    float3 n = normalize(i.v_normal);
    float3 pos = i.v_wpos;
    float night = sun_dir_night.w;
    float cam_dist = length(cam_pos_time.xyz - pos);
    float em_flag = i.v_tint_em.w;

    float3 tex_alb = u_albedo.Sample(s_alb, i.v_uvao.xy).rgb;
    float3 orm = u_orm.Sample(s_orm, i.v_uvao.xy).rgb;

    float2 suv = i.v_shadow.xy;
    float sref = i.v_shadow.z - 0.00020;
    float2 stx = shadow_params.xy * 0.75;
    float pcf = 0.5 * (
        step(sref, u_shadow.Sample(s_shad, suv - stx).r) +
        step(sref, u_shadow.Sample(s_shad, suv + stx).r)
    );
    float2 edge = abs(suv * 2.0 - 1.0);
    float in_box = step(max(edge.x, edge.y), 0.96) * step(0.001, i.v_shadow.z) * step(i.v_shadow.z, 0.996);
    float shadow_vis = lerp(1.0, pcf, in_box * shadow_params.w);

    float3 srgb_alb = tex_alb * i.v_tint_em.rgb;
    float3 albedo = srgb_alb * srgb_alb;
    float is_car = clamp(1.0 - abs(em_flag - 0.5) * 4.0, 0.0, 1.0);
    float is_lamp = clamp(1.0 - abs(em_flag - 2.0) * 2.0, 0.0, 1.0);
    float kaiju_charge = clamp(em_flag - 2.8, 0.0, 1.2);

    float rough = clamp(lerp(orm.g, min(orm.g, 0.26), is_car * 0.75), 0.14, 0.96);
    float metal = clamp(lerp(orm.b, max(orm.b, 0.52), is_car * 0.45), 0.0, 0.85);
    float ao = clamp(i.v_uvao.z * lerp(0.68, 1.0, orm.r), 0.52, 1.0);

    float3 sun_d = sun_dir_night.xyz;
    float3 view_dir = normalize(cam_pos_time.xyz - pos);
    float3 half_v = normalize(sun_d + view_dir);
    float ndl = max(dot(n, sun_d), 0.0);
    float ndv = max(dot(n, view_dir), 0.001);
    float ndh = max(dot(n, half_v), 0.0);

    float s2 = ndh * ndh;
    float s4 = s2 * s2;
    float s8 = s4 * s4;
    float s16 = s8 * s8;
    float spec_lobe = lerp(s8, s16 * s16, clamp(1.0 - rough, 0.0, 1.0));

    float3 f0 = lerp(float3(0.04, 0.04, 0.04), albedo, metal);
    float3 F_ibl = F_Schlick_fast(ndv, f0);
    float wrap_ndl = clamp((dot(n, sun_d) + 0.22) / 1.22, 0.0, 1.0);
    float3 direct = (albedo * (1.0 - metal * 0.35) * 0.92 * wrap_ndl + F_ibl * (spec_lobe * ndl * 0.85)) * sun_color_fog.rgb * shadow_vis;

    float3 refl_dir = reflect(-view_dir, n);
    float3 cube_raw = u_env.Sample(s_cube, normalize(float3(refl_dir.x, max(refl_dir.y, 0.02), refl_dir.z))).rgb;
    float3 cube_lin = cube_raw * cube_raw;
    float3 ibl_spec = cube_lin * (1.0 - night * 0.84) * (F_ibl * (1.0 - rough * 0.65) * 0.85);

    float hemi = n.y * 0.5 + 0.5;
    float3 amb_diff = lerp(amb_ground.rgb, amb_sky.rgb, hemi) * ao;
    float3 rgb = albedo * amb_diff * (1.0 - metal * 0.30) + direct + ibl_spec;

    float luma_t = dot(tex_alb, float3(0.299, 0.587, 0.114));
    rgb += float3(1.15, 0.84, 0.38) * (is_lamp * smoothstep(0.45, 0.75, luma_t) * (0.35 + 1.50 * night));
    float dorsal_blue = smoothstep(0.10, 0.30, tex_alb.b - tex_alb.r);
    rgb += float3(0.18, 0.78, 2.60) * (dorsal_blue * kaiju_charge * 1.45);

    float fog_d = max(0.0, cam_dist - fog_color.w) * sun_color_fog.w;
    float fog_t = clamp(fog_d * fog_d * 0.78, 0.0, 0.70);
    float3 fog_lin = fog_color.rgb * fog_color.rgb;
    rgb = lerp(rgb, fog_lin, fog_t);

    return float4(aces_linear_to_srgb(rgb, night), 1.0);
}
)HLSL";

static const char *const HLSL_SKY_VS = R"HLSL(
struct VSOut {
    float4 pos   : SV_Position;
    float2 v_ndc : TEXCOORD0;
};
VSOut main(float2 a_pos : POSITION) {
    VSOut o;
    o.pos = float4(a_pos, 0.9999, 1.0);
    o.v_ndc = a_pos;
    return o;
}
)HLSL";

static const char *const HLSL_SKY_PS = R"HLSL(
cbuffer SkyCB : register(b0) {
    float4 zenith_color;
    float4 horizon_color;
    float4 ground_color;
    float4 sun_color;
    float4 cam_fwd;
    float4 cam_rgt;
    float4 cam_up;
};
TextureCube u_sky_day    : register(t0);
TextureCube u_sky_sunset : register(t1);
SamplerState s_cube      : register(s0);

struct PSIn {
    float4 pos   : SV_Position;
    float2 v_ndc : TEXCOORD0;
};

float4 main(PSIn i) : SV_Target {
    float night = zenith_color.w;
    float sunset = cam_fwd.w;
    float2 ndc = i.v_ndc;

    float3 ray = normalize(cam_fwd.xyz + cam_rgt.xyz * (ndc.x * cam_rgt.w) + cam_up.xyz * (ndc.y * cam_up.w));
    float3 sky_ray = normalize(float3(ray.x, max(ray.y + 0.36, 0.08), ray.z));

    float3 hdri_sky = lerp(u_sky_day.Sample(s_cube, sky_ray).rgb, u_sky_sunset.Sample(s_cube, sky_ray).rgb, sunset);
    float elev = smoothstep(0.02, 0.52, ray.y + 0.34);
    float3 grad_sky = lerp(
        lerp(float3(0.76, 0.87, 0.97), float3(0.24, 0.54, 0.88), elev),
        lerp(float3(0.96, 0.82, 0.68), float3(0.32, 0.52, 0.84), elev),
        sunset
    );
    float3 sky = lerp(grad_sky, hdri_sky * 1.05, 0.42);

    float h_band = 1.0 - smoothstep(0.0, 0.28, max(ray.y + 0.28, 0.0));
    sky = lerp(sky, horizon_color.rgb, h_band * 0.46);

    float2 hp = ray.xz / max(length(ray.xz), 0.001);
    float ma1 = frac((hp.x * 2.6 + hp.y * 1.9 + 0.4) * 0.15915494) * 6.2831853 - 3.14159265;
    float ma2 = frac((hp.x * 5.3 - hp.y * 4.1 + 1.2) * 0.15915494) * 6.2831853 - 3.14159265;
    float ma3 = frac((hp.x * 9.7 + hp.y * 7.2 - 0.8) * 0.15915494) * 6.2831853 - 3.14159265;
    float elev_r = ray.y + 0.24;
    float h_far = 0.12 + 0.065 * sin(ma1) + 0.042 * cos(ma2) + 0.018 * sin(ma3);
    float m_far = (1.0 - smoothstep(h_far - 0.008, h_far + 0.018, elev_r)) * smoothstep(-0.08, 0.02, elev_r);
    float3 far_col = lerp(
        lerp(lerp(horizon_color.rgb, float3(0.46, 0.60, 0.76), 0.48),
             lerp(horizon_color.rgb, float3(0.44, 0.34, 0.48), 0.46), sunset),
        float3(0.05, 0.07, 0.13), night);
    sky = lerp(sky, far_col, m_far * 0.58);

    float h_near = 0.055 + 0.032 * cos(ma1 + 1.4) + 0.024 * sin(ma2 - 0.6) + 0.012 * cos(ma3);
    float m_near = (1.0 - smoothstep(h_near - 0.006, h_near + 0.012, elev_r)) * smoothstep(-0.08, 0.01, elev_r);
    float3 near_col = lerp(
        lerp(lerp(horizon_color.rgb, float3(0.32, 0.48, 0.56), 0.56),
             lerp(horizon_color.rgb, float3(0.30, 0.26, 0.34), 0.52), sunset),
        float3(0.035, 0.052, 0.095), night);
    sky = lerp(sky, near_col, m_near * 0.64);

    sky = lerp(sky, zenith_color.rgb + horizon_color.rgb * h_band * 0.65, night * 0.92);

    float cloud_mask = smoothstep(-0.18, 0.24, ray.y + 0.34);
    float2 cp = ray.xz * (1.15 / max(ray.y + 0.44, 0.16));
    float ct = sun_color.w;
    float ca1 = frac((cp.x * 1.1 + cp.y * 0.65 + ct * 0.16) * 0.15915494) * 6.2831853 - 3.14159265;
    float ca2 = frac((cp.x * 2.4 - cp.y * 1.55 - ct * 0.10) * 0.15915494) * 6.2831853 - 3.14159265;
    float wisps = smoothstep(0.10, 0.66, sin(ca1) * 0.62 + cos(ca2) * 0.38) * cloud_mask;
    float3 cloud_col = lerp(lerp(float3(0.98, 0.98, 0.97), float3(1.0, 0.90, 0.78), sunset * 0.55), float3(0.10, 0.14, 0.22), night * 0.90);
    sky = lerp(sky, cloud_col, wisps * lerp(0.44, 0.08, night));

    float2 sp = float2(ndc.x - ground_color.w, (ndc.y - horizon_color.w) * 0.5625);
    float sd = length(sp);
    sky += sun_color.rgb * (exp(-sd * 3.6) * lerp(0.30, 0.42, sunset) + clamp(1.0 - sd * 28.0, 0.0, 1.0) * 0.90);

    float3 lin = sky * sky * 1.12;
    float3 mapped = sqrt(clamp((lin * (2.51 * lin + 0.03)) / (lin * (2.43 * lin + 0.59) + 0.14), 0.0, 1.0));
    return float4(mapped, 1.0);
}
)HLSL";

static const char *const HLSL_UI_VS = R"HLSL(
cbuffer UiCB : register(b0) {
    float4 screen_scale;
};
struct VSIn {
    float2 a_pos   : POSITION;
    float4 a_color : COLOR0;
    float2 a_uv    : TEXCOORD0;
};
struct VSOut {
    float4 pos     : SV_Position;
    float4 v_color : COLOR0;
    float2 v_uv    : TEXCOORD0;
};
VSOut main(VSIn i) {
    VSOut o;
    float2 clip = i.a_pos * screen_scale.xy + screen_scale.zw;
    o.pos = float4(clip, 0.0, 1.0);
    o.v_color = i.a_color;
    o.v_uv = i.a_uv;
    return o;
}
)HLSL";

static const char *const HLSL_UI_PS = R"HLSL(
Texture2D u_tex   : register(t0);
SamplerState s_ui : register(s0);
struct PSIn {
    float4 pos     : SV_Position;
    float4 v_color : COLOR0;
    float2 v_uv    : TEXCOORD0;
};
float4 main(PSIn i) : SV_Target {
    return i.v_color * u_tex.Sample(s_ui, i.v_uv);
}
)HLSL";
