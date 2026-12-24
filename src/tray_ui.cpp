#include "tray_ui.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#include "resource.h"

namespace tray_ui {

namespace {
NOTIFYICONDATAW g_nid{};
bool g_added = false;
}

bool add(HWND hwnd, void* hInstance) {
    if (g_added) return true;
    HICON icon = static_cast<HICON>(LoadImageW(static_cast<HINSTANCE>(hInstance),
                                               MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON),
                                               GetSystemMetrics(SM_CYSMICON),
                                               LR_DEFAULTCOLOR));
    if (!icon) return false;
    g_nid = NOTIFYICONDATAW{};
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    g_nid.uCallbackMessage = WM_APP_TRAY;
    g_nid.hIcon = icon;
    wcscpy_s(g_nid.szTip, L"Keyswitch");
    if (!Shell_NotifyIconW(NIM_ADD, &g_nid)) {
        DestroyIcon(icon);
        return false;
    }
    g_nid.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &g_nid);
    // Keep the HICON alive together with the tray icon; not destroyed here.
    g_added = true;
    return true;
}

void remove(HWND hwnd) {
    if (!g_added) return;
    g_nid.hWnd = hwnd;
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
    if (g_nid.hIcon) DestroyIcon(g_nid.hIcon);
    g_nid.hIcon = nullptr;
    g_added = false;
}

int showMenu(HWND hwnd, bool enabled, bool fixTypos, bool autostart) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return 0;
    AppendMenuW(menu, MF_STRING | (enabled ? MF_CHECKED : MF_UNCHECKED),
                IDM_TOGGLE_ENABLED, L"Автоисправление раскладки");
    AppendMenuW(menu, MF_STRING | (fixTypos ? MF_CHECKED : MF_UNCHECKED),
                IDM_TOGGLE_FIX_TYPOS, L"Автоисправление опечаток");
    AppendMenuW(menu, MF_STRING, IDM_SETTINGS, L"Настройки…");
    AppendMenuW(menu, MF_STRING | (autostart ? MF_CHECKED : MF_UNCHECKED),
                IDM_TOGGLE_AUTOSTART, L"Запускать с Windows");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_EXIT, L"Выход");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    int cmd = static_cast<int>(TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD |
                                                        TPM_NONOTIFY,
                                              pt.x, pt.y, 0, hwnd, nullptr));
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
    return cmd;
}

} // namespace tray_ui
