// TruFlashShadow.asi 0.7 (profiles: ini Profile label; exclusion stub installed on its own; 0.6g StaticAllCast=2: only opaque non-casting batches forced; 0.6f FlashFirst: flashlight first in the shadow / light lists) - based on 0.6b - Lara's flashlight casts its shadow on PC (GOG tru.exe). Gates 1-4 below; gate 5 (AllZones, 0.6): the je at 0x6b17f6 in the mode picker 0x6b17c0 -> jmp, so the flashlight keeps its shadow-casting spot (mode 1) in "bright" zones too (flag [0xed00aa]; stock and Xbox use the point-only mode 2 there).
//
// Findings (tru-pc docs/PLAYTEST_LOG.md T20-T27): the PC flashlight (g_personal_light, DTP 3404) already creates the
// chest spot light from light record DTP 3407 (kind 1 = spot, shadow byte 1), exactly like the Xbox. Two run-time
// gates stop its shadow:
//   (1) right after creation its PCRenderLight cast bit (+0xc5 bit 2) is cleared;
//   (2) its per-frame light instance is never marked "visible this frame" (+0x65, set by 0x50b230).
// The frame function calls RenderShadowMaps 0x5050c0 (thiscall, ecx = scene, 1 stack arg) at 0x509756. This plugin
// redirects that one call: before the shadow pass it walks the frame's light-instance list (scene+0x20, count
// scene+0x1020) and, for instances whose light resource holds the flashlight record (fingerprint of DTP 3407 at
// res+0x42c), sets the cast bit and the visible flag. Nothing else is changed. Every address and byte is checked
// first; on any mismatch nothing is patched. Options: TruFlashShadow.ini [FlashShadow] Enabled, ForceVisible, LogLevel.
// Removing the .asi undoes everything (in-memory patch only).

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#include <math.h>

