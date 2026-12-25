#version 450
// Micropolis 360 - Half-Res Screen-Space Ambient Occlusion (SSAO)
// 8-tap interleaved-gradient-rotated kernel with depth-range rejection (zero halos, xost GLSL 450 safe).
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;

layout(set = 0, binding = 0) uniform sampler2D u_depth;

layout(push_constant) uniform Push {
    vec4 params; // x = 1/W, y = 1/H, z = z_near, w = z_far
    vec4 radius; // x = sample radius (screen UV), y = depth bias, z = power/intensity, w = range reject
} pc;

float linearize_depth(float d) {
    float zn = pc.params.z;
    float zf = pc.params.w;
    return (zn * zf) / max(zf - d * (zf - zn), 0.001);
}

void main()
{
    float d0 = texture(u_depth, v_uv).r;
    float z0 = linearize_depth(d0);
    // Skip sky pixels cleanly
    if (d0 >= 0.9995) {
        o_color = vec4(1.0, 1.0, 1.0, 1.0);
        return;
    }

    // Interleaved gradient noise angle in [-pi, pi]
    float ig = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    float ang = ig * 6.2831853 - 3.14159265;
    float ca = cos(ang);
    float sa = sin(ang);

    float rad = pc.radius.x * clamp(28.0 / max(z0, 4.0), 0.35, 1.45);
    float bias = pc.radius.y + z0 * 0.004;
    float rmax = pc.radius.w + z0 * 0.05;
    vec2 aspect = vec2(pc.params.x * 640.0 / 1280.0 + 0.5, 1.0); // keep circular in 16:9
    vec2 scale = vec2(rad * 0.5625, rad);

    float occ = 0.0;
    // 8 rotated golden-angle samples at 2 radii (fast & clean)
    vec2 k0 = vec2( 0.45,  0.00);
    vec2 k1 = vec2(-0.34,  0.30);
    vec2 k2 = vec2( 0.14, -0.43);
    vec2 k3 = vec2( 0.22,  0.40);
    vec2 k4 = vec2(-0.85,  0.18);
    vec2 k5 = vec2( 0.62,  0.65);
    vec2 k6 = vec2(-0.28, -0.84);
    vec2 k7 = vec2( 0.78, -0.48);

    vec2 r0 = vec2(k0.x * ca - k0.y * sa, k0.x * sa + k0.y * ca) * scale;
    vec2 r1 = vec2(k1.x * ca - k1.y * sa, k1.x * sa + k1.y * ca) * scale;
    vec2 r2 = vec2(k2.x * ca - k2.y * sa, k2.x * sa + k2.y * ca) * scale;
    vec2 r3 = vec2(k3.x * ca - k3.y * sa, k3.x * sa + k3.y * ca) * scale;
    vec2 r4 = vec2(k4.x * ca - k4.y * sa, k4.x * sa + k4.y * ca) * scale;
    vec2 r5 = vec2(k5.x * ca - k5.y * sa, k5.x * sa + k5.y * ca) * scale;
    vec2 r6 = vec2(k6.x * ca - k6.y * sa, k6.x * sa + k6.y * ca) * scale;
    vec2 r7 = vec2(k7.x * ca - k7.y * sa, k7.x * sa + k7.y * ca) * scale;

    float dz;
    dz = z0 - linearize_depth(texture(u_depth, v_uv + r0).r); occ += step(bias, dz) * smoothstep(rmax, rmax * 0.25, dz);
    dz = z0 - linearize_depth(texture(u_depth, v_uv + r1).r); occ += step(bias, dz) * smoothstep(rmax, rmax * 0.25, dz);
    dz = z0 - linearize_depth(texture(u_depth, v_uv + r2).r); occ += step(bias, dz) * smoothstep(rmax, rmax * 0.25, dz);
    dz = z0 - linearize_depth(texture(u_depth, v_uv + r3).r); occ += step(bias, dz) * smoothstep(rmax, rmax * 0.25, dz);
    dz = z0 - linearize_depth(texture(u_depth, v_uv + r4).r); occ += step(bias, dz) * smoothstep(rmax, rmax * 0.25, dz);
    dz = z0 - linearize_depth(texture(u_depth, v_uv + r5).r); occ += step(bias, dz) * smoothstep(rmax, rmax * 0.25, dz);
    dz = z0 - linearize_depth(texture(u_depth, v_uv + r6).r); occ += step(bias, dz) * smoothstep(rmax, rmax * 0.25, dz);
    dz = z0 - linearize_depth(texture(u_depth, v_uv + r7).r); occ += step(bias, dz) * smoothstep(rmax, rmax * 0.25, dz);

    float ao = clamp(1.0 - (occ * 0.125) * pc.radius.z, 0.28, 1.0);
    // Keep very distant aerial view crisp and bright
    ao = mix(ao, 1.0, smoothstep(55.0, 120.0, z0));
    o_color = vec4(ao, ao, ao, 1.0);
}
