#version 450
// Micropolis 360 - APEX 360 TURBO Single-Pass Cinematic Composite
// 2x MSAA Scene + Fast Inline 4-Tap Depth Crevice AO + Quarter-Res Bloom + Subtle Far Softness + ACES Filmic + Color Grade + Vignette
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;

layout(set = 0, binding = 0) uniform sampler2D u_scene;
layout(set = 0, binding = 1) uniform sampler2D u_depth;
layout(set = 0, binding = 2) uniform sampler2D u_bloom;

layout(push_constant) uniform Push {
    vec4 params;     // x = 1/W, y = 1/H, z = ACES blend [0..1], w = bloom strength
    vec4 fx_params;  // x = z_near, y = z_far, z = focus_dist, w = ao strength
    vec4 grade;      // x = exposure, y = dof strength, z = night factor, w = unused
} pc;

float linearize_depth(float d) {
    float zn = pc.fx_params.x;
    float zf = pc.fx_params.y;
    return (zn * zf) / max(zf - d * (zf - zn), 0.001);
}

void main()
{
    vec2 px = pc.params.xy;
    vec3 base = texture(u_scene, v_uv).rgb;
    float d0 = texture(u_depth, v_uv).r;
    float z0 = linearize_depth(d0);
    float lm = dot(base, vec3(0.299, 0.587, 0.114));

    // Fast inline 4-tap depth-crevice AO (replaces 3 full SSAO passes at ~1/4 the GPU cost!)
    vec2 ao_r = px * clamp(140.0 / max(z0, 6.0), 2.0, 9.0);
    float dz0 = z0 - linearize_depth(texture(u_depth, v_uv + vec2(-ao_r.x, -ao_r.y)).r);
    float dz1 = z0 - linearize_depth(texture(u_depth, v_uv + vec2( ao_r.x, -ao_r.y)).r);
    float dz2 = z0 - linearize_depth(texture(u_depth, v_uv + vec2(-ao_r.x,  ao_r.y)).r);
    float dz3 = z0 - linearize_depth(texture(u_depth, v_uv + vec2( ao_r.x,  ao_r.y)).r);
    float bias = 0.12 + z0 * 0.005;
    float rmax = 2.4 + z0 * 0.06;
    float occ = 0.25 * (
        step(bias, dz0) * smoothstep(rmax, rmax * 0.25, dz0) +
        step(bias, dz1) * smoothstep(rmax, rmax * 0.25, dz1) +
        step(bias, dz2) * smoothstep(rmax, rmax * 0.25, dz2) +
        step(bias, dz3) * smoothstep(rmax, rmax * 0.25, dz3)
    );
    float ao = mix(1.0, clamp(1.0 - occ * pc.fx_params.w, 0.58, 1.0), step(d0, 0.9994) * (1.0 - smoothstep(0.55, 0.92, lm)));
    base *= ao;

    // Subtle far-horizon depth softness (velvety modern aerial bokeh, keeps foreground razor sharp!)
    float focus = pc.fx_params.z;
    float coc = clamp(smoothstep(focus * 1.45, focus * 3.10, z0) * pc.grade.y, 0.0, 0.55) * step(d0, 0.9994);
    vec2 dr = px * (1.2 + coc * 1.8);
    vec3 soft_tap = 0.5 * (texture(u_scene, v_uv + vec2(-dr.x, dr.y)).rgb + texture(u_scene, v_uv + vec2(dr.x, -dr.y)).rgb);
    base = mix(base, soft_tap, coc * 0.60);

    // Add quarter-res bloom
    base += texture(u_bloom, v_uv).rgb * pc.params.w;

    // Unreal ACES Filmic tone mapping (gamma-safe)
    vec3 lin = max(base, vec3(0.0));
    lin = lin * lin * pc.grade.x;
    vec3 aces = (lin * (2.51 * lin + 0.03)) / (lin * (2.43 * lin + 0.59) + 0.14);
    vec3 mapped = sqrt(clamp(aces, 0.0, 1.0));
    vec3 outc = mix(clamp(base, 0.0, 1.0), mapped, pc.params.z);

    // Subtle warm-key / cool-shadow split grade + vignette
    float luma = dot(outc, vec3(0.299, 0.587, 0.114));
    vec3 sh_tint = mix(vec3(0.97, 0.99, 1.03), vec3(0.94, 0.97, 1.06), pc.grade.z);
    vec3 hi_tint = mix(vec3(1.03, 1.01, 0.98), vec3(1.05, 0.98, 0.93), pc.grade.z);
    outc *= mix(sh_tint, hi_tint, smoothstep(0.22, 0.72, luma));
    outc = mix(vec3(luma), outc, 1.05);

    vec2 vc = v_uv - 0.5;
    outc = clamp(outc * (1.0 - dot(vc, vc) * 0.24), 0.0, 1.0);
    o_color = vec4(outc, 1.0);
}
