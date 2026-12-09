# Definitive Edition project scope

This repository is the user's parallel project for base-game features that do not belong in the DLC port. Its
`definitive-edition` branch starts from `andrearicci93/trudlcport` commit `506975c`; the repository's `main` is not
used for this work.

Upstream's collaboration guidance separates base-game enhancements from DLC port/parity fixes. Coordinate DLC
port or parity changes with the upstream maintainers; keep base-game enhancements here. See
[upstream issue #13](https://github.com/andrearicci93/trudlcport/issues/13) for the collaboration discussion.

## Imported feature status

| Feature | Imported state | Evidence and limitations |
|---|---|---|
| TruAspect | v24g source, INI, build script, and feature notes | Owner-confirmed on the tested GOG 1.1 executable: all FMVs work; 21:9/32:9 choices are available in both selectors; pause and sub-menu dimming, including tailoring/concept-art menus, works at both ratios. D-4 is complete. The UI tick worker's pointer checks do not eliminate a possible object-lifetime race. Steam compatibility is unverified. |
| TruFlashShadow | Source 0.7.4, test INI, and Xbox profile | Owner-tested on GOG `B270_acqua` with the Xbox-accurate profile on ASI 0.7.1: `StaticAllCast=0` removes the hard cut, and stock zone behavior matches Xbox. The checked-in 0.7.4 source/config has not had a parity regression test; its INIs remain disabled. Lara/body/gear exclusion is ongoing and not implemented; Steam is untested. |
| TruShadowHD | Experimental 0.16 source, diagnostic 0.16d source, and default-stock INI | Owner-reported improvement at Scale=4 on GOG, but a controlled Scale=1 versus Scale=4 comparison is still needed. Some areas remain poor; performance and earlier VRAM readings are not fully characterized. No binary is included; Steam is untested. See [the findings](./SHADOW_RESOLUTION_HD.md). |
| TruShadowRes | Source 0.3 and INI | Offline-checked draft, disabled by default, not confirmed in game. Enlarging the atlas caused doubled shadows due to shader filter spacing; `BigAtlas` and `SunSize` remain off. |
| TruFrameStep | Not imported in this batch | The separate D-6 record describes a compiled and statically validated 0.1 draft that has never been installed or run. Revisit only after the measure-only approach and its risks are reviewed. |

These are source snapshots, not a release or an install package. No `.asi`, game executable, game data, extracted
assets, logs, dumps, or private install state is included. TruAspect is synchronized to the v24g source/config
used for the D-4 GOG 1.1 tests; the external PDA artwork is not included. Do not treat those GOG results as Steam
compatibility evidence.

## Regression and install safety

- Do not install or overwrite files in a game folder as part of repository work.
- Keep unverified experimental plugins and paths disabled by default. Do not treat compilation or static checks
  as gameplay verification.
- Before any future live test, make and verify a restorable backup of the current executable, mods, plugin files,
  configuration, and relevant state. Change one feature at a time; record the exact build, settings, test route,
  outcome, and rollback procedure.
- Check compatibility with the user's existing ASI mods and the target executable before a live test. Remove only
  the specific test plugin to roll it back; do not delete or replace unrelated mods.
- Keep game files, built binaries, generated logs, dumps, and personal paths out of commits.

## Building imported plugins

TruAspect uses 32-bit MinGW-w64/MSYS2 `mingw32`; from the repository root:

```bat
call plugins\TruAspect\build_gcc.cmd <build-name>
```

The other imported plugins use Visual Studio 2022 Build Tools:

```bat
call plugins\build_plugin.cmd TruFlashShadow
call plugins\build_plugin.cmd TruShadowRes
```

TruShadowHD is an experimental 32-bit MinGW build, separate from the aggregate build:

```bat
call plugins\TruShadowHD\build.cmd
```

The aggregate `plugins\build_all.cmd` uses both toolchains and writes x86 build outputs under the ignored `build\`
directory. A successful build alone does not establish that a plugin is safe or verified in game.

To build all three source snapshots in one command, run `call plugins\build_all.cmd`. For output locations,
compatibility caveats, and manual install/rollback guidance, see [PLUGIN_INSTALL.md](./PLUGIN_INSTALL.md). The
build helper does not install files into a game folder.
