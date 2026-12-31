# Building and manually installing the plugin snapshots

This guide covers the source snapshots in `plugins/`. It does not install anything, modify the game,
or include built binaries. Build success is not proof of game compatibility or in-game verification.
Any future live install or overwrite still requires your explicit approval.

## Build

Install 32-bit MinGW-w64/MSYS2 `mingw32` and Visual Studio 2022 Build Tools with the C++ x86 toolchain, then run
from the repository root:

```bat
call plugins\build_all.cmd
```

The script builds x86 ASIs and copies required configuration/sidecar files into the ignored `build/` directory:

| Source | Output |
|---|---|
| `plugins/TruAspect/` | `build/TruAspect/TruAspect.asi` and `TruAspect.ini` |
| `plugins/TruFlashShadow/` | `build/TruFlashShadow/TruFlashShadow.asi` and `TruFlashShadow.ini` |
| `plugins/TruShadowRes/` | `build/TruShadowRes/TruShadowRes.asi` and `TruShadowRes.ini` |
| `plugins/TruShadowHD/` | `build/TruShadowHD/TruShadowHD.asi` and `TruShadowHD.ini` |
| `plugins/TruBlobShadow/` | `build/TruBlobShadow/TruBlobShadow.asi`, `TruBlobShadow.hlsl`, and `TruBlobShadow.lights` |
| `plugins/TruLightPrio/` | `build/TruLightPrio/TruLightPrio.asi` and `TruLightPrio.ini` |

The FlashShadow build also copies its `profiles/` reference files. Keep build outputs local; do not commit them.

## Before a future install

- Confirm the target game executable and version are compatible. These imported snapshots target GOG 1.1; this
  repository does not claim a tested Steam build of these plugins.
- Close the game and use the verified game backup you already maintain. Also save copies of any same-name plugin
  and INI files that would be replaced. Do not overwrite an existing file without preserving it first.
- Check that the existing ModLoader setup loads ASIs from the directory you plan to use. Copy only the selected
  plugin's `.asi` and required matching config/sidecar files there; do not copy the whole `build/` tree.
- Install one plugin at a time and record the plugin version, INI settings, game executable version, test route,
  and outcome. Do not replace `tru.exe`, `mods/`, or unrelated plugins as part of this workflow.

Current status matters when choosing what to test:

- **TruAspect:** the v24g source targets GOG 1.1; the owner confirms all FMVs work and pause/sub-menu dimming,
  including tailoring/concept-art menus, is fixed at both 21:9 and 32:9. D-4 is complete. See
  [the feature notes](../plugins/TruAspect/README.md).
- **TruFlashShadow:** the owner-tested GOG `B270_acqua` result used the Xbox-accurate profile with ASI 0.7.1.
  The checked-in 0.7.6 source/config has not had a parity regression test; keep its INIs disabled. See
  [the feature notes](../plugins/TruFlashShadow/README.md).
- **TruShadowHD:** 0.19h has limited in-game evidence on GOG; no full regression pass or Steam test is recorded.
  The checked-in INI defaults to Scale 2. See [the feature notes](../plugins/TruShadowHD/README.md).
- **TruBlobShadow:** a shadow shape was confirmed in `l3_caverns_start`; the current stairhall adjustment is not
  verified. See [the feature notes](../plugins/TruBlobShadow/README.md).
- **TruLightPrio:** version 5 was used to prioritize a stairhall light; the current area guard is not separately
  regression-tested. See [the feature notes](../plugins/TruLightPrio/README.md).
- **TruShadowRes:** this snapshot is experimental and unconfirmed in game; its INI is disabled by default.

Do not treat the disabled experimental configurations as ready-to-use profiles.

## Manual rollback

Close the game. Restore the saved versions of any plugin or INI that existed before the test. If a file did not
exist before the test, move the test file into a dated holding folder rather than deleting it. Verify the restored
files and leave unrelated plugins untouched. This repository provides no automatic installer or rollback script.

For project-wide safety rules and current evidence, see [Definitive Edition scope](./DEFINITIVE_EDITION.md).
