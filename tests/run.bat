@echo off
setlocal
chcp 65001 >nul
set "vswhere=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%vswhere%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%i"
if not defined VSROOT exit /b 2
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 2
pushd "%~dp0.." || exit /b 2
set "D=%TEMP%\finance-test-%RANDOM%-%RANDOM%"
mkdir "%D%" || exit /b 2
set "rc=2"
cl /nologo /Od /utf-8 /W3 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS ^
  /Isrc /Ithird_party\sqlite /Ithird_party\cjson /Ithird_party\curl\include ^
  /Fo"%D%\\" /Fe"%D%\check.exe" "%~dp0integration.c" src\finance_lib.c src\db.c src\fx_api.c ^
  third_party\sqlite\sqlite3.c third_party\cjson\cJSON.c third_party\curl\lib\libcurl.lib || goto cleanup
copy third_party\curl\libcurl-x64.dll "%D%" >nul || goto cleanup
copy third_party\curl\curl-ca-bundle.crt "%D%" >nul || goto cleanup
pushd "%D%" || goto cleanup
check.exe %1
set "rc=%errorlevel%"
popd
:cleanup
popd
for %%f in (integration.obj db.obj finance_lib.obj fx_api.obj sqlite3.obj cJSON.obj check.lib check.exp check.exe libcurl-x64.dll curl-ca-bundle.crt rows.csv invalid.csv) do if exist "%D%\%%f" del /q "%D%\%%f"
rmdir "%D%" || exit /b 2
exit /b %rc%
