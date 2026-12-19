#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <initguid.h>
#include <wincodec.h>
#include <d3d9.h>

#ifdef __GNUC__
// g++ (MinGW-w64, 32-bit) build compatibility for MSVC secure-CRT helpers.
#define sprintf_s(buf, sz, ...) snprintf((buf), (sz), __VA_ARGS__)
#define strcpy_s(dst, sz, src) lstrcpynA((dst), (src), static_cast<int>(sz))
#endif

extern "C" {
const char kAspect21Label[] = "21:9"; // UI label; stored value is 64:27 (23703)
const char kAspect32Label[] = "32:9";
}

// TruAspect's ultrawide Bink path. Verified against the workspace GOG tru.exe 1.1.
// The game entry points below are fixed VAs; each hook refuses to install unless the
// original bytes match. All code is original and uses Win32 only.
namespace {
constexpr DWORD kMovieEntry = 0x004A12B0;
constexpr DWORD kMovieDrawCall = 0x004A128D;
constexpr DWORD kDrawFunction = 0x005BFC00;
constexpr DWORD kReturnAfterDraw = 0x004A129B;
constexpr DWORD kDisplayAspect = 0x00A039B4;
constexpr DWORD kGraphicsConfig = 0x00AD75E4;
constexpr DWORD kGraphicsAspectOffset = 0x170;
constexpr DWORD kMovieAspect = 0x00A039C4;
constexpr DWORD kImageBase = 0x00400000;
constexpr DWORD kAspectThresholdBits = 0x40000000; // 2.0f
constexpr DWORD kAspect64_27Bits = 0x4017B2FF; // 23703 / 10000
constexpr DWORD kAspectNext = 0x006DCB40;
constexpr DWORD kAspectPrevious = 0x006DCB60;
constexpr DWORD kAspectLabel = 0x006DCBE0;
constexpr DWORD kAspectApplyMap = 0x00479B13;
constexpr DWORD kSetupAspectTail = 0x0051F13F;
constexpr DWORD kAspectChoiceGlobal = 0x00EDEA18;
constexpr DWORD kProjectionFovCall = 0x005CB0A8;
constexpr DWORD kProjectionFovGetter = 0x005E78D0;
constexpr DWORD kProjectionMatrixCall = 0x00513E2B;
constexpr DWORD kProjectionAspect = 0x00E49704;
constexpr DWORD kCurrentCamera = 0x00E80534;
constexpr DWORD kGameplayCamera = 0x00E81070; // camera manager + 0xB80
constexpr DWORD kCutsceneCamera = 0x00E80DE0; // scripted/cutscene camera (id 11)
constexpr DWORD kUiRenderImageBind = 0x005A6F90;
constexpr DWORD kUiRenderImageNameOffset = 0x390;
constexpr DWORD kUiRenderImageScaleXOffset = 0xD0;
constexpr DWORD kUiRenderImageScaleYOffset = 0xD4;
constexpr DWORD kUiPdaBackgroundScaleXOffset = 0xE0;

HMODULE g_module = nullptr;
volatile LONG g_isCredits = 0;
volatile LONG g_isSupportedBaseMovie = 0;
volatile LONG g_movieInitialAspectCaptured = 0;
DWORD g_movieInitialAspect = 0;
DWORD g_movieInitialDisplayAspect = 0;
volatile LONG g_enabled = 1;
BYTE *g_movieStub = nullptr;
BYTE *g_drawStub = nullptr;
BYTE g_movieOriginal[8] = {};
BYTE g_drawOriginal[14] = {};
BYTE g_aspectLabelOriginal[5] = {};
BYTE g_aspectApplyOriginal[42] = {};
BYTE g_setupAspectOriginal[9] = {};
BYTE g_nextBoundOriginal = 0;
BYTE g_previousBoundOriginal = 0;
volatile LONG g_installed = 0;
volatile LONG g_aspectMenuInstalled = 0;
BYTE g_fovCallOriginal[5] = {};
BYTE g_matrixCallOriginal[5] = {};
BYTE g_uiBindOriginal[6] = {};
BYTE *g_uiBindTrampoline = nullptr;
volatile LONG g_lastLoggedCutsceneFovBits = 0;
volatile LONG g_lastLoggedCutsceneCamera = 0;
volatile LONG g_lastLoggedCutsceneAspect = 0;
volatile LONG g_lastLoggedMatrixFovBits = 0;
volatile LONG g_lastLoggedMatrixInputAspectBits = 0;
volatile LONG g_lastLoggedMatrixAspectBits = 0;

const BYTE kMovieExpected[8] = {0x8B,0x4C,0x24,0x04,0x8A,0x44,0x24,0x08};
const BYTE kDrawExpected[14] = {0x6A,0x01,0x51,0x52,0x68,0x00,0x20,0x00,0x00,0xE8,0x65,0xE9,0x11,0x00};
const BYTE kAspectNextExpected[28] = {
    0x83,0x3D,0x18,0xEA,0xED,0x00,0x02,0x73,0x08,0x83,0x05,0x18,0xEA,0xED,
    0x00,0x01,0xC3,0xC7,0x05,0x18,0xEA,0xED,0x00,0x00,0x00,0x00,0x00,0xC3
};
const BYTE kAspectPreviousExpected[28] = {
    0x83,0x3D,0x18,0xEA,0xED,0x00,0x00,0x76,0x08,0x83,0x2D,0x18,0xEA,0xED,
    0x00,0x01,0xC3,0xC7,0x05,0x18,0xEA,0xED,0x00,0x02,0x00,0x00,0x00,0xC3
};
const BYTE kAspectLabelExpected[5] = {0xA1,0x18,0xEA,0xED,0x00};
const BYTE kAspectApplyExpected[42] = {
    0x2B,0xC3,0x74,0x1E,0x83,0xE8,0x01,0x74,0x0F,0x83,0xE8,0x01,0x75,0x1C,
    0xC7,0x44,0x24,0x2C,0x80,0x3E,0x00,0x00,0xEB,0x12,0xC7,0x44,0x24,0x2C,
    0x71,0x45,0x00,0x00,0xEB,0x08,0xC7,0x44,0x24,0x2C,0x15,0x34,0x00,0x00
};
const BYTE kSetupAspectExpected[9] = {0x56,0xE8,0x1B,0xE5,0xFF,0xFF,0x83,0xC4,0x34};
const BYTE kFovCallExpected[5] = {0xE8,0x23,0xC8,0x01,0x00};
const BYTE kMatrixCallExpected[5] = {0xE8,0xA0,0xEB,0xFF,0xFF};
const BYTE kUiBindExpected[6] = {0x81,0xEC,0x94,0x00,0x00,0x00};
const BYTE kFovGetterExpected[29] = {
    0x80,0x3D,0xC8,0xEE,0xE8,0x00,0x00,0x74,0x07,0xD9,0x05,0xC0,0xEE,0xE8,0x00,0xC3,
    0x8B,0x0D,0x34,0x05,0xE8,0x00,0x8B,0x01,0x8B,0x50,0x40,0xFF,0xE2
};

bool WriteChecked(DWORD address, const BYTE *expected, const BYTE *replacement, size_t length, BYTE *saved);
bool RestoreBytes(DWORD address, const BYTE *bytes, size_t length);

void Log(const char *message) {
    char path[MAX_PATH] = {};
    DWORD n = GetTempPathA(MAX_PATH, path);
    if (!n || n >= MAX_PATH - 16) return;
    lstrcatA(path, "TruAspect.log");
    HANDLE file = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char line[640] = {};
    int len = wsprintfA(line, "%04u-%02u-%02u %02u:%02u:%02u.%03u %s\r\n", st.wYear, st.wMonth, st.wDay,
                        st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, message);
    DWORD written = 0;
    WriteFile(file, line, static_cast<DWORD>(len), &written, nullptr);
    CloseHandle(file);
}

using ProjectionFovGetter = float (__cdecl *)();
ProjectionFovGetter g_projectionFovGetter = reinterpret_cast<ProjectionFovGetter>(kProjectionFovGetter);
using ProjectionMatrixBuilder = void (__cdecl *)(float *, float, float, float, float);
ProjectionMatrixBuilder g_projectionMatrixBuilder = reinterpret_cast<ProjectionMatrixBuilder>(0x005129D0);

// Called from the camera FOV getter inside the per-frame projection refresh.
// The renderer command constructor consumes this camera-selected vertical FOV
// and the configured aspect as separate inputs. Preserve the camera's angle;
// changing its tangent here as well would apply the wide aspect twice.
float __cdecl CutsceneProjectionFovHook() {
    const float rawFov = g_projectionFovGetter();
    const DWORD config = *reinterpret_cast<volatile DWORD *>(kGraphicsConfig);
    const DWORD ratio = config ? *reinterpret_cast<volatile DWORD *>(config + kGraphicsAspectOffset) : 0;
    const DWORD camera = *reinterpret_cast<volatile DWORD *>(kCurrentCamera);
    if (!(rawFov > 0.0f) || ratio <= 17777 || ratio > 50000 || camera != kCutsceneCamera) return rawFov;

    // Counter the vertical-minus framing: 1.33x at 21:9, 1.8x at 32:9 (owner-verified values).
    const float multiplier = (ratio >= 30000) ? 1.8f : 1.33f;
    const float fov = rawFov * multiplier;
    DWORD fovBits = 0;
    memcpy(&fovBits, &fov, sizeof(fovBits));
    const LONG previousBits = InterlockedExchange(&g_lastLoggedCutsceneFovBits, static_cast<LONG>(fovBits));
    const LONG previousCamera = InterlockedExchange(&g_lastLoggedCutsceneCamera, static_cast<LONG>(camera));
    const LONG previousAspect = InterlockedExchange(&g_lastLoggedCutsceneAspect, static_cast<LONG>(ratio));
    if (previousBits != static_cast<LONG>(fovBits) || previousCamera != static_cast<LONG>(camera) ||
        previousAspect != static_cast<LONG>(ratio)) {
        char line[192] = {};
        sprintf_s(line, sizeof(line), "cutscene projection input: camera=0x%08X aspect=%.4f rawFov=%.6f scaledFov=%.6f (x%.2f)",
                  camera, static_cast<float>(ratio) / 10000.0f, rawFov, fov, multiplier);
        Log(line);
    }
    return fov;
}

// This is the final perspective-matrix call in the queued renderer command.
// Keep the active cutscene camera's FOV and force only the aspect input to the
// configured ratio. If the renderer already supplied that ratio, multiplier=1.
void __cdecl CutsceneProjectionMatrixHook(float *matrix, float fov, float aspect, float nearPlane, float farPlane) {
    const DWORD config = *reinterpret_cast<volatile DWORD *>(kGraphicsConfig);
    const DWORD ratio = config ? *reinterpret_cast<volatile DWORD *>(config + kGraphicsAspectOffset) : 0;
    const DWORD camera = *reinterpret_cast<volatile DWORD *>(kCurrentCamera);
    const DWORD gameplay = *reinterpret_cast<volatile DWORD *>(kGameplayCamera);
    const float liveFov = g_projectionFovGetter();
    if (camera && camera != gameplay && ratio > 17777 && ratio <= 50000 && aspect > 0.5f && aspect < 10.0f &&
        fabsf(liveFov - fov) < 0.0001f) {
        const float targetAspect = static_cast<float>(ratio) / 10000.0f;
        const float inputAspect = aspect;
        const float multiplier = targetAspect / inputAspect;
        aspect *= multiplier;
        DWORD fovBits = 0, inputAspectBits = 0, aspectBits = 0;
        memcpy(&fovBits, &fov, sizeof(fovBits));
        memcpy(&inputAspectBits, &inputAspect, sizeof(inputAspectBits));
        memcpy(&aspectBits, &aspect, sizeof(aspectBits));
        const LONG oldFov = InterlockedExchange(&g_lastLoggedMatrixFovBits, static_cast<LONG>(fovBits));
        const LONG oldInputAspect = InterlockedExchange(&g_lastLoggedMatrixInputAspectBits, static_cast<LONG>(inputAspectBits));
        const LONG oldAspect = InterlockedExchange(&g_lastLoggedMatrixAspectBits, static_cast<LONG>(aspectBits));
        if (oldFov != static_cast<LONG>(fovBits) || oldInputAspect != static_cast<LONG>(inputAspectBits) ||
            oldAspect != static_cast<LONG>(aspectBits)) {
            char line[192] = {};
            sprintf_s(line, sizeof(line), "cutscene matrix aspect: camera=0x%08X fov=%.6f input=%.4f multiplier=%.6f effective=%.4f",
                      camera, fov, inputAspect, multiplier, aspect);
            Log(line);
        }
    }
    g_projectionMatrixBuilder(matrix, fov, aspect, nearPlane, farPlane);
}

bool InstallCutsceneFovHook() {
    if (memcmp(reinterpret_cast<void *>(kProjectionFovCall), kFovCallExpected, sizeof(kFovCallExpected)) != 0 ||
        memcmp(reinterpret_cast<void *>(kProjectionFovGetter), kFovGetterExpected, sizeof(kFovGetterExpected)) != 0 ||
        memcmp(reinterpret_cast<void *>(kProjectionMatrixCall), kMatrixCallExpected, sizeof(kMatrixCallExpected)) != 0) {
        Log("cutscene FOV monitor refused: projection signatures differ; gameplay and cutscene cameras unchanged");
        return false;
    }
    BYTE replacement[5] = {0xE8,0,0,0,0};
    const DWORD displacement = reinterpret_cast<DWORD>(&CutsceneProjectionFovHook) - (kProjectionFovCall + sizeof(replacement));
    memcpy(replacement + 1, &displacement, sizeof(displacement));
    if (!WriteChecked(kProjectionFovCall, kFovCallExpected, replacement, sizeof(replacement), g_fovCallOriginal)) {
        Log("cutscene FOV monitor refused: projection FOV call could not be redirected");
        return false;
    }
    const DWORD matrixDisplacement = reinterpret_cast<DWORD>(&CutsceneProjectionMatrixHook) - (kProjectionMatrixCall + sizeof(replacement));
    memcpy(replacement + 1, &matrixDisplacement, sizeof(matrixDisplacement));
    if (!WriteChecked(kProjectionMatrixCall, kMatrixCallExpected, replacement, sizeof(replacement), g_matrixCallOriginal)) {
        RestoreBytes(kProjectionFovCall, g_fovCallOriginal, sizeof(g_fovCallOriginal));
        Log("cutscene aspect guard refused: final matrix call could not be redirected; FOV hook rolled back");
        return false;
    }
    Log("installed: per-frame cutscene matrix aspect guard; camera FOV is preserved and aspect is normalized to configured ratio");
    return true;
}

bool WriteChecked(DWORD address, const BYTE *expected, const BYTE *replacement, size_t length, BYTE *saved) {
    if (memcmp(reinterpret_cast<const void *>(address), expected, length) != 0) return false;
    if (saved) memcpy(saved, expected, length);
    DWORD oldProtect = 0;
    if (!VirtualProtect(reinterpret_cast<void *>(address), length, PAGE_EXECUTE_READWRITE, &oldProtect)) return false;
    memcpy(reinterpret_cast<void *>(address), replacement, length);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void *>(address), length);
    DWORD ignored = 0;
    VirtualProtect(reinterpret_cast<void *>(address), length, oldProtect, &ignored);
    return true;
}

bool RestoreBytes(DWORD address, const BYTE *bytes, size_t length) {
    DWORD oldProtect = 0;
    if (!VirtualProtect(reinterpret_cast<void *>(address), length, PAGE_EXECUTE_READWRITE, &oldProtect)) return false;
    memcpy(reinterpret_cast<void *>(address), bytes, length);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void *>(address), length);
    DWORD ignored = 0;
    VirtualProtect(reinterpret_cast<void *>(address), length, oldProtect, &ignored);
    return true;
}

bool WriteJump(DWORD address, const BYTE *expected, size_t length, BYTE *target, BYTE *saved);

extern "C" const char *__cdecl AspectChoiceLabel() {
    const DWORD choice = *reinterpret_cast<volatile DWORD *>(kAspectChoiceGlobal);
    if (choice == 4) return kAspect32Label;
    if (choice == 3) return kAspect21Label;
    if (choice == 2) return reinterpret_cast<const char *>(0x0084A47C); // 16:10
    if (choice == 1) return reinterpret_cast<const char *>(0x0084A484); // 16:9
    return reinterpret_cast<const char *>(0x0084A48C);                 // 4:3
}

