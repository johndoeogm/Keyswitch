#include "settings_ui.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>

#include "version.h"

namespace {

enum ControlId {
    IDC_CHK_ENABLED = 1001,
    IDC_CHK_SOUND = 1002,
    IDC_CHK_AUTOSTART = 1003,
    IDC_BTN_CONVERT = 1004,
    IDC_BTN_UNDO = 1005,
    IDC_BTN_OK = 1007,
    IDC_BTN_CANCEL = 1008,
    IDC_STATIC_HINT = 1009,
    IDC_STATIC_VERSION = 1011,
    IDC_CHK_FIX_TYPOS = 1012,
    IDC_CHK_OVERLAY = 1013,
};

struct DialogState {
    HWND hwnd = nullptr;
    HWND chkEnabled = nullptr;
    HWND chkSound = nullptr;
    HWND chkAutostart = nullptr;
    HWND chkFixTypos = nullptr;
    HWND chkOverlay = nullptr;
    HWND btnConvert = nullptr;
    HWND btnUndo = nullptr;
    HWND hintConvert = nullptr;
    HWND hintUndo = nullptr;
    Settings working;
    std::function<void(const Settings&)> onApply;
    bool applied = false;
    int captureTarget = 0; // 0 none, 1 convert, 2 undo
};

DialogState g_dlg;
bool g_classRegistered = false;

void makeFont(HWND hwnd) {
    HFONT font = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
}

HWND createChild(HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style,
                 int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(0, cls, text, style | WS_CHILD | WS_VISIBLE, x, y, w, h,
                             parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                             GetModuleHandleW(nullptr), nullptr);
    if (c) makeFont(c);
    return c;
}

void updateHotkeyButtons() {
    if (!g_dlg.btnConvert || !g_dlg.btnUndo) return;
    if (g_dlg.captureTarget == 1)
        SetWindowTextW(g_dlg.btnConvert, L"Нажмите клавишу…");
    else
        SetWindowTextW(g_dlg.btnConvert, hotkeyToString(g_dlg.working.hotkeyConvert).c_str());
    if (g_dlg.captureTarget == 2)
        SetWindowTextW(g_dlg.btnUndo, L"Нажмите клавишу…");
    else
        SetWindowTextW(g_dlg.btnUndo, hotkeyToString(g_dlg.working.hotkeyUndo).c_str());
    if (g_dlg.hintConvert) {
        SetWindowTextW(g_dlg.hintConvert,
                       g_dlg.captureTarget == 1
                           ? L"Нажмите сочетание клавиш\r\n(Esc — отмена)"
                           : L"");
        InvalidateRect(g_dlg.hintConvert, nullptr, TRUE);
        UpdateWindow(g_dlg.hintConvert);
    }
    if (g_dlg.hintUndo) {
        SetWindowTextW(g_dlg.hintUndo,
                       g_dlg.captureTarget == 2
                           ? L"Нажмите сочетание клавиш\r\n(Esc — отмена)"
                           : L"");
        InvalidateRect(g_dlg.hintUndo, nullptr, TRUE);
        UpdateWindow(g_dlg.hintUndo);
    }
    // Repaint the whole dialog so no stale text remains when a hint disappears.
    if (g_dlg.hwnd) {
        RedrawWindow(g_dlg.hwnd, nullptr, nullptr,
                     RDW_ERASE | RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
    }
}

void readControls() {
    g_dlg.working.enabled = SendMessageW(g_dlg.chkEnabled, BM_GETCHECK, 0, 0) == BST_CHECKED;
    g_dlg.working.sound = SendMessageW(g_dlg.chkSound, BM_GETCHECK, 0, 0) == BST_CHECKED;
    g_dlg.working.autostart =
        SendMessageW(g_dlg.chkAutostart, BM_GETCHECK, 0, 0) == BST_CHECKED;
    g_dlg.working.fix_typos =
        SendMessageW(g_dlg.chkFixTypos, BM_GETCHECK, 0, 0) == BST_CHECKED;
    g_dlg.working.overlay =
        SendMessageW(g_dlg.chkOverlay, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

void applyNow() {
    readControls();
    if (g_dlg.onApply) g_dlg.onApply(g_dlg.working);
    g_dlg.applied = true;
}

bool isModifierVk(unsigned vk) {
    switch (vk) {
        case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT:
        case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
        case VK_MENU: case VK_LMENU: case VK_RMENU:
        case VK_LWIN: case VK_RWIN:
        case VK_CAPITAL: case VK_NUMLOCK: case VK_SCROLL:
            return true;
        default:
            return false;
    }
}

bool handleCaptureKey(unsigned vk) {
    if (!g_dlg.captureTarget) return false;
    if (isModifierVk(vk)) return true; // keep waiting

    bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
    bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    bool win = (GetKeyState(VK_LWIN) & 0x8000) != 0 ||
               (GetKeyState(VK_RWIN) & 0x8000) != 0;

    if (vk == VK_ESCAPE && !ctrl && !alt && !shift && !win) {
        g_dlg.captureTarget = 0;
        updateHotkeyButtons();
        return true;
    }

    Hotkey hk;
    hk.vk = vk;
    hk.ctrl = ctrl;
    hk.alt = alt;
    hk.shift = shift;
    hk.win = win;
    if (!hk.valid()) return true;

    if (g_dlg.captureTarget == 1)
        g_dlg.working.hotkeyConvert = hk;
    else if (g_dlg.captureTarget == 2)
        g_dlg.working.hotkeyUndo = hk;
    g_dlg.captureTarget = 0;
    updateHotkeyButtons();
    return true;
}

LRESULT CALLBACK settingsProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);
            if (id == IDC_BTN_CONVERT && code == BN_CLICKED) {
                g_dlg.captureTarget = 1;
                updateHotkeyButtons();
                SetFocus(hwnd);
                return 0;
            }
            if (id == IDC_BTN_UNDO && code == BN_CLICKED) {
                g_dlg.captureTarget = 2;
                updateHotkeyButtons();
                SetFocus(hwnd);
                return 0;
            }
            if (id == IDC_BTN_OK && code == BN_CLICKED) {
                applyNow();
                g_dlg.captureTarget = 0;
                DestroyWindow(hwnd);
                return 0;
            }
            if (id == IDC_BTN_CANCEL && code == BN_CLICKED) {
                g_dlg.captureTarget = 0;
                DestroyWindow(hwnd);
                return 0;
            }
            return 0;
        }
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            if (g_dlg.captureTarget) {
                handleCaptureKey(static_cast<unsigned>(wParam));
                return 0;
            }
            if (msg == WM_KEYDOWN && wParam == VK_ESCAPE) {
                DestroyWindow(hwnd);
                return 0;
            }
            if (msg == WM_SYSKEYDOWN && wParam == VK_F4) {
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        }
        case WM_SYSCHAR:
            if (g_dlg.captureTarget) return 0;
            break;
        case WM_CTLCOLORSTATIC: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            HWND ctl = reinterpret_cast<HWND>(lParam);
            if (ctl && GetDlgCtrlID(ctl) == IDC_STATIC_VERSION) {
                SetTextColor(hdc, GetSysColor(COLOR_GRAYTEXT));
                SetBkMode(hdc, TRANSPARENT);
                return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
            }
            break;
        }
        case WM_QUERYENDSESSION:
            return TRUE;
        case WM_ENDSESSION:
            if (wParam) {
                g_dlg.captureTarget = 0;
                DestroyWindow(hwnd);
            }
            return 0;
        case WM_CLOSE:
            g_dlg.captureTarget = 0;
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            if (g_dlg.hwnd == hwnd) g_dlg.hwnd = nullptr;
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void registerClass(void* hInstance) {
    if (g_classRegistered) return;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = settingsProc;
    wc.hInstance = static_cast<HINSTANCE>(hInstance);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"KeyswitchSettingsWnd";
    RegisterClassExW(&wc);
    g_classRegistered = true;
}

} // namespace

