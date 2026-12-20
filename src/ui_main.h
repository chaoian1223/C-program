#ifndef UI_MAIN_H
#define UI_MAIN_H

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 建立並啟動桌面主視窗，回傳 WinMain 結束碼 */
int ui_run(HINSTANCE hInstance, int nCmdShow);

#ifdef __cplusplus
}
#endif

#endif /* UI_MAIN_H */
