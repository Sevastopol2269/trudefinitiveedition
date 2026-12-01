#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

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

const char kAspect21Label[] = "21:9"; // UI label; stored value is 64:27 (23703)
const char kAspect32Label[] = "32:9";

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

// The standalone setup dialog and the in-game display screen share this option
// registration path. Existing entries stay in place; append the two ultrawide
// choices before finalizing the combo box.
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
// the stock values first). Keep a registry of live loading_bg_/outfit_ objects and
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

DWORD WINAPI UiScaleTickThread(LPVOID) {
    for (;;) {
        Sleep(16);
        const DWORD config = *reinterpret_cast<volatile DWORD *>(kGraphicsConfig);
        const DWORD ratio = config ? *reinterpret_cast<volatile DWORD *>(config + kGraphicsAspectOffset) : 0;
        const bool wide = ratio > 17777 && ratio <= 50000;
        const float aspect = static_cast<float>(ratio) / 10000.0f;
        for (int i = 0; i < kUiRegistrySize; ++i) {
            const DWORD obj = static_cast<DWORD>(g_uiRegistry[i].obj);
            if (!obj) continue;
            const LONG kind = g_uiRegistry[i].kind;
            bool valid = !IsBadReadPtr(reinterpret_cast<void *>(obj), kUiRenderImageScaleYOffset + 4) &&
                         *reinterpret_cast<volatile DWORD *>(obj) == kUiRenderImageVtable;
            const char *name = nullptr;
            if (valid) {
                name = *reinterpret_cast<const char *volatile *>(obj + kUiRenderImageNameOffset);
                valid = name && !IsBadStringPtrA(name, 32) &&
                        ((kind == 1 && StartsWithCaseInsensitive(name, "loading_bg_")) ||
                         (kind == 2 && (StartsWithCaseInsensitive(name, "outfit_") || StartsWithCaseInsensitive(name, "dlc_outfit_"))));
            }
            if (!valid) { InterlockedExchange(&g_uiRegistry[i].obj, 0); continue; }
            if (kind == 1) {
                // Universal loading_bg_* crop: +0xE4 = 1.5 at 32:9 (owner-verified on dungeon and Thailand 2026-11-30; Mexico pending test).
                // Other ratios write nothing, so unverified arts keep their stock E4. E0 untouched.
                if (wide && ratio >= 30000) *reinterpret_cast<volatile float *>(obj + 0xE4) = 1.5f;
            } else {
                // Outfit preview is driven by +0xE0 (E4 untouched). Computed from the stock
                // baseline every tick, so repeated writes never compound.
                const float factor = wide ? (16.0f / 9.0f) / aspect : 1.0f;
                *reinterpret_cast<volatile float *>(obj + 0xE0) = kOutfitStockE0 * factor;
            }
        }
    }
    return 0;
}

void __fastcall UiRenderImageBindHook(void *thisPtr) {
    g_uiRenderImageBindOriginal(thisPtr);
    if (!thisPtr) return;
    const char *name = *reinterpret_cast<const char **>(static_cast<BYTE *>(thisPtr) + kUiRenderImageNameOffset);
    if (!name || !name[0]) return;
    if (StartsWithCaseInsensitive(name, "loading_bg_")) RegisterUiObject(reinterpret_cast<DWORD>(thisPtr), 1);
    else if (StartsWithCaseInsensitive(name, "outfit_") || StartsWithCaseInsensitive(name, "dlc_outfit_")) RegisterUiObject(reinterpret_cast<DWORD>(thisPtr), 2);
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
    Log("installed: UIRenderImage bind hook + per-tick scale reapply (32:9 loading_bg_ crop, ultrawide outfit preview unstretch)");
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
