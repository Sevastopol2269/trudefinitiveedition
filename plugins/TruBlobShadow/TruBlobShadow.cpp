// TruBlobShadow 1: draws Lara's shadow from the l3_caverns_start bulb as a screen pass. Adds no light.
// At the scene resolve (StretchRect, INTZ depth bound): world position from depth, analytic soft occlusion of a
// small spherical source by capsules, multiplied onto the colour. No shadow map, no noise.
// Ctrl+F9 on/off, Ctrl+PgUp/PgDn strength, Ctrl+F10 debug (shadow in red).
#include <windows.h>
#include <d3d9.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

static char g_log[MAX_PATH];
static void Log(const char *fmt, ...) {
    FILE *f = fopen(g_log, "a"); if (!f) return;
    SYSTEMTIME t; GetLocalTime(&t); fprintf(f, "%02d:%02d:%02d ", t.wHour, t.wMinute, t.wSecond);
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap); fputc('\n', f); fclose(f);
}

static const char *kHlsl =
"float4 I0:register(c0);float4 I1:register(c1);float4 I2:register(c2);float4 I3:register(c3);\n"
"float4 Lp:register(c4);float4 Foot:register(c5);float4 Opt:register(c6);\n"
"float4 A[6]:register(c8);float4 B[6]:register(c14);\n"
"sampler Z:register(s0);\n"
"void vs(float4 p:POSITION,float2 t:TEXCOORD0,out float4 o:POSITION,out float2 u:TEXCOORD0){o=p;u=t;}\n"
"float3 world(float2 uv){ float d=tex2Dlod(Z,float4(uv,0,0)).r;\n"
" float4 h=(uv.x*2-1)*I0+(1-uv.y*2)*I1+d*I2+I3; return h.xyz/h.w; }\n"
"float segd(float3 p,float3 a,float3 b){ float3 ab=b-a; float s=saturate(dot(p-a,ab)/dot(ab,ab)); return length(p-a-ab*s); }\n"
"float4 ps(float2 uv:TEXCOORD0):COLOR{\n"
" if(Opt.y>1.5&&Opt.y<2.5) return float4(1,0.35,1,1);\n"
" float3 P=world(uv);\n"
" if(Opt.y>2.5&&Opt.y<3.5) return float4(0.25+0.75*step(0.5,frac(P/100)),1);\n"
" if(Opt.y>3.5) return length(P-Foot.xyz)<200?float4(0.2,1,0.2,1):float4(1,1,1,1);\n"
" float3 L=Lp.xyz-P; float len=length(L); if(len>Lp.w) return 1;\n"
" float3 dir=L/len;\n"
" float3 r=world(uv+float2(Opt.z,0))-P; float3 l=P-world(uv-float2(Opt.z,0));\n"
" float3 dn=world(uv+float2(0,Opt.w))-P; float3 up=P-world(uv-float2(0,Opt.w));\n"
" float3 dx=dot(r,r)<dot(l,l)?r:l; float3 dy=dot(dn,dn)<dot(up,up)?dn:up;\n"
" float3 N=normalize(cross(dy,dx)); float facing=saturate(abs(dot(N,dir))*3);\n"
" float vis=1; float self=0;\n"
" [unroll] for(int i=0;i<6;i++){\n"
"  float3 a=A[i].xyz; float3 b=B[i].xyz; float rad=A[i].w;\n"
"  if(segd(P,a,b)<rad*1.35) self=1;\n"
"  float3 v=b-a; float3 w=P-a; float uu=dot(L,L),uvd=dot(L,v),vv=dot(v,v),uw=dot(L,w),vw=dot(v,w);\n"
"  float den=uu*vv-uvd*uvd; float t=den>1e-4?saturate((uvd*vw-vv*uw)/den):0;\n"
"  float s=saturate((uvd*t+vw)/vv); t=saturate((uvd*s-uw)/uu);\n"
"  float d=length(w+L*t-v*s)-rad; float pen=Foot.w*t+0.6;\n"
"  if(t>0.002) vis=min(vis,smoothstep(-pen,pen,d));\n"
" }\n"
" if(self>0 && P.z>Foot.z+6) return 1;\n"
" float fade=saturate((Lp.w-len)/(Lp.w*0.4));\n"
" float k=(1-vis)*fade*facing;\n"
" if(Opt.y>0.5) return float4(1,1-k,1-k,1);\n"
" float m=1-k*Opt.x; return float4(m,m,m,1);\n"
"}\n";

