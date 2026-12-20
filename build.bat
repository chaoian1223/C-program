@echo off
setlocal enabledelayedexpansion
chcp 65001 >nul

echo === Personal Finance Win32 (MSVC Build) ===

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo [ERROR] vswhere.exe not found. Please install Visual Studio with C++ desktop workload.
    exit /b 1
)

for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
    set "VS_PATH=%%i"
)

if not defined VS_PATH (
    echo [ERROR] Visual Studio C++ Build Tools not found.
    exit /b 1
)

call "%VS_PATH%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 (
    echo [ERROR] Failed to initialize MSVC x64 environment.
    exit /b 1
)

if not exist build mkdir build

cl /nologo /O2 /W3 /utf-8 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS ^
   /Isrc /Ithird_party\sqlite /Ithird_party\cjson /Ithird_party\curl\include ^
   /Fobuild\ /Febuild\PersonalFinance.exe ^
   src\main.c src\finance_lib.c src\fx_api.c src\db.c src\charts.c src\ui_main.c ^
   third_party\sqlite\sqlite3.c third_party\cjson\cJSON.c ^
   /link /SUBSYSTEM:WINDOWS ^
   third_party\curl\lib\libcurl.lib ^
   user32.lib gdi32.lib comctl32.lib comdlg32.lib

if errorlevel 1 (
    echo [ERROR] Build failed.
    exit /b 1
)

copy /Y third_party\curl\libcurl-x64.dll build\ >nul
copy /Y third_party\curl\curl-ca-bundle.crt build\ >nul

echo [SUCCESS] Built: build\PersonalFinance.exe
exit /b 0
