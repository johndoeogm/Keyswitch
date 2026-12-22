#include <windows.h>

#include "app.h"

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\KeyswitchSingleton");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(L"KeyswitchHiddenWnd", nullptr);
        if (existing) PostMessageW(existing, WM_APP_SHOW_SETTINGS, 0, 0);
        CloseHandle(mutex);
        return 0;
    }

    App app;
    int rc = app.run(hInst);

    if (mutex) {
        ReleaseMutex(mutex);
        CloseHandle(mutex);
    }
    return rc;
}