namespace {

const char kVersion[] = "0.7.6 StockUnits";
const DWORD kCallSite = 0x00509756;                 // call 0x5050c0 (RenderShadowMaps) in the frame function
const BYTE kCallBytes[] = {0xe8, 0x65, 0xb9, 0xff, 0xff};
const DWORD kRenderShadowMaps = 0x005050c0;
const DWORD kLightVt = 0x00849594;                  // PCRenderLight vtable
const DWORD kResVt = 0x008494ec;                    // PCLightResource vtable
// first 0x40 bytes of the flashlight light record (PC g_personal_light DTP 3407) = res+0x42c
const BYTE kFlashRecord[0x40] = {
    0x01, 0x00, 0x00, 0x00, 0x00, 0x40, 0x9c, 0x45, 0x00, 0x00, 0x00, 0x40, 0x2e, 0xe7, 0x82, 0x3f,
    0x2a, 0x74, 0xe6, 0x3f, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x80, 0x3f,
    0x39, 0xe1, 0x7f, 0x3f, 0xed, 0xc5, 0x7f, 0x3f, 0x06, 0xae, 0x7f, 0x3f, 0x70, 0x99, 0x7f, 0x3f,
    0x14, 0x88, 0x7f, 0x3f, 0xdc, 0x79, 0x7f, 0x3f, 0xb2, 0x6e, 0x7f, 0x3f, 0x82, 0x66, 0x7f, 0x3f};

// 0.2: the game passes the renderer two light lists per draw set: all lights and the shadow-casting lights
// (device SetLights 0x5076a0 -> scene 0x505530(list, count, shadowList, shadowCount, x) at 0x5076c2). The flashlight
// is never in the shadow list, so 0x504ee0 never registers it for the shadow pass (+0x65 stays 0, T29).
const DWORD kSetLightsCall = 0x005076c2;            // call 0x505530
const BYTE kSetLightsBytes[] = {0xe8, 0x69, 0xde, 0xff, 0xff};
const DWORD kSceneSetLights = 0x00505530;
DWORD g_shadowCopy[256];

// 0.3 diagnostics: static level geometry registers as caster through 0x504ee0(batch, x) for every light in the
// current shadow list (scene +0x1240 count / +0x1248 array); entry `mov eax,[ecx+1240h]` (6 bytes) is redirected.
const DWORD kStaticReg = 0x00504ee0;
const BYTE kStaticRegBytes[] = {0x8b, 0x81, 0x40, 0x12, 0x00, 0x00};
const DWORD kStaticRegCont = 0x00504ee6;
volatile LONG g_statCalls = 0, g_statWithFlash = 0, g_setCalls = 0, g_setWithFlash = 0, g_setForced = 0;
volatile DWORD g_flashLight = 0;          // last flashlight light seen (shadow-pass frame list)

// 0.4: static batches are registered as casters in 0x50f7c0 only when their flags have bit 2 (je at the three
// sites below). With StaticAllCast the three je are removed and the 0x504ee0 stub decides per call: flagged
// batches -> stock registration (all shadow lights); unflagged -> registered for the flashlight only.
const DWORD kJeA = 0x0050fc32, kJeB = 0x0050fd10, kJeC = 0x0050fe2f;   // 74 12 / 74 2d / 74 1a
const BYTE kJeABytes[] = {0x74, 0x12}, kJeBBytes[] = {0x74, 0x2d}, kJeCBytes[] = {0x74, 0x1a};
const DWORD kRetA = 0x0050fc46, kRetB = 0x0050fd35, kRetC = 0x0050fe43;   // return addresses of the 3 calls
const DWORD kLightInstance = 0x0050dbe0, kRegisterCaster = 0x0050b230;
volatile LONG g_statFlashOnly = 0, g_statSkipped = 0;   // 0.6g: unflagged batches left out by the opaque filter
// 0.6g diagnostic: pass-bit combinations of the unflagged batches seen by the stub (forced or skipped), 16 slots
volatile LONG g_passKey[16], g_passCnt[16], g_passForced[16];
void PassHist(DWORD flags, bool forced) {
    LONG key = static_cast<LONG>(flags & 0xfff);
    for (int i = 0; i < 16; ++i) {
        LONG k = g_passKey[i];
        if (k == key + 1) { InterlockedIncrement(&g_passCnt[i]); if (forced) InterlockedIncrement(&g_passForced[i]); return; }
        if (k == 0 && InterlockedCompareExchange(&g_passKey[i], key + 1, 0) == 0) {
            InterlockedIncrement(&g_passCnt[i]); if (forced) InterlockedIncrement(&g_passForced[i]); return; }
    }
}
// 0.5: level terrain (PCRenderTerrain, vtable slot 0x8499c8 = draw 0x5128b0(lights, count, matrix, partRecords, x)).
// Each part record (0x28 bytes) holds a 128-bit shadow-caster light mask at +0x18 (lights 0-63: +0x18 lo / +0x1c hi)
// and +0x20 / +0x24 (lights 64-127), indexing the light array passed in. The flashlight is set in every part's mask
// (and appended to the array when missing), so terrain casts into the flashlight's shadow map.
const DWORD kTerrainSlot = 0x008499c8, kTerrainDraw = 0x005128b0;
DWORD g_terrainLights[129];
volatile LONG g_terrainCalls = 0, g_terrainParts = 0, g_terrainAppended = 0, g_terrainSkipped = 0;
int g_terrainCast = 1;
int g_allZones = 0;
// 0.7.2 ZoneReattach (with AllZones=2): the mode stays 2 everywhere, so the setter 0x6b1620 never runs the stock
// 1 -> 2 transition (light-set swap 0x69a900) that re-attaches the spot set after a zone change; the spot was left at
// the zone line (Jan Mayen hanging light, tracker 2026-11-26). On a zone-flag change with mode 2 the current mode
// [0xecfc78] is set to 1, so the next picker call (returns 2) runs that stock transition.
int g_zoneReattach = 1; BYTE g_lastZone = 0xff; volatile LONG g_reattached = 0;
// 0.7.3: also on a unit coordinate rebase (Lara's position jumps; tracker 2026-11-26 21:58, dark -> dark, no zone change)
float g_lastLara[3] = {0, 0, 0}; bool g_haveLara = false;
const DWORD kPlayerInst = 0x00e7f094;
// 0.7.4 (tracker 2026-11-26 22:13-22:23): replaying the transition IN the rebase frame re-creates the spot, but about
// every second new spot is never attached to Lara (stays at 0,0,0 = halo only). Likely created while the old unit is
// still the active one. So: wait ReattachDelay frames after the event, then re-attach; ReattachCheck frames later
// look at the spot: if it is not near Lara (> 1500 u, incl. 0,0,0), re-attach again (at most ReattachRetries times).
int g_reattachDelay = 15, g_reattachRetries = 2;
const int kReattachCheck = 20;
int g_reattachPending = 0, g_reattachCheck = 0, g_reattachTries = 0; const char *g_reattachWhy = "";
const DWORD kDevice = 0x00a1407c;
bool IsFlashlight(DWORD light);
const DWORD kZoneFlag = 0x00ed00aa, kModeCur = 0x00ecfc78, kModeSetter = 0x006b1620;
float g_excludeR = 0.0f;   // 0.6e ExcludeNearRadius: skip flashlight casters with a bone within this of the light
volatile LONG g_excluded = 0;
float g_fovScale = 1.0f;   // 0.6c: flashlight shadow-view field of view x this (instance +0x70 from light +0xb8)
volatile LONG g_fovLogged = 0;
const DWORD kZoneJe = 0x006b17f6;   // 74 0c  je 0x6b1804 (mode 1) after cmp byte [0xed00aa],0
// 0.7.6 StockUnits: stream unit ids (GameTracker +0xc0 = [0xe7f148], as TruMenu's kUnitId) in which AllZones=2 is switched off
// again: the stock je at kZoneJe is restored while Lara is in such a unit, so bright zones there use mode 1 (point only,
// no flashlight shadows) exactly like the Xbox; dark zones in the unit keep their stock spot set. Elsewhere AllZones=2 stays.
// The mode changes by itself when the je is restored or removed, so the game's own 1 <-> 2 transition re-attaches the spot.
const DWORD kUnitId = 0x00e7f148;
DWORD g_stockIds[32]; int g_stockCount = 0; bool g_stockActive = false, g_zoneJeNopped = false; DWORD g_lastUnit = 0xffffffffUL;
volatile LONG g_stockSwitches = 0;
void SetZoneJe(bool nop) {   // nop: je removed (AllZones=2); else the stock `74 0c` is restored
    DWORD oz;
    if (!VirtualProtect(reinterpret_cast<void *>(kZoneJe), 2, PAGE_EXECUTE_READWRITE, &oz)) return;
    *reinterpret_cast<WORD *>(kZoneJe) = nop ? 0x9090 : 0x0c74;
    VirtualProtect(reinterpret_cast<void *>(kZoneJe), 2, oz, &oz);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void *>(kZoneJe), 2);
}

int g_enabled = 1, g_forceVisible = 0, g_addToShadowList = 1, g_addToAll = 1, g_staticAll = 1, g_diag = 1, g_logLevel = 1;
volatile LONG g_added = 0;
char g_logPath[MAX_PATH];
volatile LONG g_frames = 0, g_touched = 0, g_lastLogged = -1;

