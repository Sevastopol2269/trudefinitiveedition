# TruShadowRes

This is the local 0.3 experimental source snapshot. It was statically checked but is not confirmed in game.
Its INI is disabled by default. Tests showed that the larger shadow atlas doubled shadows because shader filter
spacing did not change, so `BigAtlas` and `SunSize` remain off.

Build with `call plugins\build_plugin.cmd TruShadowRes` from the repository root. No built ASI is included.
Do not install this plugin without a separate compatibility, backup, test, and rollback plan.