// Entry is reached after the caller has loaded the selected aspect index in EAX.
// Preserve the game's stack layout and continue at the first instruction after
// its original three-choice conversion block.
#ifdef _MSC_VER
__declspec(naked) void AspectApplyMap() {
    __asm {
        sub eax, ebx
        cmp eax, 0
        je ratio_4_3
        cmp eax, 1
        je ratio_16_9
        cmp eax, 2
        je ratio_16_10
        cmp eax, 3
        je ratio_64_27
        cmp eax, 4
        je ratio_32_9
        jmp continue_apply
    ratio_4_3:
        mov dword ptr [esp+2Ch], 13333
        jmp continue_apply
    ratio_16_9:
        mov dword ptr [esp+2Ch], 17777
        jmp continue_apply
    ratio_16_10:
        mov dword ptr [esp+2Ch], 16000
        jmp continue_apply
    ratio_64_27:
        mov dword ptr [esp+2Ch], 23703
        jmp continue_apply
    ratio_32_9:
        mov dword ptr [esp+2Ch], 35556
    continue_apply:
        mov ecx, 0479B3Dh
        jmp ecx
    }
}
#else
__attribute__((naked, noinline, used)) void AspectApplyMap() {
    asm(".intel_syntax noprefix\n\t"
        "sub eax, ebx\n\t"
        "cmp eax, 0\n\t"
        "je .Lratio_4_3\n\t"
        "cmp eax, 1\n\t"
        "je .Lratio_16_9\n\t"
        "cmp eax, 2\n\t"
        "je .Lratio_16_10\n\t"
        "cmp eax, 3\n\t"
        "je .Lratio_64_27\n\t"
        "cmp eax, 4\n\t"
        "je .Lratio_32_9\n\t"
        "jmp .Lcontinue_apply\n"
        ".Lratio_4_3:\n\t"
        "mov dword ptr [esp+0x2c], 13333\n\t"
        "jmp .Lcontinue_apply\n"
        ".Lratio_16_9:\n\t"
        "mov dword ptr [esp+0x2c], 17777\n\t"
        "jmp .Lcontinue_apply\n"
        ".Lratio_16_10:\n\t"
        "mov dword ptr [esp+0x2c], 16000\n\t"
        "jmp .Lcontinue_apply\n"
        ".Lratio_64_27:\n\t"
        "mov dword ptr [esp+0x2c], 23703\n\t"
        "jmp .Lcontinue_apply\n"
        ".Lratio_32_9:\n\t"
        "mov dword ptr [esp+0x2c], 35556\n"
        ".Lcontinue_apply:\n\t"
        "mov ecx, 0x479B3D\n\t"
        "jmp ecx\n\t"
        ".att_syntax prefix\n\t");
}
#endif

// The standalone setup dialog and the in-game display screen share this option
// registration path. Existing entries stay in place; append the two ultrawide
// choices before finalizing the combo box.
#ifdef _MSC_VER
__declspec(naked) void AddSetupAspectChoices() {
    __asm {
        push 23703
        push offset kAspect21Label
        push 0417h
        push esi
        mov eax, 051E030h
        call eax
        push 35556
        push offset kAspect32Label
        push 0417h
        push esi
        mov eax, 051E030h
        call eax
        push esi
        mov eax, 051D660h
        call eax
        add esp, 054h
        mov eax, 051F148h
        jmp eax
    }
}
#else
__attribute__((naked, noinline, used)) void AddSetupAspectChoices() {
    asm(".intel_syntax noprefix\n\t"
        "push 23703\n\t"
        "push offset _kAspect21Label\n\t"
        "push 0x417\n\t"
        "push esi\n\t"
        "mov eax, 0x51E030\n\t"
        "call eax\n\t"
        "push 35556\n\t"
        "push offset _kAspect32Label\n\t"
        "push 0x417\n\t"
        "push esi\n\t"
        "mov eax, 0x51E030\n\t"
        "call eax\n\t"
        "push esi\n\t"
        "mov eax, 0x51D660\n\t"
        "call eax\n\t"
        "add esp, 0x54\n\t"
        "mov eax, 0x51F148\n\t"
        "jmp eax\n\t"
        ".att_syntax prefix\n\t");
}
#endif

int ReadConfigInt(const char *section, const char *key, int fallback);

// Setup dialog registration (0x0051F100): stock adds 4:3, 16:9, 16:10 via three FUN_0051E030 calls whose
// pushed (item data, label) pairs sit at fixed offsets. Swap the 16:9 and 16:10 pairs so the combo box lists
// 4:3, 16:10, 16:9, 21:9, 32:9 (ascending width). Item data carries the ratio, so selection and the saved
// AspectRatio value are unaffected. Signature-checked; off with [AspectMenu] SortAscending=0.
void SortSetupAspectChoices() {
    if (ReadConfigInt("AspectMenu", "SortAscending", 1) == 0) { Log("aspect menu: ascending order disabled by INI"); return; }
    constexpr DWORD kBase = 0x0051F100;
    static const BYTE expected[0x39] = {
        0x68,0x15,0x34,0x00,0x00, 0x68,0x8C,0xA4,0x84,0x00, 0x68,0x17,0x04,0x00,0x00, 0x56, 0xE8,0x1B,0xEF,0xFF,0xFF,
        0x68,0x72,0x45,0x00,0x00, 0x68,0x84,0xA4,0x84,0x00, 0x68,0x17,0x04,0x00,0x00, 0x56, 0xE8,0x06,0xEF,0xFF,0xFF,
        0x68,0x80,0x3E,0x00,0x00, 0x68,0x7C,0xA4,0x84,0x00, 0x68,0x17,0x04,0x00,0x00};
    BYTE repl[0x39];
    memcpy(repl, expected, sizeof(repl));
    // call 2 (was 16:9) becomes 16:10; call 3 (was 16:10) becomes 16:9
    const BYTE d2[4] = {0x80,0x3E,0x00,0x00}, s2[4] = {0x7C,0xA4,0x84,0x00};
    const BYTE d3[4] = {0x72,0x45,0x00,0x00}, s3[4] = {0x84,0xA4,0x84,0x00};
    memcpy(repl + 0x16, d2, 4); memcpy(repl + 0x1B, s2, 4);
    memcpy(repl + 0x2B, d3, 4); memcpy(repl + 0x30, s3, 4);
    static BYTE saved[0x39] = {};
    if (WriteChecked(kBase, expected, repl, sizeof(repl), saved)) Log("installed: setup dialog aspect list ordered 4:3, 16:10, 16:9, 21:9, 32:9");
    else Log("aspect menu: setup list reorder skipped (signature differs)");
}

// In-game display selector: the stored choice index keeps its meaning (0=4:3, 1=16:9, 2=16:10, 3=21:9, 4=32:9), so saved
// settings, the apply mapping and the label resolver stay untouched. Only the next/previous cycle order changes to
// 4:3, 16:10, 16:9, 21:9, 32:9 (index sequence 0, 2, 1, 3, 4). Both original routines only modify the index global.
extern "C" void __cdecl AspectCycleNext() {
    static const DWORD order[5] = {0, 2, 1, 3, 4};
    volatile DWORD *g = reinterpret_cast<volatile DWORD *>(kAspectChoiceGlobal);
    DWORD p = 0; for (DWORD i = 0; i < 5; ++i) if (order[i] == *g) p = i;
    *g = order[(p + 1) % 5];
}
extern "C" void __cdecl AspectCyclePrevious() {
    static const DWORD order[5] = {0, 2, 1, 3, 4};
    volatile DWORD *g = reinterpret_cast<volatile DWORD *>(kAspectChoiceGlobal);
    DWORD p = 0; for (DWORD i = 0; i < 5; ++i) if (order[i] == *g) p = i;
    *g = order[(p + 4) % 5];
}
BYTE g_cycleNextOriginal[5] = {}, g_cyclePrevOriginal[5] = {};
void SortInGameAspectCycle() {
    if (ReadConfigInt("AspectMenu", "SortAscending", 1) == 0) return;
    const bool a = WriteJump(kAspectNext, kAspectNextExpected, 5, reinterpret_cast<BYTE *>(&AspectCycleNext), g_cycleNextOriginal);
    const bool b = a && WriteJump(kAspectPrevious, kAspectPreviousExpected, 5, reinterpret_cast<BYTE *>(&AspectCyclePrevious), g_cyclePrevOriginal);
    if (a && !b) RestoreBytes(kAspectNext, g_cycleNextOriginal, 5);
    Log((a && b) ? "installed: in-game aspect selector cycles 4:3, 16:10, 16:9, 21:9, 32:9" : "aspect menu: in-game cycle reorder skipped");
}

// FUN_00478250: maps the configured AspectRatio (float, 1/10000 units, first stack arg, cdecl) to the selector index by
// nearest of the three stock ratios, so 21:9 / 32:9 re-synced to index 1 (16:9) whenever display settings were revisited.
// Same contract with all five choices: 0=4:3 (13333), 1=16:9 (17777), 2=16:10 (16000), 3=21:9 (23703), 4=32:9 (35556).
extern "C" int __cdecl AspectIndexNearest(float ratio) {
    static const float table[5] = {13333.0f, 17777.0f, 16000.0f, 23703.0f, 35556.0f};
    int best = 0; float bestDiff = 1.0e9f;
    for (int i = 0; i < 5; ++i) {
        float d = ratio - table[i]; if (d < 0) d = -d;
        if (d < bestDiff) { bestDiff = d; best = i; }
    }
    return best;
}
const BYTE kAspectIndexExpected[5] = {0x83, 0xEC, 0x0C, 0xD9, 0x05};
BYTE g_aspectIndexOriginal[5] = {};
void FixAspectIndexResync() {
    if (ReadConfigInt("AspectMenu", "RememberUltrawide", 1) == 0) return;
    const bool ok = WriteJump(0x00478250, kAspectIndexExpected, 5, reinterpret_cast<BYTE *>(&AspectIndexNearest), g_aspectIndexOriginal);
    Log(ok ? "installed: display settings remember 21:9 / 32:9 (ratio->selector index covers all five choices)" : "aspect menu: ratio->index fix skipped (signature differs)");
}

bool InstallAspectMenuHooks() {
    if (memcmp(reinterpret_cast<void *>(kAspectNext), kAspectNextExpected, sizeof(kAspectNextExpected)) != 0 ||
        memcmp(reinterpret_cast<void *>(kAspectPrevious), kAspectPreviousExpected, sizeof(kAspectPreviousExpected)) != 0 ||
        memcmp(reinterpret_cast<void *>(kAspectLabel), kAspectLabelExpected, sizeof(kAspectLabelExpected)) != 0 ||
        memcmp(reinterpret_cast<void *>(kAspectApplyMap), kAspectApplyExpected, sizeof(kAspectApplyExpected)) != 0 ||
        memcmp(reinterpret_cast<void *>(kSetupAspectTail), kSetupAspectExpected, sizeof(kSetupAspectExpected)) != 0) {
        Log("aspect menu refused: one or more executable signatures differ; no selector patches installed");
        return false;
    }

    const BYTE maxChoice = 4;
    if (!WriteChecked(kAspectNext + 6, kAspectNextExpected + 6, &maxChoice, 1, &g_nextBoundOriginal) ||
        !WriteChecked(kAspectPrevious + 0x17, kAspectPreviousExpected + 0x17, &maxChoice, 1, &g_previousBoundOriginal)) {
        if (g_nextBoundOriginal) RestoreBytes(kAspectNext + 6, &g_nextBoundOriginal, 1);
        Log("aspect menu refused: failed to extend selector bounds");
        return false;
    }

    bool labelInstalled = false, applyInstalled = false, setupInstalled = false;
    labelInstalled = WriteJump(kAspectLabel, kAspectLabelExpected, sizeof(kAspectLabelExpected),
                               reinterpret_cast<BYTE *>(&AspectChoiceLabel), g_aspectLabelOriginal);
    if (labelInstalled) {
        applyInstalled = WriteJump(kAspectApplyMap, kAspectApplyExpected, sizeof(kAspectApplyExpected),
                                   reinterpret_cast<BYTE *>(&AspectApplyMap), g_aspectApplyOriginal);
    }
    if (applyInstalled) {
        setupInstalled = WriteJump(kSetupAspectTail, kSetupAspectExpected, sizeof(kSetupAspectExpected),
                                   reinterpret_cast<BYTE *>(&AddSetupAspectChoices), g_setupAspectOriginal);
    }
    if (!labelInstalled || !applyInstalled || !setupInstalled) {
        if (labelInstalled) RestoreBytes(kAspectLabel, g_aspectLabelOriginal, sizeof(g_aspectLabelOriginal));
        if (applyInstalled) RestoreBytes(kAspectApplyMap, g_aspectApplyOriginal, sizeof(g_aspectApplyOriginal));
        if (setupInstalled) RestoreBytes(kSetupAspectTail, g_setupAspectOriginal, sizeof(g_setupAspectOriginal));
        RestoreBytes(kAspectNext + 6, &g_nextBoundOriginal, 1);
        RestoreBytes(kAspectPrevious + 0x17, &g_previousBoundOriginal, 1);
        Log("aspect menu refused: hook installation failed; partial selector writes rolled back");
        return false;
    }
    SortSetupAspectChoices();
    SortInGameAspectCycle();
    FixAspectIndexResync();
    InterlockedExchange(&g_aspectMenuInstalled, 1);
    Log("installed: 4:3, 16:9, 16:10, 21:9 (64:27), 32:9 selector choices and AspectRatio mapping");
    return true;
}

bool IsCreditName(const char *name) {
    if (!name) return false;
    for (const char *p = name; *p; ++p) {
        if ((p[0] == 'c' || p[0] == 'C') &&
            (p[1] == 'r' || p[1] == 'R') &&
            (p[2] == 'e' || p[2] == 'E') &&
            (p[3] == 'd' || p[3] == 'D') &&
            (p[4] == 'i' || p[4] == 'I') &&
            (p[5] == 't' || p[5] == 'T')) return true;
    }
    return false;
}

bool IsSupportedBaseMovie(const char *name) {
    if (!name) return false;
    const char *base = name;
    for (const char *p = name; *p; ++p) if (*p == '\\' || *p == '/') base = p + 1;
    static const char *names[] = {"prevontr", "medsea_loop", "intro", "explode"};
    for (const char *candidate : names) {
        size_t i = 0;
        while (base[i] && candidate[i] &&
               (base[i] == candidate[i] || (base[i] | 0x20) == candidate[i])) ++i;
        if (!base[i] && !candidate[i]) return true;
    }
    return false;
}

extern "C" void __cdecl RecordMovieName(const char *name) {
    const LONG credits = IsCreditName(name) ? 1 : 0;
    const LONG supportedBase = IsSupportedBaseMovie(name) && !credits ? 1 : 0;
    InterlockedExchange(&g_isCredits, credits);
    InterlockedExchange(&g_isSupportedBaseMovie, supportedBase);
    InterlockedExchange(&g_movieInitialAspectCaptured, 0);
    char line[256] = {};
    wsprintfA(line, "movie open: %.160s; credits=%ld; supported_base=%ld", name ? name : "(null)", credits, supportedBase);
    Log(line);
}

extern "C" void __cdecl ApplyMovieCrop(DWORD *quad) {
    if (!quad || !InterlockedCompareExchange(&g_isSupportedBaseMovie,0,0)) return;
    // The projection path reads this integer from the graphics config and
    // converts it to a float every frame.  Read the same canonical setting:
    // unlike the UI cache, it changes immediately when ApplySettings succeeds.
    const DWORD config = *reinterpret_cast<volatile DWORD *>(kGraphicsConfig);
    const DWORD ratio = config ? *reinterpret_cast<volatile DWORD *>(config + kGraphicsAspectOffset) : 0;
    const float configuredAspect = static_cast<float>(ratio) / 10000.0f;
    DWORD configuredDisplayAspect = 0;
    memcpy(&configuredDisplayAspect, &configuredAspect, sizeof(configuredDisplayAspect));
    if (!InterlockedCompareExchange(&g_movieInitialAspectCaptured,1,0)) {
        g_movieInitialAspect = *reinterpret_cast<volatile DWORD *>(kMovieAspect);
        g_movieInitialDisplayAspect = *reinterpret_cast<volatile DWORD *>(kDisplayAspect);
    }
    if (ratio <= 20000 || ratio > 50000) {
        // Restore stock movie framing if the owner switches back to a stock ratio
        // during this same clip. Credits and other movies never enter this path.
        *reinterpret_cast<volatile DWORD *>(kMovieAspect) = g_movieInitialAspect;
        // Source stays the movie's native 16:9; destination must follow the
        // current stock display ratio (4:3, 16:10, or 16:9), not the aspect
        // that happened to be selected when this movie opened.
        *reinterpret_cast<volatile DWORD *>(kDisplayAspect) =
            ratio ? configuredDisplayAspect : g_movieInitialDisplayAspect;
        quad[0x14/4] = 0x00000000;
        quad[0x34/4] = 0x00000000;
        quad[0x54/4] = 0x3F800000;
        quad[0x74/4] = 0x3F800000;
        return;
    }
    // These base non-credit FMVs have a 64:27 active image inside a 16:9 frame.
    // Keep that shape on 32:9, where the game will pillarbox the unused sides.
    const DWORD topV = 0x3E000000;    // 0.125f
    const DWORD bottomV = 0x3F600000; // 0.875f
    DWORD movieAspect = 0;
    DWORD displayAspect = 0;
    memcpy(&movieAspect, &configuredAspect, sizeof(movieAspect));
    memcpy(&displayAspect, &configuredAspect, sizeof(displayAspect));
    if (ratio >= 30000) movieAspect = kAspect64_27Bits;
    *reinterpret_cast<volatile DWORD *>(kMovieAspect) = movieAspect;
    *reinterpret_cast<volatile DWORD *>(kDisplayAspect) = displayAspect;
    quad[0x14/4] = topV;
    quad[0x34/4] = topV;
    quad[0x54/4] = bottomV;
    quad[0x74/4] = bottomV;
}

void Emit(BYTE *out, size_t &used, const BYTE *bytes, size_t count) {
    memcpy(out + used, bytes, count);
    used += count;
}
void Emit8(BYTE *out, size_t &used, BYTE value) { out[used++] = value; }
void Emit32(BYTE *out, size_t &used, DWORD value) {
    memcpy(out + used, &value, sizeof(value));
    used += sizeof(value);
}
void PatchRel32(BYTE *out, size_t field, size_t next, DWORD target) {
    const DWORD displacement = target - (reinterpret_cast<DWORD>(out) + static_cast<DWORD>(next));
    memcpy(out + field, &displacement, sizeof(displacement));
}