typedef HRESULT(WINAPI *StretchFn)(IDirect3DDevice9 *, IDirect3DSurface9 *, const RECT *, IDirect3DSurface9 *, const RECT *, D3DTEXTUREFILTERTYPE);
static StretchFn g_stretch;
static ID3DBlob *g_vsb, *g_psb;
static IDirect3DVertexShader9 *g_vs;
static IDirect3DPixelShader9 *g_ps;
static int g_view; static bool g_reload = true;
static bool g_guns = true, g_d7; static bool g_on = true, g_d8, g_d9, g_d10, g_said;
static float g_strength = 0.55f;
static volatile LONG g_calls, g_passes;

static bool Invert(const float *m, float *o) {
    double a[4][8] = {};
    for (int r = 0; r < 4; ++r) { for (int c = 0; c < 4; ++c) a[r][c] = m[r * 4 + c]; a[r][4 + r] = 1; }
    for (int c = 0; c < 4; ++c) {
        int p = c; for (int r = c + 1; r < 4; ++r) if (fabs(a[r][c]) > fabs(a[p][c])) p = r;
        if (fabs(a[p][c]) < 1e-12) return false;
        for (int k = 0; k < 8; ++k) { double t = a[c][k]; a[c][k] = a[p][k]; a[p][k] = t; }
        double d = a[c][c]; for (int k = 0; k < 8; ++k) a[c][k] /= d;
        for (int r = 0; r < 4; ++r) if (r != c) { double f = a[r][c]; for (int k = 0; k < 8; ++k) a[r][k] -= f * a[c][k]; }
    }
    for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) o[r * 4 + c] = (float)a[r][4 + c];
    return true;
}

// Bulbs that get a shadow: "area x y z range" per line in TruBlobShadow.lights (reloaded with Ctrl+F10).
struct Bulb { char area[32]; float p[4]; };
static Bulb g_list[32] = {{"l3_caverns_start", {15321, -2886, -3684, 1999}}}; static int g_nlist = 1;
static float g_lp[4];
static void LoadLights() {
    char path[MAX_PATH]; strcpy(path, g_log); strcpy(strrchr(path, '.'), ".lights");
    FILE *f = fopen(path, "r"); if (!f) return;
    int n = 0; char line[160];
    while (n < 32 && fgets(line, sizeof(line), f)) {
        Bulb b = {}; if (line[0] != '#' && sscanf(line, "%31s %f %f %f %f", b.area, &b.p[0], &b.p[1], &b.p[2], &b.p[3]) == 5) g_list[n++] = b;
    }
    fclose(f); if (n) g_nlist = n; Log("lights file: %d bulbs", n);
}
static void Keys() {
    bool d7 = (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_F7) & 0x8000);
    if (d7 && !g_d7) { g_guns = !g_guns; Log("gun shapes %s", g_guns ? "ON" : "off"); }
    g_d7 = d7;
    bool c = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    bool d8 = c && ((GetAsyncKeyState(VK_PRIOR) | GetAsyncKeyState(VK_NEXT)) & 0x8000), d9 = c && (GetAsyncKeyState(VK_F9) & 0x8000), d10 = c && (GetAsyncKeyState(VK_F10) & 0x8000);
    if (d9 && !g_d9) { g_on = !g_on; Log("shadow %s", g_on ? "ON" : "off"); }
    if (d8 && !g_d8) { g_strength += (GetAsyncKeyState(VK_PRIOR) & 0x8000) ? 0.15f : -0.15f; g_strength = g_strength > 1.f ? 1.f : g_strength < 0.1f ? 0.1f : g_strength; Log("strength %.2f", g_strength); }
    if (d10 && !g_d10) { g_view = (g_view + 1) % 5; g_reload = true; Log("view %d (0 normal, 1 red shadow, 2 paint test, 3 world grid, 4 near Lara)", g_view); }
    g_d8 = d8; g_d9 = d9; g_d10 = d10;
}

