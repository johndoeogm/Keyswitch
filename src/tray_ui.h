#pragma once

struct HWND__;
typedef HWND__* HWND;

namespace tray_ui {

constexpr unsigned WM_APP_TRAY = 0x8000 + 1; // WM_APP + 1
constexpr int IDM_TOGGLE_ENABLED = 40001;
constexpr int IDM_SETTINGS = 40002;
constexpr int IDM_TOGGLE_AUTOSTART = 40003;
constexpr int IDM_EXIT = 40004;
constexpr int IDM_TOGGLE_FIX_TYPOS = 40005;

bool add(HWND hwnd, void* hInstance);
void remove(HWND hwnd);

// Shows the tray context menu and returns the chosen command id (or 0).
int showMenu(HWND hwnd, bool enabled, bool fixTypos, bool autostart);

} // namespace tray_ui