size_t BuildMovieEntryStub(BYTE *out) {
    size_t n = 0;
    Emit8(out,n,0x9C);                         // pushfd
    Emit8(out,n,0x60);                         // pushad
    const BYTE pushName[] = {0xFF,0x74,0x24,0x28}; // original arg1 after pushfd/pushad
    Emit(out,n,pushName,sizeof(pushName));
    Emit8(out,n,0xB8); Emit32(out,n,reinterpret_cast<DWORD>(&RecordMovieName)); // mov eax,helper
    Emit(out,n,reinterpret_cast<const BYTE *>("\xFF\xD0\x83\xC4\x04\x61\x9D"),7); // call; cleanup; popad; popfd
    Emit(out,n,kMovieExpected,sizeof(kMovieExpected)); // replay overwritten entry instructions
    Emit8(out,n,0xE9);
    const size_t rel = n; Emit32(out,n,0);
    PatchRel32(out,rel,n,kMovieEntry + sizeof(kMovieExpected));
    return n;
}

size_t BuildDrawStub(BYTE *out) {
    size_t n = 0;
    const BYTE saveAndPassQuad[] = {0x9C,0x60,0x51,0xB8}; // pushfd, pushad, push ecx, mov eax,helper
    Emit(out,n,saveAndPassQuad,sizeof(saveAndPassQuad));
    Emit32(out,n,reinterpret_cast<DWORD>(&ApplyMovieCrop));
    const BYTE callHelper[] = {0xFF,0xD0,0x83,0xC4,0x04,0x61,0x9D}; // call; clean; popad; popfd
    Emit(out,n,callHelper,sizeof(callHelper));
    const BYTE originalCall[] = {0x6A,0x01,0x51,0x52,0x68,0x00,0x20,0x00,0x00}; Emit(out,n,originalCall,sizeof(originalCall));
    Emit8(out,n,0xE8); const size_t callRel=n; Emit32(out,n,0);
    const DWORD callNext = reinterpret_cast<DWORD>(out) + static_cast<DWORD>(n);
    const DWORD callDisp = kDrawFunction - callNext; memcpy(out + callRel,&callDisp,4);
    Emit8(out,n,0xE9); const size_t retRel=n; Emit32(out,n,0);
    PatchRel32(out,retRel,n,kReturnAfterDraw);
    return n;
}

bool WriteJump(DWORD address, const BYTE *expected, size_t length, BYTE *target, BYTE *saved) {
    if (length < 5 || memcmp(reinterpret_cast<const void *>(address), expected, length) != 0) return false;
    memcpy(saved, expected, length);
    BYTE patch[64] = {};
    if (length > sizeof(patch)) return false;
    patch[0] = 0xE9;
    const DWORD displacement = reinterpret_cast<DWORD>(target) - (address + 5);
    memcpy(patch + 1, &displacement, 4);
    for (size_t i=5; i<length; ++i) patch[i] = 0x90;
    DWORD oldProtect = 0;
    if (!VirtualProtect(reinterpret_cast<void *>(address), length, PAGE_EXECUTE_READWRITE, &oldProtect)) return false;
    memcpy(reinterpret_cast<void *>(address), patch, length);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void *>(address), length);
    DWORD ignored = 0;
    VirtualProtect(reinterpret_cast<void *>(address), length, oldProtect, &ignored);
    return true;
}

int ReadConfigInt(const char *section, const char *key, int fallback) {
    char module[MAX_PATH] = {};
    if (!GetModuleFileNameA(g_module,module,MAX_PATH)) return fallback;
    char *slash = strrchr(module,'\\');
    if (!slash) return fallback;
    strcpy_s(slash+1,MAX_PATH-static_cast<size_t>(slash+1-module),"TruAspect.ini");
    return static_cast<int>(GetPrivateProfileIntA(section,key,fallback,module));
}

bool ReadConfig() {
    return ReadConfigInt("FMV", "UltrawideCrop", 1) != 0;
}

using UiRenderImageBindFn = void (__fastcall *)(void *);
UiRenderImageBindFn g_uiRenderImageBindOriginal = nullptr;

bool StartsWithCaseInsensitive(const char *str, const char *prefix) {
    if (!str || !prefix) return false;
    for (size_t i = 0; prefix[i]; ++i) {
        char a = str[i];
        char b = prefix[i];
        if (!a) return false;
        if (a >= 'A' && a <= 'Z') a = static_cast<char>(a + ('a' - 'A'));
        if (b >= 'A' && b <= 'Z') b = static_cast<char>(b + ('a' - 'A'));
        if (a != b) return false;
    }
    return true;
}

// v17: bind-time writes do not reach the drawn image (the render child is built from
// the stock values first). Keep a registry of live loading_bg_/outfit_/PDA objects and
// re-apply their scale every tick, checking vtable and name before each write.
constexpr DWORD kUiRenderImageVtable = 0x00852E1C;
constexpr int kUiRegistrySize = 64;
// Stock +0xE0 for every outfit preview object (verified live 2026-11-30). The drawn outfit
// squish is this value times (16:9)/aspect: 0.16 -> 0.08 at 32:9, matching the owner's edit.
constexpr float kOutfitStockE0 = 0.16f;
struct UiRegEntry { volatile LONG obj; volatile LONG kind; };
UiRegEntry g_uiRegistry[kUiRegistrySize] = {};

void RegisterUiObject(DWORD obj, LONG kind) {
    int empty = -1;
    for (int i = 0; i < kUiRegistrySize; ++i) {
        const LONG cur = g_uiRegistry[i].obj;
        if (cur == static_cast<LONG>(obj)) { InterlockedExchange(&g_uiRegistry[i].kind, kind); return; }
        if (!cur && empty < 0) empty = i;
    }
    if (empty < 0) return;
    InterlockedExchange(&g_uiRegistry[empty].kind, kind);
    InterlockedExchange(&g_uiRegistry[empty].obj, static_cast<LONG>(obj));
}

// ---------------------------------------------------------------------------------
// v23: PDA background art swap (21:9 and 32:9 only; every other ratio stays stock).
// The 1280x720 PDA background texture (found by content match against the stock image)
// has its pixels replaced in place with an external PNG, squeezed to 1280x720 so the
// full-width stretch at 21:9 un-squeezes it. At 32:9 the same art is shown at 21:9 width
// (E0 = 23703/ratio) with black side bars, so nothing is distorted. If anything is missing
// or fails, the v22 behaviour is used unchanged. [PdaBackground] Enable=0 turns it all off.
// ---------------------------------------------------------------------------------
constexpr int kPdaW = 1280, kPdaH = 720;
constexpr DWORD kPdaSetTextureSlot = 65;
volatile LONG g_pdaActive = 0;       // a live pda_bg_1280 UIRenderImage exists
volatile LONG g_pdaNeedVerify = 0;   // PDA just (re)opened: re-verify the tracked texture
volatile LONG g_pdaArtApplied = 0;   // tracked texture currently holds the external art
volatile LONG g_pdaFeatureOn = 0;    // enabled and both images loaded
volatile LONG g_pdaArtVersion = 0;
LONG g_pdaAppliedVersion = -1;
CRITICAL_SECTION g_pdaLock;
uint32_t *g_pdaArt = nullptr, *g_pdaBackup = nullptr;
char g_pdaArtPath[MAX_PATH] = {};
IDirect3DBaseTexture9 *g_pdaTex = nullptr;
struct PdaReject { void *p; DWORD t; };
PdaReject g_pdaRej[32] = {};
void *g_pdaSeen[64] = {};
typedef HRESULT (__stdcall *SetTextureFn)(IDirect3DDevice9 *, DWORD, IDirect3DBaseTexture9 *);
SetTextureFn g_setTextureOriginal = nullptr;

bool PdaWantArt() {
    if (!InterlockedCompareExchange(&g_pdaFeatureOn, 0, 0) || !g_pdaArt) return false;
    const DWORD config = *reinterpret_cast<volatile DWORD *>(kGraphicsConfig);
    const DWORD ratio = config ? *reinterpret_cast<volatile DWORD *>(config + kGraphicsAspectOffset) : 0;
    return ratio > 20000 && ratio <= 50000;
}

// Mean abs BGR difference over a 12x8 grid of sample points.
// The stock PDA background is recognised by these 96 sampled pixels (B,G,R) only; no image of the
// game art is read from disk or shipped. Sample point (i,j) is x=(2i+1)*1280/24, y=(2j+1)*720/16.
const BYTE kPdaStockSig[96][3] = {
    {65,57,48}, {64,57,48}, {41,41,44}, {41,41,44}, {41,41,44}, {41,41,44}, {41,41,44}, {41,41,44},
    {41,41,44}, {41,41,44}, {60,54,45}, {61,55,45}, {15,15,15}, {58,50,43}, {32,24,20}, {25,19,16},
    {31,22,20}, {24,17,15}, {24,18,15}, {24,19,15}, {24,17,15}, {25,19,15}, {63,55,47}, {15,15,15},
    {10,10,10}, {28,28,25}, {16,13,10}, {12,10,8}, {12,10,8}, {12,10,8}, {12,10,8}, {12,10,8},
    {13,11,8}, {16,13,10}, {25,25,23}, {10,10,10}, {5,5,5}, {30,28,26}, {2,1,1}, {2,1,1},
    {2,1,1}, {2,1,1}, {2,1,1}, {3,1,1}, {2,1,1}, {2,1,1}, {30,28,26}, {5,5,5},
    {3,3,3}, {34,31,28}, {5,4,3}, {5,4,3}, {5,4,3}, {7,5,4}, {5,4,3}, {5,4,3},
    {5,4,3}, {5,4,3}, {30,26,25}, {3,3,3}, {10,10,10}, {30,29,26}, {15,12,10}, {18,14,12},
    {14,11,9}, {14,11,9}, {14,11,9}, {14,11,9}, {14,11,9}, {15,12,10}, {33,31,27}, {10,10,10},
    {17,17,17}, {28,27,25}, {255,173,125}, {255,173,125}, {255,173,125}, {255,173,125}, {255,173,125}, {255,173,125},
    {255,173,125}, {255,173,125}, {24,24,22}, {17,17,17}, {22,21,19}, {108,52,18}, {20,20,17}, {19,18,17},
    {20,20,18}, {22,23,20}, {20,19,18}, {20,20,18}, {19,19,17}, {20,19,18}, {22,22,20}, {22,22,20},
};

float PdaSignatureDiffSig(const BYTE *bits, int pitch, const BYTE (*sig)[3]) {
    float sum = 0.0f; int n = 0;
    for (int j = 0; j < 8; ++j) for (int i = 0; i < 12; ++i) {
        const int x = (i * 2 + 1) * kPdaW / 24, y = (j * 2 + 1) * kPdaH / 16;
        const BYTE *a = bits + y * pitch + x * 4;
        const BYTE *b = sig[j * 12 + i];
        sum += (fabsf(float(a[0]) - b[0]) + fabsf(float(a[1]) - b[1]) + fabsf(float(a[2]) - b[2])) / 3.0f; ++n;
    }
    return sum / n;
}

// Same comparison against a full image (used for the external art, which the user supplies).
float PdaSignatureDiff(const BYTE *bits, int pitch, const uint32_t *ref) {
    BYTE sig[96][3];
    for (int j = 0; j < 8; ++j) for (int i = 0; i < 12; ++i) {
        const int x = (i * 2 + 1) * kPdaW / 24, y = (j * 2 + 1) * kPdaH / 16;
        const BYTE *b = reinterpret_cast<const BYTE *>(ref + y * kPdaW + x);
        sig[j * 12 + i][0] = b[0]; sig[j * 12 + i][1] = b[1]; sig[j * 12 + i][2] = b[2];
    }
    return PdaSignatureDiffSig(bits, pitch, sig);
}

bool PdaWriteTexture(IDirect3DBaseTexture9 *tex, const uint32_t *src) {
    D3DLOCKED_RECT lr = {};
    if (FAILED(static_cast<IDirect3DTexture9 *>(tex)->LockRect(0, &lr, nullptr, 0))) return false;
    for (int y = 0; y < kPdaH; ++y)
        memcpy(static_cast<BYTE *>(lr.pBits) + y * lr.Pitch, src + y * kPdaW, kPdaW * 4);
    static_cast<IDirect3DTexture9 *>(tex)->UnlockRect(0);
    return true;
}

void PdaApplyDesired() {
    const bool want = PdaWantArt();
    EnterCriticalSection(&g_pdaLock);
    const LONG ver = g_pdaArtVersion;
    if (want && g_pdaArt && (!g_pdaArtApplied || g_pdaAppliedVersion != ver)) {
        if (PdaWriteTexture(g_pdaTex, g_pdaArt)) {
            g_pdaAppliedVersion = ver; InterlockedExchange(&g_pdaArtApplied, 1);
            Log("pda art: external image written into PDA background texture");
        } else Log("pda art: texture write failed (stock kept)");
    } else if (!want && g_pdaArtApplied && g_pdaBackup) {
        if (PdaWriteTexture(g_pdaTex, g_pdaBackup)) { InterlockedExchange(&g_pdaArtApplied, 0); Log("pda art: stock image restored (ratio not ultrawide)"); }
    }
    LeaveCriticalSection(&g_pdaLock);
}

void PdaInspect(IDirect3DBaseTexture9 *tex) {
    if (tex == g_pdaTex) {
        if (InterlockedExchange(&g_pdaNeedVerify, 0)) {
            D3DLOCKED_RECT lr = {};
            if (SUCCEEDED(static_cast<IDirect3DTexture9 *>(tex)->LockRect(0, &lr, nullptr, D3DLOCK_READONLY))) {
                const float dStock = PdaSignatureDiffSig(static_cast<BYTE *>(lr.pBits), lr.Pitch, kPdaStockSig);
                const float dArt = g_pdaArt ? PdaSignatureDiff(static_cast<BYTE *>(lr.pBits), lr.Pitch, g_pdaArt) : 999.0f;
                static_cast<IDirect3DTexture9 *>(tex)->UnlockRect(0);
                if (dStock <= 5.0f) InterlockedExchange(&g_pdaArtApplied, 0);
                else if (dArt <= 5.0f && g_pdaBackup) InterlockedExchange(&g_pdaArtApplied, 1);
                else { g_pdaTex = nullptr; InterlockedExchange(&g_pdaArtApplied, 0); Log("pda art: tracked texture no longer matches; tracking dropped"); return; }
            } else { g_pdaTex = nullptr; InterlockedExchange(&g_pdaArtApplied, 0); return; }
        }
        PdaApplyDesired();
        return;
    }
    const DWORD now = GetTickCount();
    for (auto &r : g_pdaRej) if (r.p == tex && now - r.t < 500) return;
    {   // diagnostic: describe every distinct texture seen while the PDA is open
        bool seen = false;
        for (auto &p : g_pdaSeen) if (p == tex) { seen = true; break; }
        if (!seen) {
            for (auto &p : g_pdaSeen) if (!p) { p = tex; break; }
            char line[200] = {};
            if (tex->GetType() == D3DRTYPE_TEXTURE) {
                D3DSURFACE_DESC sd = {};
                static_cast<IDirect3DTexture9 *>(tex)->GetLevelDesc(0, &sd);
                sprintf_s(line, sizeof(line), "pda art: tex %p %ux%u fmt=%d pool=%d usage=0x%lX levels=%lu", static_cast<void *>(tex),
                          sd.Width, sd.Height, static_cast<int>(sd.Format), static_cast<int>(sd.Pool), sd.Usage, tex->GetLevelCount());
            } else sprintf_s(line, sizeof(line), "pda art: tex %p type=%d", static_cast<void *>(tex), static_cast<int>(tex->GetType()));
            Log(line);
        }
    }
    if (tex->GetType() != D3DRTYPE_TEXTURE) return;
    IDirect3DTexture9 *t = static_cast<IDirect3DTexture9 *>(tex);
    D3DSURFACE_DESC d = {};
    if (FAILED(t->GetLevelDesc(0, &d)) || d.Width != kPdaW || d.Height != kPdaH ||
        (d.Format != D3DFMT_A8R8G8B8 && d.Format != D3DFMT_X8R8G8B8)) return;
    D3DLOCKED_RECT lr = {};
    bool match = false; float diff = 999.0f;
    if (SUCCEEDED(t->LockRect(0, &lr, nullptr, D3DLOCK_READONLY))) {
        diff = PdaSignatureDiffSig(static_cast<BYTE *>(lr.pBits), lr.Pitch, kPdaStockSig);
        if (diff <= 5.0f) {
            match = true;
            if (!g_pdaBackup) g_pdaBackup = static_cast<uint32_t *>(malloc(kPdaW * kPdaH * 4));
            if (g_pdaBackup) for (int y = 0; y < kPdaH; ++y)
                memcpy(g_pdaBackup + y * kPdaW, static_cast<BYTE *>(lr.pBits) + y * lr.Pitch, kPdaW * 4);
            else match = false;
        }
        t->UnlockRect(0);
    } else {
        Log("pda art: 1280x720 texture is not lockable (default pool?); cannot swap");
    }
    if (match) {
        g_pdaTex = tex; InterlockedExchange(&g_pdaArtApplied, 0); g_pdaAppliedVersion = -1;
        char line[160] = {};
        sprintf_s(line, sizeof(line), "pda art: PDA background texture found %p (levels=%lu fmt=%d diff=%.2f)",
                  static_cast<void *>(tex), t->GetLevelCount(), static_cast<int>(d.Format), diff);
        Log(line);
        PdaApplyDesired();
    } else {
        int slot = 0;
        for (int i = 0; i < 32; ++i) { if (!g_pdaRej[i].p || now - g_pdaRej[i].t >= 500) { slot = i; break; } }
        g_pdaRej[slot].p = tex; g_pdaRej[slot].t = now;
        if (diff < 999.0f) {
            char line[128] = {};
            sprintf_s(line, sizeof(line), "pda art: 1280x720 candidate %p rejected (diff=%.2f)", static_cast<void *>(tex), diff);
            Log(line);
        }
    }
}

