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
| TruAspect | v24g source, INI, build script, and feature notes | D-4 notes record owner testing on the GOG 1.1 executable: 21:9/32:9 choices in both selectors, base-game FMVs, camera behavior, and multiple UI paths. The final v24g sub-menu dim matcher was not rechecked in tailoring/concept-art menus at both ratios. Non-credit DLC FMVs are unverified; the UI tick worker's pointer checks do not eliminate a possible object-lifetime race. Steam compatibility is unverified. |
| TruFlashShadow | Source 0.7.4, test INI, and Xbox profile | The 0.7.4 reattach attempt failed in game; the last recorded interim install used 0.7.3. The imported INIs are disabled by default. The Xbox profile is not yet verified in game. |
| TruShadowRes | Source 0.3 and INI | Offline-checked draft, disabled by default, not confirmed in game. Enlarging the atlas caused doubled shadows due to shader filter spacing; `BigAtlas` and `SunSize` remain off. |
| TruFrameStep | Not imported in this batch | The separate D-6 record describes a compiled and statically validated 0.1 draft that has never been installed or run. Revisit only after the measure-only approach and its risks are reviewed. |

These are source snapshots, not a release or an install package. No `.asi`, game executable, game data, extracted
assets, logs, dumps, or private install state is included. TruAspect is synchronized to the v24g source/config
used for the D-4 GOG 1.1 tests; the external PDA artwork is not included. Do not treat those GOG results as Steam
compatibility evidence, or describe the final v24g tailoring/concept-art dim check as verified.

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

The script targets x86 and writes build outputs under the ignored `build\` directory. A successful build alone
does not establish that a plugin is safe or verified in game.

To build all three source snapshots in one command, run `call plugins\build_all.cmd`. For output locations,
compatibility caveats, and manual install/rollback guidance, see [PLUGIN_INSTALL.md](./PLUGIN_INSTALL.md). The
build helper does not install files into a game folder.
