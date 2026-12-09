// TruShadowHD 0.16 - uniform brute force: every real-time shadow slot at Scale x stock (ini: 1, 2 or 4).
// Stock layout, light selection and budget are kept; there is no per-band, per-light or per-area choosing.
// 1) atlas immediates scaled; 2) the stock packer runs, then its rects are scaled; 3) shadow pixel shaders
// (those declaring s14) get their hard-coded atlas constants rescaled and a 16-sample filter.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <vector>

namespace {
const DWORD kAtlasW = 0x0050458b, kAtlasH = 0x00504590, kPacker = 0x00504800;
char g_log[MAX_PATH];
unsigned g_scale = 4;
int g_soften = 1;
volatile LONG g_shaders = 0, g_patched = 0, g_wide = 0, g_packs = 0;

void Log(const char *s, long a = 0, long b = 0) {
    FILE *f = fopen(g_log, "a");
    if (!f) return;
    fprintf(f, s, a, b);
    fputc('\n', f);
    fclose(f);
}

bool Write(void *a, const void *src, size_t n) {
    DWORD old;
    if (!VirtualProtect(a, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(a, src, n);
    VirtualProtect(a, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), a, n);
    return true;
}

// Scale for atlas dimensions, 1/Scale for texel offsets, 1 otherwise.
float Factor(float v) {
    const float a = fabsf(v), s = static_cast<float>(g_scale);
    if (a == 4096.0f || a == 3072.0f) return s;
    const float t[] = {1.f / 8192, 1.f / 6144, 1.f / 4096, 1.f / 3072, 3.f / 8192, 2.f / 4096};
    for (float x : t)
        if (fabsf(a - x) < 2e-7f) return 1.0f / s;
    return 1.0f;
}

// Returns a patched copy of a shadow pixel shader, or nullptr if it does not sample the shadow atlas.
DWORD *Patch(const DWORD *code) {
    if ((code[0] >> 16) != 0xffff) return nullptr;
    size_t i = 1;
    bool s14 = false;
    while (code[i] != 0x0000ffff) {
        DWORD t = code[i], op = t & 0xffff;
        if (op == 0xfffe) { i += 1 + ((t >> 16) & 0x7fff); continue; }
        if (op == 0x1f && (code[i + 2] & 0x7ff) == 14) s14 = true;
        i += 1 + ((t >> 24) & 15);
    }
    if (!s14) return nullptr;
    const size_t n = i + 1;
    DWORD *copy = static_cast<DWORD *>(malloc(n * 4));
    if (!copy) return nullptr;
    memcpy(copy, code, n * 4);
    for (i = 1; copy[i] != 0x0000ffff;) {
        DWORD t = copy[i], op = t & 0xffff;
        if (op == 0xfffe) { i += 1 + ((t >> 16) & 0x7fff); continue; }
        if (op == 0x51) {
            for (int k = 0; k < 4; ++k) {
                float v;
                memcpy(&v, &copy[i + 2 + k], 4);
                v *= Factor(v);
                memcpy(&copy[i + 2 + k], &v, 4);
            }
        }
        i += 1 + ((t >> 24) & 15);
    }
    return copy;
}

// Runs each stock 4-sample block four times, one texel diagonally apart, and averages (16 samples).
// A block that does not match the expected shape is left as it is. Same matcher as 0.15.
DWORD *Widen(DWORD *code) {
    const float aw = 4096.0f * g_scale, ah = 3072.0f * g_scale;
    size_t end = 1;
    unsigned maxTemp = 0;
    bool usedC[224] = {};
    int atlas = -1;
    while (code[end] != 0x0000ffff) {
        DWORD t = code[end], op = t & 0xffff;
        if (op == 0xfffe) { end += 1 + ((t >> 16) & 0x7fff); continue; }
        size_t len = (t >> 24) & 15;
        if (op == 0x51) {
            if ((code[end + 1] & 0x7ff) < 224) usedC[code[end + 1] & 0x7ff] = true;
            float x, y;
            memcpy(&x, &code[end + 2], 4);
            memcpy(&y, &code[end + 3], 4);
            if (x == aw && y == ah) atlas = code[end + 1] & 0x7ff;
        }
        if (op != 0x51 && op != 0x30 && op != 0x2f && op != 0x1f)
            for (size_t k = 1; k <= len; ++k) {
                DWORD p = code[end + k];
                unsigned type = ((p >> 28) & 7) | ((p >> 8) & 0x18), num = p & 0x7ff;
                if (type == 0 && num > maxTemp) maxTemp = num;
                if (type == 2 && num < 224) usedC[num] = true;
            }
        end += 1 + len;
    }
    DWORD K[5];
    int nk = 0;
    for (int c = 223; c >= 0 && nk < 5; --c)
        if (!usedC[c]) K[nk++] = c;
    if (maxTemp > 29 || nk < 5) return code;
    const DWORD save = maxTemp + 1, acc = maxTemp + 2;
    std::vector<DWORD> out;
    out.push_back(code[0]);
    for (int k = 0; k < 5; ++k) {
        float v[4] = {(k & 1 ? 1.f : -1.f) / aw, (k & 2 ? 1.f : -1.f) / ah, 0, 0};
        if (k == 4) v[0] = v[1] = v[2] = v[3] = 0.25f;
        out.push_back(0x05000051);
        out.push_back(0xa00f0000 | K[k]);
        DWORD d[4];
        memcpy(d, v, 16);
        out.insert(out.end(), d, d + 4);
    }
    int found = 0;
    for (size_t i = 1; i < end;) {
        DWORD t = code[i], op = t & 0xffff;
        size_t len = op == 0xfffe ? ((t >> 16) & 0x7fff) : ((t >> 24) & 15);
        const bool manual = atlas >= 0 && op == 5 && len == 3 && (code[i + 2] & 0xf0ff1800) == 0x80440000 &&
                            code[i + 3] == (0xa0440000u | atlas);
        const bool hw = op == 2 && len == 3 && i + 7 < end && (code[i + 4] & 0xffff) == 0x5f &&
                        (code[i + 7] & 0x7ff) == 14 && (code[i + 6] & 0x7ff) == (code[i + 1] & 0x7ff) &&
                        (code[i + 2] & 0x70001800) == 0 && (code[i + 3] & 0x70001800) == 0x20000000;
        if (manual || hw) {
            const DWORD uv = code[i + 2] & 0x7ff;
            int taps = 0, dots = 0;
            bool uvWritten = false;
            size_t j = i, stop = 0, last = 0;
            while (j < end) {
                DWORD u = code[j], o = u & 0xffff;
                if (o == 0xfffe || (o >= 0x19 && o <= 0x2d)) break;
                size_t l = (u >> 24) & 15;
                if ((code[j + 1] & 0x70001fff) == uv) uvWritten = true;
                if (o == (hw ? 0x5fu : 0x42u) && (code[j + 3] & 0x7ff) == 14) ++taps;
                if (taps == 4 && o == (hw ? 2u : 9u) && (hw ? (code[j + 1] & 0x7ff) != uv : ++dots == 2)) {
                    last = j;
                    stop = j + 1 + l;
                    break;
                }
                j += 1 + l;
            }
            if (stop) {
                const DWORD dst = code[last + 1];
                auto op2 = [&](DWORD o, DWORD d, DWORD a) { out.insert(out.end(), {o, d, a}); };
                auto op3 = [&](DWORD o, DWORD d, DWORD a, DWORD b) { out.insert(out.end(), {o, d, a, b}); };
                op2(0x02000001, 0x800f0000 | save, 0x80e40000 | uv);
                for (int k = 0; k < 4; ++k) {
                    op3(0x03000002, 0x800f0000 | uv, 0x80e40000 | save, 0xa0e40000 | K[k]);
                    out.insert(out.end(), code + i, code + stop);
                    const DWORD res = 0x80e40000 | (dst & 0x7ff);
                    if (k == 0) op2(0x02000001, 0x800f0000 | acc, res);
                    else op3(0x03000002, 0x800f0000 | acc, 0x80e40000 | acc, res);
                }
                op3(0x03000005, dst, 0x80e40000 | acc, 0xa0e40000 | K[4]);
                if (!uvWritten) op2(0x02000001, 0x800f0000 | uv, 0x80e40000 | save);
                ++found;
                i = stop;
                continue;
            }
        }
        out.insert(out.end(), code + i, code + i + 1 + len);
        i += 1 + len;
    }
    if (!found) return code;
    out.push_back(0x0000ffff);
    DWORD *n = static_cast<DWORD *>(malloc(out.size() * 4));
    if (!n) return code;
    memcpy(n, out.data(), out.size() * 4);
    free(code);
    InterlockedIncrement(&g_wide);
    return n;
}

typedef HRESULT(__stdcall *CreatePS_t)(void *, const DWORD *, void **);
typedef HRESULT(__stdcall *CreateDev_t)(void *, UINT, UINT, HWND, DWORD, void *, void **);
typedef void *(__stdcall *Create9_t)(UINT);
CreatePS_t g_createPS;

HRESULT __stdcall HookPS(void *dev, const DWORD *code, void **out) {
    InterlockedIncrement(&g_shaders);
    DWORD *p = code ? Patch(code) : nullptr;
    if (p && g_soften) p = Widen(p);
    HRESULT hr = g_createPS(dev, p ? p : code, out);
    if (p) {
        LONG c = InterlockedIncrement(&g_patched);
        if (FAILED(hr)) Log("ERROR: patched shader rejected %08lx", hr);
        if (c == 1 || c % 50 == 0) Log("shadow shaders rescaled: %ld (wider filter %ld)", c, g_wide);
        free(p);
    }
    return hr;
}

typedef void(__fastcall *Pack_t)(DWORD, DWORD, DWORD *, DWORD *);
Pack_t g_pack;

// ---- diagnostic ------------------------------------------------------------------------------------------------
DWORD g_lights[32];
int g_types[32], g_sizes[32];
volatile LONG g_asked = 0;
typedef unsigned(__fastcall *Size_t)(DWORD);

unsigned __fastcall HookSize(DWORD inst) {
    const unsigned r = reinterpret_cast<Size_t>(0x0050b5f0)(inst);
    const DWORD light = inst ? *reinterpret_cast<DWORD *>(inst) : 0;
    const LONG k = InterlockedIncrement(&g_asked) - 1;
    if (k < 32) {
        g_lights[k] = light;
        g_types[k] = light ? *reinterpret_cast<BYTE *>(light + 0xc0) : -1;
        g_sizes[k] = static_cast<int>(r);
    }
    return r;
}

// F8 shrinks all slots of one light at a time (low beep = normal). F7 logs what is there.
void Diag(DWORD self, unsigned n) {
    static int probe = 0;
    static bool held8 = false, held7 = false;
    const LONG asked = InterlockedExchange(&g_asked, 0);
    const int lights = asked < 32 ? static_cast<int>(asked) : 32;
    const bool k8 = (GetAsyncKeyState(VK_F8) & 0x8000) != 0, k7 = (GetAsyncKeyState(VK_F7) & 0x8000) != 0;
    bool report = k7 && !held7;
    if (k8 && !held8) {
        probe = (probe + 1) % (lights + 1);
        report = true;
        Beep(probe ? 800 : 400, 120);
    }
    held8 = k8;
    held7 = k7;
    unsigned first = 0;
    char area[40] = {};
    const char *src = reinterpret_cast<const char *>(0x00e7f0c0);
    for (int i = 0; i < 39 && src[i] > 32 && src[i] < 127; ++i) area[i] = src[i];
    FILE *f = report ? fopen(g_log, "a") : nullptr;
    if (f) fprintf(f, "area %s: %d lights, %u slots, testing light %d\n", area, lights, n, probe);
    for (int k = 0; k < lights; ++k) {
        const unsigned count = g_types[k] == 2 ? 4 : 1;
        for (unsigned i = first; i < first + count && i < n && i < 16; ++i) {
            DWORD *size = reinterpret_cast<DWORD *>(self + 0x100 + i * 4);
            if (f) fprintf(f, "  light %d type %d asked %d: slot %u size %lu\n", k + 1, g_types[k], g_sizes[k], i, *size);
            if (probe == k + 1) *size = 128;
        }
        first += count;
    }
    if (f) fclose(f);
}

void __fastcall HookPack(DWORD self, DWORD edx, DWORD *outW, DWORD *outH) {
    g_pack(self, edx, outW, outH);
    if (!outW || !outH || *outW != 4096 || *outH != 3072) return;
    const unsigned n = *reinterpret_cast<DWORD *>(self + 0x140);
    for (unsigned i = 0; i < n && i < 16; ++i) {
        const unsigned idx = *reinterpret_cast<DWORD *>(self + 0x40 + i * 4) & 0xffff;
        if (idx >= 16) continue;
        *reinterpret_cast<DWORD *>(self + 0x80 + idx * 8) *= g_scale;
        *reinterpret_cast<DWORD *>(self + 0x84 + idx * 8) *= g_scale;
        *reinterpret_cast<DWORD *>(self + 0x100 + idx * 4) *= g_scale;
    }
    *outW = 4096 * g_scale;
    *outH = 3072 * g_scale;
    Diag(self, n);
    if (InterlockedIncrement(&g_packs) == 1) Log("first atlas packed at %ldx (%ld slots)", g_scale, n);
}

// Inline-hooks d3d9's CreatePixelShader, found through a throwaway device.
DWORD WINAPI HookThread(LPVOID) {
    HMODULE m = LoadLibraryA("d3d9.dll");
    Create9_t create9 = m ? reinterpret_cast<Create9_t>(GetProcAddress(m, "Direct3DCreate9")) : nullptr;
    void *d3d = create9 ? create9(32) : nullptr;
    HWND w = CreateWindowA("STATIC", "", WS_POPUP, 0, 0, 8, 8, nullptr, nullptr, nullptr, nullptr);
    DWORD pp[14] = {8, 8, 0, 1, 0, 0, 1, reinterpret_cast<DWORD>(w), 1};
    void *dev = nullptr;
    if (d3d) {
        auto make = reinterpret_cast<CreateDev_t>((*static_cast<void ***>(d3d))[16]);
        make(d3d, 0, 1, w, 0x40 | 0x2, pp, &dev);
    }
    if (!dev) {
        Log("ERROR: no probe device - shaders NOT rescaled, remove the plugin");
        return 0;
    }
    BYTE *fn = static_cast<BYTE *>((*static_cast<void ***>(dev))[106]);
    const BYTE hot[5] = {0x8b, 0xff, 0x55, 0x8b, 0xec};
    const int len = !memcmp(fn, hot, 5) ? 5 : (fn[0] == 0x6a && fn[2] == 0xb8) ? 7 : 0;
    BYTE *tr = static_cast<BYTE *>(VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (tr && len) {
        memcpy(tr, fn, len);
        tr[len] = 0xe9;
        DWORD rel = reinterpret_cast<DWORD>(fn + len) - reinterpret_cast<DWORD>(tr + len + 5);
        memcpy(tr + len + 1, &rel, 4);
        g_createPS = reinterpret_cast<CreatePS_t>(tr);
        BYTE jmp[5] = {0xe9};
        rel = reinterpret_cast<DWORD>(&HookPS) - reinterpret_cast<DWORD>(fn + 5);
        memcpy(jmp + 1, &rel, 4);
        Log(Write(fn, jmp, 5) ? "CreatePixelShader hooked" : "ERROR: hook write failed - remove the plugin");
    } else {
        Log("ERROR: unexpected CreatePixelShader prologue - remove the plugin");
    }
    typedef ULONG(__stdcall *Rel_t)(void *);
    reinterpret_cast<Rel_t>((*static_cast<void ***>(dev))[2])(dev);
    reinterpret_cast<Rel_t>((*static_cast<void ***>(d3d))[2])(d3d);
    DestroyWindow(w);
    return 0;
}

void Install(HMODULE self) {
    GetModuleFileNameA(self, g_log, MAX_PATH);
    char *dot = strrchr(g_log, '.');
    if (!dot || strlen(dot) < 4) return;
    memcpy(dot, ".ini", 5);
    g_scale = GetPrivateProfileIntA("ShadowHD", "Scale", 4, g_log);
    g_soften = GetPrivateProfileIntA("ShadowHD", "Soften", 1, g_log);
    memcpy(dot, ".log", 5);
    if (g_scale == 1) {
        Log("Scale=1: stock shadows, nothing patched");
        return;
    }
    if (g_scale != 2) g_scale = 4;
    const BYTE w0[] = {0xbb, 0, 0x10, 0, 0}, h0[] = {0xbd, 0, 0x0c, 0, 0}, p0[] = {0x81, 0xec, 0x0c, 0x08, 0, 0};
    if (memcmp(reinterpret_cast<void *>(kAtlasW), w0, 5) || memcmp(reinterpret_cast<void *>(kAtlasH), h0, 5) ||
        memcmp(reinterpret_cast<void *>(kPacker), p0, 6)) {
        Log("refused: unknown exe or another plugin already patched the atlas");
        return;
    }
    BYTE *tr = static_cast<BYTE *>(VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!tr) {
        Log("refused: no memory");
        return;
    }
    memcpy(tr, p0, 6);
    tr[6] = 0xe9;
    DWORD rel = (kPacker + 6) - reinterpret_cast<DWORD>(tr + 11);
    memcpy(tr + 7, &rel, 4);
    g_pack = reinterpret_cast<Pack_t>(tr);
    BYTE jmp[5] = {0xe9};
    rel = reinterpret_cast<DWORD>(&HookPack) - (kPacker + 5);
    memcpy(jmp + 1, &rel, 4);
    const DWORD w = 4096 * g_scale, h = 3072 * g_scale;
    Write(reinterpret_cast<void *>(kAtlasW + 1), &w, 4);
    Write(reinterpret_cast<void *>(kAtlasH + 1), &h, 4);
    Write(reinterpret_cast<void *>(kPacker), jmp, 5);
    const BYTE call0[] = {0xe8, 0xaf, 0x66, 0, 0};
    if (!memcmp(reinterpret_cast<void *>(0x00504f3c), call0, 5)) {
        BYTE call[5] = {0xe8};
        const DWORD r2 = reinterpret_cast<DWORD>(&HookSize) - (0x00504f3c + 5);
        memcpy(call + 1, &r2, 4);
        Write(reinterpret_cast<void *>(0x00504f3c), call, 5);
        Log("diagnostic keys F7/F8 on");
    }
    Log("TruShadowHD 0.16d installed: atlas %ldx%ld", w, h);
    CreateThread(nullptr, 0, HookThread, nullptr, 0, nullptr);
}
}  // namespace

BOOL APIENTRY DllMain(HMODULE self, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) Install(self);
    return TRUE;
}