HRESULT __stdcall PdaSetTextureHook(IDirect3DDevice9 *dev, DWORD stage, IDirect3DBaseTexture9 *tex) {
    static volatile LONG calls = 0, activeCalls = 0;
    const LONG c = InterlockedIncrement(&calls);
    if (InterlockedCompareExchange(&g_pdaActive, 0, 0)) {
        const LONG a = InterlockedIncrement(&activeCalls);
        if (a == 1 || a == 50 || a == 500) {
            char line[160] = {};
            sprintf_s(line, sizeof(line), "pda art: SetTexture calls while PDA active=%ld (total=%ld featureOn=%ld)", a, c, g_pdaFeatureOn);
            Log(line);
        }
    } else if (c == 1 || c == 5000 || c == 100000) {
        char line[96] = {};
        sprintf_s(line, sizeof(line), "pda art: SetTexture hook alive, total calls=%ld", c);
        Log(line);
    }
    if (tex && InterlockedCompareExchange(&g_pdaFeatureOn, 0, 0) && InterlockedCompareExchange(&g_pdaActive, 0, 0))
        PdaInspect(tex);
    return g_setTextureOriginal(dev, stage, tex);
}

bool PdaLoadBgra(const char *path, uint32_t *out) {
    wchar_t wide[MAX_PATH] = {};
    if (!MultiByteToWideChar(CP_ACP, 0, path, -1, wide, MAX_PATH)) return false;
    IWICImagingFactory *fac = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory,
                                reinterpret_cast<void **>(&fac))) || !fac) return false;
    IWICBitmapDecoder *dec = nullptr; IWICBitmapFrameDecode *frame = nullptr;
    IWICFormatConverter *conv = nullptr; IWICBitmapScaler *scl = nullptr;
    bool ok = false;
    if (SUCCEEDED(fac->CreateDecoderFromFilename(wide, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
        SUCCEEDED(dec->GetFrame(0, &frame)) && SUCCEEDED(fac->CreateFormatConverter(&conv)) &&
        SUCCEEDED(conv->Initialize(frame, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
        UINT w = 0, h = 0; conv->GetSize(&w, &h);
        if (w == kPdaW && h == kPdaH) {
            ok = SUCCEEDED(conv->CopyPixels(nullptr, kPdaW * 4, kPdaW * kPdaH * 4, reinterpret_cast<BYTE *>(out)));
        } else if (SUCCEEDED(fac->CreateBitmapScaler(&scl)) &&
                   SUCCEEDED(scl->Initialize(conv, kPdaW, kPdaH, WICBitmapInterpolationModeFant))) {
            ok = SUCCEEDED(scl->CopyPixels(nullptr, kPdaW * 4, kPdaW * kPdaH * 4, reinterpret_cast<BYTE *>(out)));
        }
    }
    if (scl) scl->Release(); if (conv) conv->Release(); if (frame) frame->Release();
    if (dec) dec->Release(); fac->Release();
    if (ok) for (int i = 0; i < kPdaW * kPdaH; ++i) out[i] |= 0xFF000000u;
    return ok;
}

bool PdaFileTime(const char *path, FILETIME *ft) {
    WIN32_FILE_ATTRIBUTE_DATA a = {};
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &a)) return false;
    *ft = a.ftLastWriteTime; return true;
}

// (Re)loads the art whenever the PNG changes on disk,
// so a different background can be tried without restarting the game.
DWORD WINAPI PdaAssetThread(LPVOID) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    FILETIME last = {};
    bool loadedOnce = false, warned = false;
    for (;;) {
        FILETIME now = {};
        if (PdaFileTime(g_pdaArtPath, &now)) {
            if (!loadedOnce || CompareFileTime(&now, &last) != 0) {
                Sleep(150); // let a copy finish
                uint32_t *art = static_cast<uint32_t *>(malloc(kPdaW * kPdaH * 4));
                if (art && PdaLoadBgra(g_pdaArtPath, art)) {
                    EnterCriticalSection(&g_pdaLock);
                    uint32_t *old = g_pdaArt; g_pdaArt = art;
                    InterlockedIncrement(&g_pdaArtVersion);
                    LeaveCriticalSection(&g_pdaLock);
                    last = now; loadedOnce = true; warned = false; art = nullptr;
                    InterlockedExchange(&g_pdaFeatureOn, 1);
                    Log("pda art: external image loaded");
                    (void)old; // old buffer intentionally leaked (render thread may still read it); tiny and rare
                } else if (!warned) {
                    warned = true; last = now;
                    char line[400] = {};
                    sprintf_s(line, sizeof(line), "pda art: could not decode %s", g_pdaArtPath);
                    Log(line);
                }
                if (art) free(art);
            }
        } else if (!warned) {
            warned = true;
            char line[400] = {};
            sprintf_s(line, sizeof(line), "pda art: image not found (%s); stock PDA behaviour", g_pdaArtPath);
            Log(line);
        }
        Sleep(500);
    }
    return 0;
}

bool PdaResolvePath(const char *key, const char *fallback, char *out) {
    char module[MAX_PATH] = {};
    if (!GetModuleFileNameA(g_module, module, MAX_PATH)) return false;
    char *slash = strrchr(module, '\\');
    if (!slash) return false;
    char ini[MAX_PATH] = {}, rel[MAX_PATH] = {};
    strcpy_s(ini, MAX_PATH, module); strcpy_s(ini + (slash + 1 - module), MAX_PATH - static_cast<size_t>(slash + 1 - module), "TruAspect.ini");
    GetPrivateProfileStringA("PdaBackground", key, fallback, rel, MAX_PATH, ini);
    if (rel[1] == ':' || rel[0] == '\\') strcpy_s(out, MAX_PATH, rel);
    else { *(slash + 1) = 0; sprintf_s(out, MAX_PATH, "%s%s", module, rel); }
    return true;
}

DWORD WINAPI PdaHookThread(LPVOID) {
    InitializeCriticalSection(&g_pdaLock);
    if (ReadConfigInt("PdaBackground", "Enable", 1) == 0) { Log("pda art: disabled by INI ([PdaBackground] Enable=0)"); return 0; }
    if (!PdaResolvePath("Image", "TruAspect\\PDA\\pda_21x9.png", g_pdaArtPath)) return 0;
    IUnknown *dev = nullptr;
    for (int i = 0; i < 1200 && !dev; ++i) { // wait up to 2 min for the renderer
        Sleep(100);
        const DWORD g = *reinterpret_cast<volatile DWORD *>(kGraphicsConfig);
        // PCDeviceManager (0x00AD75E4): CreateDevice() out-parameter is stored at +0x20.
        if (g && !IsBadReadPtr(reinterpret_cast<void *>(g + 0x20), 4)) {
            IUnknown *cand = *reinterpret_cast<IUnknown *volatile *>(g + 0x20);
            if (cand && !IsBadReadPtr(cand, 4) && !IsBadReadPtr(*reinterpret_cast<void **>(cand), 4 * 120)) {
                void *probe = nullptr;
                if (SUCCEEDED(cand->QueryInterface(IID_IDirect3DDevice9, &probe)) && probe) {
                    static_cast<IUnknown *>(probe)->Release();
                    dev = cand;
                }
            }
        }
    }
    if (!dev) { Log("pda art: D3D9 device not found; feature off"); return 0; }
    void **vtbl = *reinterpret_cast<void ***>(dev);
    void **slot = &vtbl[kPdaSetTextureSlot];
    DWORD old = 0;
    if (!VirtualProtect(slot, 4, PAGE_READWRITE, &old)) { Log("pda art: vtable unprotect failed; feature off"); return 0; }
    g_setTextureOriginal = reinterpret_cast<SetTextureFn>(*slot);
    *slot = reinterpret_cast<void *>(&PdaSetTextureHook);
    VirtualProtect(slot, 4, old, &old);
    HANDLE t = CreateThread(nullptr, 0, PdaAssetThread, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
    char line[200] = {};
    sprintf_s(line, sizeof(line), "pda art: SetTexture hooked (device %p, original %p); art=%s", static_cast<void *>(dev),
              reinterpret_cast<void *>(g_setTextureOriginal), g_pdaArtPath);
    Log(line);
    return 0;
}

// v23e: the D3D9 vtable hook proved to be bypassed by the game, so hook the engine's own
// texture-bind function (0x00527840, thiscall(this, stage, textureWrapper, ...)) instead.
// The wrapper's vfunc 0x18 returns the IDirect3DTexture9. The first 5 bytes (push ebx;
// mov ebx,[esp+8]) are replayed in the stub.
constexpr DWORD kEngineSetTexture = 0x00527840;
const BYTE kEngineSetTextureExpected[5] = {0x53, 0x8B, 0x5C, 0x24, 0x08};
BYTE g_engineSetTextureOriginal[5] = {};
#ifdef _MSC_VER
typedef IDirect3DBaseTexture9 *(__thiscall *WrapperGetTexFn)(void *);
#else
typedef IDirect3DBaseTexture9 *(__attribute__((thiscall)) *WrapperGetTexFn)(void *);
#endif

// Debug aid ([Debug] LogTextures=1): log every distinct texture the engine binds, with size/format,
// so a UI element (e.g. the aim reticle) can be isolated by what appears when it is shown.
volatile LONG g_debugTex = 0, g_debugDump = 0;
int g_dumpCount = 0;
volatile LONG g_drawCounts[4] = {};
void *g_reticleWrapper = nullptr;
DWORD g_reticleSeenTick = 0;
volatile LONG g_scanRequest = 0;
void *g_dbgSeen[1024] = {};
volatile LONG g_dbgCount[1024] = {};
unsigned g_dbgW[1024] = {}, g_dbgH[1024] = {};
void DebugLogTexture(void *wrapper) {
    int idx = -1;
    for (int i = 0; i < 1024; ++i) { if (g_dbgSeen[i] == wrapper) { InterlockedIncrement(&g_dbgCount[i]); return; } if (!g_dbgSeen[i]) { idx = i; break; } }
    if (idx < 0) return;
    g_dbgSeen[idx] = wrapper; g_dbgCount[idx] = 1;
    if (IsBadReadPtr(wrapper, 4)) return;
    void **vt = *reinterpret_cast<void ***>(wrapper);
    if (!vt || IsBadReadPtr(vt, 0x20)) return;
    IDirect3DBaseTexture9 *tex = reinterpret_cast<WrapperGetTexFn>(vt[6])(wrapper);
    char line[220] = {};
    if (!tex || IsBadReadPtr(tex, 4)) { sprintf_s(line, sizeof(line), "dbg tex: wrapper %p -> no d3d texture", wrapper); Log(line); return; }
    if (tex->GetType() != D3DRTYPE_TEXTURE) { sprintf_s(line, sizeof(line), "dbg tex: wrapper %p type=%d", wrapper, static_cast<int>(tex->GetType())); Log(line); return; }
    D3DSURFACE_DESC d = {};
    static_cast<IDirect3DTexture9 *>(tex)->GetLevelDesc(0, &d);
    g_dbgW[idx] = d.Width; g_dbgH[idx] = d.Height;
    if (d.Format == D3DFMT_A8R8G8B8 && d.Width == 32 && d.Height == 32) { // manual-aim reticle texture (content hash)
        D3DLOCKED_RECT lr = {};
        if (SUCCEEDED(static_cast<IDirect3DTexture9 *>(tex)->LockRect(0, &lr, nullptr, D3DLOCK_READONLY))) {
            DWORD h = 2166136261u;
            for (int y = 0; y < 32; ++y) for (int x = 0; x < 128; ++x) h = (h ^ static_cast<BYTE *>(lr.pBits)[y * lr.Pitch + x]) * 16777619u;
            static_cast<IDirect3DTexture9 *>(tex)->UnlockRect(0);
            if (h == 0x78AF630C) {
                g_reticleWrapper = wrapper; g_reticleSeenTick = GetTickCount(); g_scanRequest = 1;
                char l2[120] = {}; sprintf_s(l2, sizeof(l2), "dbg reticle: aim reticle texture identified, wrapper %p", wrapper); Log(l2);
            }
        }
    }
    // v24h debug: dump 1024x512 DXT textures (candidate zoom-view lens overlay) as DDS + CRC32 for asset tracing.
    if (g_debugDump && d.Width == 1024 && d.Height == 512 && (d.Format == D3DFMT_DXT1 || d.Format == D3DFMT_DXT3 || d.Format == D3DFMT_DXT5)) {
        static int s_ddsCount = 0;
        const DWORD blk = (d.Format == D3DFMT_DXT1) ? 8 : 16;
        const DWORD dataSize = (d.Width / 4) * (d.Height / 4) * blk;
        D3DLOCKED_RECT lr = {};
        if (s_ddsCount < 60 && SUCCEEDED(static_cast<IDirect3DTexture9 *>(tex)->LockRect(0, &lr, nullptr, D3DLOCK_READONLY))) {
            DWORD crc = 0xFFFFFFFFu;
            const BYTE *p = static_cast<const BYTE *>(lr.pBits);
            for (DWORD i = 0; i < dataSize; ++i) { crc ^= p[i]; for (int b = 0; b < 8; ++b) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u))); }
            crc = ~crc;
            char path[MAX_PATH] = {};
            GetTempPathA(MAX_PATH, path); lstrcatA(path, "TruAspectDump\\"); CreateDirectoryA(path, nullptr);
            char name[96] = {};
            wsprintfA(name, "dxt_%ux%u_%08X_w%08X.dds", d.Width, d.Height, crc, reinterpret_cast<DWORD>(wrapper));
            lstrcatA(path, name);
            HANDLE f = CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (f != INVALID_HANDLE_VALUE) {
                DWORD hdr[32] = {};
                hdr[0] = 0x20534444; hdr[1] = 124; hdr[2] = 0x81007; hdr[3] = d.Height; hdr[4] = d.Width; hdr[5] = dataSize;
                hdr[19] = 32; hdr[20] = 4; hdr[21] = static_cast<DWORD>(d.Format); hdr[27] = 0x1000;
                DWORD wr = 0; WriteFile(f, hdr, 128, &wr, nullptr); WriteFile(f, p, dataSize, &wr, nullptr); CloseHandle(f); ++s_ddsCount;
            }
            static_cast<IDirect3DTexture9 *>(tex)->UnlockRect(0);
            char l3[220] = {}; sprintf_s(l3, sizeof(l3), "dbg dds: wrapper %p %ux%u fmt=%d crc32=%08lX saved %s", wrapper, d.Width, d.Height, static_cast<int>(d.Format), crc, name); Log(l3);
        }
    }
    if (g_debugDump && d.Format == D3DFMT_A8R8G8B8 && d.Width <= 128 && d.Height <= 128 && g_dumpCount < 400) {
        D3DLOCKED_RECT lr = {};
        if (SUCCEEDED(static_cast<IDirect3DTexture9 *>(tex)->LockRect(0, &lr, nullptr, D3DLOCK_READONLY))) {
            char path[MAX_PATH] = {};
            GetTempPathA(MAX_PATH, path);
            lstrcatA(path, "TruAspectDump\\");
            CreateDirectoryA(path, nullptr);
            char name[64] = {};
            wsprintfA(name, "tex_%ux%u_%08X.bmp", d.Width, d.Height, reinterpret_cast<DWORD>(wrapper));
            lstrcatA(path, name);
            HANDLE f = CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (f != INVALID_HANDLE_VALUE) {
                BYTE hdr[54] = {'B', 'M'};
                const DWORD imgSize = d.Width * d.Height * 4, fileSize = 54 + imgSize, off = 54, dib = 40;
                const LONG w = static_cast<LONG>(d.Width), h = -static_cast<LONG>(d.Height);
                const WORD planes = 1, bpp = 32;
                memcpy(hdr + 2, &fileSize, 4); memcpy(hdr + 10, &off, 4); memcpy(hdr + 14, &dib, 4);
                memcpy(hdr + 18, &w, 4); memcpy(hdr + 22, &h, 4); memcpy(hdr + 26, &planes, 2); memcpy(hdr + 28, &bpp, 2);
                memcpy(hdr + 34, &imgSize, 4);
                DWORD wr = 0; WriteFile(f, hdr, 54, &wr, nullptr);
                for (UINT y = 0; y < d.Height; ++y) WriteFile(f, static_cast<BYTE *>(lr.pBits) + y * lr.Pitch, d.Width * 4, &wr, nullptr);
                CloseHandle(f); ++g_dumpCount;
            }
            static_cast<IDirect3DTexture9 *>(tex)->UnlockRect(0);
        }
    }
    sprintf_s(line, sizeof(line), "dbg tex: wrapper %p tex %p %ux%u fmt=%d pool=%d usage=0x%lX levels=%lu", wrapper, static_cast<void *>(tex),
              d.Width, d.Height, static_cast<int>(d.Format), static_cast<int>(d.Pool), d.Usage, tex->GetLevelCount());
    Log(line);
}

