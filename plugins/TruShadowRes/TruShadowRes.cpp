// TruShadowRes.asi 0.3 - D-7 TEST: sharper real-time shadows (sun cascades) on PC, without touching filters or shaders.
//
// Findings (tru-pc docs/SHADOW_TRACK.md): every real-time shadow is a slice of one shadow atlas.
//   * atlas created in 0x504400: 4096 x 3072 when shadows are on (mov ebx,0x1000 / mov ebp,0xc00);
//   * per frame RenderShadowMaps 0x5050c0 resets the pixel budget to 0xc00000 (0x505129) and asks the slice
//     allocator 0x504f30 for each shadow light: size = min(0x50b5f0(instance), 2048), slices = light+0xf4
//     (the sun has 4 cascades), refused when the budget / 16 slices / "more than 2 lights at 2048" (0x504f87) fail;
//   * the packer 0x504800 places the slices with a FIXED free-block list for 4096 x 3072 (one 2048 block, four 1024
//     blocks) and quad-splits them.
// The sun's base size is 1024, so its four cascades are 1024 each: above water Lara's / the boat's shadows are blocky.
//
// Parts (TruShadowRes.ini [ShadowRes], each byte-checked first; on any mismatch that part stays off):
//   BigAtlas=1  atlas 8192 x 4096, budget 0x2000000, own packer (same quad-split method, free list covering the whole
//               atlas), the "max 2 lights at 2048" limit raised to 16.
//   SunSize=2048 (needs BigAtlas) the sun's (light type 2) slice size; 0 = stock.
//   (0.2 tests: a bigger atlas doubles shadows - the filter's sample spacing is in the shaders - so BigAtlas and
//    SunSize default to 0 since 0.3.)
//   Split0 / Split1 / Split2 (0.3): sun cascade split fractions. The device keeps four fractions at +0xfac4..+0xfad0
//               (defaults 1/64, 1/16, 1/4, 1; setter 0x508350, device vtable slot 0x84934c), multiplied per view by the
//               shadow distance (0x513be0 -> view +0x444..+0x454). At 0x50826b the scene code loads their address
//               (lea eax,[ebx+0xfac4]) for that call; the plugin passes a copy instead: a value > 0 replaces that
//               fraction, 0 keeps the game's. The game's own values are never written. Same atlas, same shaders.
// Removing the .asi undoes everything (in-memory patches only).

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

