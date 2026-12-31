@echo off
setlocal

if "%~1"=="" (
    echo Usage: call plugins\build_plugin.cmd ^<TruFlashShadow^|TruShadowRes^|TruShadowHD^|TruBlobShadow^|TruLightPrio^>
    exit /b 2
)

set "NAME=%~1"
set "PLUGIN=%~dp0%NAME%"
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
set "OUT=%ROOT%\build\%NAME%"
set "VCVARS=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"

if not exist "%PLUGIN%\%NAME%.cpp" (
    echo Plugin source not found: "%PLUGIN%\%NAME%.cpp"
    exit /b 2
)
if /I not "%NAME%"=="TruBlobShadow" if not exist "%PLUGIN%\%NAME%.ini" (
    echo Plugin configuration not found: "%PLUGIN%\%NAME%.ini"
    exit /b 2
)
if /I "%NAME%"=="TruBlobShadow" if not exist "%PLUGIN%\%NAME%.hlsl" (
    echo Plugin shader source not found: "%PLUGIN%\%NAME%.hlsl"
    exit /b 2
)
if not exist "%VCVARS%" (
    echo Visual Studio Build Tools vcvarsall.bat not found: "%VCVARS%"
    exit /b 2
)
if not exist "%OUT%" mkdir "%OUT%"

call "%VCVARS%" amd64_x86 >nul
if errorlevel 1 exit /b %errorlevel%

set "EXTRA_LIBS="
if /I "%NAME%"=="TruBlobShadow" set "EXTRA_LIBS=d3d9.lib d3dcompiler.lib"

cl /nologo /LD /O2 /MT /W4 /EHsc /std:c++17 /Fo"%OUT%\%NAME%.obj" /Fe"%OUT%\%NAME%.asi" "%PLUGIN%\%NAME%.cpp" /link /NOLOGO user32.lib kernel32.lib %EXTRA_LIBS%
if errorlevel 1 exit /b %errorlevel%
if exist "%PLUGIN%\%NAME%.ini" (
    copy /y "%PLUGIN%\%NAME%.ini" "%OUT%\%NAME%.ini" >nul
    if errorlevel 1 exit /b %errorlevel%
)
for %%F in (hlsl lights) do (
    if exist "%PLUGIN%\%NAME%.%%F" (
        copy /y "%PLUGIN%\%NAME%.%%F" "%OUT%\%NAME%.%%F" >nul
        if errorlevel 1 exit /b %errorlevel%
    )
)
if exist "%PLUGIN%\profiles" xcopy "%PLUGIN%\profiles" "%OUT%\profiles\" /E /I /Y >nul
if errorlevel 1 exit /b %errorlevel%
