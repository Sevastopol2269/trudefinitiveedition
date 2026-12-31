# TruFlashShadow

This repository contains source 0.7.6 StockUnits, a disabled experimental main INI, and a disabled Xbox profile.
The 0.7.6 source adds per-stream-unit stock zoning when `AllZones=2`.

The owner reported a successful GOG `B270_acqua` test using the Xbox-accurate profile with ASI 0.7.1. The 0.7.6
StockUnits source was built earlier but has not been installed or tested in game; it is not covered by that result.
The checked-in Xbox profile keeps stock zoning and `StaticAllCast=0`, but its current source/profile combination is
unverified. Keep both INIs disabled. The main INI is an experimental beyond-Xbox profile, not a recommendation.
Lara/body/gear shadow exclusion remains unresolved, and Steam compatibility is untested.

Build with `call plugins\build_plugin.cmd TruFlashShadow` from the repository root. The build only creates files
under ignored `build/`; it does not install them.

No built ASI is included. Do not install this plugin without a separate compatibility, backup, test, and rollback
plan.