namespace {

const DWORD kAtlasW = 0x0050458b;      // bb 00100000  mov ebx,0x1000
const DWORD kAtlasH = 0x00504590;      // bd 000c0000  mov ebp,0xc00
const DWORD kBudget = 0x00505129;      // c7 85 44010000 0000c000  mov [ebp+0x144],0xc00000
const DWORD kBigCount = 0x00504f87;    // 83 be 4c010000 02  cmp [esi+0x14c],2
const DWORD kPacker = 0x00504800;      // 81 ec 0c080000  sub esp,0x80c
const DWORD kSizeCall = 0x00504f3c;    // e8 af660000  call 0x50b5f0
const DWORD kSizeFn = 0x0050b5f0;
const DWORD kLightVt = 0x00849594;     // PCRenderLight vtable

const DWORD kNewW = 0x2000, kNewH = 0x1000;
const DWORD kSplitLea = 0x0050826b;    // 8d 83 c4fa0000  lea eax,[ebx+0xfac4]
float g_split[3] = {0, 0, 0};
float g_splitBuf[4];
volatile LONG g_splitCalls = 0;

int g_enabled = 1, g_bigAtlas = 0, g_sunSize = 0, g_logLevel = 1;
bool g_bigOn = false;
char g_logPath[MAX_PATH];
volatile LONG g_packs = 0, g_packFail = 0, g_sunHits = 0;

void Log(int level, const char *fmt, ...) {
    if (level > g_logLevel || !g_logPath[0]) return;
    char line[512];
    SYSTEMTIME t;
    GetLocalTime(&t);
    int n = _snprintf_s(line, sizeof(line), _TRUNCATE, "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond,
                        t.wMilliseconds);
    va_list ap;
    va_start(ap, fmt);
    if (n > 0) _vsnprintf_s(line + n, sizeof(line) - n, _TRUNCATE, fmt, ap);
    va_end(ap);
    FILE *f = nullptr;
    if (fopen_s(&f, g_logPath, "a") == 0 && f) {
        fputs(line, f);
        fputs("\n", f);
        fclose(f);
    }
}

bool BytesAt(DWORD a, const char *hex) {
    const BYTE *p = reinterpret_cast<const BYTE *>(a);
    size_t n = strlen(hex) / 2;
    __try {
        for (size_t i = 0; i < n; ++i) {
            char b[3] = {hex[2 * i], hex[2 * i + 1], 0};
            if (p[i] != static_cast<BYTE>(strtoul(b, nullptr, 16))) return false;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Write(DWORD a, const void *src, size_t n) {
    DWORD old;
    if (!VirtualProtect(reinterpret_cast<void *>(a), n, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(reinterpret_cast<void *>(a), src, n);
    VirtualProtect(reinterpret_cast<void *>(a), n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void *>(a), n);
    return true;
}

bool WriteRel(DWORD site, BYTE op, const void *target) {   // e8 / e9 rel32
    BYTE b[5];
    b[0] = op;
    DWORD rel = reinterpret_cast<DWORD>(target) - (site + 5);
    memcpy(b + 1, &rel, 4);
    return Write(site, b, 5);
}

// ---- size chooser: stock 0x50b5f0 (fastcall, ecx = light instance), sun overridden -------------------------------
typedef unsigned (__fastcall *SizeFn)(DWORD inst);

unsigned __fastcall SizeHook(DWORD inst) {
    unsigned r = reinterpret_cast<SizeFn>(kSizeFn)(inst);
    __try {
        DWORD L = *reinterpret_cast<DWORD *>(inst);
        if (L && *reinterpret_cast<DWORD *>(L) == kLightVt && *reinterpret_cast<BYTE *>(L + 0xc0) == 2 &&
            g_sunSize > 0) {
            InterlockedIncrement(&g_sunHits);
            r = static_cast<unsigned>(g_sunSize);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return r;
}

// ---- packer: replaces 0x504800 (thiscall: ecx = allocator state, 2 stack args, ret 8) -----------------------------
// state +0x40.. slices (size << 16 | index), +0x140 count; writes +0x80 + i*8 = x, +0x84 + i*8 = y, +0x100 + i*4 = size.
struct Block { unsigned x, y, s; };

void __fastcall PackerHook(DWORD self, DWORD /*edx*/, DWORD *outW, DWORD *outH) {
    InterlockedIncrement(&g_packs);
    DWORD *sl = reinterpret_cast<DWORD *>(self + 0x40);
    unsigned n = *reinterpret_cast<DWORD *>(self + 0x140);
    if (n > 16) n = 16;
    DWORD order[16];
    for (unsigned i = 0; i < n; ++i) order[i] = sl[i];
    // Same order as the stock qsort (comparator 0x504270: *b - *a = descending by the full value size << 16 | index),
    // so a light's slices are placed highest index first, exactly like the game does.
    for (unsigned i = 1; i < n; ++i)
        for (unsigned j = i; j > 0 && order[j] > order[j - 1]; --j) {
            DWORD t = order[j]; order[j] = order[j - 1]; order[j - 1] = t;
        }
    // 0.2: free list = two 4096 blocks (left / right half). The stock list starts with a 2048 block, so the sun's four
    // 1024 cascades always form a 2x2 grid; with 2048 cascades the same grid needs a 4096 block (0.1 placed them in a
    // row and only the cascade that matched the expected grid position rendered correctly).
    Block st[128];
    int top = 0;
    st[top++] = {0x1000u, 0u, 0x1000u};   // popped second
    st[top++] = {0u, 0u, 0x1000u};        // popped first
    for (unsigned i = 0; i < n; ++i) {
        unsigned size = order[i] >> 16, idx = order[i] & 0xffff;
        if (idx >= 16 || size == 0) continue;
        if (top == 0 || st[top - 1].s < size) {   // cannot happen with power-of-two sizes and the budget; be safe
            InterlockedIncrement(&g_packFail);
            *reinterpret_cast<DWORD *>(self + 0x100 + idx * 4) = 0;
            *reinterpret_cast<DWORD *>(self + 0x80 + idx * 8) = 0;
            *reinterpret_cast<DWORD *>(self + 0x84 + idx * 8) = 0;
            continue;
        }
        Block b = st[--top];
        while (b.s > size && top + 3 <= 128) {   // quad split, keep the top-left quarter
            unsigned h = b.s >> 1;
            st[top++] = {b.x + h, b.y + h, h};
            st[top++] = {b.x, b.y + h, h};
            st[top++] = {b.x + h, b.y, h};
            b.s = h;
        }
        *reinterpret_cast<DWORD *>(self + 0x100 + idx * 4) = size;
        *reinterpret_cast<DWORD *>(self + 0x80 + idx * 8) = b.x;
        *reinterpret_cast<DWORD *>(self + 0x84 + idx * 8) = b.y;
    }
    if (outW) *outW = kNewW;
    if (outH) *outH = kNewH;
}

// ---- cascade split fractions (0.3) ---------------------------------------------------------------------------
float *__stdcall SplitCopy(DWORD dev) {
    InterlockedIncrement(&g_splitCalls);
    const float *src = reinterpret_cast<const float *>(dev + 0xfac4);
    float prev = 0.0f;
    for (int i = 0; i < 4; ++i) {
        float v = src[i];
        if (i < 3 && g_split[i] > 0.0f) v = g_split[i];
        if (v < prev) v = prev;                 // keep them ascending, like the game's setter
        if (v > 1.0f) v = 1.0f;
        g_splitBuf[i] = v;
        prev = v;
    }
    return g_splitBuf;
}

__declspec(naked) void SplitStub() {   // replaces lea eax,[ebx+0xfac4]: eax = copy, all other registers kept
    __asm {
        push ecx
        push edx
        push ebx
        call SplitCopy
        pop edx
        pop ecx
        ret
    }
}

float IniFloat(const char *ini, const char *key) {
    char b[32];
    GetPrivateProfileStringA("ShadowRes", key, "0", b, sizeof(b), ini);
    return static_cast<float>(atof(b));
}

void Install() {
    char ini[MAX_PATH];
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCSTR>(&Install), &self);
    GetModuleFileNameA(self, ini, MAX_PATH);
    char *dot = strrchr(ini, '.');
    if (!dot) return;
    strcpy_s(g_logPath, ini);
    strcpy_s(g_logPath + (dot - ini), MAX_PATH - (dot - ini), ".log");
    strcpy_s(dot, MAX_PATH - (dot - ini), ".ini");
    g_enabled = GetPrivateProfileIntA("ShadowRes", "Enabled", 1, ini);
    g_bigAtlas = GetPrivateProfileIntA("ShadowRes", "BigAtlas", 0, ini);
    g_sunSize = GetPrivateProfileIntA("ShadowRes", "SunSize", 0, ini);
    g_split[0] = IniFloat(ini, "Split0");
    g_split[1] = IniFloat(ini, "Split1");
    g_split[2] = IniFloat(ini, "Split2");
    g_logLevel = GetPrivateProfileIntA("ShadowRes", "LogLevel", 1, ini);
    if (g_sunSize != 0 && g_sunSize != 512 && g_sunSize != 1024 && g_sunSize != 2048) g_sunSize = 0;
    Log(0, "TruShadowRes 0.3 (D-7 test): Enabled %d BigAtlas %d SunSize %d Split0 %.5f Split1 %.5f Split2 %.5f",
        g_enabled, g_bigAtlas, g_sunSize, g_split[0], g_split[1], g_split[2]);
    if (!g_enabled) return;

    if (g_bigAtlas) {
        bool ok = BytesAt(kAtlasW, "bb00100000") && BytesAt(kAtlasH, "bd000c0000") &&
                  BytesAt(kBudget, "c785440100000000c000") && BytesAt(kBigCount, "83be4c01000002") &&
                  BytesAt(kPacker, "81ec0c080000");
        if (!ok) {
            Log(0, "BigAtlas refused: bytes differ (unknown exe)");
        } else {
            BYTE w[5] = {0xbb, 0, 0, 0, 0}, h[5] = {0xbd, 0, 0, 0, 0};
            memcpy(w + 1, &kNewW, 4);
            memcpy(h + 1, &kNewH, 4);
            DWORD budget = kNewW * kNewH;
            BYTE c16 = 0x10;
            ok = Write(kAtlasW, w, 5) && Write(kAtlasH, h, 5) && Write(kBudget + 6, &budget, 4) &&
                 Write(kBigCount + 6, &c16, 1) && WriteRel(kPacker, 0xe9, reinterpret_cast<void *>(&PackerHook));
            g_bigOn = ok;
            Log(0, ok ? "BigAtlas on: atlas %lux%lu, budget 0x%lx, own packer, max 16 lights at 2048"
                      : "BigAtlas: write failed", kNewW, kNewH, budget);
        }
    }
    if (g_sunSize) {
        if (!g_bigOn && g_sunSize > 1024) {
            Log(0, "SunSize %d needs BigAtlas (4 cascades do not fit the stock atlas) - off", g_sunSize);
        } else if (!BytesAt(kSizeCall, "e8af660000")) {
            Log(0, "SunSize refused: bytes differ at 0x504f3c");
        } else if (WriteRel(kSizeCall, 0xe8, reinterpret_cast<void *>(&SizeHook))) {
            Log(0, "SunSize on: sun cascades %d", g_sunSize);
        }
    }
}

void InstallSplits() {
    if (g_split[0] <= 0.0f && g_split[1] <= 0.0f && g_split[2] <= 0.0f) return;
    if (!BytesAt(kSplitLea, "8d83c4fa0000")) {
        Log(0, "Splits refused: bytes differ at 0x50826b");
        return;
    }
    BYTE b[6];
    b[0] = 0xe8;
    DWORD rel = reinterpret_cast<DWORD>(&SplitStub) - (kSplitLea + 5);
    memcpy(b + 1, &rel, 4);
    b[5] = 0x90;
    Log(0, Write(kSplitLea, b, 6) ? "Splits on: cascade fractions overridden where > 0" : "Splits: write failed");
}

DWORD WINAPI Reporter(LPVOID) {
    LONG lastP = -1;
    for (;;) {
        Sleep(10000);
        LONG p = g_packs;
        if (p != lastP || g_splitCalls) Log(1, "packs %ld, pack failures %ld, sun size overrides %ld, split calls %ld, used %.5f %.5f %.5f %.5f",
                                          p, g_packFail, g_sunHits, g_splitCalls, g_splitBuf[0], g_splitBuf[1], g_splitBuf[2], g_splitBuf[3]);
        lastP = p;
    }
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        Install();
        if (g_enabled) InstallSplits();
        if (g_enabled && g_logLevel >= 1) CreateThread(nullptr, 0, Reporter, nullptr, 0, nullptr);
    }
    return TRUE;
}
