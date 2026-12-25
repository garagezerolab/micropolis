#version 450
// Micropolis 360 - APEX 360 PRO Lean Early-Z HDRI Cubemap Sky + 2-Octave Cirrus + Inline ACES Filmic
layout(location = 0) in vec2 v_ndc;
layout(location = 0) out vec4 o_color;

layout(set = 0, binding = 0) uniform samplerCube u_sky_day;
layout(set = 0, binding = 1) uniform samplerCube u_sky_sunset;

layout(push_constant) uniform Push {
    vec4 zenith_color;   // rgb = top sky tint, w = night factor [0..1]
    vec4 horizon_color;  // rgb = horizon haze, w = sun elevation offset
    vec4 ground_color;   // rgb = lower bounce, w = sun screen X
    vec4 sun_color;      // rgb = sun/moon disc color, w = drifting cloud phase in [-pi, pi]
    vec4 cam_fwd;        // xyz = camera forward, w = sunset factor [0..1]
    vec4 cam_rgt;        // xyz = camera right, w = tan(fov_y/2) * aspect
    vec4 cam_up;         // xyz = camera up, w = tan(fov_y/2)
} pc;

void main()
{
    float night = pc.zenith_color.w;
    float sunset = pc.cam_fwd.w;

    vec3 ray = normalize(pc.cam_fwd.xyz + pc.cam_rgt.xyz * (v_ndc.x * pc.cam_rgt.w) + pc.cam_up.xyz * (v_ndc.y * pc.cam_up.w));
    vec3 sky_ray = normalize(vec3(ray.x, max(ray.y + 0.36, 0.08), ray.z));

    vec3 hdri_sky = mix(texture(u_sky_day, sky_ray).rgb, texture(u_sky_sunset, sky_ray).rgb, sunset);
    float elev = smoothstep(0.02, 0.52, ray.y + 0.34);
    vec3 grad_sky = mix(
        mix(vec3(0.76, 0.87, 0.97), vec3(0.24, 0.54, 0.88), elev),
        mix(vec3(0.96, 0.82, 0.68), vec3(0.32, 0.52, 0.84), elev),
        sunset
    );
    vec3 sky = mix(grad_sky, hdri_sky * 1.05, 0.42);

    float h_band = 1.0 - smoothstep(0.0, 0.28, max(ray.y + 0.28, 0.0));
    sky = mix(sky, pc.horizon_color.rgb, h_band * 0.46);

    // SimCity 2013 layered misty mountain silhouettes along horizon (ZERO extra polygons, ZERO atan!)
    vec2 hp = ray.xz / max(length(ray.xz), 0.001);
    float ma1 = fract((hp.x * 2.6 + hp.y * 1.9 + 0.4) * 0.15915494) * 6.2831853 - 3.14159265;
    float ma2 = fract((hp.x * 5.3 - hp.y * 4.1 + 1.2) * 0.15915494) * 6.2831853 - 3.14159265;
    float ma3 = fract((hp.x * 9.7 + hp.y * 7.2 - 0.8) * 0.15915494) * 6.2831853 - 3.14159265;
    float elev_r = ray.y + 0.24;
    float h_far = 0.12 + 0.065 * sin(ma1) + 0.042 * cos(ma2) + 0.018 * sin(ma3);
    float m_far = smoothstep(h_far + 0.018, h_far - 0.008, elev_r) * smoothstep(-0.08, 0.02, elev_r);
    vec3 far_col = mix(
        mix(mix(pc.horizon_color.rgb, vec3(0.46, 0.60, 0.76), 0.48),
            mix(pc.horizon_color.rgb, vec3(0.44, 0.34, 0.48), 0.46), sunset),
        vec3(0.05, 0.07, 0.13), night);
    sky = mix(sky, far_col, m_far * 0.58);

    float h_near = 0.055 + 0.032 * cos(ma1 * 1.0 + 1.4) + 0.024 * sin(ma2 - 0.6) + 0.012 * cos(ma3);
    float m_near = smoothstep(h_near + 0.012, h_near - 0.006, elev_r) * smoothstep(-0.08, 0.01, elev_r);
    vec3 near_col = mix(
        mix(mix(pc.horizon_color.rgb, vec3(0.32, 0.48, 0.56), 0.56),
            mix(pc.horizon_color.rgb, vec3(0.30, 0.26, 0.34), 0.52), sunset),
        vec3(0.035, 0.052, 0.095), night);
    sky = mix(sky, near_col, m_near * 0.64);

    sky = mix(sky, pc.zenith_color.rgb + pc.horizon_color.rgb * h_band * 0.65, night * 0.92);

    // Lean 2-octave cirrus cloud wisps
    float cloud_mask = smoothstep(-0.18, 0.24, ray.y + 0.34);
    vec2 cp = ray.xz * (1.15 / max(ray.y + 0.44, 0.16));
    float ct = pc.sun_color.w;
    float ca1 = fract((cp.x * 1.1 + cp.y * 0.65 + ct * 0.16) * 0.15915494) * 6.2831853 - 3.14159265;
    float ca2 = fract((cp.x * 2.4 - cp.y * 1.55 - ct * 0.10) * 0.15915494) * 6.2831853 - 3.14159265;
    float wisps = smoothstep(0.10, 0.66, sin(ca1) * 0.62 + cos(ca2) * 0.38) * cloud_mask;
    vec3 cloud_col = mix(mix(vec3(0.98, 0.98, 0.97), vec3(1.0, 0.90, 0.78), sunset * 0.55), vec3(0.10, 0.14, 0.22), night * 0.90);
    sky = mix(sky, cloud_col, wisps * mix(0.44, 0.08, night));

    // Mie sun scattering glow + sun disc
    vec2 sp = vec2(v_ndc.x - pc.ground_color.w, (v_ndc.y - pc.horizon_color.w) * 0.5625);
    float sd = length(sp);
    sky += pc.sun_color.rgb * (exp(-sd * 3.6) * mix(0.30, 0.42, sunset) + clamp(1.0 - sd * 28.0, 0.0, 1.0) * 0.90);

    // Linear-space ACES Filmic matching arch.frag, instanced.frag & world.frag
    vec3 lin = sky * sky * 1.12;
    vec3 mapped = sqrt(clamp((lin * (2.51 * lin + 0.03)) / (lin * (2.43 * lin + 0.59) + 0.14), 0.0, 1.0));
    o_color = vec4(mapped, 1.0);
}
