@echo off
chcp 65001 >nul
echo === Personal Finance Win32 (MinGW GCC Build) ===

if not exist build mkdir build

gcc -O2 -Wall -DUNICODE -D_UNICODE -mwindows ^
    -Isrc -Ithird_party/sqlite -Ithird_party/cjson -Ithird_party/curl/include ^
    src/main.c src/finance_lib.c src/fx_api.c src/db.c src/charts.c src/ui_main.c ^
    third_party/sqlite/sqlite3.c third_party/cjson/cJSON.c ^
    -Lthird_party/curl/lib -lcurl -lcomctl32 -lcomdlg32 -lgdi32 -luser32 -lm ^
    -o build/PersonalFinance.exe

if errorlevel 1 (
    echo [ERROR] MinGW build failed.
    exit /b 1
)

copy /Y third_party\curl\libcurl-x64.dll build\ >nul
copy /Y third_party\curl\curl-ca-bundle.crt build\ >nul

echo [SUCCESS] Built: build\PersonalFinance.exe
exit /b 0
