// Micropolis 360 - Native Windows x64 Portable Direct3D 11 Host
// 100% self-contained single-file portable .exe (all 14 binary assets & 12 HLSL SM 5.0 shaders embedded,
// static CRT /MT, zero registry/AppData, portable saves\ next to .exe, 4x MSAA, 16x Anisotropy,
// XInput Xbox Controller + full Keyboard & Mouse support, borderless fullscreen F11 / Alt+Enter).

#include <winsock2.h>
#include <windows.h>
#include <windowsx.h>
#include <d3d11.h>
#include <dxgi.h>
#include <d3dcompiler.h>
#include <xinput.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "app.h"
#include "audio.h"
#include "generated/assets_font.h"
#include "mesh_builder.h"
#include "micropolis.h"
#include "model_library.h"
#include "textures.h"
#include "ui.h"
#include "win32_assets.h"
#include "win32_shaders.h"

namespace {

static inline uint16_t be16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static inline uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static inline float bef32(const uint8_t *p) {
    uint32_t u = be32(p);
    float f;
    memcpy(&f, &u, 4);
    return f;
}

template <typename T>
static inline void safe_release(T *&p) { if (p) { p->Release(); p = nullptr; } }

struct WinResData {
    const uint8_t *ptr = nullptr;
    uint32_t size = 0;
};

static WinResData load_rcdata(int id) {
    WinResData r{};
    HRSRC hs = FindResourceW(nullptr, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10)); // RT_RCDATA
    if (!hs) return r;
    HGLOBAL hg = LoadResource(nullptr, hs);
    if (!hg) return r;
    r.ptr = (const uint8_t *)LockResource(hg);
    r.size = (uint32_t)SizeofResource(nullptr, hs);
    return r;
}

// ---------- Portable Windows Math Helpers ----------
static bool mat4_invert(const float m[16], float invOut[16]) {
    double inv[16], det;
    inv[0] = m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
    inv[4] = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
    inv[8] = m[4]*m[9]*m[15] - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
    inv[12] = -m[4]*m[9]*m[14] + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];
    inv[1] = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
    inv[5] = m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
    inv[9] = -m[0]*m[9]*m[15] + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
    inv[13] = m[0]*m[9]*m[14] - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];
    inv[2] = m[1]*m[6]*m[15] - m[1]*m[7]*m[14] - m[5]*m[2]*m[15] + m[5]*m[3]*m[14] + m[13]*m[2]*m[7] - m[13]*m[3]*m[6];
    inv[6] = -m[0]*m[6]*m[15] + m[0]*m[7]*m[14] + m[4]*m[2]*m[15] - m[4]*m[3]*m[14] - m[12]*m[2]*m[7] + m[12]*m[3]*m[6];
    inv[10] = m[0]*m[5]*m[15] - m[0]*m[7]*m[13] - m[4]*m[1]*m[15] + m[4]*m[3]*m[13] + m[12]*m[1]*m[7] - m[12]*m[3]*m[5];
    inv[14] = -m[0]*m[5]*m[14] + m[0]*m[6]*m[13] + m[4]*m[1]*m[14] - m[4]*m[2]*m[13] - m[12]*m[1]*m[6] + m[12]*m[2]*m[5];
    inv[3] = -m[1]*m[6]*m[11] + m[1]*m[7]*m[10] + m[5]*m[2]*m[11] - m[5]*m[3]*m[10] - m[9]*m[2]*m[7] + m[9]*m[3]*m[6];
    inv[7] = m[0]*m[6]*m[11] - m[0]*m[7]*m[10] - m[4]*m[2]*m[11] + m[4]*m[3]*m[10] + m[8]*m[2]*m[7] - m[8]*m[3]*m[6];
    inv[11] = -m[0]*m[5]*m[11] + m[0]*m[7]*m[9] + m[4]*m[1]*m[11] - m[4]*m[3]*m[9] - m[8]*m[1]*m[7] + m[8]*m[3]*m[5];
    inv[15] = m[0]*m[5]*m[10] - m[0]*m[6]*m[9] - m[4]*m[1]*m[10] + m[4]*m[2]*m[9] + m[8]*m[1]*m[6] - m[8]*m[2]*m[5];
    det = m[0]*inv[0] + m[1]*inv[4] + m[2]*inv[8] + m[3]*inv[12];
    if (fabs(det) < 1e-12) return false;
    det = 1.0 / det;
    for (int i = 0; i < 16; ++i) invOut[i] = (float)(inv[i] * det);
    return true;
}

static bool raycast_ground_y0(const float inv_vp[16], float mx, float my, float w, float h, float *out_x, float *out_z) {
    float nx = (mx / w) * 2.0f - 1.0f;
    float ny = 1.0f - (my / h) * 2.0f;
    auto unproj = [&](float z, float p[3]) {
        float x = inv_vp[0]*nx + inv_vp[4]*ny + inv_vp[8]*z + inv_vp[12];
        float y = inv_vp[1]*nx + inv_vp[5]*ny + inv_vp[9]*z + inv_vp[13];
        float zv = inv_vp[2]*nx + inv_vp[6]*ny + inv_vp[10]*z + inv_vp[14];
        float wv = inv_vp[3]*nx + inv_vp[7]*ny + inv_vp[11]*z + inv_vp[15];
        if (fabsf(wv) < 1e-6f) return false;
        p[0] = x / wv; p[1] = y / wv; p[2] = zv / wv;
        return true;
    };
    float p0[3], p1[3];
    if (!unproj(0.0f, p0) || !unproj(1.0f, p1)) return false;
    float dy = p1[1] - p0[1];
    if (fabsf(dy) < 1e-5f) return false;
    float t = -p0[1] / dy;
    if (t < 0.0f || t > 1.5f) return false;
    *out_x = p0[0] + (p1[0] - p0[0]) * t;
    *out_z = p0[2] + (p1[2] - p0[2]) * t;
    return (*out_x >= 0.0f && *out_x < (float)WORLD_W && *out_z >= 0.0f && *out_z < (float)WORLD_H);
}

static bool aabb_in_frustum(const float vp[16], const float b[4], float y0, float y1) {
    float xs[2] = { b[0], b[2] };
    float ys[2] = { y0, y1 };
    float zs[2] = { b[1], b[3] };
    int out_l = 0, out_r = 0, out_b = 0, out_t = 0, out_n = 0, out_f = 0;
    for (int ix = 0; ix < 2; ++ix)
        for (int iy = 0; iy < 2; ++iy)
            for (int iz = 0; iz < 2; ++iz) {
                float x = xs[ix], y = ys[iy], z = zs[iz];
                float cx = vp[0]*x + vp[4]*y + vp[8]*z + vp[12];
                float cy = vp[1]*x + vp[5]*y + vp[9]*z + vp[13];
                float cz = vp[2]*x + vp[6]*y + vp[10]*z + vp[14];
                float cw = vp[3]*x + vp[7]*y + vp[11]*z + vp[15];
                if (cx < -cw) out_l++;
                if (cx >  cw) out_r++;
                if (cy < -cw) out_b++;
                if (cy >  cw) out_t++;
                if (cz <  0.0f) out_n++;
                if (cz >  cw) out_f++;
            }
    return !(out_l == 8 || out_r == 8 || out_b == 8 || out_t == 8 || out_n == 8 || out_f == 8);
}

// ---------- GPU Resources ----------
struct ModelGpuMeta {
    uint32_t vb_offset_bytes;
    uint32_t vert_count;
    uint32_t ib_offset_indices;
    uint32_t idx_count;
};

struct ChunkGpuD3D {
    ID3D11Buffer *vb = nullptr;
    uint32_t capacity = 0;
    uint32_t vert_count = 0;
};

struct GodzillaD3D {
    bool loaded = false;
    bool yaw_init = false;
    float cur_yaw = 0.0f;
    uint32_t frame_count = 0;
    uint32_t vert_count = 0;
    uint32_t idx_count = 0;
    std::vector<float> uvao;
    std::vector<float> poses;
    std::vector<ModelVertex> morph_cpu;
    ID3D11Buffer *vb = nullptr;
    ID3D11Buffer *ib = nullptr;
    ID3D11Buffer *inst_vb = nullptr;
    ID3D11ShaderResourceView *alb_srv = nullptr;
    ID3D11ShaderResourceView *orm_srv = nullptr;
};

struct WinGpuState {
    HWND hwnd = nullptr;
    uint32_t width = SCREEN_W;
    uint32_t height = SCREEN_H;
    uint32_t msaa_count = 1;
    uint32_t msaa_quality = 0;
    bool fullscreen = false;
    RECT windowed_rect{};
    DWORD windowed_style = 0;

    ID3D11Device *dev = nullptr;
    ID3D11DeviceContext *ctx = nullptr;
    IDXGISwapChain *swap = nullptr;
    ID3D11Texture2D *backbuf = nullptr;
    ID3D11Texture2D *msaa_color = nullptr;
    ID3D11RenderTargetView *main_rtv = nullptr;
    ID3D11Texture2D *main_depth = nullptr;
    ID3D11DepthStencilView *main_dsv = nullptr;

    ID3D11Texture2D *shadow_tex = nullptr;
    ID3D11DepthStencilView *shadow_dsv = nullptr;
    ID3D11ShaderResourceView *shadow_srv = nullptr;

    ID3D11VertexShader *shadow_vs = nullptr;
    ID3D11VertexShader *inst_shadow_vs = nullptr;
    ID3D11VertexShader *world_vs = nullptr;
    ID3D11PixelShader  *world_ps = nullptr;
    ID3D11VertexShader *inst_vs = nullptr;
    ID3D11PixelShader  *arch_ps = nullptr;
    ID3D11PixelShader  *inst_ps = nullptr;
    ID3D11VertexShader *sky_vs = nullptr;
    ID3D11PixelShader  *sky_ps = nullptr;
    ID3D11VertexShader *ui_vs = nullptr;
    ID3D11PixelShader  *ui_ps = nullptr;

    ID3D11InputLayout *layout_shadow = nullptr;
    ID3D11InputLayout *layout_inst_shadow = nullptr;
    ID3D11InputLayout *layout_world = nullptr;
    ID3D11InputLayout *layout_inst = nullptr;
    ID3D11InputLayout *layout_sky = nullptr;
    ID3D11InputLayout *layout_ui = nullptr;

    ID3D11RasterizerState *rs_world = nullptr;
    ID3D11RasterizerState *rs_shadow = nullptr;
    ID3D11RasterizerState *rs_decal = nullptr;
    ID3D11RasterizerState *rs_none = nullptr;
    ID3D11DepthStencilState *ds_opaque = nullptr;
    ID3D11DepthStencilState *ds_trans = nullptr;
    ID3D11DepthStencilState *ds_ui = nullptr;
    ID3D11BlendState *bl_opaque = nullptr;
    ID3D11BlendState *bl_alpha = nullptr;

    ID3D11SamplerState *samp_world = nullptr;
    ID3D11SamplerState *samp_arch_alb = nullptr;
    ID3D11SamplerState *samp_arch_no = nullptr;
    ID3D11SamplerState *samp_prop_alb = nullptr;
    ID3D11SamplerState *samp_prop_orm = nullptr;
    ID3D11SamplerState *samp_macro = nullptr;
    ID3D11SamplerState *samp_cube = nullptr;
    ID3D11SamplerState *samp_ui = nullptr;
    ID3D11SamplerState *samp_point = nullptr;
    ID3D11SamplerState *samp_gz = nullptr;

    ID3D11Buffer *cb_world = nullptr;
    ID3D11Buffer *cb_shadow = nullptr;
    ID3D11Buffer *cb_sky = nullptr;
    ID3D11Buffer *cb_ui = nullptr;
    ID3D11Buffer *sky_vb = nullptr;
    ID3D11Buffer *dyn_world_vb = nullptr;
    ID3D11Buffer *inst_vb = nullptr;
    ID3D11Buffer *ui_vb = nullptr;
    ID3D11Buffer *models_vb = nullptr;
    ID3D11Buffer *models_ib = nullptr;
    bool models_loaded = false;
    ModelGpuMeta model_meta[MDL_COUNT]{};

