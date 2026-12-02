@echo off
setlocal

for %%P in (TruAspect TruFlashShadow TruShadowRes) do (
    echo === Building %%P ===
    call "%~dp0build_plugin.cmd" %%P
    if errorlevel 1 exit /b 1
)

echo Build outputs are under build\.
