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
| TruAspect | Current local C++ source, INI, and feature notes | Strong owner-reported in-game progress: 21:9/32:9 choices verified in both the in-game selector and standalone setup dialog; base-game Bink behavior and 21:9/32:9 switching verified; cutscene FOV scaling verified at both ratios, with the v21 camera-only guard reported to preserve gameplay and shooting cameras; outfit preview and five loading screens tested at 32:9 (stock behavior at 21:9). The owner confirms credits have worked correctly for a long time; they are not an outstanding aspect test. Remaining: PDA menu text positioning did not respond to the tested candidate adjustment; some non-credit DLC and UI cases need separate confirmation. The UI tick worker's pointer checks do not eliminate a possible object-lifetime race. |
| TruFlashShadow | Source 0.7.4, test INI, and Xbox profile | Owner-tested on GOG `B270_acqua` with the Xbox-accurate profile on ASI 0.7.1: `StaticAllCast=0` removes the hard cut, and stock zone behavior matches Xbox. The checked-in 0.7.4 source/config has not had a parity regression test; its INIs remain disabled. Lara/body/gear exclusion is ongoing and not implemented; Steam is untested. |
| TruShadowRes | Source 0.3 and INI | Offline-checked draft, disabled by default, not confirmed in game. Enlarging the atlas caused doubled shadows due to shader filter spacing; `BigAtlas` and `SunSize` remain off. |
| TruFrameStep | Not imported in this batch | The separate D-6 record describes a compiled and statically validated 0.1 draft that has never been installed or run. Revisit only after the measure-only approach and its risks are reviewed. |

These are source snapshots, not a release or an install package. No `.asi`, game executable, game data, extracted
assets, logs, dumps, or private install state is included. The imported TruAspect source includes the v21
scripted-camera restriction that was uncommitted in its source worktree; the D-4 log records the owner-reported
in-game result on 2026-12-01. The imported INI enables this verified path. Keep the remaining limitations above
visible when reviewing or publishing it.

## Regression and install safety

- Do not install or overwrite files in a game folder as part of repository work.
- Keep unverified experimental plugins and paths disabled by default. The imported TruAspect v21 camera path is
  enabled in its INI based on the owner-reported in-game verification above. Do not treat compilation or static
  checks as gameplay verification.
- Before any future live test, make and verify a restorable backup of the current executable, mods, plugin files,
  configuration, and relevant state. Change one feature at a time; record the exact build, settings, test route,
  outcome, and rollback procedure.
- Check compatibility with the user's existing ASI mods and the target executable before a live test. Remove only
  the specific test plugin to roll it back; do not delete or replace unrelated mods.
- Keep game files, built binaries, generated logs, dumps, and personal paths out of commits.

## Building imported plugins

With Visual Studio 2022 Build Tools installed, run from the repository root:

```bat
call plugins\build_plugin.cmd TruAspect
call plugins\build_plugin.cmd TruFlashShadow
call plugins\build_plugin.cmd TruShadowRes
```

The script targets x86 and writes build outputs under the ignored `build\` directory. A successful build alone
does not establish that a plugin is safe or verified in game.

To build all three source snapshots in one command, run `call plugins\build_all.cmd`. For output locations,
compatibility caveats, and manual install/rollback guidance, see [PLUGIN_INSTALL.md](./PLUGIN_INSTALL.md). The
build helper does not install files into a game folder.
