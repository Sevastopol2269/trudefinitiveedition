@echo off
setlocal

echo === Building TruAspect ===
call "%~dp0TruAspect\build_gcc.cmd" TruAspect
if errorlevel 1 exit /b 1

for %%P in (TruFlashShadow TruShadowRes TruShadowHD TruBlobShadow TruLightPrio) do (
    echo === Building %%P ===
    call "%~dp0build_plugin.cmd" %%P
    if errorlevel 1 exit /b 1
)

echo Build outputs are under build\.
