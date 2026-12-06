# TruAspect — ultrawide aspect and FMV support

This source-only snapshot synchronizes TruAspect with the D-4 v24g (`v24g_subdim2`) implementation. It is an
opt-in base-game enhancement, separate from the DLC port. No ASI binary, game executable, extracted game assets, or
PDA artwork is included.

## Compatibility and build

The hooks and expected-byte checks target the GOG 1.1 executable used for the D-4 tests. A signature mismatch makes
the relevant hook refuse to install. The Steam executable has not been validated with this source; do not infer
Steam compatibility from the GOG test results.

Build on Windows with a 32-bit MinGW-w64/MSYS2 `mingw32` toolchain and the Windows Imaging Component libraries:

```bat
call plugins\TruAspect\build_gcc.cmd <build-name>
```

The script writes the ASI and INI to `build\<build-name>\`. The build was not rerun in this checkout because the
MinGW compiler is unavailable in the current environment.

## Implemented behavior

- Adds 21:9 (64:27, registry value `23703`) and 32:9 (`35556`) to the standalone setup dialog and in-game selector.
  The order is 4:3, 16:10, 16:9, 21:9, 32:9; the selected ultrawide ratio is retained when the display settings
  are revisited.
- On aspects above 2:1, crops the embedded matte only for the observed base-game non-credit FMV names
  `prevontr`, `medsea_loop`, `intro`, and `explode`. Credits and unrecognized names keep stock handling. The
  64:27 active image fills the viewport; at 32:9 it retains that shape with side pillars. Non-credit DLC FMVs
  have not been verified.
- Preserves the scripted cutscene camera's selected FOV and corrects a stale projection aspect without changing
  the gameplay camera.
- Applies aspect-specific UI handling for loading backgrounds, outfit previews, the legal/start screen, the PDA
  background, the manual-aim reticle, and pause/sub-menu dim layers.
- Logs to `%TEMP%\TruAspect.log`. Texture logging and small-texture dumps are disabled in the default INI.

The PDA art paths in the INI refer to user-supplied files relative to the folder containing `TruAspect.asi`. Those
images are intentionally not stored in this repository; if the replacement image is absent, the plugin logs this
and keeps stock PDA behavior. TexMod may also override the PDA background.

## Evidence and remaining checks

The D-4 notes record owner testing on the GOG 1.1 build: the aspect choices in both selectors, base-game FMVs,
21:9/32:9 switching, scripted-camera behavior, and multiple UI paths. The owner marked the D-4 work complete after
the v24g build was installed. However, the final v24g change broadened the sub-menu dim matcher; the handoff still
records a tailoring/concept-art sub-menu recheck at both 21:9 and 32:9 as pending. Do not describe that specific
final-build check as verified.

The 16 ms UI scale worker checks an object's vtable and resource name before writing, but a stale-object race
remains theoretically possible. The source also retains explicitly enabled diagnostic hooks; keep
`[Debug] LogTextures=0` and `[Debug] DumpSmall=0` for normal use.