static void Reload() {
    g_reload = false; LoadLights();
    char path[MAX_PATH]; strcpy(path, g_log); strcpy(strrchr(path, '.'), ".hlsl");
    FILE *h = fopen(path, "rb"); if (!h) return;
    static char src[32768]; size_t n = fread(src, 1, sizeof(src) - 1, h); fclose(h);
    ID3DBlob *v = nullptr, *p = nullptr, *err = nullptr;
    if (FAILED(D3DCompile(src, n, "file", 0, 0, "vs", "vs_3_0", 0, 0, &v, &err)) || FAILED(D3DCompile(src, n, "file", 0, 0, "ps", "ps_3_0", 0, 0, &p, &err))) {
        Log("hlsl file failed: %s", err ? (const char *)err->GetBufferPointer() : "?"); return;
    }
    g_vsb = v; g_psb = p;
    if (g_vs) { g_vs->Release(); g_vs = nullptr; }
    if (g_ps) { g_ps->Release(); g_ps = nullptr; }
    Log("shader reloaded from file");
}
typedef HRESULT(WINAPI *VsFn)(IDirect3DDevice9 *, UINT, const float *, UINT);
static VsFn g_setvs;
// One entry per distinct camera uploaded this frame while the scene depth (INTZ) is bound.
struct Cam { float m[16]; float mn, mx; int draws; };
static Cam g_cams[16]; static int g_ncam, g_cur = -1;
typedef HRESULT(WINAPI *DipFn)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
static DipFn g_dip;
// The game's own light blocks (5 regs: position, direction, attParams, spotParams, colour) from c178 on.
typedef HRESULT(WINAPI *PsFn)(IDirect3DDevice9 *, UINT, const float *, UINT);
static PsFn g_setps;
static float g_flash[20], g_bulb[20]; static bool g_flashOn, g_bulbSeen;
static IDirect3DBaseTexture9 *g_att;
static HRESULT WINAPI PsHook(IDirect3DDevice9 *dev, UINT start, const float *data, UINT count) {
    if (g_on && g_cur >= 0 && data && start < 208 && start + count > 178) {
        { // slot counter: how full the light slots are in uploads that contain the chosen bulb
            static int hs[4], hn[4], inSh, inNs; static DWORD t0;
            int sh = 0, ns = 0, at = 0;
            for (UINT r = 178; r + 5 <= 208; r += 5) {
                if (r < start || r + 5 > start + count) continue;
                const float *b = data + (r - start) * 4;
                float x = b[0] - g_lp[0], y = b[1] - g_lp[1], z = b[2] - g_lp[2];
                if (x * x + y * y + z * z < 1600.f) at = r < 193 ? 1 : 2;
                if (b[16] + b[17] + b[18] > 0.001f) { if (r < 193) sh++; else ns++; }
            }
            if (at) { hs[sh]++; hn[ns]++; if (at == 1) inSh++; else inNs++; }
            if (GetTickCount() - t0 > 5000) {
                t0 = GetTickCount();
                if (inSh + inNs) Log("slots %.24s bulb %.0f %.0f %.0f: bulb in shadowed %d / unshadowed %d; shadowed slots used 0..3 = %d %d %d %d; unshadowed used 0..3 = %d %d %d %d; flashlight %d", (const char *)0xe7f0c0, g_lp[0], g_lp[1], g_lp[2], inSh, inNs, hs[0], hs[1], hs[2], hs[3], hn[0], hn[1], hn[2], hn[3], (int)g_flashOn);
                memset(hs, 0, sizeof(hs)); memset(hn, 0, sizeof(hn)); inSh = inNs = 0;
            }
        }
        for (UINT reg = 178; reg + 5 <= 208; reg += 5) {
            if (reg < start || reg + 5 > start + count) continue;
            const float *b = data + (reg - start) * 4;
            float bx = b[0] - g_lp[0], by = b[1] - g_lp[1], bz = b[2] - g_lp[2];
            {
                DWORD la = *(DWORD *)0xe7f094; static float seen[64][3]; static int ns;
                if (la && b[8] > 0.f && ns < 64) {
                    const float *f = (const float *)(la + 0x20);
                    float x = b[0] - f[0], y = b[1] - f[1], z = b[2] - f[2];
                    if (x * x + y * y + z * z < 1500.f * 1500.f) {
                        int i = 0; while (i < ns && (fabs(seen[i][0] - b[0]) + fabs(seen[i][1] - b[1]) + fabs(seen[i][2] - b[2])) > 60.f) i++;
                        if (i == ns) { memcpy(seen[ns++], b, 12); Log("light seen: %.24s %.0f %.0f %.0f %.0f  (dist %.0f, cone %g, colour %.2f %.2f %.2f)", (const char *)0xe7f0c0, b[0], b[1], b[2], 1.f / b[8], sqrtf(x * x + y * y + z * z), b[12], b[16], b[17], b[18]); }
                    }
                }
            }
            bool bulb = bx * bx + by * by + bz * bz < 40.f * 40.f, flash = false;
            DWORD lara = *(DWORD *)0xe7f094;
            if (!bulb && lara && b[12] != 0.f) {   // a spot (cone slope non-zero) at her chest
                const float *f = (const float *)(lara + 0x20);
                float x = b[0] - f[0], y = b[1] - f[1], z = b[2] - (f[2] + 350);
                flash = x * x + y * y + z * z < 250.f * 250.f;
            }
            if (bulb) { memcpy(g_bulb, b, 80); g_bulbSeen = true; }
            if (flash) { memcpy(g_flash, b, 80); g_flashOn = true; }
            if ((bulb || flash) && !g_att) dev->GetTexture(15, &g_att);
        }
    }
    return g_setps(dev, start, data, count);
}
static HRESULT WINAPI DipHook(IDirect3DDevice9 *dev, D3DPRIMITIVETYPE t, INT base, UINT mi, UINT nv, UINT si, UINT pc) {
    if (g_on && g_cur >= 0) g_cams[g_cur].draws++;
    return g_dip(dev, t, base, mi, nv, si, pc);
}
static HRESULT WINAPI VsHook(IDirect3DDevice9 *dev, UINT start, const float *data, UINT count) {
    if (g_on && data && start <= 12 && start + count >= 16) {
        g_cur = -1;
        IDirect3DSurface9 *ds = nullptr; D3DSURFACE_DESC d;
        if (SUCCEEDED(dev->GetDepthStencilSurface(&ds)) && ds) {
            if (SUCCEEDED(ds->GetDesc(&d)) && d.Format == (D3DFORMAT)MAKEFOURCC('I', 'N', 'T', 'Z')) {
                const float *m = data + (12 - start) * 4; D3DVIEWPORT9 v; dev->GetViewport(&v);
                int i = 0; while (i < g_ncam && (memcmp(g_cams[i].m, m, 64) || g_cams[i].mn != v.MinZ || g_cams[i].mx != v.MaxZ)) i++;
                if (i == g_ncam && g_ncam < 16) { memcpy(g_cams[i].m, m, 64); g_cams[i].mn = v.MinZ; g_cams[i].mx = v.MaxZ; g_cams[i].draws = 0; g_ncam++; }
                if (i < g_ncam) g_cur = i;
            }
            ds->Release();
        }
    }
    return g_setvs(dev, start, data, count);
}
static void Pass(IDirect3DDevice9 *dev, IDirect3DSurface9 *src) {
    if (g_reload) Reload();
    IDirect3DSurface9 *rt = nullptr, *ds = nullptr; IDirect3DTexture9 *depth = nullptr; IDirect3DStateBlock9 *sb = nullptr;
    D3DSURFACE_DESC desc; float vp[16], inv[16]; DWORD lara; D3DVIEWPORT9 view;
    if (FAILED(dev->GetRenderTarget(0, &rt)) || rt != src) goto done;
    if (FAILED(dev->GetDepthStencilSurface(&ds)) || !ds) goto done;
    if (FAILED(ds->GetContainer(__uuidof(IDirect3DTexture9), (void **)&depth)) || !depth) goto done;
    if (FAILED(ds->GetDesc(&desc)) || desc.Format != (D3DFORMAT)MAKEFOURCC('I', 'N', 'T', 'Z')) goto done;
    lara = *(DWORD *)0xe7f094;
    if (!lara) goto done;
    {
        const float *f = (const float *)(lara + 0x20); int best = -1; float bd = 0;
        for (int i = 0; i < g_nlist; ++i) {
            if (strncmp((const char *)0xe7f0c0, g_list[i].area, 31) != 0) continue;
            float x = g_list[i].p[0] - f[0], y = g_list[i].p[1] - f[1], z = g_list[i].p[2] - f[2], d = x * x + y * y + z * z;
            if (best < 0 || d < bd) { best = i; bd = d; }
        }
        if (best < 0) goto done;
        if (memcmp(g_lp, g_list[best].p, 16)) { memcpy(g_lp, g_list[best].p, 16); g_bulbSeen = false; }
    }
    if (FAILED(dev->GetVertexShaderConstantF(12, vp, 4))) goto done;
    {
        int best = -1; for (int i = 0; i < g_ncam; ++i) if (g_cams[i].draws > 0 && (best < 0 || g_cams[i].draws > g_cams[best].draws)) best = i;
        static DWORD t; if (GetTickCount() - t > 5000) {
            t = GetTickCount();
            Log("resolve c12: z/w %.6f offset z %.2f w %.2f", vp[2] / vp[3], vp[14], vp[15]);
            for (int i = 0; i < g_ncam; ++i) { const float *m = g_cams[i].m;
                Log("  camera %d%s: draws %d, z/w %.6f offset z %.2f w %.2f, depth range %.4f..%.4f", i, i == best ? " (used)" : "", g_cams[i].draws, m[2] / m[3], m[14], m[15], g_cams[i].mn, g_cams[i].mx); }
        }
        if (best >= 0) {
            memcpy(vp, g_cams[best].m, 64);
            float mn = g_cams[best].mn, mx = g_cams[best].mx;
            for (int r = 0; r < 4; ++r) vp[r * 4 + 2] = vp[r * 4 + 2] * (mx - mn) + vp[r * 4 + 3] * mn;
        }
    }
    if (!Invert(vp, inv)) goto done;
    if (g_vs) {
        IDirect3DDevice9 *owner = nullptr; g_vs->GetDevice(&owner);
        if (owner != dev) { g_vs->Release(); g_vs = nullptr; if (g_ps) { g_ps->Release(); g_ps = nullptr; } Log("new device: shaders recreated"); }
        if (owner) owner->Release();
    }
    if (!g_vs && FAILED(dev->CreateVertexShader((const DWORD *)g_vsb->GetBufferPointer(), &g_vs))) goto done;
    if (!g_ps && FAILED(dev->CreatePixelShader((const DWORD *)g_psb->GetBufferPointer(), &g_ps))) goto done;
    if (FAILED(dev->CreateStateBlock(D3DSBT_ALL, &sb))) goto done;
    dev->GetViewport(&view);
    {
        const float *f = (const float *)(lara + 0x20);
        float x = f[0], y = f[1], z = f[2];
        static DWORD last; if (GetTickCount() - last > 5000) {
            last = GetTickCount();
            float c[4]; for (int i = 0; i < 4; ++i) c[i] = x * vp[i] + y * vp[4 + i] + (z + 90) * vp[8 + i] + vp[12 + i];
            Log("Lara %.0f %.0f %.0f -> screen %.2f %.2f depth %.5f w %.0f | vp r0 %.3f %.3f %.3f %.3f r3 %.0f %.0f %.0f %.0f", x, y, z,
                c[0] / c[3], c[1] / c[3], c[2] / c[3], c[3], vp[0], vp[1], vp[2], vp[3], vp[12], vp[13], vp[14], vp[15]);
        }
        float lp[4] = {g_lp[0], g_lp[1], g_lp[2], g_lp[3]}, foot[4] = {x, y, z, 5.0f};
        float opt[4] = {g_strength, (float)g_view, 1.f / desc.Width, 1.f / desc.Height};
        // Lara's live skeleton: world matrices at lara+0x90 (0x40 each, translation at +0x30).
        const BYTE *bones = *(const BYTE **)(lara + 0x90);
        if (!bones || IsBadReadPtr(bones, 123 * 0x40)) goto done;
        static const struct { int a, b; float r; } kCaps[22] = {
            {4, 5, 34}, {5, 6, 22}, {6, 7, 17}, {7, 8, 13},        // one leg
            {9, 10, 34}, {10, 11, 22}, {11, 12, 17}, {12, 13, 13}, // other leg
            {4, 9, 38}, {3, 15, 34}, {15, 16, 42}, {53, 78, 20},   // hips, belly, chest, shoulders
            {16, 19, 17}, {19, 18, 30},                            // neck, head
            {53, 54, 17}, {54, 55, 13}, {55, 61, 11},              // one arm
            {78, 79, 17}, {79, 80, 13}, {80, 86, 11},              // other arm
            {116, 119, 13}, {119, 122, 10}};                       // ponytail
        float A[25][4], B[25][4];
        for (int i = 0; i < 22; ++i) {
            const float *p = (const float *)(bones + kCaps[i].a * 0x40 + 0x30), *q = (const float *)(bones + kCaps[i].b * 0x40 + 0x30);
            for (int k = 0; k < 3; ++k) { A[i][k] = p[k]; B[i][k] = q[k]; }
            A[i][3] = kCaps[i].r; B[i][3] = 0;
            float d2 = (p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]);
            float o2 = (p[0] - x) * (p[0] - x) + (p[1] - y) * (p[1] - y) + (p[2] - z) * (p[2] - z);
            if (!(d2 < 250.f * 250.f && o2 < 1200.f * 1200.f)) goto done; // not this skeleton: draw nothing
        }
        {   // gun stand-ins that follow her body: rifle across the back, a holster on each thigh
            #define BP(i) ((const float *)(bones + (i) * 0x40 + 0x30))
            float up[3], fr[3], rt[3], l = 0, d = 0;
            for (int k = 0; k < 3; ++k) { up[k] = BP(16)[k] - BP(3)[k]; fr[k] = (BP(103)[k] + BP(105)[k]) * 0.5f - BP(16)[k]; l += up[k] * up[k]; }
            l = sqrtf(l) + 1e-3f; for (int k = 0; k < 3; ++k) { up[k] /= l; d += fr[k] * up[k]; }
            l = 0; for (int k = 0; k < 3; ++k) { fr[k] -= d * up[k]; l += fr[k] * fr[k]; }
            l = sqrtf(l) + 1e-3f; for (int k = 0; k < 3; ++k) fr[k] /= l;
            rt[0] = fr[1] * up[2] - fr[2] * up[1]; rt[1] = fr[2] * up[0] - fr[0] * up[2]; rt[2] = fr[0] * up[1] - fr[1] * up[0];
            for (int k = 0; k < 3; ++k) {
                A[22][k] = BP(16)[k] - fr[k] * 60 - rt[k] * 55 + up[k] * 45;
                B[22][k] = BP(16)[k] - fr[k] * 60 + rt[k] * 60 - up[k] * 130;
            }
            static const int kLeg[2][2] = {{4, 5}, {9, 10}};
            for (int j = 0; j < 2; ++j) {
                float side = 0; for (int k = 0; k < 3; ++k) side += (BP(kLeg[j][0])[k] - BP(3)[k]) * rt[k];
                side = side < 0 ? -1.f : 1.f;
                for (int k = 0; k < 3; ++k) {
                    float h = BP(kLeg[j][0])[k], n = BP(kLeg[j][1])[k];
                    A[23 + j][k] = h + (n - h) * 0.25f + rt[k] * side * 38; B[23 + j][k] = h + (n - h) * 0.65f + rt[k] * side * 34;
                }
            }
            A[22][3] = g_guns ? 14.f : -1000.f; A[23][3] = A[24][3] = g_guns ? 14.f : -1000.f;
            B[22][3] = B[23][3] = B[24][3] = 0;
            #undef BP
        }
        float low = 1e9f; static const int kFeet[4] = {7, 8, 12, 13};
        for (int i = 0; i < 4; ++i) { float h = ((const float *)(bones + kFeet[i] * 0x40 + 0x30))[2]; if (h < low) low = h; }
        foot[3] = low;
        float ox = 1.f / desc.Width, oy = 1.f / desc.Height;
        float q[4][6] = {{-1 - ox, 1 + oy, 0, 1, 0, 0}, {1 - ox, 1 + oy, 0, 1, 1, 0}, {-1 - ox, -1 + oy, 0, 1, 0, 1}, {1 - ox, -1 + oy, 0, 1, 1, 1}};
        dev->SetDepthStencilSurface(nullptr);
        dev->SetVertexShader(g_vs); dev->SetPixelShader(g_ps);
        dev->SetPixelShaderConstantF(0, inv, 4); dev->SetPixelShaderConstantF(4, lp, 1); dev->SetPixelShaderConstantF(5, foot, 1);
        dev->SetPixelShaderConstantF(6, opt, 1); dev->SetPixelShaderConstantF(70, A[0], 25); dev->SetPixelShaderConstantF(100, B[0], 25);
        dev->SetTexture(0, depth);
        {
            float fl[20], bk[20]; memcpy(fl, g_flash, 80); memcpy(bk, g_bulb, 80);
            fl[3] = (g_flashOn && g_att) ? 1.f : 0.f; bk[3] = (g_bulbSeen && g_att) ? 1.f : 0.f;
            dev->SetPixelShaderConstantF(56, fl, 5); dev->SetPixelShaderConstantF(61, bk, 5);
            dev->SetTexture(1, g_att);
            dev->SetSamplerState(1, D3DSAMP_MINFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(1, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
            dev->SetSamplerState(1, D3DSAMP_MIPFILTER, D3DTEXF_NONE); dev->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
            dev->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP); dev->SetSamplerState(1, D3DSAMP_SRGBTEXTURE, FALSE);
            static DWORD t; if (GetTickCount() - t > 5000) {
                t = GetTickCount();
                Log("flashlight %d pos %.0f %.0f %.0f dir %.2f %.2f %.2f att %g %g %g %g cone %g %g %g colour %.2f %.2f %.2f", (int)fl[3], fl[0], fl[1], fl[2], fl[4], fl[5], fl[6], fl[8], fl[9], fl[10], fl[11], fl[12], fl[13], fl[14], fl[16], fl[17], fl[18]);
                Log("bulb %d att %g %g %g %g colour %.2f %.2f %.2f, falloff texture %p", (int)bk[3], bk[8], bk[9], bk[10], bk[11], bk[16], bk[17], bk[18], g_att);
            }
        }
        dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT); dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
        dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE); dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP); dev->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, FALSE);
        dev->SetRenderState(D3DRS_ZENABLE, FALSE); dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        dev->SetRenderState(D3DRS_STENCILENABLE, FALSE); dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE); dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
        dev->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE); dev->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
        dev->SetRenderState(D3DRS_COLORWRITEENABLE, 7); dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ZERO); dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR);
        dev->SetFVF(D3DFVF_XYZW | D3DFVF_TEX1);
        HRESULT hr = dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(q[0]));
        dev->SetTexture(0, nullptr); dev->SetTexture(1, nullptr);
        dev->SetDepthStencilSurface(ds);
        sb->Apply();
        dev->SetViewport(&view);
        InterlockedIncrement(&g_passes);
        if (!g_said) { g_said = true; Log("first pass: depth %ux%u draw 0x%08lx; Lara %.0f %.0f %.0f", desc.Width, desc.Height, hr, x, y, z); }
    }