    ID3D11ShaderResourceView *world_alb = nullptr, *world_nrm = nullptr, *world_orm = nullptr, *macro_var = nullptr;
    ID3D11ShaderResourceView *arch_alb = nullptr, *arch_nrm = nullptr, *arch_orm = nullptr;
    ID3D11ShaderResourceView *prop_alb = nullptr, *prop_orm = nullptr;
    ID3D11ShaderResourceView *sky_day = nullptr, *sky_sunset = nullptr;
    ID3D11ShaderResourceView *font_srv = nullptr, *round_srv = nullptr, *icon_srv = nullptr, *white_srv = nullptr;
    ID3D11Texture2D *minimap_tex = nullptr;
    ID3D11ShaderResourceView *minimap_srv = nullptr;

    ChunkGpuD3D chunks[CHUNK_COUNT]{};
    GodzillaD3D gz;
};

static WinGpuState g_d3d;
static App g_app;
static std::vector<WorldVertex> g_chunk_cpu[CHUNK_COUNT];
static std::vector<ModelInstance> g_chunk_inst_by_mdl[CHUNK_COUNT][MDL_COUNT];
static float g_chunk_bounds_xz[CHUNK_COUNT][4];
static std::vector<ChunkInstance> g_dyn_inst_cpu;
static const uint32_t MAX_INSTANCES = 32768u;
static const uint32_t MAX_DYN_VERTS = 24576u;
static const uint32_t MAX_UI_VERTS = 16384u;
static ModelInstance g_inst_flat[MAX_INSTANCES];
static std::vector<WorldVertex> g_dyn_opaque_cpu;
static std::vector<WorldVertex> g_dyn_trans_cpu;
static UiDrawList g_ui_cpu;
static uint32_t g_minimap_cpu[WORLD_W * WORLD_H];
static uint32_t g_round_cpu[ROUND_TEX_SIZE * ROUND_TEX_SIZE];
static uint32_t g_icon_cpu[ICON_ATLAS_W * ICON_ATLAS_H];
static uint32_t g_font_rgba[FONT_ATLAS_W * FONT_ATLAS_H];
static uint32_t g_white_cpu[16 * 16];
static uint32_t g_gz_orm_cpu[16 * 16];

// Mouse / Keyboard live state
static float g_mouse_x = 0.0f, g_mouse_y = 0.0f;
static bool g_lmb_down = false, g_lmb_edge = false;
static bool g_rmb_down = false, g_rmb_dragged = false, g_rmb_tap = false;
static POINT g_rmb_last{};
static float g_wheel_accum = 0.0f;
static float g_last_inv_vp[16]{};
static bool g_inv_vp_valid = false;
static bool g_toggle_fs = false;
static uint32_t g_prev_xpad = 0;
static uint32_t g_prev_kbd = 0;
static uint32_t g_kbd_edge_queue = 0;