void Log(int level, const char *fmt, ...) {
    if (level > g_logLevel || !g_logPath[0]) return;
    char line[512];
    SYSTEMTIME t;
    GetLocalTime(&t);
    int n = _snprintf_s(line, sizeof(line), _TRUNCATE, "%04d-%02d-%02d %02d:%02d:%02d.%03d ", t.wYear, t.wMonth, t.wDay,
                        t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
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

bool Readable(DWORD a, size_t n) {
    __try {
        volatile BYTE x = 0;
        for (size_t i = 0; i < n; i += 64) x ^= *reinterpret_cast<volatile BYTE *>(a + i);
        x ^= *reinterpret_cast<volatile BYTE *>(a + n - 1);
        (void)x;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// called on the game's render thread right before RenderShadowMaps
void __stdcall BeforeShadowPass(DWORD scene) {
    LONG frame = InterlockedIncrement(&g_frames);
    if (g_diag && frame % 120 == 0) {
        Log(1, "diag frames %ld: SetLights %ld (flashlight in light list %ld, forced %ld), static caster batches %ld (flashlight in shadow list %ld), unflagged batches for the flashlight %ld; terrain draws with the flashlight %ld (parts %ld, appended %ld); excluded near-light casters %ld; non-opaque unflagged batches skipped %ld; terrain parts skipped (TerrainCast=2) %ld",
            frame, InterlockedExchange(&g_setCalls, 0), InterlockedExchange(&g_setWithFlash, 0), InterlockedExchange(&g_setForced, 0),
            InterlockedExchange(&g_statCalls, 0), InterlockedExchange(&g_statWithFlash, 0), InterlockedExchange(&g_statFlashOnly, 0), InterlockedExchange(&g_terrainCalls, 0), InterlockedExchange(&g_terrainParts, 0), InterlockedExchange(&g_terrainAppended, 0), InterlockedExchange(&g_excluded, 0), InterlockedExchange(&g_statSkipped, 0), InterlockedExchange(&g_terrainSkipped, 0));
    }
    if (g_diag && frame % 600 == 0) {
        char b[400]; int n = 0;
        for (int i = 0; i < 16 && n < 360; ++i) if (g_passKey[i])
            n += _snprintf_s(b + n, sizeof(b) - n, _TRUNCATE, " 0x%03lx:%ld/%ld", g_passKey[i] - 1, InterlockedExchange(&g_passCnt[i], 0), InterlockedExchange(&g_passForced[i], 0));
        if (n) Log(1, "unflagged batch pass bits (value:seen/forced, last 600 frames):%s", b);
    }
    if (!g_enabled || !scene) return;
    if (g_stockCount && g_zoneJeNopped) {
        __try {
            DWORD id = *reinterpret_cast<volatile DWORD *>(kUnitId);
            bool stock = false;
            for (int i = 0; i < g_stockCount; ++i) if (g_stockIds[i] == id) { stock = true; break; }
            if (id != g_lastUnit) {
                g_lastUnit = id;
                Log(1, "StockUnits: stream unit id %lu -> %s", id, stock ? "STOCK zone behaviour (je restored)" : "forced shadows (AllZones=2)");
            }
            if (stock != g_stockActive) { SetZoneJe(!stock); g_stockActive = stock; InterlockedIncrement(&g_stockSwitches); }
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    if (g_zoneReattach && g_stockActive) {
        __try { g_lastZone = *reinterpret_cast<volatile BYTE *>(kZoneFlag); g_haveLara = false; g_reattachPending = 0; g_reattachCheck = 0; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    if (g_zoneReattach && !g_stockActive) {
        __try {
            BYTE z = *reinterpret_cast<volatile BYTE *>(kZoneFlag);
            DWORD *mode = reinterpret_cast<DWORD *>(kModeCur);
            bool jump = false; float jd = 0.0f;
            DWORD inst = *reinterpret_cast<DWORD *>(kPlayerInst);
            if (inst) {
                const float *pos = reinterpret_cast<const float *>(inst + 0x20);
                if (g_haveLara) {
                    float dx = pos[0] - g_lastLara[0], dy = pos[1] - g_lastLara[1], dz = pos[2] - g_lastLara[2];
                    jd = dx * dx + dy * dy + dz * dz;
                    jump = jd > 1500.0f * 1500.0f;   // one frame: no movement covers 1500 u; a unit rebase does
                }
                g_lastLara[0] = pos[0]; g_lastLara[1] = pos[1]; g_lastLara[2] = pos[2]; g_haveLara = true;
            } else g_haveLara = false;
            bool zone = g_lastZone != 0xff && z != g_lastZone;
            if ((zone || jump) && *mode == 2) {
                g_reattachPending = g_reattachDelay > 0 ? g_reattachDelay : 1; g_reattachCheck = 0; g_reattachTries = 0;
                g_reattachWhy = zone ? "zone change" : "unit rebase";
                LONG n = InterlockedIncrement(&g_reattached);
                if (n <= 100 || g_logLevel >= 2) Log(1, "ZoneReattach event (%s): zone flag %u -> %u, re-attach in %d frames #%ld",
                    g_reattachWhy, g_lastZone, z, g_reattachPending, n);
            }
            if (g_reattachPending > 0 && --g_reattachPending == 0) {
                if (*mode == 2) {
                    *mode = 1; ++g_reattachTries; g_reattachCheck = kReattachCheck;
                    Log(1, "ZoneReattach (%s): mode 2 -> 1 (stock 1 -> 2 transition re-creates the spot), try %d", g_reattachWhy, g_reattachTries);
                } else Log(1, "ZoneReattach (%s): skipped, mode is %lu (flashlight off / changed)", g_reattachWhy, *mode);
            }
            if (g_reattachCheck > 0 && --g_reattachCheck == 0 && *mode == 2 && inst) {
                // find the flashlight spot in the scene's light array and compare its position (+0x50) with Lara's
                DWORD dev = *reinterpret_cast<DWORD *>(kDevice), spot = 0;
                if (dev) {
                    DWORD sc = dev + 0xfdfc, n = *reinterpret_cast<DWORD *>(sc + 0x14);
                    DWORD *arr = *reinterpret_cast<DWORD **>(sc + 0x1c);
                    if (arr && n <= 1024) for (DWORD k = 0; k < n && !spot; ++k) if (IsFlashlight(arr[k])) spot = arr[k];
                }
                const float *lp = reinterpret_cast<const float *>(inst + 0x20);
                float d2 = -1.0f;
                if (spot) {
                    const float *sp = reinterpret_cast<const float *>(spot + 0x50);
                    float dx = sp[0] - lp[0], dy = sp[1] - lp[1], dz = sp[2] - lp[2]; d2 = dx * dx + dy * dy + dz * dz;
                }
                bool ok = spot && d2 <= 1500.0f * 1500.0f;
                Log(1, "ZoneReattach check: spot 0x%08lx, distance to Lara %.0f -> %s", spot, d2 >= 0 ? sqrtf(d2) : -1.0f,
                    ok ? "attached" : (g_reattachTries <= g_reattachRetries ? "NOT attached, retry" : "NOT attached, giving up"));
                if (!ok && g_reattachTries <= g_reattachRetries) g_reattachPending = 2;
            }
            g_lastZone = z;
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    __try {
        DWORD count = *reinterpret_cast<DWORD *>(scene + 0x1020);
        if (count > 1024) return;
        int touched = 0;
        for (DWORD i = 0; i < count; ++i) {
            DWORD e = *reinterpret_cast<DWORD *>(scene + 0x20 + 4 * i);
            if (!e) continue;
            DWORD light = *reinterpret_cast<DWORD *>(e);
            if (!light || *reinterpret_cast<DWORD *>(light) != kLightVt) continue;
            DWORD res = *reinterpret_cast<DWORD *>(light + 0x1c);
            if (!res || *reinterpret_cast<DWORD *>(res) != kResVt) continue;
            if (memcmp(reinterpret_cast<const void *>(res + 0x42c), kFlashRecord, sizeof(kFlashRecord)) != 0) continue;
            g_flashLight = light;
            BYTE *c5 = reinterpret_cast<BYTE *>(light + 0xc5);
            BYTE before = *c5, vis = *reinterpret_cast<BYTE *>(e + 0x65);
            *c5 = static_cast<BYTE>(before | 4);
            if (g_forceVisible) *reinterpret_cast<BYTE *>(e + 0x65) = 1;
            // 0.6c test: the spot shadow projection (0x50c420) uses instance +0x70 as its field of view (copied from the
            // light's +0xb8 by 0x50db90; the cone setter 0x50a280 stores its 2nd angle there). Widen only the shadow view,
            // never the light's cone; set from the light's own value each frame so it cannot compound.
            float base = *reinterpret_cast<float *>(light + 0xb8);
            if (InterlockedExchange(&g_fovLogged, 1) == 0)
                Log(0, "flashlight cone data: light +0xb4 %.1f +0xb8 %.4f rad (%.1f deg) +0xbc %.4f; instance +0x68 %.2f +0x6c %.1f +0x70 %.4f",
                    *reinterpret_cast<float *>(light + 0xb4), base, base * 57.29578f, *reinterpret_cast<float *>(light + 0xbc),
                    *reinterpret_cast<float *>(e + 0x68), *reinterpret_cast<float *>(e + 0x6c), *reinterpret_cast<float *>(e + 0x70));
            if (g_fovScale != 1.0f && base > 0.05f && base < 3.0f) {
                float w = base * g_fovScale;
                if (w > 2.97f) w = 2.97f;   // < 170 deg
                *reinterpret_cast<float *>(e + 0x70) = w;
            }
            ++touched;
            if (g_logLevel >= 2 || (g_logLevel >= 1 && InterlockedExchange(&g_lastLogged, static_cast<LONG>(light)) != static_cast<LONG>(light)))
                Log(1, "frame %ld: flashlight light 0x%08lx (instance 0x%08lx): +0xc5 0x%02x -> 0x%02x, +0x65 %u -> %u",
                    frame, light, e, before, *c5, vis, *reinterpret_cast<BYTE *>(e + 0x65));
        }
        if (touched) InterlockedExchangeAdd(&g_touched, touched);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log(0, "exception while walking the light list (scene 0x%08lx) - frame %ld", scene, frame);
    }
}

bool IsFlashlight(DWORD light) {
    if (!light || *reinterpret_cast<DWORD *>(light) != kLightVt) return false;
    DWORD res = *reinterpret_cast<DWORD *>(light + 0x1c);
    if (!res || *reinterpret_cast<DWORD *>(res) != kResVt) return false;
    return memcmp(reinterpret_cast<const void *>(res + 0x42c), kFlashRecord, sizeof(kFlashRecord)) == 0;
}

bool LightAlive(DWORD scene, DWORD L) {
    DWORD n = *reinterpret_cast<DWORD *>(scene + 0x14);
    DWORD *arr = *reinterpret_cast<DWORD **>(scene + 0x1c);
    if (!arr || n > 1024) return false;
    for (DWORD k = 0; k < n; ++k) if (arr[k] == L) return true;
    return false;
}

// args points at the 5 stack arguments of 0x505530; may replace args[0..3] (light list / count, shadow list / count).
// 0.6f FlashFirst: the PC material shaders take only 3 shadowed lights per draw (Xbox 7). Until 0.6e the flashlight
// was APPENDED to the shadow list, so with 3+ other shadow lights (sun-heavy areas: Thailand sea / ruins) it lost the
// slot on some mesh pieces -> straight-edged cuts in the beam. FlashFirst puts the flashlight at index 0 of the shadow
// list and of the light list. 0 = 0.6e behaviour (append).
int g_flashFirst = 1, g_flashFirstAll = 0;   // FlashFirstAll: also reorder the full light list (off: other code may index it)
DWORD g_listCopy[256];
volatile LONG g_movedFront = 0;
void __stdcall BeforeSetLights(DWORD *args, DWORD scene) {
    if (!g_enabled || !g_addToShadowList) return;
    __try {
        DWORD *list = reinterpret_cast<DWORD *>(args[0]); DWORD n = args[1];
        DWORD *sh = reinterpret_cast<DWORD *>(args[2]); DWORD sn = args[3];
        if (!list || n > 64 || sn > 64) return;
        InterlockedIncrement(&g_setCalls);
        DWORD found = 0, foundAt = 0;
        for (DWORD i = 0; i < n && !found; ++i) if (IsFlashlight(list[i])) { found = list[i]; foundAt = i; }
        if (found) InterlockedIncrement(&g_setWithFlash);
        DWORD L = found;
        bool forced = false;
        if (!found) {
            if (!(g_addToAll && g_flashLight && LightAlive(scene, g_flashLight) && IsFlashlight(g_flashLight))) return;
            L = g_flashLight; forced = true;
        } else {
            *reinterpret_cast<BYTE *>(L + 0xc5) |= 4;      // the shadow pass also asks CastsShadow
        }
        // shadow list: flashlight first (FlashFirst) or appended (0.6e), never twice
        DWORD m = 0;
        if (g_flashFirst) g_shadowCopy[m++] = L;
        bool was = false;
        for (DWORD k = 0; k < sn && sh; ++k) { if (sh[k] == L) { was = true; if (g_flashFirst) continue; } g_shadowCopy[m++] = sh[k]; }
        if (!g_flashFirst) { if (was) return; g_shadowCopy[m++] = L; }
        args[2] = reinterpret_cast<DWORD>(g_shadowCopy);
        args[3] = m;
        if (forced) InterlockedIncrement(&g_setForced);
        else if (!was && (InterlockedIncrement(&g_added) == 1 || g_logLevel >= 2))
            Log(1, "SetLights: flashlight light 0x%08lx added to the shadow list (%lu -> %lu)", L, sn, m);
        // light list: flashlight first too (only when it is already in it)
        if (g_flashFirstAll && g_flashFirst && found && foundAt > 0) {
            g_listCopy[0] = L;
            DWORD j = 1;
            for (DWORD i = 0; i < n; ++i) if (i != foundAt) g_listCopy[j++] = list[i];
            args[0] = reinterpret_cast<DWORD>(g_listCopy);
        }
        if (g_flashFirst && (was || found)) InterlockedIncrement(&g_movedFront);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log(0, "exception in BeforeSetLights");
    }
}

void RegisterFor(DWORD light, DWORD batch) {
    __asm {
        mov ecx, light
        call kLightInstance
        push batch
        mov ecx, eax
        call kRegisterCaster
    }
}

// f -> the stack at 0x504ee0's entry: f[0] return address, f[1] batch, f[2] x. Returns 1 = run the stock code.
int g_casterDiag = 0;
DWORD g_seen[256]; volatile LONG g_seenN = 0;
// 0.6d diagnostic: log each model instance registered as a caster (once), with Lara's game position, to find how to
// recognise Lara's own model (ExcludeLara test). node = 0x50f7c0's ebx, [node+4] = model instance.
void CasterDiag(DWORD node) {
    if (!g_casterDiag || !node || g_seenN >= 200) return;
    __try {
        DWORD inst = *reinterpret_cast<DWORD *>(node + 4);
        for (LONG i = 0; i < g_seenN; ++i) if (g_seen[i] == inst) return;
        LONG k = InterlockedIncrement(&g_seenN) - 1; if (k >= 256) return;
        g_seen[k] = inst;
        DWORD gt = *reinterpret_cast<DWORD *>(0x00e7f088 + 0xc);
        const float *lp = gt ? reinterpret_cast<const float *>(gt + 0x20) : nullptr;
        char buf[2048]; int n = 0;
        n += _snprintf_s(buf + n, sizeof(buf) - n, _TRUNCATE, "caster %ld: node 0x%08lx inst 0x%08lx vt 0x%08lx; Lara obj 0x%08lx at %.1f %.1f %.1f | inst floats:",
                         k, node, inst, inst ? *reinterpret_cast<DWORD *>(inst) : 0, gt, lp ? lp[0] : 0.f, lp ? lp[1] : 0.f, lp ? lp[2] : 0.f);
        for (int o = 0; o < 0x100 && n < (int)sizeof(buf) - 24; o += 4) {
            float v = *reinterpret_cast<const float *>(inst + o);
            DWORD w = *reinterpret_cast<const DWORD *>(inst + o);
            if (v == v && v > -1e6f && v < 1e6f && (v > 0.5f || v < -0.5f)) n += _snprintf_s(buf + n, sizeof(buf) - n, _TRUNCATE, " +%x=%.1f", o, v);
            else if (w == gt) n += _snprintf_s(buf + n, sizeof(buf) - n, _TRUNCATE, " +%x=LARAOBJ", o);
        }
        Log(0, "%s", buf);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

bool NearFlashlight(DWORD node, DWORD L) {
    if (g_excludeR <= 0.0f || !node || !L) return false;
    const float *lp = reinterpret_cast<const float *>(L + 0x50);
    static const DWORD rows[] = {0x70, 0xb0, 0xf0, 0x130, 0x170, 0x1b0};
    for (DWORD r : rows) {
        const float *q = reinterpret_cast<const float *>(node + r);
        if (q[3] != 1.0f) continue;   // bone translation rows have w = 1
        float dx = q[0] - lp[0], dy = q[1] - lp[1], dz = q[2] - lp[2];
        if (dx * dx + dy * dy + dz * dz < g_excludeR * g_excludeR) return true;
    }
    return false;
}

DWORD __stdcall StaticDecide(DWORD scene, DWORD *f, DWORD node) {
    __try {
        CasterDiag(node);
        DWORD FL = g_flashLight;
        if (g_excludeR > 0.0f && FL && LightAlive(scene, FL) && IsFlashlight(FL) && NearFlashlight(node, FL)) {
            // Lara's own model (and attached gear) at the flashlight's origin: register for every other shadow light
            // the stock way, never for the flashlight (Xbox behaviour; avoids near-plane-clipped blockers).
            InterlockedIncrement(&g_excluded);
            DWORD ret = f[0], flags = 2;
            if (ret == kRetA || ret == kRetC) flags = f[9];
            else if (ret == kRetB) flags = f[7];
            if (flags & 2) {
                DWORD n = *reinterpret_cast<DWORD *>(scene + 0x1240);
                DWORD *arr = *reinterpret_cast<DWORD **>(scene + 0x1248);
                for (DWORD k = 0; k < n && k < 64 && arr; ++k) {
                    DWORD L = arr[k];
                    if (!L || L == FL) continue;
                    DWORD res = *reinterpret_cast<DWORD *>(L + 0x1c);
                    if ((*reinterpret_cast<BYTE *>(L + 0xc5) & 4) && res && *reinterpret_cast<BYTE *>(res + 0x1878))
                        RegisterFor(L, f[1]);
                }
            }
            return 0;
        }
        InterlockedIncrement(&g_statCalls);
        DWORD n = *reinterpret_cast<DWORD *>(scene + 0x1240);
        DWORD *arr = *reinterpret_cast<DWORD **>(scene + 0x1248);
        for (DWORD k = 0; k < n && k < 64 && arr; ++k)
            if (IsFlashlight(arr[k])) { InterlockedIncrement(&g_statWithFlash); break; }
        DWORD ret = f[0], flags = 2;
        if (ret == kRetA || ret == kRetC) flags = f[9];
        else if (ret == kRetB) flags = f[7];
        if ((flags & 2) || !g_staticAll) return 1;
        // 0.6g StaticAllCast=2: force only OPAQUE batches. Pass bits built in 0x50f7c0 (0x50fa4b..0x50faf1), lists in
        // 0x50f720: 0x80 = opaque lit pass, 0x200 = translucent (opacity < 1), 0x400 / 0xc00 = special material class
        // (material +0x44 bit 2: water / refraction / distortion), 0x100 = other. Translucent and special batches
        // (the sea / water surface) made the straight "cut" in the beam; furniture / pillars are opaque and stay.
        bool skip = g_staticAll == 2 && (!(flags & 0x80) || (flags & 0x600));
        if (g_diag) PassHist(flags, !skip);
        if (skip) { InterlockedIncrement(&g_statSkipped); return 0; }   // 0 = skip (the stock path would register it for every light)
        DWORD L = g_flashLight;
        if (L && LightAlive(scene, L) && IsFlashlight(L) && (*reinterpret_cast<BYTE *>(L + 0xc5) & 4)) {
            RegisterFor(L, f[1]);
            InterlockedIncrement(&g_statFlashOnly);
        }
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

__declspec(naked) void StaticRegStub() {
    __asm {
        push ecx
        push ebx
        lea eax, [esp + 8]
        push eax
        push ecx
        call StaticDecide
        pop ecx
        test eax, eax
        jz handled
        mov eax, dword ptr [ecx + 0x1240]
        jmp kStaticRegCont
    handled:
        ret 8
    }
}

void __stdcall TerrainPrep(DWORD self, DWORD *args) {
    if (!g_terrainCast) return;
    __try {
        DWORD L = g_flashLight;
        DWORD dev = *reinterpret_cast<DWORD *>(0x00a1407c);
        if (!L || !dev || !LightAlive(dev + 0xfdfc, L) || !IsFlashlight(L) || !(*reinterpret_cast<BYTE *>(L + 0xc5) & 4)) return;
        DWORD *lights = reinterpret_cast<DWORD *>(args[0]);
        DWORD n = args[1];
        BYTE *recs = reinterpret_cast<BYTE *>(args[3]);
        if (!recs || n > 128) return;
        DWORD idx = 0xffffffff;
        for (DWORD k = 0; k < n && lights; ++k) if (lights[k] == L) { idx = k; break; }
        if (idx == 0xffffffff) {
            if (n >= 128) return;
            for (DWORD k = 0; k < n; ++k) g_terrainLights[k] = lights[k];
            g_terrainLights[n] = L;
            args[0] = reinterpret_cast<DWORD>(g_terrainLights);
            args[1] = n + 1;
            idx = n;
            InterlockedIncrement(&g_terrainAppended);
        }
        DWORD geo = *reinterpret_cast<DWORD *>(self + 0x20);
        DWORD parts = geo ? *reinterpret_cast<DWORD *>(geo + 0x24) : 0;
        if (parts > 100000) return;
        DWORD off = idx < 32 ? 0x18 : idx < 64 ? 0x1c : idx < 96 ? 0x20 : 0x24;
        DWORD bit = 1u << (idx & 31);
        // TerrainCast=2 (0.7.1): only parts the data already lets cast for some other light (any caster-mask bit
        // besides ours) - leaves out parts the data never shadows (sea plants: flicker suspect). 1 = every part.
        for (DWORD k = 0; k < parts; ++k) {
            DWORD *m = reinterpret_cast<DWORD *>(recs + k * 0x28 + 0x18);
            if (g_terrainCast == 2) {
                DWORD rest = (off == 0x18 ? (m[0] & ~bit) : m[0]) | (off == 0x1c ? (m[1] & ~bit) : m[1]) |
                             (off == 0x20 ? (m[2] & ~bit) : m[2]) | (off == 0x24 ? (m[3] & ~bit) : m[3]);
                if (!rest) { InterlockedIncrement(&g_terrainSkipped); continue; }
            }
            *reinterpret_cast<DWORD *>(recs + k * 0x28 + off) |= bit;
        }
        InterlockedIncrement(&g_terrainCalls);
        InterlockedExchangeAdd(&g_terrainParts, static_cast<LONG>(parts));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// replaces the PCRenderTerrain vtable entry 0x8499c8 (thiscall, 5 stack args)
__declspec(naked) void TerrainStub() {
    __asm {
        push ecx
        lea eax, [esp + 8]
        push eax
        push ecx
        call TerrainPrep
        pop ecx
        jmp kTerrainDraw
    }
}

// replaces `call 0x505530` at 0x5076c2 (thiscall ecx = scene, 5 stack args)
__declspec(naked) void SetLightsStub() {
    __asm {
        push ecx
        push ecx
        lea eax, [esp + 12]
        push eax
        call BeforeSetLights
        pop ecx
        jmp kSceneSetLights
    }
}

// replaces `call 0x5050c0` at 0x509756: ecx = scene, [esp+4] = RenderShadowMaps' argument
__declspec(naked) void Stub() {
    __asm {
        push ecx
        push ecx
        call BeforeShadowPass
        pop ecx
        jmp kRenderShadowMaps
    }
}

void Install() {
    char ini[MAX_PATH];
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCSTR>(&Install), &self);
    GetModuleFileNameA(self, ini, MAX_PATH);
    char *dot = strrchr(ini, '.');
    if (dot) strcpy_s(dot, ini + MAX_PATH - dot, ".ini");
    strcpy_s(g_logPath, ini);
    dot = strrchr(g_logPath, '.');
    if (dot) strcpy_s(dot, g_logPath + MAX_PATH - dot, ".log");
    g_enabled = GetPrivateProfileIntA("FlashShadow", "Enabled", 1, ini);
    g_forceVisible = GetPrivateProfileIntA("FlashShadow", "ForceVisible", 0, ini);
    g_addToShadowList = GetPrivateProfileIntA("FlashShadow", "AddToShadowList", 1, ini);
    g_addToAll = GetPrivateProfileIntA("FlashShadow", "AddToAllShadowLists", 1, ini);
    g_staticAll = GetPrivateProfileIntA("FlashShadow", "StaticAllCast", 1, ini);
    g_terrainCast = GetPrivateProfileIntA("FlashShadow", "TerrainCast", 1, ini);
    g_allZones = GetPrivateProfileIntA("FlashShadow", "AllZones", 0, ini);
    g_casterDiag = GetPrivateProfileIntA("FlashShadow", "CasterDiag", 0, ini);
    g_flashFirst = GetPrivateProfileIntA("FlashShadow", "FlashFirst", 1, ini);
    g_flashFirstAll = GetPrivateProfileIntA("FlashShadow", "FlashFirstAll", 0, ini);
    g_zoneReattach = GetPrivateProfileIntA("FlashShadow", "ZoneReattach", 1, ini);
    g_reattachDelay = GetPrivateProfileIntA("FlashShadow", "ReattachDelay", 15, ini);
    if (g_reattachDelay < 0) g_reattachDelay = 0; if (g_reattachDelay > 600) g_reattachDelay = 600;
    g_reattachRetries = GetPrivateProfileIntA("FlashShadow", "ReattachRetries", 2, ini);
    if (g_reattachRetries < 0) g_reattachRetries = 0; if (g_reattachRetries > 5) g_reattachRetries = 5;
    {
        char b[256]; GetPrivateProfileStringA("FlashShadow", "StockUnits", "", b, sizeof(b), ini);
        g_stockCount = 0;
        for (char *p = b; *p && g_stockCount < 32; ) {
            while (*p == ' ' || *p == ',') ++p;
            if (!*p) break;
            char *e = p; unsigned long v = strtoul(p, &e, 10);
            if (e == p) { ++p; continue; }
            g_stockIds[g_stockCount++] = static_cast<DWORD>(v); p = e;
        }
    }
    {
        char b[32];
        GetPrivateProfileStringA("FlashShadow", "ExcludeNearRadius", "0", b, sizeof(b), ini);
        g_excludeR = static_cast<float>(atof(b));
        if (g_excludeR < 0.0f || g_excludeR > 2000.0f) g_excludeR = 0.0f;
    }
    {
        char b[32];
        GetPrivateProfileStringA("FlashShadow", "ShadowFovScale", "1.0", b, sizeof(b), ini);
        g_fovScale = static_cast<float>(atof(b));
        if (g_fovScale < 0.5f || g_fovScale > 2.0f) g_fovScale = 1.0f;
    }
    g_diag = GetPrivateProfileIntA("FlashShadow", "Diagnostics", 1, ini);
    g_logLevel = GetPrivateProfileIntA("FlashShadow", "LogLevel", 1, ini);
    char profile[64];
    GetPrivateProfileStringA("FlashShadow", "Profile", "custom", profile, sizeof(profile), ini);
    Log(0, "TruFlashShadow %s - profile \"%s\"", kVersion, profile);
    Log(0, "options: FlashFirst %d FlashFirstAll %d ExcludeNearRadius %.0f CasterDiag %d ShadowFovScale %.2f Enabled %d ForceVisible %d AddToShadowList %d AddToAllShadowLists %d StaticAllCast %d TerrainCast %d AllZones %d Diagnostics %d LogLevel %d", g_flashFirst, g_flashFirstAll, g_excludeR, g_casterDiag, g_fovScale, g_enabled, g_forceVisible, g_addToShadowList, g_addToAll, g_staticAll, g_terrainCast, g_allZones, g_diag, g_logLevel);
    if (!g_enabled) { Log(0, "disabled in the ini - nothing patched"); return; }
    if (!Readable(kCallSite, sizeof(kCallBytes)) || memcmp(reinterpret_cast<void *>(kCallSite), kCallBytes, sizeof(kCallBytes)) != 0) {
        Log(0, "refused: bytes at 0x%08lx are not `call 0x5050c0` - nothing patched", kCallSite);
        return;
    }
    if (!Readable(kLightVt, 0x54) || *reinterpret_cast<DWORD *>(kLightVt + 0x4c) != 0x0050a3a0) {
        Log(0, "refused: PCRenderLight vtable 0x%08lx does not match - nothing patched", kLightVt);
        return;
    }
    if (!Readable(kSetLightsCall, 5) || memcmp(reinterpret_cast<void *>(kSetLightsCall), kSetLightsBytes, 5) != 0) {
        Log(0, "refused: bytes at 0x%08lx are not `call 0x505530` - nothing patched", kSetLightsCall);
        return;
    }
    DWORD old = 0;
    if (g_addToShadowList && VirtualProtect(reinterpret_cast<void *>(kSetLightsCall), 5, PAGE_EXECUTE_READWRITE, &old)) {
        *reinterpret_cast<LONG *>(kSetLightsCall + 1) = static_cast<LONG>(reinterpret_cast<DWORD>(&SetLightsStub) - (kSetLightsCall + 5));
        VirtualProtect(reinterpret_cast<void *>(kSetLightsCall), 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void *>(kSetLightsCall), 5);
        Log(0, "patched: 0x%08lx call -> SetLights stub (then 0x%08lx)", kSetLightsCall, kSceneSetLights);
    }
    if (g_terrainCast) {
        DWORD o3 = 0;
        if (Readable(kTerrainSlot, 4) && *reinterpret_cast<DWORD *>(kTerrainSlot) == kTerrainDraw &&
            VirtualProtect(reinterpret_cast<void *>(kTerrainSlot), 4, PAGE_READWRITE, &o3)) {
            *reinterpret_cast<DWORD *>(kTerrainSlot) = reinterpret_cast<DWORD>(&TerrainStub);
            VirtualProtect(reinterpret_cast<void *>(kTerrainSlot), 4, o3, &o3);
            Log(0, "patched: PCRenderTerrain vtable 0x%08lx -> terrain caster-mask stub (then 0x%08lx)", kTerrainSlot, kTerrainDraw);
        } else {
            g_terrainCast = 0;
            Log(0, "TerrainCast refused: vtable 0x%08lx does not hold 0x%08lx", kTerrainSlot, kTerrainDraw);
        }
    }
    // the static caster stub carries StaticAllCast, the Lara / gear exclusion (ExcludeNearRadius) and the counters:
    // install it whenever any of them is on (0.7: exclusion alone used to leave it out when Diagnostics=0)
    bool needStatic = g_staticAll || g_excludeR > 0.0f || g_casterDiag;
    if (g_staticAll) g_diag = 1;
    if ((g_diag || needStatic) && Readable(kStaticReg, 6) && memcmp(reinterpret_cast<void *>(kStaticReg), kStaticRegBytes, 6) == 0 &&
        VirtualProtect(reinterpret_cast<void *>(kStaticReg), 6, PAGE_EXECUTE_READWRITE, &old)) {
        BYTE *p = reinterpret_cast<BYTE *>(kStaticReg);
        p[0] = 0xe9;
        *reinterpret_cast<LONG *>(p + 1) = static_cast<LONG>(reinterpret_cast<DWORD>(&StaticRegStub) - (kStaticReg + 5));
        p[5] = 0x90;
        VirtualProtect(reinterpret_cast<void *>(kStaticReg), 6, old, &old);
        FlushInstructionCache(GetCurrentProcess(), p, 6);
        Log(0, "patched: 0x%08lx -> static caster stub", kStaticReg);
        if (g_staticAll) {
            const DWORD je[3] = {kJeA, kJeB, kJeC};
            const BYTE *jb[3] = {kJeABytes, kJeBBytes, kJeCBytes};
            bool ok = true;
            for (int k = 0; k < 3; ++k) ok = ok && memcmp(reinterpret_cast<void *>(je[k]), jb[k], 2) == 0;
            if (ok) {
                for (int k = 0; k < 3; ++k) {
                    DWORD o2 = 0;
                    VirtualProtect(reinterpret_cast<void *>(je[k]), 2, PAGE_EXECUTE_READWRITE, &o2);
                    reinterpret_cast<BYTE *>(je[k])[0] = 0x90;
                    reinterpret_cast<BYTE *>(je[k])[1] = 0x90;
                    VirtualProtect(reinterpret_cast<void *>(je[k]), 2, o2, &o2);
                    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void *>(je[k]), 2);
                }
                Log(0, "patched: cast-flag jumps 0x%08lx / 0x%08lx / 0x%08lx removed", kJeA, kJeB, kJeC);
            } else {
                g_staticAll = 0;
                Log(0, "StaticAllCast refused: cast-flag jump bytes differ");
            }
        }
    } else if (g_diag || needStatic) {
        Log(0, "static caster stub not installed (bytes at 0x%08lx differ)", kStaticReg);
    }
    if (g_allZones == 2) {
        // 0.6b: [0xed00aa] is the DARK-zone flag (set -> mode 2 = chest spot set; clear -> mode 1 = point only). The
        // 0.6 variant (je -> jmp = always mode 1) forced the point-only mode everywhere (owner test 2026-11-25: no
        // flashlight shadows anywhere, no dimming at the zone line). Here the je is removed instead: "on" always falls
        // through to mode 2, the spot set.
        const BYTE *z = reinterpret_cast<const BYTE *>(kZoneJe);
        DWORD oz;
        if (z[0] == 0x74 && z[1] == 0x0c && z[-7] == 0x80 && z[-6] == 0x3d &&
            *reinterpret_cast<const DWORD *>(z - 5) == 0x00ed00aa &&
            VirtualProtect(reinterpret_cast<void *>(kZoneJe), 2, PAGE_EXECUTE_READWRITE, &oz)) {
            *reinterpret_cast<WORD *>(kZoneJe) = 0x9090;
            VirtualProtect(reinterpret_cast<void *>(kZoneJe), 2, oz, &oz);
            FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void *>(kZoneJe), 2);
            Log(0, "AllZones=2: flashlight always mode 2 (spot set, as in dark zones): je at 0x%08lx removed", kZoneJe);
            g_zoneJeNopped = true;
            if (g_stockCount) Log(0, "StockUnits: %d stream unit id(s) use stock zone behaviour (je restored while Lara is in them)", g_stockCount);
        } else {
            Log(0, "AllZones refused: bytes differ at 0x%08lx", kZoneJe);
        }
        // ZoneReattach needs AllZones=2 and the setter reading [0xecfc78] (`mov eax, [0xecfc78]` = a1 78 fc ec 00)
        const BYTE *ms = reinterpret_cast<const BYTE *>(kModeSetter);
        if (g_zoneReattach && !(ms[0] == 0xa1 && *reinterpret_cast<const DWORD *>(ms + 1) == kModeCur)) {
            g_zoneReattach = 0; Log(0, "ZoneReattach refused: bytes at 0x%08lx differ", kModeSetter);
        } else if (g_zoneReattach) Log(0, "ZoneReattach on (mode store 0x%08lx, zone flag 0x%08lx, delay %d frames, retries %d)", kModeCur, kZoneFlag, g_reattachDelay, g_reattachRetries);
    } else if (g_allZones) {
        Log(0, "AllZones=%d ignored: only 2 is valid (1 = the 0.6 point-only variant, removed)", g_allZones);
    }
    if (g_allZones != 2) g_zoneReattach = 0;
    if (!VirtualProtect(reinterpret_cast<void *>(kCallSite), 5, PAGE_EXECUTE_READWRITE, &old)) {
        Log(0, "refused: VirtualProtect failed (%lu)", GetLastError());
        return;
    }
    *reinterpret_cast<LONG *>(kCallSite + 1) = static_cast<LONG>(reinterpret_cast<DWORD>(&Stub) - (kCallSite + 5));
    VirtualProtect(reinterpret_cast<void *>(kCallSite), 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void *>(kCallSite), 5);
    Log(0, "patched: 0x%08lx call -> stub 0x%08lx (then 0x%08lx)", kCallSite, reinterpret_cast<DWORD>(&Stub), kRenderShadowMaps);
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) Install();
    return TRUE;
}