bool showSettingsDialog(void* hInstance, HWND owner, const Settings& current,
                        const std::function<void(const Settings&)>& onApply) {
    registerClass(hInstance);
    g_dlg = DialogState{};
    g_dlg.working = current;
    g_dlg.onApply = onApply;

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
    RECT rc{0, 0, 340, 364};
    AdjustWindowRect(&rc, style, FALSE);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    // Open in the bottom-right corner of the work area (above the taskbar)
    // on the monitor where the mouse cursor currently is.
    POINT cursor{};
    if (!GetCursorPos(&cursor)) cursor = POINT{0, 0};
    HMONITOR mon = MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    RECT work{};
    if (mon && GetMonitorInfoW(mon, &mi)) {
        work = mi.rcWork;
    } else if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) {
        work = RECT{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    }
    constexpr int kMargin = 12;
    int x = work.right - w - kMargin;
    int y = work.bottom - h - kMargin;
    if (x < work.left) x = work.left;
    if (y < work.top) y = work.top;
    HWND hwnd = CreateWindowExW(0, L"KeyswitchSettingsWnd", L"Keyswitch — настройки",
                                style | WS_VISIBLE, x, y, w, h, owner, nullptr,
                                static_cast<HINSTANCE>(hInstance), nullptr);
    if (!hwnd) return false;
    g_dlg.hwnd = hwnd;

    createChild(hwnd, L"BUTTON", L"Автоисправление раскладки",
                BS_AUTOCHECKBOX | WS_TABSTOP, 20, 18, 300, 24, IDC_CHK_ENABLED);
    createChild(hwnd, L"BUTTON", L"Автоисправление опечаток",
                BS_AUTOCHECKBOX | WS_TABSTOP, 20, 46, 300, 24, IDC_CHK_FIX_TYPOS);
    createChild(hwnd, L"BUTTON", L"Звук при переключении",
                BS_AUTOCHECKBOX | WS_TABSTOP, 20, 74, 300, 24, IDC_CHK_SOUND);
    createChild(hwnd, L"BUTTON", L"Запускать с Windows",
                BS_AUTOCHECKBOX | WS_TABSTOP, 20, 102, 300, 24, IDC_CHK_AUTOSTART);
    createChild(hwnd, L"BUTTON", L"Показывать уведомление об исправлении",
                BS_AUTOCHECKBOX | WS_TABSTOP, 20, 130, 300, 24, IDC_CHK_OVERLAY);
    createChild(hwnd, L"STATIC", L"Ручная конвертация последнего слова / выделения:",
                SS_LEFT, 20, 166, 300, 20, -1);
    createChild(hwnd, L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, 20, 190, 150, 30,
                IDC_BTN_CONVERT);
    createChild(hwnd, L"STATIC", L"Отменить последнее исправление:", SS_LEFT, 20,
                230, 300, 20, -1);
    createChild(hwnd, L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, 20, 254, 150, 30,
                IDC_BTN_UNDO);

    g_dlg.chkEnabled = GetDlgItem(hwnd, IDC_CHK_ENABLED);
    g_dlg.chkFixTypos = GetDlgItem(hwnd, IDC_CHK_FIX_TYPOS);
    g_dlg.chkSound = GetDlgItem(hwnd, IDC_CHK_SOUND);
    g_dlg.chkAutostart = GetDlgItem(hwnd, IDC_CHK_AUTOSTART);
    g_dlg.chkOverlay = GetDlgItem(hwnd, IDC_CHK_OVERLAY);
    g_dlg.btnConvert = GetDlgItem(hwnd, IDC_BTN_CONVERT);
    g_dlg.btnUndo = GetDlgItem(hwnd, IDC_BTN_UNDO);
    g_dlg.hintConvert = createChild(hwnd, L"STATIC", L"", SS_LEFT, 178, 190, 148, 34,
                                    IDC_STATIC_HINT);
    g_dlg.hintUndo = createChild(hwnd, L"STATIC", L"", SS_LEFT, 178, 254, 148, 34,
                                 IDC_STATIC_HINT + 1);

    SendMessageW(g_dlg.chkEnabled, BM_SETCHECK, g_dlg.working.enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_dlg.chkFixTypos, BM_SETCHECK, g_dlg.working.fix_typos ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_dlg.chkSound, BM_SETCHECK, g_dlg.working.sound ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_dlg.chkAutostart, BM_SETCHECK, g_dlg.working.autostart ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_dlg.chkOverlay, BM_SETCHECK, g_dlg.working.overlay ? BST_CHECKED : BST_UNCHECKED, 0);
    updateHotkeyButtons();

    createChild(hwnd, L"STATIC", L"Версия " KS_VERSION_STRING,
                SS_LEFT | SS_CENTERIMAGE, 18, 312, 108, 30, IDC_STATIC_VERSION);
    HWND btnOk = createChild(hwnd, L"BUTTON", L"ОК", BS_DEFPUSHBUTTON | WS_TABSTOP,
                             130, 312, 90, 30, IDC_BTN_OK);
    HWND btnCancel = createChild(hwnd, L"BUTTON", L"Отмена", BS_PUSHBUTTON | WS_TABSTOP,
                                 230, 312, 90, 30, IDC_BTN_CANCEL);
    (void)btnOk; (void)btnCancel;

    EnableWindow(owner, FALSE);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN ||
            msg.message == WM_CHAR || msg.message == WM_SYSCHAR) {
            if (g_dlg.captureTarget) {
                // Route capture keys through the dialog window.
                if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) {
                    handleCaptureKey(static_cast<unsigned>(msg.wParam));
                }
                continue;
            }
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    // The nested loop can also end because the application is exiting
    // (WM_ENDSESSION / PostQuitMessage from the main window). Make sure the
    // settings window does not survive the shutdown.
    if (g_dlg.hwnd && IsWindow(g_dlg.hwnd)) {
        g_dlg.captureTarget = 0;
        DestroyWindow(g_dlg.hwnd);
    }
    // If WM_QUIT arrived because the owner (hidden main window) was destroyed,
    // our dialog was destroyed together with it and this nested loop consumed
    // the quit message; post a fresh WM_QUIT so the outer main loop exits too.
    // Normal dialog close leaves the owner alive, so the outer loop keeps going.
    if (owner && !IsWindow(owner)) PostQuitMessage(0);

    if (owner && IsWindow(owner)) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
    }
    bool result = g_dlg.applied;
    g_dlg = DialogState{};
    return result;
}

void closeSettingsDialog() {
    if (g_dlg.hwnd && IsWindow(g_dlg.hwnd)) {
        g_dlg.captureTarget = 0;
        DestroyWindow(g_dlg.hwnd);
    }
    g_dlg.hwnd = nullptr;
}
