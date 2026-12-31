# TruLightPrio

Experimental light-ordering plugin for Tomb Raider: Underworld PC. It moves configured lights toward the front
of the game's per-draw light list so they are less likely to lose one of the limited shadowed-light slots.
In configured areas, overflow handling can demote selected shadow lights while leaving duplicate and fire-coloured
lights out of the draw instead.

## Files and build

- `TruLightPrio.cpp`: x86 ASI source.
- `TruLightPrio.ini`: area and light-range list.

From the repository root, run `call plugins\build_plugin.cmd TruLightPrio`. The helper writes outputs under
ignored `build/`; it does not install them. No built ASI is included.

## Evidence and limits

Version 5 was used in game to prioritize the stairhall light. The checked-in source also limits overflow handling
to configured areas; that guard has not been separately regression-tested. The current INI is specific to
`l3_stairhall`. Other areas, Steam compatibility, and broader regression coverage are unverified.

Ctrl+Home toggles the feature; Ctrl+End writes a light-list snapshot. The plugin is not part of the DLC installer.
