# TruShadowHD findings

## Status

TruShadowHD 0.16 is an experimental GOG PC plugin for increasing real-time shadow resolution. The owner reported
improvement at `Scale=4`, but later noted that a controlled, same-scene and same-camera comparison against
`Scale=1` is still needed. Some outdoor and spot-lit areas retain poor or jagged shadows. This is not a finished
fix or a release.

The checked-in `TruShadowHD.cpp` is the 0.16 uniform-scale source. `TruShadowHD_016d.cpp` is a diagnostic variant
used to probe individual shadow slots; its reports help locate problem areas but do not establish a final fix.

## Approach

- The stock 4096x3072 shadow atlas is enlarged by the configured scale (1, 2, or 4).
- The game's stock atlas packer, light selection, and shadow budget are retained; packed rectangles are scaled.
- Pixel shaders that sample the shadow atlas are identified and their embedded atlas constants rescaled.
- The matched filter pattern is widened to 16 samples. Other shader patterns remain unchanged.
- The default INI uses `Scale=1` so the plugin does not change stock shadow behavior unless explicitly configured.

## Owner-reported test evidence

- On the owner's GOG `tru.exe`, 0.16 at `Scale=4` was reported to improve shadow detail in many areas; Jan Mayen
  was better. The exact game build was not recorded in the source test notes.
- Southern Mexico and several other outdoor or spot-lit areas still showed inconsistent quality. Diagnostic
  reports found shadow slots requesting 256 or 512 pixels in some areas, while other poor shadows already used
  4096-pixel slots. Raising low requests or changing spot selection remains unimplemented and could affect other
  lights.
- A 0.16d diagnostic run measured a 16384x12288 D16 atlas. The owner estimated the atlas itself at about 384 MiB;
  a separate 581 MB dedicated-VRAM reading was consistent with that, but earlier higher readings were not
  explained and graphics settings differed between sessions.
- The owner reported high GPU load in shadow-dense areas. Comparative performance and quality measurements are
  still needed.
- The latest proposed quality check is a `Scale=1` versus `Scale=4` comparison at the same location, camera, and
  graphics settings. Do not treat the reported visual improvement as objectively confirmed until that comparison
  is recorded.

Steam compatibility, extended-session stability, and compatibility with other shadow plugins have not been
verified. The plugin checks expected executable bytes before patching, but that is not a substitute for testing
and a recoverable backup.

## Scope and safety

This plugin targets real-time shadow maps; it does not modify baked shadows. It is separate from TruFlashShadow,
which addresses flashlight-shadow behavior rather than this resolution work.

No built ASI, game executable, installed game data, private install paths, or raw run logs are included in this
repository. Build the plugin separately and use a backup and rollback plan before any live test.
