# TruFlashShadow

This repository contains source 0.7.4, an experimental main INI, and an Xbox profile. The 0.7.4 reattach attempt
failed in game; the last recorded interim install used 0.7.3.

The owner later reported a successful GOG `B270_acqua` test using the Xbox-accurate profile with ASI 0.7.1. That
test is evidence for the 0.7.1 profile, not a regression test of this repository's 0.7.4 source/config combination.
The checked-in Xbox profile has the same core parity settings, including `StaticAllCast=0` and stock zone behavior,
but remains disabled by default. Keep both INIs disabled until the current source/profile combination is tested.
The main INI is an experimental beyond-Xbox profile, not a recommended configuration. Lara/body/gear shadow
exclusion is still an ongoing bugfix and is not implemented.

Build with `call plugins\build_plugin.cmd TruFlashShadow` from the repository root. Steam is untested.

No built ASI is included. Do not install this plugin without a separate compatibility, backup, test, and rollback
plan.
