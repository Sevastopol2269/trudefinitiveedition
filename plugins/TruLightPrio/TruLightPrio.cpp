// TruLightPrio: offers listed lights to the game's per-draw light picker (FUN_00504cc0) first, so they keep a slot.
// TruLightPrio.ini: "area range" per line (area * = any). Ctrl+Home on/off. Chains onto an existing jmp hook at the same address.
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
struct Cfg { char area[32]; float range; };
struct Seen { DWORD L; float p[3], range; LONG n, first; };
static Seen g_seen[64]; static volatile LONG g_nseen, g_had, g_first;
static Cfg g_cfg[32]; static int g_ncfg; static char g_ini[MAX_PATH], g_log[MAX_PATH];
static volatile bool g_on = true; static volatile LONG g_moved, g_calls;
typedef DWORD(__fastcall *PickFn)(DWORD);
static PickFn g_next;
const DWORD kPick = 0x00504cc0;
static void Log(const char *f, ...) { FILE *h = fopen(g_log, "a"); if (!h) return; SYSTEMTIME t; GetLocalTime(&t); fprintf(h, "%02d:%02d:%02d ", t.wHour, t.wMinute, t.wSecond); va_list a; va_start(a, f); vfprintf(h, f, a); va_end(a); fputc('\n', h); fclose(h); }
static bool Preferred(DWORD L, const char *area) {
    if (*(DWORD *)L != 0x849594) return false;
    float r = *(const float *)(L + 0xb4);
    for (int k = 0; k < g_ncfg; k++) if ((g_cfg[k].area[0] == '*' || !strcmp(area, g_cfg[k].area)) && fabsf(r - g_cfg[k].range) < 3.f) return true;
    return false;
}
static void Note(DWORD L, DWORD index) { // which lights actually reach the picker
    if (*(DWORD *)L != 0x849594) return;
    LONG i = 0; while (i < g_nseen && g_seen[i].L != L) i++;
    if (i == g_nseen) { if (i >= 64) return; const float *p = (const float *)(L + 0x50); Seen s = {L, {p[0], p[1], p[2]}, *(const float *)(L + 0xb4), 0, 0}; g_seen[i] = s; g_nseen = i + 1; }
    g_seen[i].n++; if (!index) g_seen[i].first++;
}
// Overflow: the game drops a 4th shadow light even when unshadowed slots are free. Hide the extras' cast bit
// (+0xc5 bit 2) while slots are picked and again while their constants are written, so they light without shadow.
static volatile LONG g_demPick, g_demUp; static volatile bool g_overflow = true; static volatile LONG g_left;
static bool SameLight(DWORD a, DWORD b) { return !memcmp((void *)(a + 0x50), (void *)(b + 0x50), 12) && *(DWORD *)(a + 0xb4) == *(DWORD *)(b + 0xb4); }
static bool AreaOn() { // overflow rules only in the areas listed in the ini
    const char *a = (const char *)0xe7f0c0;
    for (int k = 0; k < g_ncfg; k++) if (!strcmp(a, g_cfg[k].area)) return true;
    return false;
}
static int Demote(const DWORD *L, int n, DWORD *out) {
    if (!AreaOn()) return 0;
    DWORD c[256]; float score[256]; int nc = 0, proj = 0;
    DWORD lara = *(DWORD *)0xe7f094;
    for (int i = 0; i < n && i < 256; i++) {
        DWORD l = L[i], res = *(DWORD *)(l + 0x1c); if (!res) continue;
        int type = *(int *)(res + 0x42c); if (type == 2) continue;                    // sun
        if (*(int *)(res + 0x418) && type) { proj++; continue; }                      // projector keeps its slot
        if (*(DWORD *)(*(DWORD *)l + 0x50) != 0x0050a080) continue;
        if (!(*(BYTE *)(l + 0xc5) & 4) || !*(BYTE *)(res + 0x1878)) continue;
        float s = 0; if (lara) for (int k = 0; k < 3; k++) { float d = *(float *)(l + 0x50 + 4 * k) - *(float *)(lara + 0x20 + 4 * k); s += d * d; }
        for (int j = 0; j < nc; j++) if (SameLight(c[j], l)) s = 1e30f;              // second copy of a light goes first
        if (s < 1e30f && *(float *)(l + 0xa8) < 0.25f * *(float *)(l + 0xa0)) s = 1e29f;
        if (s < 1e29f && Preferred(l, (const char *)0xe7f0c0)) s = -1.f;
        c[nc] = l; score[nc] = s; nc++;
    }
    int room = 3 - proj; if (room < 0) room = 0;
    int nd = 0;
    while (nc - nd > room) {
        int best = -1; for (int j = 0; j < nc; j++) if (c[j] && (best < 0 || score[j] > score[best])) best = j;
        out[nd++] = c[best]; c[best] = 0;
    }
    return nd;
}
static void Cast(const DWORD *l, int n, bool on) { for (int i = 0; i < n; i++) { if (on) *(BYTE *)(l[i] + 0xc5) |= 4; else *(BYTE *)(l[i] + 0xc5) &= ~4; } }
typedef void(__fastcall *UpFn)(DWORD, DWORD, DWORD);
const DWORD kUp = 0x005042b0;
__declspec(naked) static void __fastcall UpOriginal(DWORD, DWORD, DWORD) {
    __asm { sub esp, 10h
            push ebp
            mov ebp, [esp+18h]
            mov eax, 005042b8h
            jmp eax }
}
static void __fastcall UpHook(DWORD self, DWORD edx, DWORD rec) {
    DWORD lights[8], d[8]; int n = 0, nd = 0;
    if (g_on && rec) {
        int cnt = *(BYTE *)(rec + 2); if (cnt > 7) cnt = 0;
        for (int i = 0; i < cnt; i++) lights[n++] = *(DWORD *)*(DWORD *)(rec + 4 + 4 * i);
        nd = Demote(lights, n, d);
    }
    if (nd) InterlockedIncrement(&g_demUp);
    Cast(d, nd, false); UpOriginal(self, edx, rec); Cast(d, nd, true);
}
// Ctrl+End: record every distinct light list handed to the picker for half a second (c = casts shadow, p = plain),
// so a snapshot with a floor lit can be compared with one where it is dark.
struct Sig { char s[320]; long n; };
static Sig g_sig[768]; static volatile long g_nsig, g_snap; static int g_snapNo;
static void Record(DWORD scene) {
    DWORD n = *(DWORD *)(scene + 0x1234), *list = *(DWORD **)(scene + 0x123c);
    char s[320]; int len = sprintf(s, "n=%lu:", n);
    for (DWORD i = 0; list && i < n && i < 24; i++) {
        DWORD l = list[i], res = *(DWORD *)(l + 0x1c);
        bool cast = *(DWORD *)l == 0x849594 && res && (*(BYTE *)(l + 0xc5) & 4) && *(BYTE *)(res + 0x1878);
        len += sprintf(s + len, " %.0f%c", *(float *)(l + 0xb4), cast ? 'c' : 'p');
    }
    long i = 0; while (i < g_nsig && strcmp(g_sig[i].s, s)) i++;
    if (i == g_nsig) { if (i >= 768) return; strcpy(g_sig[i].s, s); g_sig[i].n = 0; g_nsig = i + 1; }
    g_sig[i].n++;
}
static void Snapshot() {
    g_nsig = 0; g_snap = 1; Sleep(500); g_snap = 0; Sleep(100);
    char path[MAX_PATH]; strcpy(path, g_log); sprintf(strrchr(path, '.'), "_snap%d.txt", ++g_snapNo);
    FILE *h = fopen(path, "w"); if (!h) return;
    DWORD lara = *(DWORD *)0xe7f094; const float *p = (const float *)(lara + 0x20);
    fprintf(h, "area %s lara %.0f %.0f %.0f plugin %s\n", (const char *)0xe7f0c0, lara ? p[0] : 0, lara ? p[1] : 0, lara ? p[2] : 0, g_on ? "on" : "off");
    for (long i = 0; i < g_nsig; i++) fprintf(h, "%ld x %s\n", g_sig[i].n, g_sig[i].s);
    fclose(h); Log("snapshot %d written, %ld distinct lists", g_snapNo, g_nsig);
}
// A fire light (colour with next to no blue) or a second copy of a light must never be made shadowless: the game
// relies on its shadow to block it behind walls. When slots run short it is left out of the draw instead.
static bool Leaks(DWORD l, const DWORD *list, DWORD n) {
    if (*(float *)(l + 0xa8) < 0.25f * *(float *)(l + 0xa0)) return true;
    for (DWORD i = 0; i < n && list[i] != l; i++) if (SameLight(list[i], l)) return true;
    return false;
}
static DWORD __fastcall Hook(DWORD scene) {
    static DWORD buf[256], kept[256];
    if (g_snap && !*(DWORD *)(scene + 0x1654)) Record(scene);
    DWORD n = *(DWORD *)(scene + 0x1234), *list = *(DWORD **)(scene + 0x123c);
    if (!g_on || *(DWORD *)(scene + 0x1654) || n < 2 || n > 256 || !list) return g_next(scene);
    InterlockedIncrement(&g_calls);
    const char *area = (const char *)0xe7f0c0;
    DWORD m = 0; bool moved = false;
    for (DWORD i = 0; i < n; i++) Note(list[i], i);
    for (DWORD i = 0; i < n; i++) if (Preferred(list[i], area)) { if (i != m) moved = true; buf[m++] = list[i]; }
    if (m) { InterlockedIncrement(&g_had); if (!moved) InterlockedIncrement(&g_first); }
    for (DWORD i = 0; i < n; i++) if (!Preferred(list[i], area)) buf[m++] = list[i];
    DWORD d[256], dem[256]; int nd = g_overflow ? Demote(buf, n, d) : 0, ndem = 0; DWORD k = 0;
    bool gone[256] = {false};
    for (int j = 0; j < nd; j++) {
        if (!Leaks(d[j], buf, n)) { dem[ndem++] = d[j]; continue; }
        for (DWORD i = 0; i < n; i++) if (buf[i] == d[j]) gone[i] = true;
    }
    for (DWORD i = 0; i < n; i++) if (!gone[i]) kept[k++] = buf[i];
    if (moved) InterlockedIncrement(&g_moved);
    if (ndem) InterlockedIncrement(&g_demPick);
    if (k < n) InterlockedIncrement(&g_left);
    *(DWORD **)(scene + 0x123c) = kept; *(DWORD *)(scene + 0x1234) = k;
    Cast(dem, ndem, false);
    DWORD r = g_next(scene);
    Cast(dem, ndem, true);
    *(DWORD **)(scene + 0x123c) = list; *(DWORD *)(scene + 0x1234) = n;
    return r;
}
__declspec(naked) static DWORD __fastcall Original(DWORD) {
    __asm { sub esp, 30h
            push esi
            push edi
            mov eax, 00504cc5h
            jmp eax }
}
static void Load() {
    FILE *h = fopen(g_ini, "r"); if (!h) return; char line[128];
    while (g_ncfg < 32 && fgets(line, sizeof(line), h)) { Cfg c; if (line[0] != '#' && sscanf(line, "%31s %f", c.area, &c.range) == 2) g_cfg[g_ncfg++] = c; }
    fclose(h);
}
static DWORD WINAPI Run(LPVOID) {
    Sleep(5000); // let other plugins patch first, then chain to them
    BYTE *p = (BYTE *)kPick; static const BYTE stock[5] = {0x83, 0xec, 0x30, 0x56, 0x57};
    if (!memcmp(p, stock, 5)) { g_next = Original; Log("chaining to the game's own code"); }
    else if (p[0] == 0xe9) { g_next = (PickFn)(kPick + 5 + *(LONG *)(p + 1)); Log("chaining to an existing hook"); }
    else { Log("refused: unexpected bytes at %08lx, nothing patched", kPick); return 0; }
    DWORD old; if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old)) { Log("VirtualProtect failed"); return 0; }
    BYTE j[5] = {0xe9}; *(LONG *)(j + 1) = (LONG)((DWORD)&Hook - (kPick + 5)); memcpy(p, j, 5);
    VirtualProtect(p, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), p, 5);
    BYTE *u = (BYTE *)kUp; static const BYTE ustock[8] = {0x83, 0xec, 0x10, 0x55, 0x8b, 0x6c, 0x24, 0x18};
    if (!memcmp(u, ustock, 8) && VirtualProtect(u, 8, PAGE_EXECUTE_READWRITE, &old)) {
        BYTE uj[8] = {0xe9, 0, 0, 0, 0, 0x90, 0x90, 0x90}; *(LONG *)(uj + 1) = (LONG)((DWORD)&UpHook - (kUp + 5)); memcpy(u, uj, 8);
        VirtualProtect(u, 8, old, &old); FlushInstructionCache(GetCurrentProcess(), u, 8); Log("overflow handling installed");
    } else { g_overflow = false; Log("overflow handling refused: unexpected bytes at %08lx", kUp); }
    Log("installed, %d preferred lights", g_ncfg);
    bool key = false; DWORD t = GetTickCount();
    for (;;) {
        Sleep(30);
        bool k = (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_HOME) & 0x8000);
        if (k && !key) { g_on = !g_on; Log(g_on ? "ON" : "off"); }
        key = k;
        static bool key7 = false;
        bool k7 = (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_END) & 0x8000);
        if (k7 && !key7) Snapshot();
        key7 = k7;
        if (GetTickCount() - t > 10000) { t = GetTickCount(); Log("%s: light lists seen %ld, with preferred light %ld (already first %ld), reordered %ld", (const char *)0xe7f0c0, InterlockedExchange(&g_calls, 0), InterlockedExchange(&g_had, 0), InterlockedExchange(&g_first, 0), InterlockedExchange(&g_moved, 0));
            LONG ns = g_nseen; for (LONG i = 0; i < ns; i++) if (g_seen[i].n > 200) Log("  light %.0f %.0f %.0f range %.0f: in %ld lists, first in %ld", g_seen[i].p[0], g_seen[i].p[1], g_seen[i].p[2], g_seen[i].range, g_seen[i].n, g_seen[i].first);
            g_nseen = 0; Log("  draws with a shadow light moved to a plain slot: picked %ld, written %ld; draws with a fire or duplicate light left out %ld", InterlockedExchange(&g_demPick, 0), InterlockedExchange(&g_demUp, 0), InterlockedExchange(&g_left, 0)); }
    }
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID) {
    if (why == DLL_PROCESS_ATTACH) {
        GetModuleFileNameA(h, g_ini, MAX_PATH); strcpy(g_log, g_ini);
        strcpy(strrchr(g_ini, '.'), ".ini"); strcpy(strrchr(g_log, '.'), ".log");
        Load(); DisableThreadLibraryCalls(h); CreateThread(0, 0, Run, 0, 0, 0);
    }
    return TRUE;
}