done:
    if (sb) sb->Release(); if (depth) depth->Release(); if (ds) ds->Release(); if (rt) rt->Release();
}

static HRESULT WINAPI StretchHook(IDirect3DDevice9 *dev, IDirect3DSurface9 *s, const RECT *sr, IDirect3DSurface9 *d, const RECT *dr, D3DTEXTUREFILTERTYPE f) {
    InterlockedIncrement(&g_calls);
    Keys();
    if (g_on) Pass(dev, s);
    g_ncam = 0; g_cur = -1; g_flashOn = false;
    if (g_att) { g_att->Release(); g_att = nullptr; }
    return g_stretch(dev, s, sr, d, dr, f);
}

// PCDeviceManager pointer at 0xad75e4, its IDirect3DDevice9* at +0x20 (tru.exe decompile, checked in the running game).
static IDirect3DDevice9 *Find() {
    __try {
        DWORD m = *(DWORD *)0xad75e4; if (!m) return nullptr;
        return *(IDirect3DDevice9 **)(m + 0x20);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}

static DWORD WINAPI Install(LPVOID) {
    ID3DBlob *err = nullptr;
    if (FAILED(D3DCompile(kHlsl, strlen(kHlsl), "blob", 0, 0, "vs", "vs_3_0", 0, 0, &g_vsb, &err)) ||
        FAILED(D3DCompile(kHlsl, strlen(kHlsl), "blob", 0, 0, "ps", "ps_3_0", 0, 0, &g_psb, &err))) {
        Log("shader compile failed: %s", err ? (const char *)err->GetBufferPointer() : "?"); return 0;
    }
    Log("TruBlobShadow 9: shaders compiled");
    for (int tick = 1;; ++tick) {
        Sleep(1000);
        IDirect3DDevice9 *dev = Find(); if (!dev) continue;
        __try {
            void **vt = *(void ***)dev; DWORD old;
            if (vt && vt[34] != (void *)&StretchHook && VirtualProtect(&vt[34], 4, PAGE_EXECUTE_READWRITE, &old)) {
                g_stretch = (StretchFn)vt[34]; vt[34] = (void *)&StretchHook;
                VirtualProtect(&vt[34], 4, old, &old);
                if (vt[94] != (void *)&VsHook && VirtualProtect(&vt[94], 4, PAGE_EXECUTE_READWRITE, &old)) { g_setvs = (VsFn)vt[94]; vt[94] = (void *)&VsHook; VirtualProtect(&vt[94], 4, old, &old); }
                if (vt[82] != (void *)&DipHook && VirtualProtect(&vt[82], 4, PAGE_EXECUTE_READWRITE, &old)) { g_dip = (DipFn)vt[82]; vt[82] = (void *)&DipHook; VirtualProtect(&vt[82], 4, old, &old); }
                if (vt[109] != (void *)&PsHook && VirtualProtect(&vt[109], 4, PAGE_EXECUTE_READWRITE, &old)) { g_setps = (PsFn)vt[109]; vt[109] = (void *)&PsHook; VirtualProtect(&vt[109], 4, old, &old); }
                Log("installed (device %p); Ctrl+F9 on/off, Ctrl+PgUp/PgDn strength, Ctrl+F10 debug", dev);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
        if (g_on && tick % 5 == 0) Log("5s: resolve calls %ld, shadow passes %ld, area %.24s", InterlockedExchange(&g_calls, 0), InterlockedExchange(&g_passes, 0), (const char *)0xe7f0c0);
    }
}

BOOL APIENTRY DllMain(HMODULE self, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        GetModuleFileNameA(self, g_log, MAX_PATH);
        char *dot = strrchr(g_log, '.'); if (dot) strcpy(dot, ".log");
        CloseHandle(CreateThread(nullptr, 0, Install, nullptr, 0, nullptr));
    }
    return TRUE;
}