// Scan committed private memory for DWORDs equal to the reticle wrapper pointer and dump the
// neighbourhood of each hit (hex), to find the HUD element that owns the reticle.
void ScanForReticleOwner() {
    DWORD target = reinterpret_cast<DWORD>(g_reticleWrapper);
    if (!target) return;
    char line[480] = {};
    sprintf_s(line, sizeof(line), "dbg scan: looking for references to wrapper %08lX", target); Log(line);
    int hits = 0;
    MEMORY_BASIC_INFORMATION mbi = {};
    const DWORD selfLo = reinterpret_cast<DWORD>(&g_dbgSeen[0]), selfHi = selfLo + sizeof(g_dbgSeen);
    for (DWORD addr = 0x10000; addr < 0x7FFE0000 && hits < 16;) {
        if (!VirtualQuery(reinterpret_cast<void *>(addr), &mbi, sizeof(mbi))) break;
        const DWORD base = reinterpret_cast<DWORD>(mbi.BaseAddress), size = static_cast<DWORD>(mbi.RegionSize);
        const bool ok = mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) &&
                        (mbi.Protect & (PAGE_READWRITE | PAGE_READONLY | PAGE_WRITECOPY)) && size <= 0x10000000;
        if (ok) {
            for (DWORD p = base; p + 4 <= base + size && hits < 16; p += 4) {
                if (*reinterpret_cast<DWORD *>(p) != target) continue;
                if (p >= selfLo && p < selfHi) continue;
                ++hits;
                sprintf_s(line, sizeof(line), "dbg scan hit %d @ %08lX (region %08lX size %lX prot %lX type %lX)", hits, p, base, size,
                          mbi.Protect, mbi.Type); Log(line);
                // 0x40 bytes before to 0x80 after, 16 dwords per line, only where readable
                for (int row = 0; row < 3; ++row) {
                    int n = wsprintfA(line, "dbg scan  +%03X:", row * 0x40 - 0x40);
                    for (int k = 0; k < 16; ++k) {
                        const DWORD q = p - 0x40 + row * 0x40 + k * 4;
                        if (IsBadReadPtr(reinterpret_cast<void *>(q), 4)) n += wsprintfA(line + n, " --------");
                        else n += wsprintfA(line + n, " %08lX", *reinterpret_cast<DWORD *>(q));
                    }
                    Log(line);
                }
            }
        }
        addr = base + size;
        if (addr < base) break;
    }
    sprintf_s(line, sizeof(line), "dbg scan done: %d hits", hits); Log(line);
}

// Every 2 s, log which small (<=512px) textures were bound in that window and how often, so the
// set can be compared between "aim on" and "aim off" periods.
DWORD WINAPI DebugWindowThread(LPVOID) {
    for (;;) {
        Sleep(2000);
        {   // scan request: automatically 6 s after the reticle texture is first seen, or when %TEMP%\TruAspectScan.txt exists
            char trig[MAX_PATH] = {}; GetTempPathA(MAX_PATH, trig); lstrcatA(trig, "TruAspectScan.txt");
            const bool manual = GetFileAttributesA(trig) != INVALID_FILE_ATTRIBUTES;
            if (manual) DeleteFileA(trig);
            if (manual || (g_scanRequest && GetTickCount() - g_reticleSeenTick > 6000)) { g_scanRequest = 0; ScanForReticleOwner(); }
        }
        // Log() formats into a 640-byte buffer, so each line must stay well under that (the old
        // 1.7 KB line overflowed it and crashed the game). Emit several short lines instead.
        char line[480] = {}; int n = 0;
        { char dl[120]; wsprintfA(dl, "dbg draw counts/2s: DP=%ld DIP=%ld DPUP=%ld DIPUP=%ld", InterlockedExchange(&g_drawCounts[0], 0),
                                  InterlockedExchange(&g_drawCounts[1], 0), InterlockedExchange(&g_drawCounts[2], 0), InterlockedExchange(&g_drawCounts[3], 0)); Log(dl); }
        n += wsprintfA(line, "dbg win:");
        for (int i = 0; i < 1024 && g_dbgSeen[i]; ++i) {
            const LONG c = InterlockedExchange(&g_dbgCount[i], 0);
            if (c > 0 && g_dbgW[i] <= 512 && g_dbgH[i] <= 512) {
                if (n > 400) { Log(line); n = wsprintfA(line, "dbg win+:"); }
                n += wsprintfA(line + n, " %08X:%ux%u:%ld", reinterpret_cast<DWORD>(g_dbgSeen[i]), g_dbgW[i], g_dbgH[i], c);
            }
        }
        Log(line);
    }
}

// FUN_00502cb0 (draw-batch submit, thiscall): remember the batch being drawn so the texture-bind
// hook can see which batch the reticle texture belongs to.
volatile DWORD g_currentBatch = 0;
constexpr DWORD kBatchDraw = 0x00502CB0;
const BYTE kBatchDrawExpected[6] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0};
BYTE g_batchDrawOriginal[6] = {};
volatile LONG g_reticlePending = 0; // reticle texture was just bound; the next draw call belongs to it
extern "C" void __cdecl BatchDrawHook(DWORD batch) { g_currentBatch = batch; g_reticlePending = 0; }

// Debug: describe the draw call (vertex data, viewport, FVF) that follows the reticle texture bind.
typedef HRESULT (__stdcall *DrawPrimFn)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, UINT, UINT);
typedef HRESULT (__stdcall *DrawIdxFn)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
DrawPrimFn g_drawPrimOriginal = nullptr;
DrawIdxFn g_drawIdxOriginal = nullptr;
void *g_hookedVtables[2] = {};

void DescribeReticleDraw(IDirect3DDevice9 *dev, int kind, D3DPRIMITIVETYPE type, INT baseVertex, UINT start, UINT count) {
    static int logged = 0; static DWORD lastTick = 0;
    if (!InterlockedExchange(&g_reticlePending, 0)) return;
    const DWORD now = GetTickCount();
    if (logged >= 10 || now - lastTick < 1500) return;
    lastTick = now; ++logged;
    IDirect3DVertexBuffer9 *vb = nullptr; UINT off = 0, stride = 0; DWORD fvf = 0; D3DVIEWPORT9 vp = {};
    dev->GetStreamSource(0, &vb, &off, &stride); dev->GetFVF(&fvf); dev->GetViewport(&vp);
    char line[480] = {};
    sprintf_s(line, sizeof(line), "dbg reticle draw: kind=%d type=%d base=%d start=%u count=%u stride=%u off=%u fvf=%08lX vp=%lux%lu+%lu+%lu aspect=%lu",
              kind, static_cast<int>(type), static_cast<int>(baseVertex), start, count, stride, off, fvf, vp.Width, vp.Height, vp.X, vp.Y,
              *reinterpret_cast<volatile DWORD *>(*reinterpret_cast<volatile DWORD *>(kGraphicsConfig) + kGraphicsAspectOffset));
    Log(line);
    if (vb && stride >= 16 && stride <= 64) {
        const UINT first = (kind == 0) ? start : static_cast<UINT>(baseVertex);
        void *p = nullptr;
        const HRESULT hr = vb->Lock(off + first * stride, stride * 4, &p, D3DLOCK_READONLY);
        if (SUCCEEDED(hr) && p) {
            for (int v = 0; v < 4; ++v) {
                const float *f = reinterpret_cast<const float *>(static_cast<BYTE *>(p) + v * stride);
                const int nf = static_cast<int>(stride / 4) < 8 ? static_cast<int>(stride / 4) : 8;
                int m = wsprintfA(line, "dbg reticle vtx %d:", v);
                for (int k = 0; k < nf; ++k) { char t[40]; sprintf_s(t, sizeof(t), " %.4f", f[k]); lstrcatA(line, t); m = lstrlenA(line); }
                Log(line);
            }
            vb->Unlock();
        } else { sprintf_s(line, sizeof(line), "dbg reticle vb lock failed hr=%08lX", static_cast<DWORD>(hr)); Log(line); }
    }
    if (vb) vb->Release();
}
typedef HRESULT (__stdcall *DrawPrimUPFn)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, UINT, const void *, UINT);
typedef HRESULT (__stdcall *DrawIdxUPFn)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, UINT, UINT, UINT, const void *, D3DFORMAT, const void *, UINT);
DrawPrimUPFn g_drawPrimUPOriginal = nullptr;
DrawIdxUPFn g_drawIdxUPOriginal = nullptr;

void DescribeReticleDrawUP(IDirect3DDevice9 *dev, int kind, D3DPRIMITIVETYPE type, UINT count, const void *verts, UINT stride) {
    static int logged = 0; static DWORD lastTick = 0;
    if (!InterlockedExchange(&g_reticlePending, 0)) return;
    const DWORD now = GetTickCount();
    if (logged >= 10 || now - lastTick < 1500) return;
    lastTick = now; ++logged;
    DWORD fvf = 0; D3DVIEWPORT9 vp = {}; dev->GetFVF(&fvf); dev->GetViewport(&vp);
    char line[480] = {};
    sprintf_s(line, sizeof(line), "dbg reticle draw: kind=%d(UP) type=%d count=%u stride=%u fvf=%08lX vp=%lux%lu+%lu+%lu aspect=%lu",
              kind, static_cast<int>(type), count, stride, fvf, vp.Width, vp.Height, vp.X, vp.Y,
              *reinterpret_cast<volatile DWORD *>(*reinterpret_cast<volatile DWORD *>(kGraphicsConfig) + kGraphicsAspectOffset));
    Log(line);
    if (verts && stride >= 16 && stride <= 64 && !IsBadReadPtr(verts, stride * 4)) {
        for (int v = 0; v < 4; ++v) {
            const float *f = reinterpret_cast<const float *>(static_cast<const BYTE *>(verts) + v * stride);
            const int nf = static_cast<int>(stride / 4) < 8 ? static_cast<int>(stride / 4) : 8;
            wsprintfA(line, "dbg reticle vtx %d:", v);
            for (int k = 0; k < nf; ++k) { char t[40]; sprintf_s(t, sizeof(t), " %.4f", f[k]); lstrcatA(line, t); }
            Log(line);
        }
    }
}
HRESULT __stdcall DrawPrimHook(IDirect3DDevice9 *dev, D3DPRIMITIVETYPE type, UINT start, UINT count) {
    InterlockedIncrement(&g_drawCounts[0]);
    if (g_reticlePending) DescribeReticleDraw(dev, 0, type, 0, start, count);
    return g_drawPrimOriginal(dev, type, start, count);
}
HRESULT __stdcall DrawIdxHook(IDirect3DDevice9 *dev, D3DPRIMITIVETYPE type, INT base, UINT minIdx, UINT numVerts, UINT startIdx, UINT primCount) {
    InterlockedIncrement(&g_drawCounts[1]);
    if (g_reticlePending) DescribeReticleDraw(dev, 1, type, base + static_cast<INT>(minIdx), startIdx, primCount);
    return g_drawIdxOriginal(dev, type, base, minIdx, numVerts, startIdx, primCount);
}
HRESULT __stdcall DrawPrimUPHook(IDirect3DDevice9 *dev, D3DPRIMITIVETYPE type, UINT count, const void *verts, UINT stride) {
    InterlockedIncrement(&g_drawCounts[2]);
    if (g_reticlePending) DescribeReticleDrawUP(dev, 2, type, count, verts, stride);
    return g_drawPrimUPOriginal(dev, type, count, verts, stride);
}
HRESULT __stdcall DrawIdxUPHook(IDirect3DDevice9 *dev, D3DPRIMITIVETYPE type, UINT minV, UINT numV, UINT count, const void *idx, D3DFORMAT fmt, const void *verts, UINT stride) {
    InterlockedIncrement(&g_drawCounts[3]);
    if (g_reticlePending) DescribeReticleDrawUP(dev, 3, type, count, verts, stride);
    return g_drawIdxUPOriginal(dev, type, minV, numV, count, idx, fmt, verts, stride);
}

IUnknown *ProbeDevice(DWORD addr) {
    if (!addr || IsBadReadPtr(reinterpret_cast<void *>(addr), 4)) return nullptr;
    IUnknown *cand = *reinterpret_cast<IUnknown *volatile *>(addr);
    if (!cand || IsBadReadPtr(cand, 4) || IsBadReadPtr(*reinterpret_cast<void **>(cand), 4 * 120)) return nullptr;
    void *probe = nullptr;
    if (FAILED(cand->QueryInterface(IID_IDirect3DDevice9, &probe)) || !probe) return nullptr;
    static_cast<IUnknown *>(probe)->Release();
    return cand;
}

// The device object is recreated (setup dialog -> game, mode changes), and each instance has its own
// vtable, so keep polling and hook every new vtable that appears.
DWORD WINAPI DebugDrawHookThread(LPVOID) {
  void *hooked[16] = {}; int hookedCount = 0;
  for (;;) {
    Sleep(500);
    IUnknown *devs[2] = {};
    const DWORD g = *reinterpret_cast<volatile DWORD *>(kGraphicsConfig);
    if (!g) continue;
    devs[0] = ProbeDevice(g + 0x20);
    const DWORD st = *reinterpret_cast<volatile DWORD *>(g + 0x284);
    if (st && !IsBadReadPtr(reinterpret_cast<void *>(st), 0x10)) devs[1] = ProbeDevice(st + 0xC);
    char line[300] = {};
    for (int d = 0; d < 2; ++d) {
        if (!devs[d]) continue;
        void **vt = *reinterpret_cast<void ***>(devs[d]);
        bool already = false;
        for (int h = 0; h < hookedCount; ++h) if (hooked[h] == vt) already = true;
        if (already || hookedCount >= 16) continue;
        hooked[hookedCount++] = vt;
        sprintf_s(line, sizeof(line), "debug draw: new device %s=%p vtbl=%p", d ? "B(state+0xC)" : "A(+0x20)", static_cast<void *>(devs[d]), static_cast<void *>(vt)); Log(line);
        DWORD old = 0;
        if (!VirtualProtect(&vt[81], 16, PAGE_READWRITE, &old)) continue;
        if (!g_drawPrimOriginal) {
            g_drawPrimOriginal = reinterpret_cast<DrawPrimFn>(vt[81]); g_drawIdxOriginal = reinterpret_cast<DrawIdxFn>(vt[82]);
            g_drawPrimUPOriginal = reinterpret_cast<DrawPrimUPFn>(vt[83]); g_drawIdxUPOriginal = reinterpret_cast<DrawIdxUPFn>(vt[84]);
        }
        vt[81] = reinterpret_cast<void *>(&DrawPrimHook); vt[82] = reinterpret_cast<void *>(&DrawIdxHook);
        vt[83] = reinterpret_cast<void *>(&DrawPrimUPHook); vt[84] = reinterpret_cast<void *>(&DrawIdxUPHook);
        VirtualProtect(&vt[81], 16, old, &old);
        sprintf_s(line, sizeof(line), "debug draw: hooked DrawPrimitive/DrawIndexedPrimitive on vtable %p", static_cast<void *>(vt)); Log(line);
    }
  }
  return 0;
}

bool InstallBatchDrawHook() {
    BYTE *stub = static_cast<BYTE *>(VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!stub) return false;
    size_t n = 0;
    const BYTE head[] = {0x9C, 0x60, 0x51, 0xB8}; // pushfd, pushad, push ecx, mov eax,imm
    Emit(stub, n, head, sizeof(head));
    Emit32(stub, n, reinterpret_cast<DWORD>(&BatchDrawHook));
    const BYTE call[] = {0xFF, 0xD0, 0x83, 0xC4, 0x04, 0x61, 0x9D};
    Emit(stub, n, call, sizeof(call));
    Emit(stub, n, kBatchDrawExpected, 6);
    Emit8(stub, n, 0xE9); const size_t rel = n; Emit32(stub, n, 0);
    PatchRel32(stub, rel, n, kBatchDraw + 6);
    DWORD old = 0; VirtualProtect(stub, 64, PAGE_EXECUTE_READ, &old);
    return WriteJump(kBatchDraw, kBatchDrawExpected, 6, stub, g_batchDrawOriginal);
}

// Debug: FUN_00502FF0 (batch constructor, thiscall) -> remember a copy of each batch's source vertices.
constexpr DWORD kBatchCtor = 0x00502820;
BYTE g_batchCtorOriginal[6] = {};
volatile int g_reticleFix = 0;
volatile int g_dimFix = 0;

// ---- v24h: zoom (binocular) lens overlay ----------------------------------------------------------------
// The lens art is a 1024x512 DXT5 texture (content signature below) drawn on a 16:9 quad at depth 45, so on
// ultrawide it is pillarboxed. With [ZoomOverlay] images present, the texture is overwritten with the external
// ultrawide art (BC3-encoded at load) and the quad is stretched to the full screen width. No image = stock.
constexpr DWORD kZoomStockSig = 0xE31E620A;
constexpr int kZoomW = 1024, kZoomH = 512, kZoomBytes = 1024 * 512;
volatile int g_zoomFix = 0;
volatile int g_cursorFix = 0, g_cursorAnchorPct = 0;   // [Cursor] Fix / AnchorPercent (0 = left edge fixed, 50 = centre)
BYTE *g_zoomBlocks21 = nullptr, *g_zoomBlocks32 = nullptr;
volatile DWORD g_zoomSig21 = 0, g_zoomSig32 = 0;
char g_zoomPath21[MAX_PATH] = {}, g_zoomPath32[MAX_PATH] = {};
BYTE *g_zoomBackup = nullptr;

