@echo off
setlocal
set "NAME=%~1"
if not defined NAME set "NAME=gcc_build"
set "ROOT=%~dp0..\.."
set "OUT=%ROOT%\build\%NAME%"

where g++ >nul 2>nul
if errorlevel 1 (
    echo error: 32-bit MinGW-w64 g++ was not found on PATH.
    exit /b 1
)

if not exist "%OUT%" mkdir "%OUT%"
g++ -std=c++17 -O2 -m32 -shared -static -s -Wall -Wno-unused-function -Wno-misleading-indentation -o "%OUT%\TruAspect.asi" "%~dp0TruAspect.cpp" -lwindowscodecs -lole32 -luuid -luser32 -lkernel32
if errorlevel 1 exit /b 1
copy /y "%~dp0TruAspect.ini" "%OUT%\TruAspect.ini" >nul
if errorlevel 1 exit /b 1
echo built %OUT%\TruAspect.asi
