#version 450
// Micropolis 360 - Depth-Aware Bilateral SSAO Blur (eliminates stipple while preserving building edges)
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;

layout(set = 0, binding = 0) uniform sampler2D u_ssao;
layout(set = 0, binding = 1) uniform sampler2D u_depth;

layout(push_constant) uniform Push {
    vec4 params; // x = dx, y = dy, z = z_near, w = z_far
} pc;

float linearize_depth(float d) {
    float zn = pc.params.z;
    float zf = pc.params.w;
    return (zn * zf) / max(zf - d * (zf - zn), 0.001);
}

void main()
{
    vec2 step_uv = pc.params.xy;
    float ao_c = texture(u_ssao, v_uv).r;
    float z_c = linearize_depth(texture(u_depth, v_uv).r);

    float sum = ao_c * 0.30;
    float wsum = 0.30;

    float inv_sig = 1.0 / max(1.2 + z_c * 0.04, 0.5);

    vec2 o1 = step_uv * 1.3;
    vec2 o2 = step_uv * 2.8;
    float a, z, w;

    a = texture(u_ssao, v_uv + o1).r; z = linearize_depth(texture(u_depth, v_uv + o1).r);
    w = 0.22 * exp(-abs(z - z_c) * inv_sig); sum += a * w; wsum += w;

    a = texture(u_ssao, v_uv - o1).r; z = linearize_depth(texture(u_depth, v_uv - o1).r);
    w = 0.22 * exp(-abs(z - z_c) * inv_sig); sum += a * w; wsum += w;

    a = texture(u_ssao, v_uv + o2).r; z = linearize_depth(texture(u_depth, v_uv + o2).r);
    w = 0.13 * exp(-abs(z - z_c) * inv_sig); sum += a * w; wsum += w;

    a = texture(u_ssao, v_uv - o2).r; z = linearize_depth(texture(u_depth, v_uv - o2).r);
    w = 0.13 * exp(-abs(z - z_c) * inv_sig); sum += a * w; wsum += w;

    float res = sum / max(wsum, 0.001);
    o_color = vec4(res, res, res, 1.0);
}
