#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "ui_main.h"

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance;
    (void)lpCmdLine;

    /* 啟用高 DPI 感知，讓字體與圖表在筆電高解析度螢幕上保持清晰 */
    SetProcessDPIAware();

    return ui_run(hInstance, nCmdShow);
}
