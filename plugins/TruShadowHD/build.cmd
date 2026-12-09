@echo off
setlocal

for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
set "OUT=%ROOT%\build\TruShadowHD"
if not defined MINGW32_BIN set "MINGW32_BIN=C:\msys64\mingw32\bin"

if not exist "%MINGW32_BIN%\g++.exe" (
    echo 32-bit MinGW g++ not found: "%MINGW32_BIN%\g++.exe"
    exit /b 2
)
if not exist "%OUT%" mkdir "%OUT%"

"%MINGW32_BIN%\g++.exe" -O2 -std=c++17 -shared -static -s "%~dp0TruShadowHD.cpp" -o "%OUT%\TruShadowHD.asi" -luser32
if errorlevel 1 exit /b %errorlevel%
copy /y "%~dp0TruShadowHD.ini" "%OUT%\TruShadowHD.ini" >nul
if errorlevel 1 exit /b %errorlevel%

echo Built TruShadowHD 0.16 in "%OUT%".
