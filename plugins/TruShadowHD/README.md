# TruShadowHD

Experimental real-time shadow-resolution plugin for the GOG PC executable. Source `TruShadowHD.cpp` is the 0.16
uniform-scale build. It enlarges the shadow atlas while keeping the game's stock packer, light selection, and
budget; matching shadow pixel shaders have their atlas constants rescaled and their filter widened.

The owner reported a visible improvement at `Scale=4`, but the result is not yet objectively confirmed with a
same-scene, same-camera `Scale=1` versus `Scale=4` comparison. Some areas still have poor or jagged shadows, and
performance and earlier VRAM readings need further characterization. See
[the test findings](../../docs/SHADOW_RESOLUTION_HD.md).

`TruShadowHD_016d.cpp` is a diagnostic variant with F7/F8 probes used to investigate individual shadow slots. It
is not the normal build and does not contain a confirmed fix for the remaining poor-quality areas.

The checked-in INI defaults to `Scale=1` (stock behavior). `Scale=2` and `Scale=4` increase atlas dimensions and
memory use; `Scale=4` was the tested setting. No built ASI or game files are included.

Build the 0.16 source with `call plugins\TruShadowHD\build.cmd` from the repository root. The script only writes
the ASI and INI to the ignored `build\TruShadowHD\` directory; it does not install them into a game folder.
Requires the 32-bit MSYS2/MinGW g++ toolchain. Steam compatibility is untested.