DWORD ZoomSig(const BYTE *p) {
    DWORD h = 2166136261u;
    for (int i = 0; i < kZoomBytes / 4; i += 16) h = (h ^ reinterpret_cast<const DWORD *>(p)[i]) * 16777619u;
    return h;
}
const BYTE *ZoomActive() {   // art for the current aspect, or null (stock behaviour)
    const DWORD config = *reinterpret_cast<volatile DWORD *>(kGraphicsConfig);
    const DWORD ratio = config ? *reinterpret_cast<volatile DWORD *>(config + kGraphicsAspectOffset) : 0;
    if (ratio >= 30000 && ratio <= 50000) return g_zoomBlocks32;
    if (ratio > 20000 && ratio < 30000) return g_zoomBlocks21;
    return nullptr;
}
bool ZoomLoadBgra(const char *path, uint32_t *out) {
    wchar_t wide[MAX_PATH] = {};
    if (!MultiByteToWideChar(CP_ACP, 0, path, -1, wide, MAX_PATH)) return false;
    IWICImagingFactory *fac = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory,
                                reinterpret_cast<void **>(&fac))) || !fac) return false;
    IWICBitmapDecoder *dec = nullptr; IWICBitmapFrameDecode *frame = nullptr;
    IWICFormatConverter *conv = nullptr; IWICBitmapScaler *scl = nullptr;
    bool ok = false;
    if (SUCCEEDED(fac->CreateDecoderFromFilename(wide, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
        SUCCEEDED(dec->GetFrame(0, &frame)) && SUCCEEDED(fac->CreateFormatConverter(&conv)) &&
        SUCCEEDED(conv->Initialize(frame, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
        UINT w = 0, h = 0; conv->GetSize(&w, &h);
        if (w == kZoomW && h == kZoomH) ok = SUCCEEDED(conv->CopyPixels(nullptr, kZoomW * 4, kZoomW * kZoomH * 4, reinterpret_cast<BYTE *>(out)));
        else if (SUCCEEDED(fac->CreateBitmapScaler(&scl)) && SUCCEEDED(scl->Initialize(conv, kZoomW, kZoomH, WICBitmapInterpolationModeFant)))
            ok = SUCCEEDED(scl->CopyPixels(nullptr, kZoomW * 4, kZoomW * kZoomH * 4, reinterpret_cast<BYTE *>(out)));
    }
    if (scl) scl->Release(); if (conv) conv->Release(); if (frame) frame->Release();
    if (dec) dec->Release(); fac->Release();
    return ok;
}
// BGRA8 (1024x512) -> BC3/DXT5 blocks. Range-fit colour endpoints, 8-step alpha.
void ZoomEncodeBc3(const uint32_t *bgra, BYTE *out) {
    for (int by = 0; by < kZoomH / 4; ++by) for (int bx = 0; bx < kZoomW / 4; ++bx) {
        int r[16], g[16], b[16], a[16];
        for (int i = 0; i < 16; ++i) {
            const uint32_t p = bgra[(by * 4 + (i >> 2)) * kZoomW + bx * 4 + (i & 3)];
            b[i] = p & 255; g[i] = (p >> 8) & 255; r[i] = (p >> 16) & 255; a[i] = p >> 24;
        }
        int amin = 255, amax = 0;
        for (int i = 0; i < 16; ++i) { if (a[i] < amin) amin = a[i]; if (a[i] > amax) amax = a[i]; }
        int pal[8]; pal[0] = amax; pal[1] = amin;
        for (int i = 1; i < 7; ++i) pal[i + 1] = ((7 - i) * amax + i * amin) / 7;
        unsigned long long bits = 0;
        for (int i = 0; i < 16; ++i) {
            int best = 0, bd = 1 << 30;
            if (amax != amin) for (int k = 0; k < 8; ++k) { const int dd = (a[i] - pal[k]) * (a[i] - pal[k]); if (dd < bd) { bd = dd; best = k; } }
            bits |= static_cast<unsigned long long>(best) << (3 * i);
        }
        BYTE *o = out + (by * (kZoomW / 4) + bx) * 16;
        o[0] = static_cast<BYTE>(amax); o[1] = static_cast<BYTE>(amin);
        for (int k = 0; k < 6; ++k) o[2 + k] = static_cast<BYTE>((bits >> (8 * k)) & 255);
        int rmin = 255, gmin = 255, bmin = 255, rmax = 0, gmax = 0, bmax = 0, n = 0;
        for (int i = 0; i < 16; ++i) if (a[i] >= 8) {
            ++n;
            if (r[i] < rmin) rmin = r[i]; if (r[i] > rmax) rmax = r[i];
            if (g[i] < gmin) gmin = g[i]; if (g[i] > gmax) gmax = g[i];
            if (b[i] < bmin) bmin = b[i]; if (b[i] > bmax) bmax = b[i];
        }
        if (!n) for (int i = 0; i < 16; ++i) {
            if (r[i] < rmin) rmin = r[i]; if (r[i] > rmax) rmax = r[i];
            if (g[i] < gmin) gmin = g[i]; if (g[i] > gmax) gmax = g[i];
            if (b[i] < bmin) bmin = b[i]; if (b[i] > bmax) bmax = b[i];
        }
        const int ir = (rmax - rmin) >> 4, ig = (gmax - gmin) >> 4, ib = (bmax - bmin) >> 4;
        rmax -= ir; gmax -= ig; bmax -= ib; rmin += ir; gmin += ig; bmin += ib;
        unsigned c0 = ((rmax >> 3) << 11) | ((gmax >> 2) << 5) | (bmax >> 3);
        unsigned c1 = ((rmin >> 3) << 11) | ((gmin >> 2) << 5) | (bmin >> 3);
        if (c0 < c1) { const unsigned t = c0; c0 = c1; c1 = t; }
        if (c0 == c1) { if (c0 < 0xFFFF) ++c0; else --c1; }
        auto expand = [](unsigned c, int *rgb) { rgb[0] = ((c >> 11) & 31) * 255 / 31; rgb[1] = ((c >> 5) & 63) * 255 / 63; rgb[2] = (c & 31) * 255 / 31; };
        int e0[3], e1[3]; expand(c0, e0); expand(c1, e1);
        int cp[4][3];
        for (int k = 0; k < 3; ++k) { cp[0][k] = e0[k]; cp[1][k] = e1[k]; cp[2][k] = (2 * e0[k] + e1[k]) / 3; cp[3][k] = (e0[k] + 2 * e1[k]) / 3; }
        unsigned idx = 0;
        for (int i = 0; i < 16; ++i) {
            int best = 0, bd = 1 << 30;
            for (int k = 0; k < 4; ++k) {
                const int dr = r[i] - cp[k][0], dg = g[i] - cp[k][1], db = b[i] - cp[k][2];
                const int dd = dr * dr + dg * dg + db * db;
                if (dd < bd) { bd = dd; best = k; }
            }
            idx |= static_cast<unsigned>(best) << (2 * i);
        }
        o[8] = c0 & 255; o[9] = c0 >> 8; o[10] = c1 & 255; o[11] = c1 >> 8;
        o[12] = idx & 255; o[13] = (idx >> 8) & 255; o[14] = (idx >> 16) & 255; o[15] = (idx >> 24) & 255;
    }
}
bool ZoomResolvePath(const char *key, const char *fallback, char *out) {
    char module[MAX_PATH] = {};
    if (!GetModuleFileNameA(g_module, module, MAX_PATH)) return false;
    char *slash = strrchr(module, '\\');
    if (!slash) return false;
    char ini[MAX_PATH] = {}, rel[MAX_PATH] = {};
    strcpy_s(ini, MAX_PATH, module); strcpy_s(ini + (slash + 1 - module), MAX_PATH - static_cast<size_t>(slash + 1 - module), "TruAspect.ini");
    GetPrivateProfileStringA("ZoomOverlay", key, fallback, rel, MAX_PATH, ini);
    if (rel[1] == ':' || rel[0] == '\\') strcpy_s(out, MAX_PATH, rel);
    else { *(slash + 1) = 0; sprintf_s(out, MAX_PATH, "%s%s", module, rel); }
    return true;
}
// Loads (and hot-reloads) the zoom art PNGs. A missing file just means stock behaviour for that ratio.
DWORD WINAPI ZoomAssetThread(LPVOID) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    FILETIME last[2] = {}; bool warned[2] = {};
    uint32_t *tmp = static_cast<uint32_t *>(malloc(kZoomW * kZoomH * 4));
    if (!tmp) return 0;
    for (;;) {
        for (int w = 0; w < 2; ++w) {
            const char *path = w ? g_zoomPath32 : g_zoomPath21;
            WIN32_FILE_ATTRIBUTE_DATA at = {};
            if (!GetFileAttributesExA(path, GetFileExInfoStandard, &at)) {
                if (!warned[w]) { warned[w] = true; char l[400]; sprintf_s(l, sizeof(l), "zoom overlay: %s image not found (%s); stock", w ? "32:9" : "21:9", path); Log(l); }
                continue;
            }
            if (CompareFileTime(&at.ftLastWriteTime, &last[w]) == 0) continue;
            Sleep(150);
            if (ZoomLoadBgra(path, tmp)) {
                BYTE *blk = static_cast<BYTE *>(malloc(kZoomBytes));
                if (blk) {
                    ZoomEncodeBc3(tmp, blk);
                    const DWORD sig = ZoomSig(blk);
                    if (w) { g_zoomBlocks32 = blk; g_zoomSig32 = sig; } else { g_zoomBlocks21 = blk; g_zoomSig21 = sig; }   // old buffer leaked on purpose (render thread may read it)
                    char l[200]; sprintf_s(l, sizeof(l), "zoom overlay: %s art loaded and encoded (sig %08lX)", w ? "32:9" : "21:9", sig); Log(l);
                }
            } else if (!warned[w]) { warned[w] = true; char l[400]; sprintf_s(l, sizeof(l), "zoom overlay: could not decode %s", path); Log(l); }
            last[w] = at.ftLastWriteTime;
        }
        Sleep(500);
    }
    return 0;
}
// Called for every engine texture bind: finds the stock lens texture (or our art in it) and keeps it matching the ratio.
void ZoomInspect(IDirect3DBaseTexture9 *tex) {
    if (tex->GetType() != D3DRTYPE_TEXTURE) return;
    IDirect3DTexture9 *t = static_cast<IDirect3DTexture9 *>(tex);
    D3DSURFACE_DESC d = {};
    if (FAILED(t->GetLevelDesc(0, &d)) || d.Width != kZoomW || d.Height != kZoomH || d.Format != D3DFMT_DXT5 ||
        d.Pool == D3DPOOL_DEFAULT || t->GetLevelCount() != 1) return;
    static IDirect3DBaseTexture9 *cacheTex[16] = {}; static DWORD cacheTick[16] = {}; static BYTE cacheOverlay[16] = {};
    const DWORD now = GetTickCount();
    int slot = -1;
    for (int i = 0; i < 16; ++i) if (cacheTex[i] == tex) { slot = i; break; }
    if (slot >= 0 && now - cacheTick[slot] < 1000) return;
    if (slot < 0) { slot = static_cast<int>((now >> 4) & 15); for (int i = 0; i < 16; ++i) if (!cacheTex[i]) { slot = i; break; } }
    cacheTex[slot] = tex; cacheTick[slot] = now; cacheOverlay[slot] = 0;
    D3DLOCKED_RECT lr = {};
    if (FAILED(t->LockRect(0, &lr, nullptr, D3DLOCK_READONLY))) return;
    if (lr.Pitch != kZoomW / 4 * 16) { t->UnlockRect(0); return; }
    const DWORD sig = ZoomSig(static_cast<const BYTE *>(lr.pBits));
    const bool isStock = sig == kZoomStockSig;
    const bool isArt = (g_zoomSig21 && sig == g_zoomSig21) || (g_zoomSig32 && sig == g_zoomSig32);
    if (isStock && !g_zoomBackup) {
        g_zoomBackup = static_cast<BYTE *>(malloc(kZoomBytes));
        if (g_zoomBackup) memcpy(g_zoomBackup, lr.pBits, kZoomBytes);
    }
    t->UnlockRect(0);
    if (!isStock && !isArt) return;
    cacheOverlay[slot] = 1;
    const BYTE *want = ZoomActive();
    const BYTE *src = want ? want : (isArt ? g_zoomBackup : nullptr);
    if (!src || (isArt && want && sig == ZoomSig(want))) return;
    if (isStock && !want) return;
    if (SUCCEEDED(t->LockRect(0, &lr, nullptr, 0))) {
        memcpy(lr.pBits, src, kZoomBytes); t->UnlockRect(0);
        static LONG once = 0; if (InterlockedIncrement(&once) <= 3) Log(want ? "zoom overlay: external art written into lens texture" : "zoom overlay: stock lens art restored");
    }
}
struct QuadPatch { float z, kx; };
QuadPatch g_qp[8]; volatile int g_qpN = 0;
DWORD WINAPI QuadPatchThread(LPVOID) {
    char path[MAX_PATH] = {};
    GetEnvironmentVariableA("TEMP", path, sizeof(path)); lstrcatA(path, "\\TruQuadPatch.txt");
    for (;;) {
        Sleep(400);
        QuadPatch tmp[8]; int n = 0;
        FILE *f = nullptr; fopen_s(&f, path, "r");
        if (f) { float z, k; while (n < 8 && fscanf(f, "%f %f", &z, &k) == 2) { tmp[n].z = z; tmp[n].kx = k; ++n; } fclose(f); }
        bool changed = (n != g_qpN);
        for (int i = 0; i < n && !changed; ++i) if (tmp[i].z != g_qp[i].z || tmp[i].kx != g_qp[i].kx) changed = true;
        if (changed) {
            g_qpN = 0; for (int i = 0; i < n; ++i) g_qp[i] = tmp[i]; g_qpN = n;
            char l[160]; sprintf_s(l, sizeof(l), "dbg quadpatch: %d rule(s)", n); Log(l);
        }
    }
    return 0;
}

void LogBatchSig(int cls, DWORD batch, DWORD src, DWORD stride, DWORD prims, DWORD flags, const float *m);
struct CtorRec { DWORD batch; DWORD stride; DWORD prims; DWORD flags; BYTE data[256]; };
CtorRec g_ctorRecs[4096];
extern "C" void __cdecl BatchCtorHook(DWORD batch, const DWORD *args) {
    if (IsBadReadPtr(args, 36)) return;
    const DWORD src = args[1], fmt = args[2], prims = args[4], flags = args[5];
    if (!src || !fmt || IsBadReadPtr(reinterpret_cast<void *>(fmt), 16)) return;
    if (IsBadReadPtr(reinterpret_cast<void *>(fmt), 0x30)) return;
    const DWORD stride = *reinterpret_cast<const DWORD *>(fmt + 0x28);
    if (stride < 8 || stride > 64) return;
    DWORD nv = prims * 4; if (nv > 4 || nv == 0) nv = 4;
    if (IsBadReadPtr(reinterpret_cast<void *>(src), stride * nv)) return;
    if (g_reticleFix && stride == 32 && prims == 1 && (flags & ~0xFu) == 0x10E11640) {
        // Manual-aim reticle quad: authored 9:16 (square at 16:9); the engine does not widen it for wider aspects.
        static BYTE fixbuf[128];
        const float *s = reinterpret_cast<const float *>(src);
        const DWORD ar = *reinterpret_cast<volatile DWORD *>(*reinterpret_cast<volatile DWORD *>(kGraphicsConfig) + kGraphicsAspectOffset);
        if (ar >= 20000 && s[2] > 16.4f && s[2] < 16.6f && s[0] < -0.04f && s[0] > -0.055f) {
            const float k = (16.0f / 9.0f) / (static_cast<float>(ar) / 10000.0f);
            memcpy(fixbuf, reinterpret_cast<void *>(src), 128);
            for (int v = 0; v < 4; ++v) reinterpret_cast<float *>(fixbuf + v * 32)[0] *= k;
            const_cast<DWORD *>(args)[1] = reinterpret_cast<DWORD>(fixbuf);
            static LONG once = 0; if (InterlockedIncrement(&once) == 1) { char l[120]; sprintf_s(l, sizeof(l), "reticle fix: active, x scale %.4f (aspect %lu)", k, ar); Log(l); }
        }
    }
    if (g_cursorFix && stride == 32 && prims == 1 && (flags & ~0xFu) == 0x10010040) {
        // Mouse cursor sprite: a tiny quad (~0.03 x 0.04, screen-normalised) at depth -29.9 whose width is not corrected for wide aspects.
        const float *s = reinterpret_cast<const float *>(src);
        const float *s2 = reinterpret_cast<const float *>(src + 2 * 32);
        const float cw = s2[0] - s[0], ch = s2[1] - s[1];
        const DWORD ar = *reinterpret_cast<volatile DWORD *>(*reinterpret_cast<volatile DWORD *>(kGraphicsConfig) + kGraphicsAspectOffset);
        if (ar >= 20000 && s[2] > -29.95f && s[2] < -29.85f && cw > 0.02f && cw < 0.05f && fabsf(ch) > 0.03f && fabsf(ch) < 0.06f) {
            static BYTE curbuf[128];
            const float k = (16.0f / 9.0f) / (static_cast<float>(ar) / 10000.0f);
            const float minx = s[0] < s2[0] ? s[0] : s2[0];
            const float ax = minx + fabsf(cw) * (static_cast<float>(g_cursorAnchorPct) / 100.0f);
            memcpy(curbuf, reinterpret_cast<void *>(src), 128);
            for (int v = 0; v < 4; ++v) { float *x = reinterpret_cast<float *>(curbuf + v * 32); *x = ax + (*x - ax) * k; }
            const_cast<DWORD *>(args)[1] = reinterpret_cast<DWORD>(curbuf);
            static LONG once = 0; if (InterlockedIncrement(&once) == 1) { char l[140]; sprintf_s(l, sizeof(l), "cursor fix: active, x scale %.4f anchor %d%% (aspect %lu)", k, static_cast<int>(g_cursorAnchorPct), ar); Log(l); }
        }
    }
    if (g_dimFix && stride == 32 && prims == 1 && (flags & ~0xFu) == 0x00010040) {
        // Pause/menu dim layer: a 40x40 quad at depth 100 that the engine fits to a fixed width, leaving the screen edges undimmed on ultrawide.
        const float *s = reinterpret_cast<const float *>(src);
        const DWORD ar = *reinterpret_cast<volatile DWORD *>(*reinterpret_cast<volatile DWORD *>(kGraphicsConfig) + kGraphicsAspectOffset);
        // Pause dim: 40x40 at depth 100. Sub-menu dims: full-height (y -20.5..19.5) pieces at depth 150 spanning x -19.5..20.5,
        // slightly off-centre, so they get a small extra margin to still reach the left edge.
        const float *s2 = reinterpret_cast<const float *>(src + 2 * 32);
        const bool pauseDim = s[2] > 99.9f && s[2] < 100.1f && s[0] > -20.01f && s[0] < -19.99f && s[1] > -20.01f && s[1] < -19.99f;
        const float subH = s2[1] - s[1];   // full-height pieces (about 40 units); x spans -20..20 or -19.5..20.5 depending on the menu
        const bool subDim = s[2] > 149.9f && s[2] < 150.1f && subH > 39.0f && subH < 41.0f;
        if (ar >= 20000 && (pauseDim || subDim)) {
            static BYTE dimbuf[128];
            const float k = ((static_cast<float>(ar) / 10000.0f) / (16.0f / 9.0f)) * (subDim ? 1.1f : 1.0f);
            memcpy(dimbuf, reinterpret_cast<void *>(src), 128);
            for (int v = 0; v < 4; ++v) reinterpret_cast<float *>(dimbuf + v * 32)[0] *= k;
            const_cast<DWORD *>(args)[1] = reinterpret_cast<DWORD>(dimbuf);
            static LONG once = 0; if (InterlockedIncrement(&once) == 1) { char l[120]; sprintf_s(l, sizeof(l), "dim fix: active, x scale %.4f (aspect %lu)", k, ar); Log(l); }
        }
    }
    if (g_zoomFix && stride == 32 && prims == 1 && (flags & ~0xFu) == 0x00010040) {
        // Zoom (binocular) lens overlay: 16:9 quad (35.55 x 20.25) at depth 45; stretched to the full width once external art is loaded.
        const float *s = reinterpret_cast<const float *>(src);
        const float *s2 = reinterpret_cast<const float *>(src + 2 * 32);
        const float zw = s2[0] - s[0], zh = s2[1] - s[1];
        if (s[2] > 44.9f && s[2] < 45.1f && zw > 35.45f && zw < 35.65f && zh > 20.15f && zh < 20.35f && ZoomActive()) {
            static BYTE zoombuf[128];
            const DWORD ar = *reinterpret_cast<volatile DWORD *>(*reinterpret_cast<volatile DWORD *>(kGraphicsConfig) + kGraphicsAspectOffset);
            const float k = (static_cast<float>(ar) / 10000.0f) / (16.0f / 9.0f);
            memcpy(zoombuf, reinterpret_cast<void *>(src), 128);
            for (int v = 0; v < 4; ++v) reinterpret_cast<float *>(zoombuf + v * 32)[0] *= k;
            const_cast<DWORD *>(args)[1] = reinterpret_cast<DWORD>(zoombuf);
            static LONG once = 0; if (InterlockedIncrement(&once) == 1) { char l[120]; sprintf_s(l, sizeof(l), "zoom overlay: quad stretch active, x scale %.4f (aspect %lu)", k, ar); Log(l); }
        }
    }
    if (g_qpN > 0 && stride == 32 && prims == 1) {   // debug live quad test: rescale X of quads at a given depth
        const float *s = reinterpret_cast<const float *>(src);
        for (int qi = 0; qi < g_qpN; ++qi) {
            const float dz = s[2] - g_qp[qi].z;
            if (dz < 0.05f && dz > -0.05f) {
                static BYTE qpbuf[128];
                memcpy(qpbuf, reinterpret_cast<void *>(src), 128);
                for (int v = 0; v < 4; ++v) reinterpret_cast<float *>(qpbuf + v * 32)[0] *= g_qp[qi].kx;
                const_cast<DWORD *>(args)[1] = reinterpret_cast<DWORD>(qpbuf);
                break;
            }
        }
    }
    LogBatchSig(0, batch, args[1], stride, prims, flags, reinterpret_cast<const float *>(args[7]));
    CtorRec &r = g_ctorRecs[(batch >> 4) & 4095];
    r.batch = batch; r.stride = stride; r.prims = prims; r.flags = flags;
    memcpy(r.data, reinterpret_cast<void *>(src), stride * nv);
    if ((flags & 0xFFFFFF) == 0xE11640 && g_debugTex) {
        static LONG logged = 0;
        if (InterlockedIncrement(&logged) <= 8) {
            char line[480];
            sprintf_s(line, sizeof(line), "dbg ctor flagmatch: batch=%08lX stride=%lu prims=%lu flags=%08lX aspect=%lu", batch, stride, prims, flags,
                      *reinterpret_cast<volatile DWORD *>(*reinterpret_cast<volatile DWORD *>(kGraphicsConfig) + kGraphicsAspectOffset));
            Log(line);
            for (DWORD v = 0; v < nv; ++v) {
                const float *f = reinterpret_cast<const float *>(r.data + v * stride);
                const DWORD nf = (stride / 4) < 8 ? (stride / 4) : 8;
                wsprintfA(line, "dbg ctor vtx %lu:", v);
                for (DWORD k = 0; k < nf; ++k) { char s[40]; sprintf_s(s, sizeof(s), " %.4f", f[k]); lstrcatA(line, s); }
                Log(line);
            }
        }
    }
}
bool InstallBatchCtorHook() {
    BYTE *stub = static_cast<BYTE *>(VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!stub) return false;
    size_t n = 0;
    // pushfd, pushad, lea eax,[esp+28h] (args), push eax, push ecx, mov eax,imm, call, add esp,8, popad, popfd
    const BYTE head[] = {0x9C, 0x60, 0x8D, 0x44, 0x24, 0x28, 0x50, 0x51, 0xB8};
    Emit(stub, n, head, sizeof(head));
    Emit32(stub, n, reinterpret_cast<DWORD>(&BatchCtorHook));
    const BYTE call[] = {0xFF, 0xD0, 0x83, 0xC4, 0x08, 0x61, 0x9D};
    Emit(stub, n, call, sizeof(call));
    Emit(stub, n, kBatchDrawExpected, 6);
    Emit8(stub, n, 0xE9); const size_t rel = n; Emit32(stub, n, 0);
    PatchRel32(stub, rel, n, kBatchCtor + 6);
    DWORD old = 0; VirtualProtect(stub, 64, PAGE_EXECUTE_READ, &old);
    return WriteJump(kBatchCtor, kBatchDrawExpected, 6, stub, g_batchCtorOriginal);
}

volatile LONG g_sigArmed = 0;
volatile LONG g_sigSmall = 0;   // %TEMP%\TruSigSmall.txt present: log only SMALL quads (cursor / small UI) instead of large ones
extern DWORD g_sigSeen[1024]; extern volatile LONG g_sigLogged;
DWORD WINAPI SigArmThread(LPVOID) {
    char path[MAX_PATH] = {};
    GetEnvironmentVariableA("TEMP", path, sizeof(path)); lstrcatA(path, "\\TruSigArm.txt");
    for (;;) {
        Sleep(150);
        const bool on = GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
        { char sp[MAX_PATH] = {}; GetEnvironmentVariableA("TEMP", sp, sizeof(sp)); lstrcatA(sp, "\\TruSigSmall.txt"); g_sigSmall = GetFileAttributesA(sp) != INVALID_FILE_ATTRIBUTES; }
        if (on && !g_sigArmed) { memset(g_sigSeen, 0, sizeof(g_sigSeen)); g_sigLogged = 0; g_sigArmed = 1; Log("dbg sig ARMED"); }
        else if (!on && g_sigArmed) { g_sigArmed = 0; Log("dbg sig DISARMED"); }
    }
    return 0;
}
// Debug: log each distinct batch signature once (both batch constructors) to identify full-screen UI quads.
DWORD g_sigSeen[1024]; volatile LONG g_sigLogged = 0;
void LogBatchSig(int cls, DWORD batch, DWORD src, DWORD stride, DWORD prims, DWORD flags, const float *m) {
    if (!g_debugTex || !g_sigArmed || (cls != 0 && !g_sigSmall) || !src || stride < 12 || stride > 64 || IsBadReadPtr(reinterpret_cast<void *>(src), stride * 3)) return;
    const float *v0 = reinterpret_cast<const float *>(src);
    {   // normally only large quads (full-screen style layers); in small mode only small ones (cursor etc.)
        const float *v2 = reinterpret_cast<const float *>(src + 2 * stride);
        const float w = v2[0] > v0[0] ? v2[0] - v0[0] : v0[0] - v2[0], hh = v2[1] > v0[1] ? v2[1] - v0[1] : v0[1] - v2[1];
        const bool smallQuad = w < 10.0f && hh < 10.0f;
        if (g_sigSmall ? !smallQuad : smallQuad) return;
    }
    DWORD h = 2166136261u;
    const float *va = reinterpret_cast<const float *>(src + stride);
    const float ex = va[0] - v0[0], ey = va[1] - v0[1];
    const DWORD parts[7] = {static_cast<DWORD>(cls), stride, prims, flags,
        static_cast<DWORD>(static_cast<int>((ex * ex + ey * ey) * 0.25f)), static_cast<DWORD>(static_cast<int>(v0[2])), 0};
    for (int i = 0; i < 7; ++i) { h ^= parts[i]; h *= 16777619u; }
    if (!h) h = 1;
    DWORD &slot = g_sigSeen[h & 1023];
    if (slot == h || g_sigLogged > 150) return;
    slot = h; InterlockedIncrement(&g_sigLogged);
    char line[480];
    const DWORD nv = (prims * 4 > 4 || prims == 0) ? 4 : prims * 4;
    int n = sprintf_s(line, sizeof(line), "dbg sig c%d b=%08lX st=%lu pr=%lu fl=%08lX", cls, batch, stride, prims, flags);
    if (m && !IsBadReadPtr(m, 64)) n += sprintf_s(line + n, sizeof(line) - n, " M[%.3f %.3f %.3f | %.3f %.3f %.3f]", m[0], m[5], m[10], m[12], m[13], m[14]);
    for (DWORD v = 0; v < nv && v < 4 && n < 400; ++v) {
        const float *f = reinterpret_cast<const float *>(src + v * stride);
        n += sprintf_s(line + n, sizeof(line) - n, " v%lu(%.3f %.3f %.3f)", v, f[0], f[1], f[2]);
    }
    Log(line);
}
extern "C" void __cdecl BatchCtorHookB(DWORD batch, const DWORD *args) {   // FUN_00502FF0
    if (IsBadReadPtr(args, 40)) return;
    const DWORD fmt = args[2];
    if (!fmt || IsBadReadPtr(reinterpret_cast<void *>(fmt), 16)) return;
    LogBatchSig(1, batch, args[1], *reinterpret_cast<const BYTE *>(fmt + 10), args[3], args[4], reinterpret_cast<const float *>(args[7]));
}
BYTE g_batchCtorBOriginal[6] = {};
bool InstallBatchCtorHookB() {
    BYTE *stub = static_cast<BYTE *>(VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!stub) return false;
    size_t n = 0;
    const BYTE head[] = {0x9C, 0x60, 0x8D, 0x44, 0x24, 0x28, 0x50, 0x51, 0xB8};
    Emit(stub, n, head, sizeof(head));
    Emit32(stub, n, reinterpret_cast<DWORD>(&BatchCtorHookB));
    const BYTE call[] = {0xFF, 0xD0, 0x83, 0xC4, 0x08, 0x61, 0x9D};
    Emit(stub, n, call, sizeof(call));
    Emit(stub, n, kBatchDrawExpected, 6);
    Emit8(stub, n, 0xE9); const size_t rel = n; Emit32(stub, n, 0);
    PatchRel32(stub, rel, n, 0x00502FF0 + 6);
    DWORD old = 0; VirtualProtect(stub, 64, PAGE_EXECUTE_READ, &old);
    return WriteJump(0x00502FF0, kBatchDrawExpected, 6, stub, g_batchCtorBOriginal);
}
extern "C" void __cdecl PdaEngineTextureHook(DWORD stage, void *wrapper, const DWORD *retSlot) {
    static volatile LONG calls = 0, activeCalls = 0;
    const LONG c = InterlockedIncrement(&calls);
    if (g_debugTex && wrapper) DebugLogTexture(wrapper);
    if (g_debugTex && wrapper && wrapper == g_reticleWrapper) {
        // Who binds the reticle texture? Log code addresses found on the stack (call chain), rate limited.
        static DWORD lastTick = 0; static int logged = 0;
        const DWORD now = GetTickCount();
        InterlockedExchange(&g_reticlePending, 1);
        if (logged < 3 && now - lastTick > 1500) {
            lastTick = now; ++logged;
            char line[480] = {}; int n = wsprintfA(line, "dbg reticle bind: stage=%lu ret=%08lX chain:", stage, retSlot ? *retSlot : 0);
            for (int i = 0; i < 48 && retSlot; ++i) {
                if (IsBadReadPtr(retSlot + i, 4)) break;
                const DWORD v = retSlot[i];
                if (v >= 0x00401000 && v < 0x00800000 && n < 440) n += wsprintfA(line + n, " %08lX", v);
            }
            Log(line);
            const DWORD batch = g_currentBatch;   // FUN_00502cb0 'this' (draw batch) in progress during this bind
            if (batch && !IsBadReadPtr(reinterpret_cast<void *>(batch), 0xA0)) {
                sprintf_s(line, sizeof(line), "dbg reticle batch=%08lX aspect=%lu", batch,
                          *reinterpret_cast<volatile DWORD *>(*reinterpret_cast<volatile DWORD *>(kGraphicsConfig) + kGraphicsAspectOffset));
                Log(line);
                for (int row = 0; row < 3; ++row) {
                    int m = wsprintfA(line, "dbg reticle batch +%02X:", row * 0x30);
                    for (int k = 0; k < 12; ++k) m += wsprintfA(line + m, " %08lX", *reinterpret_cast<DWORD *>(batch + row * 0x30 + k * 4));
                    Log(line);
                }
                {
                    const CtorRec &r = g_ctorRecs[(batch >> 4) & 4095];
                    if (r.batch != batch) { Log("dbg reticle ctor rec: none for batch"); } else {
                    sprintf_s(line, sizeof(line), "dbg reticle ctor rec: stride=%lu prims=%lu flags=%08lX", r.stride, r.prims, r.flags); Log(line);
                    for (int v = 0; v < 4; ++v) {
                        const float *f = reinterpret_cast<const float *>(r.data + v * r.stride);
                        const int nf = static_cast<int>(r.stride / 4) < 8 ? static_cast<int>(r.stride / 4) : 8;
                        int m = wsprintfA(line, "dbg reticle src vtx %d:", v);
                        for (int k = 0; k < nf; ++k) { char t[40]; sprintf_s(t, sizeof(t), " %.4f", f[k]); lstrcatA(line, t); }
                        Log(line);
                    }
                    }
                }
                // 4x4 float block at +0x40 (matrix the batch sets before drawing)
                const float *f = reinterpret_cast<const float *>(batch + 0x40);
                for (int r = 0; r < 4; ++r) {
                    sprintf_s(line, sizeof(line), "dbg reticle matrix row %d: %.5f %.5f %.5f %.5f", r, f[r * 4], f[r * 4 + 1], f[r * 4 + 2], f[r * 4 + 3]);
                    Log(line);
                }
            }
        }
    }
    if (g_zoomFix && wrapper && !IsBadReadPtr(wrapper, 4)) {
        void **zvt = *reinterpret_cast<void ***>(wrapper);
        if (zvt && !IsBadReadPtr(zvt, 0x20)) {
            IDirect3DBaseTexture9 *ztex = reinterpret_cast<WrapperGetTexFn>(zvt[6])(wrapper);
            if (ztex && !IsBadReadPtr(ztex, 4)) ZoomInspect(ztex);
        }
    }
    const bool active = InterlockedCompareExchange(&g_pdaActive, 0, 0) != 0;
    if (active) {
        const LONG a = InterlockedIncrement(&activeCalls);
        if (a == 1 || a == 50 || a == 500) {
            char line[160] = {};
            sprintf_s(line, sizeof(line), "pda art: engine bind calls while PDA active=%ld (total=%ld featureOn=%ld)", a, c, g_pdaFeatureOn);
            Log(line);
        }
    } else if (c == 1 || c == 5000) {
        char line[96] = {};
        sprintf_s(line, sizeof(line), "pda art: engine bind hook alive, total calls=%ld", c);
        Log(line);
    }
    if (!active || !wrapper || !InterlockedCompareExchange(&g_pdaFeatureOn, 0, 0)) return;
    if (IsBadReadPtr(wrapper, 4)) return;
    void **vt = *reinterpret_cast<void ***>(wrapper);
    if (!vt || IsBadReadPtr(vt, 0x20)) return;
    IDirect3DBaseTexture9 *tex = reinterpret_cast<WrapperGetTexFn>(vt[6])(wrapper);
    if (tex && !IsBadReadPtr(tex, 4)) PdaInspect(tex);
}

DWORD WINAPI PdaEngineHookThread(LPVOID) {
    InitializeCriticalSection(&g_pdaLock);
    g_debugTex = ReadConfigInt("Debug", "LogTextures", 0);
    g_debugDump = ReadConfigInt("Debug", "DumpSmall", 0);
    g_reticleFix = ReadConfigInt("Reticle", "Fix", 1);
    g_dimFix = ReadConfigInt("MenuDim", "Fix", 1);
    g_cursorFix = ReadConfigInt("Cursor", "Fix", 1);
    g_cursorAnchorPct = ReadConfigInt("Cursor", "AnchorPercent", 0);
    g_zoomFix = ReadConfigInt("ZoomOverlay", "Fix", 1);
    if (g_zoomFix && ZoomResolvePath("Image21x9", "TruAspect\\Zoom\\zoom_21x9.png", g_zoomPath21) &&
        ZoomResolvePath("Image32x9", "TruAspect\\Zoom\\zoom_32x9.png", g_zoomPath32)) {
        HANDLE zh = CreateThread(nullptr, 0, ZoomAssetThread, nullptr, 0, nullptr); if (zh) CloseHandle(zh);
        Log("zoom overlay: enabled (images load from TruAspect\\Zoom; missing image = stock)");
    } else g_zoomFix = 0;
    if (g_reticleFix || g_dimFix || g_zoomFix || g_cursorFix || g_debugTex) Log(InstallBatchCtorHook() ? "batch-ctor hook installed (0x00502820)" : "batch-ctor hook FAILED");
    if (g_debugTex) { HANDLE sh = CreateThread(nullptr, 0, SigArmThread, nullptr, 0, nullptr); if (sh) CloseHandle(sh); sh = CreateThread(nullptr, 0, QuadPatchThread, nullptr, 0, nullptr); if (sh) CloseHandle(sh); }
    if (g_debugTex) { Log(InstallBatchCtorHookB() ? "debug: batch-ctor B hook installed (0x00502FF0)" : "debug: batch-ctor B hook FAILED"); }
    if (g_debugTex) {
        Log("debug: texture logging on ([Debug] LogTextures=1)");
        Log(InstallBatchDrawHook() ? "debug: batch-draw hook installed (0x00502CB0)" : "debug: batch-draw hook FAILED");
        { HANDLE dh = CreateThread(nullptr, 0, DebugDrawHookThread, nullptr, 0, nullptr); if (dh) CloseHandle(dh); }
        HANDLE dw = CreateThread(nullptr, 0, DebugWindowThread, nullptr, 0, nullptr); if (dw) CloseHandle(dw);
    }
    if (ReadConfigInt("PdaBackground", "Enable", 1) == 0) { Log("pda art: disabled by INI ([PdaBackground] Enable=0)"); return 0; }
    if (!PdaResolvePath("Image", "TruAspect\\PDA\\pda_21x9.png", g_pdaArtPath)) return 0;
    if (memcmp(reinterpret_cast<void *>(kEngineSetTexture), kEngineSetTextureExpected, 5) != 0) {
        Log("pda art: engine bind signature differs; feature off"); return 0;
    }
    BYTE *stub = static_cast<BYTE *>(VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!stub) { Log("pda art: stub allocation failed; feature off"); return 0; }
    size_t n = 0;
    // pushfd, pushad, lea eax,[esp+24h]; push eax (address of the return address), push tex, push stage, mov eax,imm
    const BYTE head[] = {0x9C, 0x60, 0x8D, 0x44, 0x24, 0x24, 0x50, 0xFF, 0x74, 0x24, 0x30, 0xFF, 0x74, 0x24, 0x30, 0xB8};
    Emit(stub, n, head, sizeof(head));
    Emit32(stub, n, reinterpret_cast<DWORD>(&PdaEngineTextureHook));
    const BYTE call[] = {0xFF, 0xD0, 0x83, 0xC4, 0x0C, 0x61, 0x9D};
    Emit(stub, n, call, sizeof(call));
    Emit(stub, n, kEngineSetTextureExpected, 5);
    Emit8(stub, n, 0xE9); const size_t rel = n; Emit32(stub, n, 0);
    PatchRel32(stub, rel, n, kEngineSetTexture + 5);
    DWORD old = 0; VirtualProtect(stub, 64, PAGE_EXECUTE_READ, &old);
    if (!WriteJump(kEngineSetTexture, kEngineSetTextureExpected, 5, stub, g_engineSetTextureOriginal)) {
        Log("pda art: engine bind hook write failed; feature off"); return 0;
    }
    HANDLE t = CreateThread(nullptr, 0, PdaAssetThread, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
    Log("pda art: engine texture-bind hook installed (0x00527840)");
    return 0;
}

DWORD WINAPI UiScaleTickThread(LPVOID) {
    for (;;) {
        Sleep(16);
        LONG pdaAlive = 0;
        const DWORD config = *reinterpret_cast<volatile DWORD *>(kGraphicsConfig);
        const DWORD ratio = config ? *reinterpret_cast<volatile DWORD *>(config + kGraphicsAspectOffset) : 0;
        const bool wide = ratio > 17777 && ratio <= 50000;
        const float aspect = static_cast<float>(ratio) / 10000.0f;
        for (int i = 0; i < kUiRegistrySize; ++i) {
            const DWORD obj = static_cast<DWORD>(g_uiRegistry[i].obj);
            if (!obj) continue;
            const LONG kind = g_uiRegistry[i].kind;
            bool valid = !IsBadReadPtr(reinterpret_cast<void *>(obj), kUiPdaBackgroundScaleXOffset + 4) &&
                         *reinterpret_cast<volatile DWORD *>(obj) == kUiRenderImageVtable;
            const char *name = nullptr;
            if (valid) {
                name = *reinterpret_cast<const char *volatile *>(obj + kUiRenderImageNameOffset);
                valid = name && !IsBadStringPtrA(name, 32) &&
                         ((kind == 1 && StartsWithCaseInsensitive(name, "loading_bg_")) ||
                         (kind == 2 && (StartsWithCaseInsensitive(name, "outfit_") || StartsWithCaseInsensitive(name, "dlc_outfit_"))) ||
                         (kind == 3 && strcmp(name, "pda_bg_1280") == 0) ||
                         (kind == 4 && StartsWithCaseInsensitive(name, "legal_")));
            }
            if (!valid) { InterlockedExchange(&g_uiRegistry[i].obj, 0); continue; }
            if (kind == 1) {
                // Universal loading_bg_* crop: +0xE4 = 1.5 at 32:9 (owner-verified on dungeon and Thailand 2026-11-30; Mexico pending test).
                // Other ratios write nothing, so unverified arts keep their stock E4. E0 untouched.
                if (wide && ratio >= 30000) *reinterpret_cast<volatile float *>(obj + 0xE4) = 1.5f;
            } else if (kind == 2) {
                // Outfit preview is driven by +0xE0 (E4 untouched). Computed from the stock
                // baseline every tick, so repeated writes never compound.
                const float factor = wide ? (16.0f / 9.0f) / aspect : 1.0f;
                *reinterpret_cast<volatile float *>(obj + 0xE0) = kOutfitStockE0 * factor;
            } else if (kind == 4) {
                // Start/legal screen: squeeze to a centered 16:9 width on wider aspects (stock E0 = 1.0).
                *reinterpret_cast<volatile float *>(obj + kUiPdaBackgroundScaleXOffset) = (wide && aspect > (16.0f / 9.0f)) ? (16.0f / 9.0f) / aspect : 1.0f;
            } else if (kind == 3) {
                // PDA background: keep its source image at 16:9 width on wider configured aspects.
                // Visually confirmed at the game's 64:27 ("21:9") and 32:9 profiles.
                float factor = (wide && aspect > (16.0f / 9.0f)) ? (16.0f / 9.0f) / aspect : 1.0f;
                // v23: with the external 21:9 art in the texture, fill the width at 21:9 and
                // keep the same 21:9 shape (black side bars) at anything wider.
                if (wide && ratio > 20000 && InterlockedCompareExchange(&g_pdaArtApplied, 0, 0))
                    factor = (ratio >= 30000) ? 23703.0f / static_cast<float>(ratio) : 1.0f;
                *reinterpret_cast<volatile float *>(obj + kUiPdaBackgroundScaleXOffset) = factor;
                pdaAlive = 1;
            }
        }
        if (pdaAlive != g_pdaActive) {
            Log(pdaAlive ? "pda art: PDA background object alive (activation)" : "pda art: PDA background object gone");
            if (pdaAlive) {
                memset(g_pdaRej, 0, sizeof(g_pdaRej));
                memset(g_pdaSeen, 0, sizeof(g_pdaSeen));
                InterlockedExchange(&g_pdaNeedVerify, 1);
            }
            InterlockedExchange(&g_pdaActive, pdaAlive);
        }
    }
    return 0;
}

void __fastcall UiRenderImageBindHook(void *thisPtr) {
    g_uiRenderImageBindOriginal(thisPtr);
    if (!thisPtr) return;
    const char *name = *reinterpret_cast<const char **>(static_cast<BYTE *>(thisPtr) + kUiRenderImageNameOffset);
    if (!name || !name[0]) return;
    if (g_debugTex) { // log every distinct UIRenderImage resource name with its scale fields
        static char seenNames[256][48]; static int seenCount = 0;
        bool seen = false;
        for (int i = 0; i < seenCount; ++i) if (strncmp(seenNames[i], name, 47) == 0) { seen = true; break; }
        if (!seen && seenCount < 256) {
            strncpy(seenNames[seenCount++], name, 47);
            const BYTE *o = static_cast<BYTE *>(thisPtr);
            char line[256] = {};
            sprintf_s(line, sizeof(line), "dbg ui_image: %.60s obj=%p D0=%.4f D4=%.4f E0=%.4f E4=%.4f", name, thisPtr,
                      *reinterpret_cast<const float *>(o + 0xD0), *reinterpret_cast<const float *>(o + 0xD4),
                      *reinterpret_cast<const float *>(o + 0xE0), *reinterpret_cast<const float *>(o + 0xE4));
            Log(line);
        }
    }
    if (StartsWithCaseInsensitive(name, "loading_bg_")) RegisterUiObject(reinterpret_cast<DWORD>(thisPtr), 1);
    else if (StartsWithCaseInsensitive(name, "outfit_") || StartsWithCaseInsensitive(name, "dlc_outfit_")) RegisterUiObject(reinterpret_cast<DWORD>(thisPtr), 2);
    else if (strcmp(name, "pda_bg_1280") == 0) RegisterUiObject(reinterpret_cast<DWORD>(thisPtr), 3);
    else if (StartsWithCaseInsensitive(name, "legal_")) {
        static int legalFix = -1;
        if (legalFix < 0) legalFix = ReadConfigInt("LegalScreen", "Fix", 1);
        if (legalFix) RegisterUiObject(reinterpret_cast<DWORD>(thisPtr), 4);
    }
    const DWORD config = *reinterpret_cast<volatile DWORD *>(kGraphicsConfig);
    const DWORD ratio = config ? *reinterpret_cast<volatile DWORD *>(config + kGraphicsAspectOffset) : 0;
    if (ratio <= 17777 || ratio > 50000) return;

    if (StartsWithCaseInsensitive(name, "loading_bg_")) {
        // Crop is driven per tick on +0xE4 (see UiScaleTickThread); nothing written at bind.
        char line[192] = {};
        sprintf_s(line, sizeof(line), "ui_image loading_bg registered: %s (E4 driven per tick)", name);
        Log(line);
    } else if (StartsWithCaseInsensitive(name, "outfit_") || StartsWithCaseInsensitive(name, "dlc_outfit_")) {
        // Outfit preview is driven per tick on +0xE0 (see UiScaleTickThread).
        char line[192] = {};
        sprintf_s(line, sizeof(line), "ui_image outfit preview registered: %s (E0 driven per tick)", name);
        Log(line);
    } else if (strcmp(name, "pda_bg_1280") == 0) {
        char line[192] = {};
        sprintf_s(line, sizeof(line), "ui_image PDA background registered: %s (E0 aspect fit driven per tick)", name);
        Log(line);
    }
}

bool InstallUiRenderImageHook() {
    if (memcmp(reinterpret_cast<void *>(kUiRenderImageBind), kUiBindExpected, sizeof(kUiBindExpected)) != 0) {
        Log("ui_image hook refused: signature mismatch at 0x005A6F90");
        return false;
    }
    g_uiBindTrampoline = static_cast<BYTE *>(VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!g_uiBindTrampoline) {
        Log("ui_image hook refused: trampoline allocation failed");
        return false;
    }
    memcpy(g_uiBindTrampoline, kUiBindExpected, sizeof(kUiBindExpected));
    g_uiBindTrampoline[sizeof(kUiBindExpected)] = 0xE9;
    const DWORD retDisp = (kUiRenderImageBind + sizeof(kUiBindExpected)) -
                          (reinterpret_cast<DWORD>(g_uiBindTrampoline) + sizeof(kUiBindExpected) + 5);
    memcpy(g_uiBindTrampoline + sizeof(kUiBindExpected) + 1, &retDisp, sizeof(retDisp));
    DWORD old = 0;
    VirtualProtect(g_uiBindTrampoline, 32, PAGE_EXECUTE_READ, &old);
    g_uiRenderImageBindOriginal = reinterpret_cast<UiRenderImageBindFn>(g_uiBindTrampoline);

    if (!WriteJump(kUiRenderImageBind, kUiBindExpected, sizeof(kUiBindExpected),
                   reinterpret_cast<BYTE *>(&UiRenderImageBindHook), g_uiBindOriginal)) {
        Log("ui_image hook refused: WriteJump failed");
        return false;
    }
    HANDLE tick = CreateThread(nullptr, 0, UiScaleTickThread, nullptr, 0, nullptr);
    if (tick) CloseHandle(tick);
    Log("installed: UIRenderImage bind hook + per-tick scale reapply (loading crop, outfit unstretch, PDA background aspect fit)");
    return true;
}

DWORD WINAPI InstallThread(LPVOID) {
    Sleep(100);
    if (reinterpret_cast<DWORD>(GetModuleHandleA(nullptr)) != kImageBase) {
        Log("refused: unexpected executable image base");
        return 0;
    }
    const bool fmvEnabled = ReadConfig();
    InstallAspectMenuHooks();
    InstallUiRenderImageHook();
    { HANDLE pdaThread = CreateThread(nullptr, 0, PdaEngineHookThread, nullptr, 0, nullptr); if (pdaThread) CloseHandle(pdaThread); }
    if (ReadConfigInt("Cutscene", "PerFrameFovMonitor", 0) != 0) {
        InstallCutsceneFovHook();
    } else {
        Log("per-frame cutscene FOV monitor disabled by INI");
    }
    if (!fmvEnabled) { Log("FMV ultrawide crop disabled by INI; aspect menu hook handled independently"); return 0; }
    if (memcmp(reinterpret_cast<void *>(kMovieEntry),kMovieExpected,sizeof(kMovieExpected)) != 0 ||
        memcmp(reinterpret_cast<void *>(kMovieDrawCall),kDrawExpected,sizeof(kDrawExpected)) != 0) {
        Log("FMV hooks refused: game code signatures do not match; aspect menu hook status is independent");
        return 0;
    }
    g_movieStub = static_cast<BYTE *>(VirtualAlloc(nullptr,256,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));
    g_drawStub = static_cast<BYTE *>(VirtualAlloc(nullptr,256,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));
    if (!g_movieStub || !g_drawStub) { Log("refused: executable stub allocation failed"); return 0; }
    const size_t movieLen = BuildMovieEntryStub(g_movieStub);
    const size_t drawLen = BuildDrawStub(g_drawStub);
    DWORD old = 0;
    VirtualProtect(g_movieStub,movieLen,PAGE_EXECUTE_READ,&old);
    VirtualProtect(g_drawStub,drawLen,PAGE_EXECUTE_READ,&old);
    if (!WriteJump(kMovieEntry,kMovieExpected,sizeof(kMovieExpected),g_movieStub,g_movieOriginal)) {
        Log("refused: movie-entry hook write failed"); return 0;
    }
    if (!WriteJump(kMovieDrawCall,kDrawExpected,sizeof(kDrawExpected),g_drawStub,g_drawOriginal)) {
        DWORD p=0; VirtualProtect(reinterpret_cast<void *>(kMovieEntry),sizeof(g_movieOriginal),PAGE_EXECUTE_READWRITE,&p);
        memcpy(reinterpret_cast<void *>(kMovieEntry),g_movieOriginal,sizeof(g_movieOriginal));
        FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void *>(kMovieEntry),sizeof(g_movieOriginal));
        VirtualProtect(reinterpret_cast<void *>(kMovieEntry),sizeof(g_movieOriginal),p,&old);
        Log("refused: draw hook write failed; movie-entry hook rolled back"); return 0;
    }
    InterlockedExchange(&g_installed,1);
    Log("installed: movie name filter plus ultrawide-only centered Bink crop; credits excluded; aspect selector handled independently");
    return 0;
}
} // namespace

BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID) {
    if (reason==DLL_PROCESS_ATTACH) {
        g_module=instance;
        DisableThreadLibraryCalls(instance);
        HANDLE thread=CreateThread(nullptr,0,InstallThread,nullptr,0,nullptr);
        if (thread) CloseHandle(thread);
    }
    return TRUE;
}

extern "C" __declspec(dllexport) const char *TruAspectVersion() {
    return "TruAspect 1.0 (per-frame cutscene aspect guard and preserved FOV)";
}