static void toggle_fullscreen() {
    if (!g_d3d.hwnd) return;
    if (!g_d3d.fullscreen) {
        g_d3d.windowed_style = (DWORD)GetWindowLongPtrA(g_d3d.hwnd, GWL_STYLE);
        GetWindowRect(g_d3d.hwnd, &g_d3d.windowed_rect);
        MONITORINFO mi{ sizeof(mi) };
        GetMonitorInfoA(MonitorFromWindow(g_d3d.hwnd, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLongPtrA(g_d3d.hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(g_d3d.hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        g_d3d.fullscreen = true;
    } else {
        SetWindowLongPtrA(g_d3d.hwnd, GWL_STYLE, g_d3d.windowed_style);
        const RECT &r = g_d3d.windowed_rect;
        SetWindowPos(g_d3d.hwnd, HWND_NOTOPMOST, r.left, r.top, r.right - r.left, r.bottom - r.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        g_d3d.fullscreen = false;
    }
}

static bool create_render_targets(uint32_t w, uint32_t h) {
    safe_release(g_d3d.main_rtv);
    safe_release(g_d3d.main_dsv);
    safe_release(g_d3d.main_depth);
    safe_release(g_d3d.msaa_color);
    safe_release(g_d3d.backbuf);

    g_d3d.width = std::max(1u, w);
    g_d3d.height = std::max(1u, h);
    if (FAILED(g_d3d.swap->ResizeBuffers(2, g_d3d.width, g_d3d.height, DXGI_FORMAT_R8G8B8A8_UNORM, 0))) {
        return false;
    }
    if (FAILED(g_d3d.swap->GetBuffer(0, IID_PPV_ARGS(&g_d3d.backbuf)))) return false;

    if (g_d3d.msaa_count > 1) {
        D3D11_TEXTURE2D_DESC cd{};
        cd.Width = g_d3d.width; cd.Height = g_d3d.height;
        cd.MipLevels = 1; cd.ArraySize = 1;
        cd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        cd.SampleDesc.Count = g_d3d.msaa_count;
        cd.SampleDesc.Quality = g_d3d.msaa_quality;
        cd.Usage = D3D11_USAGE_DEFAULT;
        cd.BindFlags = D3D11_BIND_RENDER_TARGET;
        if (FAILED(g_d3d.dev->CreateTexture2D(&cd, nullptr, &g_d3d.msaa_color))) return false;
        if (FAILED(g_d3d.dev->CreateRenderTargetView(g_d3d.msaa_color, nullptr, &g_d3d.main_rtv))) return false;
    } else {
        if (FAILED(g_d3d.dev->CreateRenderTargetView(g_d3d.backbuf, nullptr, &g_d3d.main_rtv))) return false;
    }

    D3D11_TEXTURE2D_DESC dd{};
    dd.Width = g_d3d.width; dd.Height = g_d3d.height;
    dd.MipLevels = 1; dd.ArraySize = 1;
    dd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dd.SampleDesc.Count = g_d3d.msaa_count;
    dd.SampleDesc.Quality = g_d3d.msaa_quality;
    dd.Usage = D3D11_USAGE_DEFAULT;
    dd.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    if (FAILED(g_d3d.dev->CreateTexture2D(&dd, nullptr, &g_d3d.main_depth))) return false;
    if (FAILED(g_d3d.dev->CreateDepthStencilView(g_d3d.main_depth, nullptr, &g_d3d.main_dsv))) return false;
    return true;
}

static ID3DBlob *compile_hlsl(const char *src, const char *profile, const char *label) {
    ID3DBlob *code = nullptr, *err = nullptr;
    HRESULT hr = D3DCompile(src, strlen(src), label, nullptr, nullptr, "main", profile,
                            D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err);
    if (FAILED(hr)) {
        char msg[1024];
        snprintf(msg, sizeof(msg), "Shader compile failed (%s):\n%s",
                 label, err ? (const char *)err->GetBufferPointer() : "unknown");
        MessageBoxA(nullptr, msg, "Micropolis Windows Shader Error", MB_ICONERROR);
        safe_release(err);
        safe_release(code);
        return nullptr;
    }
    safe_release(err);
    return code;
}

static bool init_shaders_and_states() {
    ID3DBlob *b_sh_vs = compile_hlsl(HLSL_SHADOW_VS, "vs_5_0", "shadow_vs");
    ID3DBlob *b_ish_vs = compile_hlsl(HLSL_INST_SHADOW_VS, "vs_5_0", "inst_shadow_vs");
    ID3DBlob *b_w_vs = compile_hlsl(HLSL_WORLD_VS, "vs_5_0", "world_vs");
    ID3DBlob *b_w_ps = compile_hlsl(HLSL_WORLD_PS, "ps_5_0", "world_ps");
    ID3DBlob *b_i_vs = compile_hlsl(HLSL_INST_VS, "vs_5_0", "inst_vs");
    ID3DBlob *b_a_ps = compile_hlsl(HLSL_ARCH_PS, "ps_5_0", "arch_ps");
    ID3DBlob *b_i_ps = compile_hlsl(HLSL_INST_PS, "ps_5_0", "inst_ps");
    ID3DBlob *b_s_vs = compile_hlsl(HLSL_SKY_VS, "vs_5_0", "sky_vs");
    ID3DBlob *b_s_ps = compile_hlsl(HLSL_SKY_PS, "ps_5_0", "sky_ps");
    ID3DBlob *b_u_vs = compile_hlsl(HLSL_UI_VS, "vs_5_0", "ui_vs");
    ID3DBlob *b_u_ps = compile_hlsl(HLSL_UI_PS, "ps_5_0", "ui_ps");
    bool ok = b_sh_vs && b_ish_vs && b_w_vs && b_w_ps && b_i_vs && b_a_ps && b_i_ps && b_s_vs && b_s_ps && b_u_vs && b_u_ps;
    if (ok) {
        g_d3d.dev->CreateVertexShader(b_sh_vs->GetBufferPointer(), b_sh_vs->GetBufferSize(), nullptr, &g_d3d.shadow_vs);
        g_d3d.dev->CreateVertexShader(b_ish_vs->GetBufferPointer(), b_ish_vs->GetBufferSize(), nullptr, &g_d3d.inst_shadow_vs);
        g_d3d.dev->CreateVertexShader(b_w_vs->GetBufferPointer(), b_w_vs->GetBufferSize(), nullptr, &g_d3d.world_vs);
        g_d3d.dev->CreatePixelShader(b_w_ps->GetBufferPointer(), b_w_ps->GetBufferSize(), nullptr, &g_d3d.world_ps);
        g_d3d.dev->CreateVertexShader(b_i_vs->GetBufferPointer(), b_i_vs->GetBufferSize(), nullptr, &g_d3d.inst_vs);
        g_d3d.dev->CreatePixelShader(b_a_ps->GetBufferPointer(), b_a_ps->GetBufferSize(), nullptr, &g_d3d.arch_ps);
        g_d3d.dev->CreatePixelShader(b_i_ps->GetBufferPointer(), b_i_ps->GetBufferSize(), nullptr, &g_d3d.inst_ps);
        g_d3d.dev->CreateVertexShader(b_s_vs->GetBufferPointer(), b_s_vs->GetBufferSize(), nullptr, &g_d3d.sky_vs);
        g_d3d.dev->CreatePixelShader(b_s_ps->GetBufferPointer(), b_s_ps->GetBufferSize(), nullptr, &g_d3d.sky_ps);
        g_d3d.dev->CreateVertexShader(b_u_vs->GetBufferPointer(), b_u_vs->GetBufferSize(), nullptr, &g_d3d.ui_vs);
        g_d3d.dev->CreatePixelShader(b_u_ps->GetBufferPointer(), b_u_ps->GetBufferSize(), nullptr, &g_d3d.ui_ps);

        static const D3D11_INPUT_ELEMENT_DESC l_sh[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        };
        static const D3D11_INPUT_ELEMENT_DESC l_ish[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D11_INPUT_PER_VERTEX_DATA,   0 },
            { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0,  D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 16, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        };
        static const D3D11_INPUT_ELEMENT_DESC l_world[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 28, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT,       0, 44, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        };
        static const D3D11_INPUT_ELEMENT_DESC l_inst[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D11_INPUT_PER_VERTEX_DATA,   0 },
            { "COLOR",    0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 12, D3D11_INPUT_PER_VERTEX_DATA,   0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 24, D3D11_INPUT_PER_VERTEX_DATA,   0 },
            { "TEXCOORD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0,  D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "TEXCOORD", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 16, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "TEXCOORD", 3, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 32, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        };
        static const D3D11_INPUT_ELEMENT_DESC l_sky[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        };
        static const D3D11_INPUT_ELEMENT_DESC l_ui[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 8,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        };
        g_d3d.dev->CreateInputLayout(l_sh, 1, b_sh_vs->GetBufferPointer(), b_sh_vs->GetBufferSize(), &g_d3d.layout_shadow);
        g_d3d.dev->CreateInputLayout(l_ish, 3, b_ish_vs->GetBufferPointer(), b_ish_vs->GetBufferSize(), &g_d3d.layout_inst_shadow);
        g_d3d.dev->CreateInputLayout(l_world, 4, b_w_vs->GetBufferPointer(), b_w_vs->GetBufferSize(), &g_d3d.layout_world);
        g_d3d.dev->CreateInputLayout(l_inst, 6, b_i_vs->GetBufferPointer(), b_i_vs->GetBufferSize(), &g_d3d.layout_inst);
        g_d3d.dev->CreateInputLayout(l_sky, 1, b_s_vs->GetBufferPointer(), b_s_vs->GetBufferSize(), &g_d3d.layout_sky);
        g_d3d.dev->CreateInputLayout(l_ui, 3, b_u_vs->GetBufferPointer(), b_u_vs->GetBufferSize(), &g_d3d.layout_ui);
    }
    safe_release(b_sh_vs); safe_release(b_ish_vs);
    safe_release(b_w_vs); safe_release(b_w_ps);
    safe_release(b_i_vs); safe_release(b_a_ps); safe_release(b_i_ps);
    safe_release(b_s_vs); safe_release(b_s_ps);
    safe_release(b_u_vs); safe_release(b_u_ps);
    if (!ok) return false;

    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_BACK;
    rd.FrontCounterClockwise = TRUE;
    rd.DepthClipEnable = TRUE;
    rd.MultisampleEnable = TRUE;
    g_d3d.dev->CreateRasterizerState(&rd, &g_d3d.rs_world);

    rd.DepthBias = 60;
    rd.SlopeScaledDepthBias = 1.75f;
    rd.MultisampleEnable = FALSE;
    g_d3d.dev->CreateRasterizerState(&rd, &g_d3d.rs_shadow);

    rd.DepthBias = 0; rd.SlopeScaledDepthBias = 0.0f;
    rd.CullMode = D3D11_CULL_NONE; rd.MultisampleEnable = TRUE;
    g_d3d.dev->CreateRasterizerState(&rd, &g_d3d.rs_none);

    rd.DepthBias = -12; rd.SlopeScaledDepthBias = -1.0f;
    g_d3d.dev->CreateRasterizerState(&rd, &g_d3d.rs_decal);

    D3D11_DEPTH_STENCIL_DESC ds{};
    ds.DepthEnable = TRUE; ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; ds.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    g_d3d.dev->CreateDepthStencilState(&ds, &g_d3d.ds_opaque);
    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    g_d3d.dev->CreateDepthStencilState(&ds, &g_d3d.ds_trans);
    ds.DepthEnable = FALSE;
    g_d3d.dev->CreateDepthStencilState(&ds, &g_d3d.ds_ui);

    D3D11_BLEND_DESC bl{};
    bl.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    g_d3d.dev->CreateBlendState(&bl, &g_d3d.bl_opaque);
    bl.RenderTarget[0].BlendEnable = TRUE;
    bl.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bl.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bl.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bl.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bl.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bl.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    g_d3d.dev->CreateBlendState(&bl, &g_d3d.bl_alpha);

    auto make_samp = [&](ID3D11SamplerState **out, D3D11_FILTER f, D3D11_TEXTURE_ADDRESS_MODE am, uint32_t aniso, float max_lod) {
        D3D11_SAMPLER_DESC sd{};
        sd.Filter = f; sd.AddressU = sd.AddressV = sd.AddressW = am;
        sd.MaxAnisotropy = aniso; sd.MinLOD = 0.0f; sd.MaxLOD = max_lod;
        g_d3d.dev->CreateSamplerState(&sd, out);
    };
    make_samp(&g_d3d.samp_world,    D3D11_FILTER_ANISOTROPIC, D3D11_TEXTURE_ADDRESS_CLAMP, 16, 3.0f);
    make_samp(&g_d3d.samp_arch_alb, D3D11_FILTER_ANISOTROPIC, D3D11_TEXTURE_ADDRESS_CLAMP, 16, (float)(ARCH_ATLAS_MIPS - 1));
    make_samp(&g_d3d.samp_arch_no,  D3D11_FILTER_ANISOTROPIC, D3D11_TEXTURE_ADDRESS_CLAMP, 16, (float)(ARCH_NORMAL_MIPS - 1));
    make_samp(&g_d3d.samp_prop_alb, D3D11_FILTER_ANISOTROPIC, D3D11_TEXTURE_ADDRESS_CLAMP, 16, (float)(MODEL_ATLAS_MIPS - 1));
    make_samp(&g_d3d.samp_prop_orm, D3D11_FILTER_ANISOTROPIC, D3D11_TEXTURE_ADDRESS_CLAMP, 16, (float)(MODEL_ORM_MIPS - 1));
    make_samp(&g_d3d.samp_macro,    D3D11_FILTER_ANISOTROPIC, D3D11_TEXTURE_ADDRESS_WRAP,  16, (float)(MACRO_VAR_MIPS - 1));
    make_samp(&g_d3d.samp_cube,     D3D11_FILTER_MIN_MAG_MIP_LINEAR, D3D11_TEXTURE_ADDRESS_CLAMP, 1, (float)(SKY_CUBE_MIPS - 1));
    make_samp(&g_d3d.samp_ui,       D3D11_FILTER_MIN_MAG_MIP_LINEAR, D3D11_TEXTURE_ADDRESS_CLAMP, 1, 0.0f);
    make_samp(&g_d3d.samp_point,    D3D11_FILTER_MIN_MAG_MIP_POINT,  D3D11_TEXTURE_ADDRESS_CLAMP, 1, 0.0f);
    make_samp(&g_d3d.samp_gz,       D3D11_FILTER_ANISOTROPIC, D3D11_TEXTURE_ADDRESS_CLAMP, 16, (float)(GODZILLA_TEX_MIPS - 1));

    auto make_cb = [&](ID3D11Buffer **out, uint32_t sz) {
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = sz; bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        g_d3d.dev->CreateBuffer(&bd, nullptr, out);
    };
    make_cb(&g_d3d.cb_world, sizeof(WorldPush));
    make_cb(&g_d3d.cb_shadow, 64);
    make_cb(&g_d3d.cb_sky, sizeof(SkyParams));
    make_cb(&g_d3d.cb_ui, 16);
    return true;
}

static ID3D11ShaderResourceView *upload_dxt_res(int res_id, DXGI_FORMAT fmt, uint32_t size, uint32_t mips, uint32_t bytes_per_block) {
    WinResData r = load_rcdata(res_id);
    if (!r.ptr || r.size < 8) return nullptr;
    // Swap ENDIAN_8IN16 big-endian Xbox 360 blocks -> little-endian D3D11 BC blocks!
    std::vector<uint8_t> swapped(r.size);
    const uint32_t n16 = r.size / 2u;
    const uint16_t *src16 = (const uint16_t *)r.ptr;
    uint16_t *dst16 = (uint16_t *)swapped.data();
    for (uint32_t i = 0; i < n16; ++i) dst16[i] = _byteswap_ushort(src16[i]);

    std::vector<D3D11_SUBRESOURCE_DATA> init(mips);
    const uint8_t *p = swapped.data();
    uint32_t sz = size;
    for (uint32_t lv = 0; lv < mips; ++lv) {
        uint32_t blocks = (sz + 3u) >> 2u;
        uint32_t row_bytes = blocks * bytes_per_block;
        init[lv].pSysMem = p;
        init[lv].SysMemPitch = row_bytes;
        init[lv].SysMemSlicePitch = 0;
        p += (size_t)row_bytes * blocks;
        sz = (sz > 1u) ? (sz >> 1u) : 1u;
    }
    D3D11_TEXTURE2D_DESC td{};
    td.Width = size; td.Height = size; td.MipLevels = mips; td.ArraySize = 1;
    td.Format = fmt; td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_IMMUTABLE;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    ID3D11Texture2D *tex = nullptr;
    if (FAILED(g_d3d.dev->CreateTexture2D(&td, init.data(), &tex))) return nullptr;
    ID3D11ShaderResourceView *srv = nullptr;
    g_d3d.dev->CreateShaderResourceView(tex, nullptr, &srv);
    safe_release(tex);
    return srv;
}

static ID3D11ShaderResourceView *upload_cube_res(int res_id) {
    WinResData r = load_rcdata(res_id);
    if (!r.ptr || r.size < 12 || memcmp(r.ptr, "CUBE", 4) != 0) return nullptr;
    uint32_t sz = be32(r.ptr + 4);
    uint32_t mips = be32(r.ptr + 8);
    const uint8_t *src = r.ptr + 12;
    size_t n_words = (r.size - 12u) / 4u;
    std::vector<uint32_t> swapped(n_words);
    for (size_t i = 0; i < n_words; ++i) swapped[i] = be32(src + i * 4u);

    // Reorder file's [lv][face] -> D3D11's [face * mips + lv]!
    std::vector<D3D11_SUBRESOURCE_DATA> init(6u * mips);
    const uint32_t *p = swapped.data();
    uint32_t cur = sz;
    for (uint32_t lv = 0; lv < mips; ++lv) {
        uint32_t row_bytes = cur * 4u;
        size_t face_words = (size_t)cur * cur;
        for (uint32_t face = 0; face < 6; ++face) {
            D3D11_SUBRESOURCE_DATA &sd = init[face * mips + lv];
            sd.pSysMem = p;
            sd.SysMemPitch = row_bytes;
            sd.SysMemSlicePitch = 0;
            p += face_words;
        }
        cur = (cur > 1u) ? (cur >> 1u) : 1u;
    }
    D3D11_TEXTURE2D_DESC td{};
    td.Width = sz; td.Height = sz; td.MipLevels = mips; td.ArraySize = 6;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    td.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
    ID3D11Texture2D *tex = nullptr;
    if (FAILED(g_d3d.dev->CreateTexture2D(&td, init.data(), &tex))) return nullptr;
    D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.Format = td.Format; sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
    sd.TextureCube.MipLevels = mips;
    ID3D11ShaderResourceView *srv = nullptr;
    g_d3d.dev->CreateShaderResourceView(tex, &sd, &srv);
    safe_release(tex);
    return srv;
}

static ID3D11ShaderResourceView *create_rgba_srv(uint32_t w, uint32_t h, const void *pixels) {
    D3D11_TEXTURE2D_DESC td{};
    td.Width = w; td.Height = h; td.MipLevels = 1; td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{ pixels, w * 4u, 0 };
    ID3D11Texture2D *tex = nullptr;
    if (FAILED(g_d3d.dev->CreateTexture2D(&td, &init, &tex))) return nullptr;
    ID3D11ShaderResourceView *srv = nullptr;
    g_d3d.dev->CreateShaderResourceView(tex, nullptr, &srv);
    safe_release(tex);
    return srv;
}

static bool load_models_res() {
    WinResData r = load_rcdata(IDR_MODELS_MESH);
    if (!r.ptr || r.size < 16 || memcmp(r.ptr, "M360", 4) != 0) return false;
    uint32_t ver = be32(r.ptr + 4);
    uint32_t cnt = be32(r.ptr + 8);
    uint32_t vb_tot = be32(r.ptr + 12);
    if (ver != 1 || cnt != (uint32_t)MDL_COUNT) return false;
    const uint32_t entries_off = 16u;
    const uint32_t vb_off = entries_off + cnt * 32u;
    const uint32_t ib_off = vb_off + vb_tot;
    if (ib_off > r.size) return false;

    std::vector<uint32_t> vb_le(vb_tot / 4u);
    for (size_t i = 0; i < vb_le.size(); ++i) vb_le[i] = be32(r.ptr + vb_off + i * 4u);

    std::vector<uint16_t> ib_le;
    for (uint32_t i = 0; i < cnt; ++i) {
        const uint8_t *e = r.ptr + entries_off + i * 32u;
        uint32_t m_vbo = be32(e + 0);
        uint32_t m_vc  = be32(e + 4);
        uint32_t m_ibo = be32(e + 8);
        uint32_t m_ic  = be32(e + 12);
        g_d3d.model_meta[i].vb_offset_bytes = m_vbo;
        g_d3d.model_meta[i].vert_count = m_vc;
        g_d3d.model_meta[i].ib_offset_indices = (uint32_t)ib_le.size();
        g_d3d.model_meta[i].idx_count = m_ic;
        const uint8_t *raw_i = r.ptr + ib_off + m_ibo;
        for (uint32_t k = 0; k < m_ic; ++k) ib_le.push_back(be16(raw_i + k * 2u));
    }

    D3D11_BUFFER_DESC vbd{};
    vbd.ByteWidth = vb_tot; vbd.Usage = D3D11_USAGE_IMMUTABLE; vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vbi{ vb_le.data(), 0, 0 };
    if (FAILED(g_d3d.dev->CreateBuffer(&vbd, &vbi, &g_d3d.models_vb))) return false;

    D3D11_BUFFER_DESC ibd{};
    ibd.ByteWidth = (uint32_t)(ib_le.size() * 2u); ibd.Usage = D3D11_USAGE_IMMUTABLE; ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA ibi{ ib_le.data(), 0, 0 };
    if (FAILED(g_d3d.dev->CreateBuffer(&ibd, &ibi, &g_d3d.models_ib))) return false;

    g_d3d.models_loaded = true;
    return true;
}

static bool init_godzilla_res() {
    WinResData r = load_rcdata(IDR_GODZILLA_ANIM);
    if (!r.ptr || r.size < 16 || memcmp(r.ptr, "GZ36", 4) != 0) return false;
    uint32_t fc = be32(r.ptr + 4);
    uint32_t vc = be32(r.ptr + 8);
    uint32_t ic = be32(r.ptr + 12);
    const size_t uvao_off = 16;
    const size_t idx_off = uvao_off + (size_t)vc * 12;
    const size_t pose_off = (idx_off + (size_t)ic * 2 + 3u) & ~3u;
    if (pose_off + (size_t)fc * vc * 24 > r.size) return false;

    g_d3d.gz.frame_count = fc;
    g_d3d.gz.vert_count = vc;
    g_d3d.gz.idx_count = ic;
    g_d3d.gz.uvao.resize((size_t)vc * 3);
    for (size_t i = 0; i < (size_t)vc * 3; ++i) g_d3d.gz.uvao[i] = bef32(r.ptr + uvao_off + i * 4);
    g_d3d.gz.poses.resize((size_t)fc * vc * 6);
    for (size_t i = 0; i < (size_t)fc * vc * 6; ++i) g_d3d.gz.poses[i] = bef32(r.ptr + pose_off + i * 4);
    g_d3d.gz.morph_cpu.resize(vc);

    std::vector<uint16_t> idx_le(ic);
    for (uint32_t k = 0; k < ic; ++k) idx_le[k] = be16(r.ptr + idx_off + k * 2);

    D3D11_BUFFER_DESC vbd{};
    vbd.ByteWidth = vc * (uint32_t)sizeof(ModelVertex); vbd.Usage = D3D11_USAGE_DYNAMIC;
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER; vbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    g_d3d.dev->CreateBuffer(&vbd, nullptr, &g_d3d.gz.vb);

    D3D11_BUFFER_DESC ivd{};
    ivd.ByteWidth = (uint32_t)sizeof(ModelInstance); ivd.Usage = D3D11_USAGE_DYNAMIC;
    ivd.BindFlags = D3D11_BIND_VERTEX_BUFFER; ivd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    g_d3d.dev->CreateBuffer(&ivd, nullptr, &g_d3d.gz.inst_vb);

    D3D11_BUFFER_DESC ibd{};
    ibd.ByteWidth = ic * 2u; ibd.Usage = D3D11_USAGE_IMMUTABLE; ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA ibi{ idx_le.data(), 0, 0 };
    g_d3d.dev->CreateBuffer(&ibd, &ibi, &g_d3d.gz.ib);

    g_d3d.gz.alb_srv = upload_dxt_res(IDR_GODZILLA_ALB, DXGI_FORMAT_BC1_UNORM, GODZILLA_TEX_SIZE, GODZILLA_TEX_MIPS, 8u);
    for (int i = 0; i < 16 * 16; ++i) g_gz_orm_cpu[i] = 0xFFFFAE10u;
    g_d3d.gz.orm_srv = create_rgba_srv(16, 16, g_gz_orm_cpu);
    g_d3d.gz.loaded = (g_d3d.gz.vb && g_d3d.gz.ib && g_d3d.gz.inst_vb && g_d3d.gz.alb_srv && g_d3d.gz.orm_srv);
    return g_d3d.gz.loaded;
}

static bool init_assets_and_buffers() {
    generate_rounded_box(g_round_cpu);
    generate_icon_atlas(g_icon_cpu);
    for (int i = 0; i < 16 * 16; ++i) g_white_cpu[i] = 0xFFFFFFFFu;
    for (int i = 0; i < FONT_ATLAS_W * FONT_ATLAS_H; ++i) {
        g_font_rgba[i] = ((uint32_t)FONT_ATLAS_PIXELS[i] << 24) | 0x00FFFFFFu;
    }
    for (int cy = 0; cy < CHUNKS_Y; ++cy)
        for (int cx = 0; cx < CHUNKS_X; ++cx) {
            int idx = cy * CHUNKS_X + cx;
            g_chunk_bounds_xz[idx][0] = (float)(cx * CHUNK_W) - 3.0f;
            g_chunk_bounds_xz[idx][1] = (float)(cy * CHUNK_H) - 3.0f;
            g_chunk_bounds_xz[idx][2] = (float)((cx + 1) * CHUNK_W) + 3.0f;
            g_chunk_bounds_xz[idx][3] = (float)((cy + 1) * CHUNK_H) + 3.0f;
        }

    // 768x768 shadow map
    D3D11_TEXTURE2D_DESC sd{};
    sd.Width = SHADOW_MAP_W; sd.Height = SHADOW_MAP_H; sd.MipLevels = 1; sd.ArraySize = 1;
    sd.Format = DXGI_FORMAT_R24G8_TYPELESS; sd.SampleDesc.Count = 1;
    sd.Usage = D3D11_USAGE_DEFAULT; sd.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(g_d3d.dev->CreateTexture2D(&sd, nullptr, &g_d3d.shadow_tex))) return false;
    D3D11_DEPTH_STENCIL_VIEW_DESC dsvd{};
    dsvd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; dsvd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    g_d3d.dev->CreateDepthStencilView(g_d3d.shadow_tex, &dsvd, &g_d3d.shadow_dsv);
    D3D11_SHADER_RESOURCE_VIEW_DESC srvd{};
    srvd.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS; srvd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvd.Texture2D.MipLevels = 1;
    g_d3d.dev->CreateShaderResourceView(g_d3d.shadow_tex, &srvd, &g_d3d.shadow_srv);

    g_d3d.world_alb  = upload_dxt_res(IDR_WORLD_ALB,  DXGI_FORMAT_BC3_UNORM, WORLD_ATLAS_SIZE, WORLD_ATLAS_MIPS, 16u);
    g_d3d.world_nrm  = upload_dxt_res(IDR_WORLD_NRM,  DXGI_FORMAT_BC5_UNORM, WORLD_NORMAL_SIZE, WORLD_NORMAL_MIPS, 16u);
    g_d3d.world_orm  = upload_dxt_res(IDR_WORLD_ORM,  DXGI_FORMAT_BC1_UNORM, WORLD_ORM_SIZE, WORLD_ORM_MIPS, 8u);
    g_d3d.macro_var  = upload_dxt_res(IDR_MACRO_VAR,  DXGI_FORMAT_BC1_UNORM, MACRO_VAR_SIZE, MACRO_VAR_MIPS, 8u);
    g_d3d.sky_day    = upload_cube_res(IDR_SKY_DAY);
    g_d3d.sky_sunset = upload_cube_res(IDR_SKY_SUNSET);
    g_d3d.arch_alb   = upload_dxt_res(IDR_ARCH_ALB,   DXGI_FORMAT_BC3_UNORM, ARCH_ATLAS_SIZE, ARCH_ATLAS_MIPS, 16u);
    g_d3d.arch_nrm   = upload_dxt_res(IDR_ARCH_NRM,   DXGI_FORMAT_BC5_UNORM, ARCH_NORMAL_SIZE, ARCH_NORMAL_MIPS, 16u);
    g_d3d.arch_orm   = upload_dxt_res(IDR_ARCH_ORM,   DXGI_FORMAT_BC1_UNORM, ARCH_ORM_SIZE, ARCH_ORM_MIPS, 8u);
    g_d3d.prop_alb   = upload_dxt_res(IDR_MODELS_ALB, DXGI_FORMAT_BC1_UNORM, MODEL_ATLAS_SIZE, MODEL_ATLAS_MIPS, 8u);
    g_d3d.prop_orm   = upload_dxt_res(IDR_MODELS_ORM, DXGI_FORMAT_BC1_UNORM, MODEL_ORM_SIZE, MODEL_ORM_MIPS, 8u);
    (void)load_models_res();
    (void)init_godzilla_res();

    g_d3d.font_srv  = create_rgba_srv(FONT_ATLAS_W, FONT_ATLAS_H, g_font_rgba);
    g_d3d.round_srv = create_rgba_srv(ROUND_TEX_SIZE, ROUND_TEX_SIZE, g_round_cpu);
    g_d3d.icon_srv  = create_rgba_srv(ICON_ATLAS_W, ICON_ATLAS_H, g_icon_cpu);
    g_d3d.white_srv = create_rgba_srv(16, 16, g_white_cpu);

    D3D11_TEXTURE2D_DESC md{};
    md.Width = WORLD_W; md.Height = WORLD_H; md.MipLevels = 1; md.ArraySize = 1;
    md.Format = DXGI_FORMAT_B8G8R8A8_UNORM; md.SampleDesc.Count = 1;
    md.Usage = D3D11_USAGE_DYNAMIC; md.BindFlags = D3D11_BIND_SHADER_RESOURCE; md.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    g_d3d.dev->CreateTexture2D(&md, nullptr, &g_d3d.minimap_tex);
    g_d3d.dev->CreateShaderResourceView(g_d3d.minimap_tex, nullptr, &g_d3d.minimap_srv);

    static const float sky_tri[6] = { -1.0f, -1.0f,  3.0f, -1.0f,  -1.0f, 3.0f };
    D3D11_BUFFER_DESC svd{};
    svd.ByteWidth = sizeof(sky_tri); svd.Usage = D3D11_USAGE_IMMUTABLE; svd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA svi{ sky_tri, 0, 0 };
    g_d3d.dev->CreateBuffer(&svd, &svi, &g_d3d.sky_vb);

    auto make_dyn_vb = [&](ID3D11Buffer **out, uint32_t bytes) {
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = bytes; bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        g_d3d.dev->CreateBuffer(&bd, nullptr, out);
    };
    make_dyn_vb(&g_d3d.dyn_world_vb, MAX_DYN_VERTS * (uint32_t)sizeof(WorldVertex));
    make_dyn_vb(&g_d3d.inst_vb, MAX_INSTANCES * (uint32_t)sizeof(ModelInstance));
    make_dyn_vb(&g_d3d.ui_vb, MAX_UI_VERTS * (uint32_t)sizeof(UiVertex));

    return g_d3d.world_alb && g_d3d.sky_day && g_d3d.sky_sunset && g_d3d.font_srv;
}

static void update_dyn_buf(ID3D11Buffer *buf, const void *data, uint32_t bytes) {
    if (!buf || bytes == 0) return;
    D3D11_MAPPED_SUBRESOURCE ms{};
    if (SUCCEEDED(g_d3d.ctx->Map(buf, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) {
        memcpy(ms.pData, data, bytes);
        g_d3d.ctx->Unmap(buf, 0);
    }
}

static void sync_dirty_chunks() {
    static std::vector<ChunkInstance> tmp_inst;
    for (int cy = 0; cy < CHUNKS_Y; ++cy) {
        for (int cx = 0; cx < CHUNKS_X; ++cx) {
            int idx = cy * CHUNKS_X + cx;
            if (!g_app.chunk_dirty[idx]) continue;
            g_app.chunk_dirty[idx] = false;
            if (g_d3d.models_loaded) {
                build_chunk_scene(*g_app.sim, cx, cy, g_chunk_cpu[idx], tmp_inst);
                for (int m = 0; m < MDL_COUNT; ++m) g_chunk_inst_by_mdl[idx][m].clear();
                for (const ChunkInstance &ci : tmp_inst) {
                    if (ci.model_id >= MDL_COUNT) continue;
                    ModelInstance mi{};
                    mi.px = ci.px; mi.py = ci.py; mi.pz = ci.pz; mi.cos_yaw = cosf(ci.yaw);
                    mi.sx = ci.sx; mi.sy = ci.sy; mi.sz = ci.sz; mi.sin_yaw = sinf(ci.yaw);
                    mi.tr = ci.tr; mi.tg = ci.tg; mi.tb = ci.tb; mi.emissive = ci.emissive;
                    g_chunk_inst_by_mdl[idx][ci.model_id].push_back(mi);
                }
            } else {
                build_chunk_mesh(*g_app.sim, cx, cy, g_chunk_cpu[idx]);
                for (int m = 0; m < MDL_COUNT; ++m) g_chunk_inst_by_mdl[idx][m].clear();
            }
            ChunkGpuD3D &cg = g_d3d.chunks[idx];
            uint32_t vc = (uint32_t)g_chunk_cpu[idx].size();
            uint32_t bytes = vc * (uint32_t)sizeof(WorldVertex);
            cg.vert_count = vc;
            if (vc == 0) continue;
            if (!cg.vb || bytes > cg.capacity) {
                safe_release(cg.vb);
                uint32_t cap = std::max(bytes, 65536u);
                cap = (cap + 16383u) & ~16383u;
                D3D11_BUFFER_DESC bd{};
                bd.ByteWidth = cap; bd.Usage = D3D11_USAGE_DYNAMIC;
                bd.BindFlags = D3D11_BIND_VERTEX_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
                g_d3d.dev->CreateBuffer(&bd, nullptr, &cg.vb);
                cg.capacity = cap;
            }
            update_dyn_buf(cg.vb, g_chunk_cpu[idx].data(), bytes);
        }
    }
}

static bool update_godzilla_d3d(const Micropolis &sim, float time_sec) {
    if (!g_d3d.gz.loaded) return false;
    const SimSprite *gz = nullptr;
    for (const SimSprite *sp = sim.spriteList; sp != nullptr; sp = sp->next) {
        if (sp->type == SPRITE_MONSTER && sp->frame > 0) { gz = sp; break; }
    }
    if (!gz) { g_d3d.gz.yaw_init = false; return false; }

    float sx = (float)(gz->x + gz->xHot) / 16.0f;
    float sz = (float)(gz->y + gz->yHot) / 16.0f;
    int md = (gz->frame > 0) ? ((gz->frame - 1) / 3) : 0;
    static const float GX[5] = { 1.0f, 1.0f, -1.0f, -1.0f, 0.0f };
    static const float GZ[5] = { -1.0f, 1.0f, 1.0f, -1.0f, 1.0f };
    float targ_yaw = atan2f(GX[(md >= 0 && md < 5) ? md : 0], GZ[(md >= 0 && md < 5) ? md : 0]);
    if (!g_d3d.gz.yaw_init) { g_d3d.gz.cur_yaw = targ_yaw; g_d3d.gz.yaw_init = true; }
    else {
        float diff = targ_yaw - g_d3d.gz.cur_yaw;
        while (diff > 3.14159265f) diff -= 6.2831853f;
        while (diff < -3.14159265f) diff += 6.2831853f;
        g_d3d.gz.cur_yaw += diff * 0.14f;
    }

    float cyc = fmodf(time_sec, 5.5f);
    bool charging = (cyc >= 2.4f && cyc < 3.8f);
    bool firing = (cyc >= 3.8f && cyc < 5.5f) || (md == 4 && cyc > 1.2f);
    float em_charge = 0.0f;
    uint32_t k0 = 0, k1 = 0;
    float frac = 0.0f;
    if (firing && g_d3d.gz.frame_count >= 10) { k0 = 9; k1 = 9; em_charge = 1.0f; }
    else if (charging && g_d3d.gz.frame_count >= 10) { k0 = 8; k1 = 8; em_charge = (cyc - 2.4f) / 1.4f; }
    else {
        float wf = fmodf(time_sec * 4.2f, 8.0f);
        k0 = (uint32_t)wf & 7u; k1 = (k0 + 1u) & 7u; frac = wf - floorf(wf); em_charge = 0.12f;
    }
    const float *p0 = g_d3d.gz.poses.data() + (size_t)k0 * g_d3d.gz.vert_count * 6u;
    const float *p1 = g_d3d.gz.poses.data() + (size_t)k1 * g_d3d.gz.vert_count * 6u;
    const float *uv = g_d3d.gz.uvao.data();
    const float inv_f = 1.0f - frac;
    for (uint32_t i = 0; i < g_d3d.gz.vert_count; ++i) {
        ModelVertex &mv = g_d3d.gz.morph_cpu[i];
        const float *a = p0 + i * 6u, *b = p1 + i * 6u;
        mv.x = a[0]*inv_f + b[0]*frac; mv.y = a[1]*inv_f + b[1]*frac; mv.z = a[2]*inv_f + b[2]*frac;
        float nx = a[3]*inv_f + b[3]*frac, ny = a[4]*inv_f + b[4]*frac, nz = a[5]*inv_f + b[5]*frac;
        float nl = sqrtf(nx*nx + ny*ny + nz*nz);
        if (nl > 1e-4f) { nx /= nl; ny /= nl; nz /= nl; } else { nx = 0.0f; ny = 1.0f; nz = 0.0f; }
        mv.nx = nx; mv.ny = ny; mv.nz = nz;
        mv.u = uv[i*3 + 0]; mv.v = uv[i*3 + 1]; mv.ao = uv[i*3 + 2];
    }
    update_dyn_buf(g_d3d.gz.vb, g_d3d.gz.morph_cpu.data(), g_d3d.gz.vert_count * (uint32_t)sizeof(ModelVertex));

    ModelInstance mi{};
    mi.px = sx; mi.py = 0.0f; mi.pz = sz; mi.cos_yaw = cosf(g_d3d.gz.cur_yaw);
    mi.sx = 4.6f; mi.sy = 4.6f; mi.sz = 4.6f; mi.sin_yaw = sinf(g_d3d.gz.cur_yaw);
    mi.tr = 1.0f; mi.tg = 1.0f; mi.tb = 1.0f; mi.emissive = 2.85f + em_charge * 1.15f;
    update_dyn_buf(g_d3d.gz.inst_vb, &mi, sizeof(ModelInstance));
    return true;
}

static void render_frame() {
    sync_dirty_chunks();
    if (g_app.minimap_dirty) {
        g_app.minimap_dirty = false;
        build_minimap_pixels(*g_app.sim, g_app.ui.overlay, g_minimap_cpu);
        D3D11_MAPPED_SUBRESOURCE ms{};
        if (SUCCEEDED(g_d3d.ctx->Map(g_d3d.minimap_tex, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) {
            const uint8_t *src = (const uint8_t *)g_minimap_cpu;
            uint8_t *dst = (uint8_t *)ms.pData;
            for (int y = 0; y < WORLD_H; ++y) memcpy(dst + y * ms.RowPitch, src + y * WORLD_W * 4, WORLD_W * 4);
            g_d3d.ctx->Unmap(g_d3d.minimap_tex, 0);
        }
    }

    float eye[3]; SkyParams sky; WorldPush wpush;
    g_app.compute_camera((float)g_d3d.width / (float)g_d3d.height, eye, sky, wpush);
    g_inv_vp_valid = mat4_invert(wpush.view_proj, g_last_inv_vp);

    const float sunset = sky.cam_fwd[3];
    const float night = sky.zenith[3];
    ID3D11ShaderResourceView *active_cube = (sunset > 0.35f) ? g_d3d.sky_sunset : g_d3d.sky_day;

    DynamicSceneParams dp{};
    dp.time_sec = g_app.ui.time_sec; dp.night_factor = night;
    dp.cam_x = eye[0]; dp.cam_y = eye[1]; dp.cam_z = eye[2];
    dp.overlay = g_app.ui.overlay;
    dp.cursor.visible = (g_app.ui.screen == SCR_PLAYING);
    dp.cursor.tile_x = g_app.ui.cursor_x; dp.cursor.tile_y = g_app.ui.cursor_y;
    dp.cursor.size = ui_tool_size(g_app.ui.tool_idx); dp.cursor.valid = g_app.ui.cursor_valid;
    dp.cursor.pulse = g_app.ui.time_sec; dp.particles = &g_app.particles;

    build_dynamic_meshes(*g_app.sim, dp, g_dyn_opaque_cpu, g_dyn_trans_cpu, g_d3d.models_loaded);
    if (g_d3d.models_loaded) build_dynamic_instances(*g_app.sim, dp, g_dyn_inst_cpu);
    else g_dyn_inst_cpu.clear();

    if (g_dyn_opaque_cpu.size() > MAX_DYN_VERTS) { g_dyn_opaque_cpu.resize(MAX_DYN_VERTS); g_dyn_trans_cpu.clear(); }
    else if (g_dyn_opaque_cpu.size() + g_dyn_trans_cpu.size() > MAX_DYN_VERTS) g_dyn_trans_cpu.resize(MAX_DYN_VERTS - g_dyn_opaque_cpu.size());
    uint32_t dyn_op_bytes = (uint32_t)(g_dyn_opaque_cpu.size() * sizeof(WorldVertex));
    uint32_t dyn_tr_bytes = (uint32_t)(g_dyn_trans_cpu.size() * sizeof(WorldVertex));
    if (dyn_op_bytes + dyn_tr_bytes > 0) {
        D3D11_MAPPED_SUBRESOURCE ms{};
        if (SUCCEEDED(g_d3d.ctx->Map(g_d3d.dyn_world_vb, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) {
            uint8_t *p = (uint8_t *)ms.pData;
            if (dyn_op_bytes) memcpy(p, g_dyn_opaque_cpu.data(), dyn_op_bytes);
            if (dyn_tr_bytes) memcpy(p + dyn_op_bytes, g_dyn_trans_cpu.data(), dyn_tr_bytes);
            g_d3d.ctx->Unmap(g_d3d.dyn_world_vb, 0);
        }
    }

    build_ui(*g_app.sim, g_app.ui, g_ui_cpu);
    if (g_ui_cpu.verts.size() > MAX_UI_VERTS) g_ui_cpu.verts.resize(MAX_UI_VERTS);
    uint32_t ui_bytes = (uint32_t)(g_ui_cpu.verts.size() * sizeof(UiVertex));
    if (ui_bytes > 0) update_dyn_buf(g_d3d.ui_vb, g_ui_cpu.verts.data(), ui_bytes);

    int cm_vis[CHUNK_COUNT], cm_n = 0;
    int sh_vis[CHUNK_COUNT], sh_n = 0;
    for (int i = 0; i < CHUNK_COUNT; ++i) {
        if (g_d3d.chunks[i].vert_count == 0) continue;
        if (aabb_in_frustum(wpush.view_proj, g_chunk_bounds_xz[i], -1.0f, 16.0f)) cm_vis[cm_n++] = i;
        if (aabb_in_frustum(wpush.shadow_view_proj, g_chunk_bounds_xz[i], -1.0f, 16.0f)) sh_vis[sh_n++] = i;
    }

    uint32_t inst_first[MDL_COUNT]{}, inst_count[MDL_COUNT]{};
    uint32_t inst_total = 0;
    if (g_d3d.models_loaded) {
        for (int m = 0; m < MDL_COUNT; ++m) {
            inst_first[m] = inst_total;
            float max_d2 = 85.0f * 85.0f;
            if (m == MDL_STREET_LIGHT || m == MDL_TRAFFIC_LIGHT) max_d2 = 18.0f * 18.0f;
            else if (m >= MDL_TREE_OAK && m <= MDL_TREE_MAPLE) max_d2 = 56.0f * 56.0f;
            else if (m >= MDL_HOUSE_RED && m <= MDL_HOUSE_MODERN) max_d2 = 52.0f * 52.0f;
            for (int i = 0; i < cm_n && inst_total < MAX_INSTANCES; ++i) {
                for (const ModelInstance &mi : g_chunk_inst_by_mdl[cm_vis[i]][m]) {
                    if (inst_total >= MAX_INSTANCES) break;
                    float dx = mi.px - g_app.cam_tx, dz = mi.pz - g_app.cam_tz;
                    if (dx*dx + dz*dz <= max_d2) g_inst_flat[inst_total++] = mi;
                }
            }
            for (const ChunkInstance &ci : g_dyn_inst_cpu) {
                if ((int)ci.model_id != m || inst_total >= MAX_INSTANCES) continue;
                ModelInstance &mi = g_inst_flat[inst_total++];
                mi.px = ci.px; mi.py = ci.py; mi.pz = ci.pz; mi.cos_yaw = cosf(ci.yaw);
                mi.sx = ci.sx; mi.sy = ci.sy; mi.sz = ci.sz; mi.sin_yaw = sinf(ci.yaw);
                mi.tr = ci.tr; mi.tg = ci.tg; mi.tb = ci.tb; mi.emissive = ci.emissive;
            }
            inst_count[m] = inst_total - inst_first[m];
        }
        if (inst_total > 0) update_dyn_buf(g_d3d.inst_vb, g_inst_flat, inst_total * (uint32_t)sizeof(ModelInstance));
    }
    const bool gz_active = update_godzilla_d3d(*g_app.sim, g_app.ui.time_sec);

    ID3D11DeviceContext *ctx = g_d3d.ctx;
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    // Clear shadow SRV binding before shadow pass
    ID3D11ShaderResourceView *null_srvs[6]{};
    ctx->PSSetShaderResources(0, 6, null_srvs);

    // --- Pass 0: Shadow Map ---
    update_dyn_buf(g_d3d.cb_shadow, wpush.shadow_view_proj, 64);
    D3D11_VIEWPORT vp_sh{ 0.0f, 0.0f, (float)SHADOW_MAP_W, (float)SHADOW_MAP_H, 0.0f, 1.0f };
    ctx->RSSetViewports(1, &vp_sh);
    ctx->OMSetRenderTargets(0, nullptr, g_d3d.shadow_dsv);
    ctx->ClearDepthStencilView(g_d3d.shadow_dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
    ctx->RSSetState(g_d3d.rs_shadow);
    ctx->OMSetDepthStencilState(g_d3d.ds_opaque, 0);
    ctx->OMSetBlendState(g_d3d.bl_opaque, nullptr, 0xFFFFFFFFu);
    ctx->IASetInputLayout(g_d3d.layout_shadow);
    ctx->VSSetShader(g_d3d.shadow_vs, nullptr, 0);
    ctx->VSSetConstantBuffers(0, 1, &g_d3d.cb_shadow);
    ctx->PSSetShader(nullptr, nullptr, 0);

    const UINT w_stride = (UINT)sizeof(WorldVertex), zero_off = 0;
    for (int i = 0; i < sh_n; ++i) {
        const ChunkGpuD3D &cg = g_d3d.chunks[sh_vis[i]];
        ctx->IASetVertexBuffers(0, 1, &cg.vb, &w_stride, &zero_off);
        ctx->Draw(cg.vert_count, 0);
    }
    if (g_d3d.models_loaded && (inst_total > 0 || gz_active)) {
        ctx->IASetInputLayout(g_d3d.layout_inst_shadow);
        ctx->VSSetShader(g_d3d.inst_shadow_vs, nullptr, 0);
        const UINT m_stride = (UINT)sizeof(ModelVertex), i_stride = (UINT)sizeof(ModelInstance);
        ctx->IASetIndexBuffer(g_d3d.models_ib, DXGI_FORMAT_R16_UINT, 0);
        if (inst_total > 0) {
            for (int m = 0; m < MDL_COUNT; ++m) {
                if (inst_count[m] == 0) continue;
                if (m >= MDL_VEH_TAXI && m <= MDL_VEH_SEMI) continue;
                if (m >= MDL_TREE_OAK && m <= MDL_TRAFFIC_LIGHT) continue;
                const ModelGpuMeta &mm = g_d3d.model_meta[m];
                ID3D11Buffer *vbs[2] = { g_d3d.models_vb, g_d3d.inst_vb };
                UINT strides[2] = { m_stride, i_stride };
                UINT offs[2] = { mm.vb_offset_bytes, inst_first[m] * i_stride };
                ctx->IASetVertexBuffers(0, 2, vbs, strides, offs);
                ctx->DrawIndexedInstanced(mm.idx_count, inst_count[m], mm.ib_offset_indices, 0, 0);
            }
        }
        if (gz_active) {
            ID3D11Buffer *vbs[2] = { g_d3d.gz.vb, g_d3d.gz.inst_vb };
            UINT strides[2] = { m_stride, i_stride };
            UINT offs[2] = { 0, 0 };
            ctx->IASetIndexBuffer(g_d3d.gz.ib, DXGI_FORMAT_R16_UINT, 0);
            ctx->IASetVertexBuffers(0, 2, vbs, strides, offs);
            ctx->DrawIndexedInstanced(g_d3d.gz.idx_count, 1, 0, 0, 0);
        }
    }

    // --- Pass 1: Main Scene (4x MSAA) ---
    update_dyn_buf(g_d3d.cb_world, &wpush, sizeof(WorldPush));
    D3D11_VIEWPORT vp_main{ 0.0f, 0.0f, (float)g_d3d.width, (float)g_d3d.height, 0.0f, 1.0f };
    ctx->RSSetViewports(1, &vp_main);
    ctx->OMSetRenderTargets(1, &g_d3d.main_rtv, g_d3d.main_dsv);
    const float clear_col[4] = { 0.06f, 0.11f, 0.18f, 1.0f };
    ctx->ClearRenderTargetView(g_d3d.main_rtv, clear_col);
    ctx->ClearDepthStencilView(g_d3d.main_dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
    ctx->RSSetState(g_d3d.rs_world);
    ctx->OMSetDepthStencilState(g_d3d.ds_opaque, 0);
    ctx->OMSetBlendState(g_d3d.bl_opaque, nullptr, 0xFFFFFFFFu);

    ctx->IASetInputLayout(g_d3d.layout_world);
    ctx->VSSetShader(g_d3d.world_vs, nullptr, 0);
    ctx->PSSetShader(g_d3d.world_ps, nullptr, 0);
    ctx->VSSetConstantBuffers(0, 1, &g_d3d.cb_world);
    ctx->PSSetConstantBuffers(0, 1, &g_d3d.cb_world);
    ID3D11ShaderResourceView *w_srvs[6] = { g_d3d.world_alb, g_d3d.shadow_srv, g_d3d.world_nrm, g_d3d.world_orm, g_d3d.macro_var, active_cube };
    ID3D11SamplerState *w_samps[6] = { g_d3d.samp_world, g_d3d.samp_point, g_d3d.samp_world, g_d3d.samp_world, g_d3d.samp_macro, g_d3d.samp_cube };
    ctx->PSSetShaderResources(0, 6, w_srvs);
    ctx->PSSetSamplers(0, 6, w_samps);

    for (int i = 0; i < cm_n; ++i) {
        const ChunkGpuD3D &cg = g_d3d.chunks[cm_vis[i]];
        ctx->IASetVertexBuffers(0, 1, &cg.vb, &w_stride, &zero_off);
        ctx->Draw(cg.vert_count, 0);
    }
    if (dyn_op_bytes > 0) {
        ctx->IASetVertexBuffers(0, 1, &g_d3d.dyn_world_vb, &w_stride, &zero_off);
        ctx->Draw((UINT)g_dyn_opaque_cpu.size(), 0);
    }

    if (g_d3d.models_loaded && (inst_total > 0 || gz_active)) {
        const UINT m_stride = (UINT)sizeof(ModelVertex), i_stride = (UINT)sizeof(ModelInstance);
        ctx->IASetInputLayout(g_d3d.layout_inst);
        ctx->VSSetShader(g_d3d.inst_vs, nullptr, 0);
        ctx->VSSetConstantBuffers(0, 1, &g_d3d.cb_world);
        ctx->PSSetConstantBuffers(0, 1, &g_d3d.cb_world);
        ctx->IASetIndexBuffer(g_d3d.models_ib, DXGI_FORMAT_R16_UINT, 0);

        // AAA Buildings (0..23) + Infra/Ruins (44..47)
        if (inst_total > 0) {
            ctx->PSSetShader(g_d3d.arch_ps, nullptr, 0);
            ID3D11ShaderResourceView *a_srvs[5] = { g_d3d.arch_alb, g_d3d.shadow_srv, g_d3d.arch_nrm, g_d3d.arch_orm, active_cube };
            ID3D11SamplerState *a_samps[5] = { g_d3d.samp_arch_alb, g_d3d.samp_point, g_d3d.samp_arch_no, g_d3d.samp_arch_no, g_d3d.samp_cube };
            ctx->PSSetShaderResources(0, 5, a_srvs);
            ctx->PSSetSamplers(0, 5, a_samps);
            for (int m = 0; m < MDL_COUNT; ++m) {
                if (m >= 24 && m < 44) continue;
                if (inst_count[m] == 0) continue;
                const ModelGpuMeta &mm = g_d3d.model_meta[m];
                ID3D11Buffer *vbs[2] = { g_d3d.models_vb, g_d3d.inst_vb };
                UINT strides[2] = { m_stride, i_stride };
                UINT offs[2] = { mm.vb_offset_bytes, inst_first[m] * i_stride };
                ctx->IASetVertexBuffers(0, 2, vbs, strides, offs);
                ctx->DrawIndexedInstanced(mm.idx_count, inst_count[m], mm.ib_offset_indices, 0, 0);
            }
        }

        // Props (24..43: vehicles, planes, ship, train, trees, streetlights)
        ctx->PSSetShader(g_d3d.inst_ps, nullptr, 0);
        ID3D11ShaderResourceView *p_srvs[4] = { g_d3d.prop_alb, g_d3d.shadow_srv, g_d3d.prop_orm, active_cube };
        ID3D11SamplerState *p_samps[4] = { g_d3d.samp_prop_alb, g_d3d.samp_point, g_d3d.samp_prop_orm, g_d3d.samp_cube };
        ctx->PSSetShaderResources(0, 4, p_srvs);
        ctx->PSSetSamplers(0, 4, p_samps);
        if (inst_total > 0) {
            for (int m = 24; m < 44 && m < MDL_COUNT; ++m) {
                if (inst_count[m] == 0) continue;
                const ModelGpuMeta &mm = g_d3d.model_meta[m];
                ID3D11Buffer *vbs[2] = { g_d3d.models_vb, g_d3d.inst_vb };
                UINT strides[2] = { m_stride, i_stride };
                UINT offs[2] = { mm.vb_offset_bytes, inst_first[m] * i_stride };
                ctx->IASetVertexBuffers(0, 2, vbs, strides, offs);
                ctx->DrawIndexedInstanced(mm.idx_count, inst_count[m], mm.ib_offset_indices, 0, 0);
            }
        }

        // Animated 3D Godzilla!
        if (gz_active) {
            ID3D11ShaderResourceView *g_srvs[2] = { g_d3d.gz.alb_srv, g_d3d.shadow_srv };
            ID3D11SamplerState *g_samps[2] = { g_d3d.samp_gz, g_d3d.samp_point };
            ctx->PSSetShaderResources(0, 2, g_srvs);
            ctx->PSSetSamplers(0, 2, g_samps);
            ctx->PSSetShaderResources(2, 1, &g_d3d.gz.orm_srv);
            ctx->PSSetSamplers(2, 1, &g_d3d.samp_point);
            ID3D11Buffer *vbs[2] = { g_d3d.gz.vb, g_d3d.gz.inst_vb };
            UINT strides[2] = { m_stride, i_stride };
            UINT offs[2] = { 0, 0 };
            ctx->IASetIndexBuffer(g_d3d.gz.ib, DXGI_FORMAT_R16_UINT, 0);
            ctx->IASetVertexBuffers(0, 2, vbs, strides, offs);
            ctx->DrawIndexedInstanced(g_d3d.gz.idx_count, 1, 0, 0, 0);
        }
    }

    // --- Sky Backdrop (Early-Z) ---
    update_dyn_buf(g_d3d.cb_sky, &sky, sizeof(SkyParams));
    ctx->RSSetState(g_d3d.rs_none);
    ctx->OMSetDepthStencilState(g_d3d.ds_trans, 0);
    ctx->OMSetBlendState(g_d3d.bl_opaque, nullptr, 0xFFFFFFFFu);
    ctx->IASetInputLayout(g_d3d.layout_sky);
    ctx->VSSetShader(g_d3d.sky_vs, nullptr, 0);
    ctx->PSSetShader(g_d3d.sky_ps, nullptr, 0);
    ctx->PSSetConstantBuffers(0, 1, &g_d3d.cb_sky);
    ID3D11ShaderResourceView *sk_srvs[2] = { g_d3d.sky_day, g_d3d.sky_sunset };
    ctx->PSSetShaderResources(0, 2, sk_srvs);
    ctx->PSSetSamplers(0, 1, &g_d3d.samp_cube);
    const UINT sky_stride = 8;
    ctx->IASetVertexBuffers(0, 1, &g_d3d.sky_vb, &sky_stride, &zero_off);
    ctx->Draw(3, 0);

    // --- Translucent World Pass (particles, overlays, explosions, Atomic Breath, tornado) ---
    if (dyn_tr_bytes > 0) {
        ctx->RSSetState(g_d3d.rs_decal);
        ctx->OMSetDepthStencilState(g_d3d.ds_trans, 0);
        ctx->OMSetBlendState(g_d3d.bl_alpha, nullptr, 0xFFFFFFFFu);
        ctx->IASetInputLayout(g_d3d.layout_world);
        ctx->VSSetShader(g_d3d.world_vs, nullptr, 0);
        ctx->PSSetShader(g_d3d.world_ps, nullptr, 0);
        ctx->VSSetConstantBuffers(0, 1, &g_d3d.cb_world);
        ctx->PSSetConstantBuffers(0, 1, &g_d3d.cb_world);
        ctx->PSSetShaderResources(0, 6, w_srvs);
        ctx->PSSetSamplers(0, 6, w_samps);
        ctx->IASetVertexBuffers(0, 1, &g_d3d.dyn_world_vb, &w_stride, &dyn_op_bytes);
        ctx->Draw((UINT)g_dyn_trans_cpu.size(), 0);
    }

    // --- Crisp 720p Virtual UI Pass ---
    if (!g_ui_cpu.batches.empty() && ui_bytes > 0) {
        const float ss[4] = { 2.0f / (float)SCREEN_W, -2.0f / (float)SCREEN_H, -1.0f, 1.0f };
        update_dyn_buf(g_d3d.cb_ui, ss, sizeof(ss));
        ctx->RSSetState(g_d3d.rs_none);
        ctx->OMSetDepthStencilState(g_d3d.ds_ui, 0);
        ctx->OMSetBlendState(g_d3d.bl_alpha, nullptr, 0xFFFFFFFFu);
        ctx->IASetInputLayout(g_d3d.layout_ui);
        ctx->VSSetShader(g_d3d.ui_vs, nullptr, 0);
        ctx->PSSetShader(g_d3d.ui_ps, nullptr, 0);
        ctx->VSSetConstantBuffers(0, 1, &g_d3d.cb_ui);
        const UINT u_stride = (UINT)sizeof(UiVertex);
        ctx->IASetVertexBuffers(0, 1, &g_d3d.ui_vb, &u_stride, &zero_off);
        for (const UiBatch &b : g_ui_cpu.batches) {
            if (b.vertex_count == 0) continue;
            ID3D11ShaderResourceView *srv = g_d3d.white_srv;
            ID3D11SamplerState *samp = g_d3d.samp_ui;
            switch (b.tex) {
            case UITEX_FONT:    srv = g_d3d.font_srv; break;
            case UITEX_ROUND:   srv = g_d3d.round_srv; break;
            case UITEX_ICONS:   srv = g_d3d.icon_srv; break;
            case UITEX_MINIMAP: srv = g_d3d.minimap_srv; samp = g_d3d.samp_point; break;
            default: break;
            }
            ctx->PSSetShaderResources(0, 1, &srv);
            ctx->PSSetSamplers(0, 1, &samp);
            ctx->Draw(b.vertex_count, b.first_vertex);
        }
    }

    if (g_d3d.msaa_count > 1) {
        ctx->ResolveSubresource(g_d3d.backbuf, 0, g_d3d.msaa_color, 0, DXGI_FORMAT_R8G8B8A8_UNORM);
    }
    g_d3d.swap->Present(1, 0);
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_DESTROY: PostQuitMessage(0); return 0;
    case WM_SIZE:
        if (g_d3d.swap && wp != SIZE_MINIMIZED) {
            uint32_t nw = (uint32_t)LOWORD(lp), nh = (uint32_t)HIWORD(lp);
            if (nw > 0 && nh > 0 && (nw != g_d3d.width || nh != g_d3d.height)) {
                create_render_targets(nw, nh);
            }
        }
        return 0;
    case WM_SYSKEYDOWN:
        if (wp == VK_RETURN && (lp & (1 << 29))) { g_toggle_fs = true; return 0; }
        break;
    case WM_KEYDOWN:
        if (lp & (1 << 30)) return 0; // Ignore Windows key auto-repeat so menus never flicker!
        if (wp == VK_F11) { g_toggle_fs = true; return 0; }
        if (wp == VK_ESCAPE) {
            g_kbd_edge_queue |= (g_app.ui.screen == SCR_PLAYING && !g_app.ui.drawer_open) ? BTN_START : BTN_B;
            return 0;
        }
        if (wp == VK_OEM_4) g_kbd_edge_queue |= BTN_LB;
        if (wp == VK_OEM_6) g_kbd_edge_queue |= BTN_RB;
        if (wp == VK_TAB || wp == 'Y') g_kbd_edge_queue |= BTN_Y;
        if (wp == 'I' || wp == 'X') g_kbd_edge_queue |= BTN_X;
        if (wp == 'O' || wp == 'M') g_kbd_edge_queue |= BTN_BACK;
        if (wp == 'C') g_kbd_edge_queue |= BTN_RS;
        if (wp == 'P' || wp == 'F') g_kbd_edge_queue |= BTN_LS;
        return 0;
    case WM_MOUSEMOVE:
        g_mouse_x = (float)GET_X_LPARAM(lp);
        g_mouse_y = (float)GET_Y_LPARAM(lp);
        return 0;
    case WM_LBUTTONDOWN:
        g_mouse_x = (float)GET_X_LPARAM(lp);
        g_mouse_y = (float)GET_Y_LPARAM(lp);
        if (!g_lmb_down) g_lmb_edge = true;
        g_lmb_down = true;
        SetCapture(hwnd);
        return 0;
    case WM_LBUTTONUP:
        g_lmb_down = false;
        if (!g_rmb_down) ReleaseCapture();
        return 0;
    case WM_RBUTTONDOWN:
        g_rmb_down = true; g_rmb_dragged = false;
        g_rmb_last.x = GET_X_LPARAM(lp); g_rmb_last.y = GET_Y_LPARAM(lp);
        SetCapture(hwnd);
        return 0;
    case WM_RBUTTONUP:
        g_rmb_down = false;
        if (!g_rmb_dragged) g_rmb_tap = true;
        if (!g_lmb_down) ReleaseCapture();
        return 0;
    case WM_MOUSEWHEEL:
        g_wheel_accum += (float)GET_WHEEL_DELTA_WPARAM(wp) / 120.0f;
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static float norm_stick(SHORT raw) {
    int v = (int)raw;
    const int dz = 7800;
    if (v > -dz && v < dz) return 0.0f;
    float s = (float)(v > 0 ? v - dz : v + dz) / (32767.0f - (float)dz);
    return std::max(-1.0f, std::min(1.0f, s * fabsf(s) * 0.65f + s * 0.35f));
}

static uint32_t map_xinput(WORD b) {
    uint32_t out = 0;
    if (b & XINPUT_GAMEPAD_A) out |= BTN_A;
    if (b & XINPUT_GAMEPAD_B) out |= BTN_B;
    if (b & XINPUT_GAMEPAD_X) out |= BTN_X;
    if (b & XINPUT_GAMEPAD_Y) out |= BTN_Y;
    if (b & XINPUT_GAMEPAD_LEFT_SHOULDER) out |= BTN_LB;
    if (b & XINPUT_GAMEPAD_RIGHT_SHOULDER) out |= BTN_RB;
    if (b & XINPUT_GAMEPAD_BACK) out |= BTN_BACK;
    if (b & XINPUT_GAMEPAD_START) out |= BTN_START;
    if (b & XINPUT_GAMEPAD_DPAD_UP) out |= BTN_UP;
    if (b & XINPUT_GAMEPAD_DPAD_DOWN) out |= BTN_DOWN;
    if (b & XINPUT_GAMEPAD_DPAD_LEFT) out |= BTN_LEFT;
    if (b & XINPUT_GAMEPAD_DPAD_RIGHT) out |= BTN_RIGHT;
    if (b & XINPUT_GAMEPAD_LEFT_THUMB) out |= BTN_LS;
    if (b & XINPUT_GAMEPAD_RIGHT_THUMB) out |= BTN_RS;
    return out;
}

static GameInput gather_input(bool active_win) {
    GameInput in{};
    // 1) Xbox Controller (XInput)
    XINPUT_STATE xs{};
    if (XInputGetState(0, &xs) == ERROR_SUCCESS) {
        uint32_t held = map_xinput(xs.Gamepad.wButtons);
        in.held |= held;
        in.pressed |= held & ~g_prev_xpad;
        g_prev_xpad = held;
        in.lx = norm_stick(xs.Gamepad.sThumbLX);
        in.ly = norm_stick(xs.Gamepad.sThumbLY);
        in.rx = norm_stick(xs.Gamepad.sThumbRX);
        in.ry = norm_stick(xs.Gamepad.sThumbRY);
        in.lt = (float)xs.Gamepad.bLeftTrigger / 255.0f;
        in.rt = (float)xs.Gamepad.bRightTrigger / 255.0f;
    } else {
        g_prev_xpad = 0;
    }

    if (!active_win) {
        g_kbd_edge_queue = 0; g_lmb_edge = false; g_rmb_tap = false; g_wheel_accum = 0.0f;
        return in;
    }

    // 2) Keyboard
    auto kd = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
    uint32_t kh = 0;
    bool up = kd('W') || kd(VK_UP);
    bool dn = kd('S') || kd(VK_DOWN);
    bool lt = kd('A') || kd(VK_LEFT);
    bool rt = kd('D') || kd(VK_RIGHT);
    if (up) kh |= BTN_UP;
    if (dn) kh |= BTN_DOWN;
    if (lt) kh |= BTN_LEFT;
    if (rt) kh |= BTN_RIGHT;
    if (kd(VK_RETURN) || kd(VK_SPACE)) kh |= BTN_A;
    if (kd(VK_BACK)) kh |= BTN_B;

    if (g_app.ui.screen == SCR_PLAYING && !g_app.ui.drawer_open) {
        if (lt) in.lx -= 1.0f;
        if (rt) in.lx += 1.0f;
        if (up) in.ly += 1.0f;
        if (dn) in.ly -= 1.0f;
        in.lx = std::max(-1.0f, std::min(1.0f, in.lx));
        in.ly = std::max(-1.0f, std::min(1.0f, in.ly));
        if (kd('Q')) in.rx -= 1.0f;
        if (kd('E')) in.rx += 1.0f;
        if (kd(VK_OEM_MINUS) || kd(VK_SUBTRACT)) in.lt = std::max(in.lt, 0.85f);
        if (kd(VK_OEM_PLUS) || kd(VK_ADD)) in.rt = std::max(in.rt, 0.85f);
    }

    // 3) Mouse Zoom + Right-Drag Orbit + Left-Click Build (direct pixel-delta, smooth & frame-rate independent!)
    if (fabsf(g_wheel_accum) > 0.01f) {
        g_app.target_dist = std::max(8.5f, std::min(76.0f, g_app.target_dist - g_wheel_accum * 2.2f));
        g_wheel_accum = 0.0f;
    }

    if (g_rmb_down) {
        POINT cur{};
        GetCursorPos(&cur);
        ScreenToClient(g_d3d.hwnd, &cur);
        int dx = cur.x - g_rmb_last.x, dy = cur.y - g_rmb_last.y;
        if (abs(dx) > 2 || abs(dy) > 2) g_rmb_dragged = true;
        if (g_app.ui.screen == SCR_PLAYING && !g_app.ui.drawer_open && (dx != 0 || dy != 0)) {
            if (g_app.ui.cam_preset == CAM_CINEMATIC) g_app.ui.cam_preset = CAM_DIORAMA;
            float inv = g_app.ui.invert_cam ? -1.0f : 1.0f;
            g_app.target_yaw   -= (float)dx * 0.0045f * inv;
            g_app.target_pitch  = std::max(0.32f, std::min(1.50f, g_app.target_pitch + (float)dy * 0.0038f * inv));
        }
        g_rmb_last = cur;
    }
    if (g_rmb_tap) { in.pressed |= BTN_B; g_rmb_tap = false; }

    if (g_app.ui.screen == SCR_PLAYING && !g_app.ui.drawer_open && (g_lmb_down || g_lmb_edge) && g_inv_vp_valid) {
        float vy = g_mouse_y * ((float)SCREEN_H / (float)g_d3d.height);
        if (vy >= 56.0f && vy <= 612.0f) {
            float wx = 0.0f, wz = 0.0f;
            if (raycast_ground_y0(g_last_inv_vp, g_mouse_x, g_mouse_y, (float)g_d3d.width, (float)g_d3d.height, &wx, &wz)) {
                g_app.cur_fx = wx; g_app.cur_fz = wz;
                g_app.ui.cursor_x = (int)floorf(wx); g_app.ui.cursor_y = (int)floorf(wz);
                kh |= BTN_A;
                if (g_lmb_edge) in.pressed |= BTN_A;
            }
        }
    }
    g_lmb_edge = false;

    in.held |= kh;
    in.pressed |= (kh & ~g_prev_kbd) | g_kbd_edge_queue;
    g_prev_kbd = kh;
    g_kbd_edge_queue = 0;
    return in;
}

static void cleanup() {
    audio_shutdown();
    g_app.shutdown();
    for (int i = 0; i < CHUNK_COUNT; ++i) safe_release(g_d3d.chunks[i].vb);
    safe_release(g_d3d.gz.vb); safe_release(g_d3d.gz.ib); safe_release(g_d3d.gz.inst_vb);
    safe_release(g_d3d.gz.alb_srv); safe_release(g_d3d.gz.orm_srv);
    safe_release(g_d3d.world_alb); safe_release(g_d3d.world_nrm); safe_release(g_d3d.world_orm); safe_release(g_d3d.macro_var);
    safe_release(g_d3d.arch_alb); safe_release(g_d3d.arch_nrm); safe_release(g_d3d.arch_orm);
    safe_release(g_d3d.prop_alb); safe_release(g_d3d.prop_orm);
    safe_release(g_d3d.sky_day); safe_release(g_d3d.sky_sunset);
    safe_release(g_d3d.font_srv); safe_release(g_d3d.round_srv); safe_release(g_d3d.icon_srv); safe_release(g_d3d.white_srv);
    safe_release(g_d3d.minimap_srv); safe_release(g_d3d.minimap_tex);
    safe_release(g_d3d.sky_vb); safe_release(g_d3d.dyn_world_vb); safe_release(g_d3d.inst_vb); safe_release(g_d3d.ui_vb);
    safe_release(g_d3d.models_vb); safe_release(g_d3d.models_ib);
    safe_release(g_d3d.cb_world); safe_release(g_d3d.cb_shadow); safe_release(g_d3d.cb_sky); safe_release(g_d3d.cb_ui);
    safe_release(g_d3d.samp_world); safe_release(g_d3d.samp_arch_alb); safe_release(g_d3d.samp_arch_no);
    safe_release(g_d3d.samp_prop_alb); safe_release(g_d3d.samp_prop_orm); safe_release(g_d3d.samp_macro);
    safe_release(g_d3d.samp_cube); safe_release(g_d3d.samp_ui); safe_release(g_d3d.samp_point); safe_release(g_d3d.samp_gz);
    safe_release(g_d3d.rs_world); safe_release(g_d3d.rs_shadow); safe_release(g_d3d.rs_decal); safe_release(g_d3d.rs_none);
    safe_release(g_d3d.ds_opaque); safe_release(g_d3d.ds_trans); safe_release(g_d3d.ds_ui);
    safe_release(g_d3d.bl_opaque); safe_release(g_d3d.bl_alpha);
    safe_release(g_d3d.layout_shadow); safe_release(g_d3d.layout_inst_shadow); safe_release(g_d3d.layout_world);
    safe_release(g_d3d.layout_inst); safe_release(g_d3d.layout_sky); safe_release(g_d3d.layout_ui);
    safe_release(g_d3d.shadow_vs); safe_release(g_d3d.inst_shadow_vs);
    safe_release(g_d3d.world_vs); safe_release(g_d3d.world_ps);
    safe_release(g_d3d.inst_vs); safe_release(g_d3d.arch_ps); safe_release(g_d3d.inst_ps);
    safe_release(g_d3d.sky_vs); safe_release(g_d3d.sky_ps);
    safe_release(g_d3d.ui_vs); safe_release(g_d3d.ui_ps);
    safe_release(g_d3d.shadow_srv); safe_release(g_d3d.shadow_dsv); safe_release(g_d3d.shadow_tex);
    safe_release(g_d3d.main_rtv); safe_release(g_d3d.main_dsv); safe_release(g_d3d.main_depth);
    safe_release(g_d3d.msaa_color); safe_release(g_d3d.backbuf);
    safe_release(g_d3d.swap); safe_release(g_d3d.ctx); safe_release(g_d3d.dev);
}

} // namespace

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nCmdShow) {
    // Portable saves folder directly beside the .exe (zero AppData / registry!)
    char exe_path[MAX_PATH]{};
    GetModuleFileNameA(nullptr, exe_path, MAX_PATH);
    std::string save_dir = exe_path;
    size_t slash = save_dir.find_last_of("\\/");
    save_dir = (slash != std::string::npos) ? save_dir.substr(0, slash) + "\\saves" : ".\\saves";

    WNDCLASSEXA wc{ sizeof(wc) };
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = "Micropolis360Win";
    RegisterClassExA(&wc);

    RECT wr{ 0, 0, SCREEN_W, SCREEN_H };
    DWORD style = WS_OVERLAPPEDWINDOW;
    AdjustWindowRect(&wr, style, FALSE);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - ww) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - wh) / 2;
    g_d3d.hwnd = CreateWindowExA(0, wc.lpszClassName,
        "Micropolis Windows - x64 Portable Edition (WASD/Mouse/Xbox Pad | Esc=Menu | F11=Fullscreen)",
        style, std::max(0, sx), std::max(0, sy), ww, wh, nullptr, nullptr, hInst, nullptr);
    if (!g_d3d.hwnd) return 1;

    DXGI_SWAP_CHAIN_DESC scd{};
    scd.BufferCount = 2;
    scd.BufferDesc.Width = SCREEN_W; scd.BufferDesc.Height = SCREEN_H;
    scd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.OutputWindow = g_d3d.hwnd;
    scd.SampleDesc.Count = 1;
    scd.Windowed = TRUE;
    scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL fl_out = D3D_FEATURE_LEVEL_11_0;
    const D3D_FEATURE_LEVEL fls[1] = { D3D_FEATURE_LEVEL_11_0 };
    if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
                                             fls, 1, D3D11_SDK_VERSION, &scd, &g_d3d.swap,
                                             &g_d3d.dev, &fl_out, &g_d3d.ctx))) {
        MessageBoxA(nullptr, "Direct3D 11 device creation failed.", "Micropolis Windows", MB_ICONERROR);
        return 1;
    }

    // Prefer crisp 4x MSAA on PC GPUs (auto-fallback to 1x if unsupported)
    UINT q = 0;
    if (SUCCEEDED(g_d3d.dev->CheckMultisampleQualityLevels(DXGI_FORMAT_R8G8B8A8_UNORM, 4, &q)) && q > 0) {
        g_d3d.msaa_count = 4; g_d3d.msaa_quality = q - 1;
    }
    if (!create_render_targets(SCREEN_W, SCREEN_H) || !init_shaders_and_states() || !init_assets_and_buffers()) {
        MessageBoxA(nullptr, "Failed to initialize graphics or embedded assets.", "Micropolis Windows", MB_ICONERROR);
        cleanup();
        return 1;
    }

    Language lang = ((GetUserDefaultUILanguage() & 0xFF) == LANG_ITALIAN) ? LANG_IT : LANG_EN;
    audio_init();
    g_app.init(lang, save_dir);

    ShowWindow(g_d3d.hwnd, nCmdShow);
    UpdateWindow(g_d3d.hwnd);

    LARGE_INTEGER freq{}, last{};
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&last);
    float last_rl = 0.0f, last_rh = 0.0f;

    MSG msg{};
    bool running = true;
    while (running && !g_app.quit_requested) {
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { running = false; break; }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (!running) break;
        if (g_toggle_fs) { g_toggle_fs = false; toggle_fullscreen(); }

        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        float dt = (float)((double)(now.QuadPart - last.QuadPart) / (double)freq.QuadPart);
        last = now;
        if (dt > 0.05f) dt = 0.05f;
        if (dt < 0.0001f) dt = 0.0001f;

        bool active_win = (GetForegroundWindow() == g_d3d.hwnd);
        audio_set_paused(!active_win || g_app.ui.screen == SCR_PAUSE);

        GameInput in = gather_input(active_win);
        g_app.update(in, dt);

        if (g_app.rumble_low != last_rl || g_app.rumble_high != last_rh) {
            last_rl = g_app.rumble_low; last_rh = g_app.rumble_high;
            XINPUT_VIBRATION vib{};
            vib.wLeftMotorSpeed = (WORD)(last_rl * 65535.0f);
            vib.wRightMotorSpeed = (WORD)(last_rh * 65535.0f);
            XInputSetState(0, &vib);
        }

        render_frame();
    }

    XINPUT_VIBRATION zv{};
    XInputSetState(0, &zv);
    cleanup();
    return 0;
}
