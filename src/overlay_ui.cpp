#include "overlay_ui.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <string>

namespace overlay_ui {

namespace {

constexpr wchar_t kClassName[] = L"KeyswitchOverlayWnd";
constexpr UINT_PTR kTimerHide = 1;
constexpr UINT kHideDelayMs = 10000;
constexpr int kMargin = 10;
constexpr int kPadX = 8;
constexpr int kPadY = 6;
constexpr int kMaxWidth = 360;

HINSTANCE g_hInst = nullptr;
HWND g_hwnd = nullptr;
HFONT g_font = nullptr;
std::wstring g_text;
bool g_classRegistered = false;

void ensureFont() {
    if (g_font) return;
    // Use the standard Windows message font.
    NONCLIENTMETRICSW ncm{};
    ncm.cbSize = sizeof(ncm);
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) {
        LOGFONTW lf = ncm.lfMessageFont;
        lf.lfWeight = FW_NORMAL;
        g_font = CreateFontIndirectW(&lf);
    }
    if (!g_font) g_font = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
}

SIZE measureText(const std::wstring& text) {
    SIZE sz{200, 40};
    HDC hdc = GetDC(g_hwnd);
    if (!hdc) return sz;
    ensureFont();
    HFONT old = static_cast<HFONT>(SelectObject(hdc, g_font));
    RECT rc{0, 0, kMaxWidth, 0};
    DrawTextW(hdc, text.c_str(), static_cast<int>(text.size()), &rc,
              DT_CALCRECT | DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL);
    SelectObject(hdc, old);
    ReleaseDC(g_hwnd, hdc);
    sz.cx = std::max(72L, rc.right - rc.left);
    sz.cy = std::max(12L, rc.bottom - rc.top);
    return sz;
}

void positionWindow(int width, int height) {
    POINT cursor{};
    if (!GetCursorPos(&cursor)) cursor = POINT{0, 0};
    HMONITOR mon = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    RECT work{};
    if (mon && GetMonitorInfoW(mon, &mi)) {
        work = mi.rcWork;
    } else {
        work = RECT{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    }
    int x = work.right - width - kMargin;
    int y = work.bottom - height - kMargin;
    if (x < work.left) x = work.left;
    if (y < work.top) y = work.top;
    SetWindowPos(g_hwnd, HWND_TOPMOST, x, y, width, height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_TIMER:
            if (wParam == kTimerHide) {
                KillTimer(hwnd, kTimerHide);
                ShowWindow(hwnd, SW_HIDE);
                g_text.clear();
                return 0;
            }
            break;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc{};
            GetClientRect(hwnd, &rc);
            // Soft light background with a subtle border.
            HBRUSH bg = CreateSolidBrush(RGB(250, 250, 245));
            FillRect(hdc, &rc, bg);
            DeleteObject(bg);
            HPEN pen = CreatePen(PS_SOLID, 1, RGB(180, 180, 170));
            HGDIOBJ oldPen = SelectObject(hdc, pen);
            HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(HOLLOW_BRUSH));
            Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
            SelectObject(hdc, oldBrush);
            SelectObject(hdc, oldPen);
            DeleteObject(pen);

            RECT textRc = rc;
            textRc.left += kPadX;
            textRc.top += kPadY;
            textRc.right -= kPadX;
            textRc.bottom -= kPadY;
            ensureFont();
            HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, g_font));
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, RGB(32, 32, 32));
            DrawTextW(hdc, g_text.c_str(), static_cast<int>(g_text.size()), &textRc,
                      DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL);
            SelectObject(hdc, oldFont);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_NCDESTROY:
            if (hwnd == g_hwnd) g_hwnd = nullptr;
            break;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void ensureWindow() {
    if (g_hwnd && IsWindow(g_hwnd)) return;
    if (!g_classRegistered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = wndProc;
        wc.hInstance = g_hInst ? g_hInst : GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc); // ok if already exists
        g_classRegistered = true;
    }
    g_hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
                             kClassName, L"", WS_POPUP,
                             0, 0, 100, 40, nullptr, nullptr,
                             g_hInst ? g_hInst : GetModuleHandleW(nullptr), nullptr);
}

} // namespace

void init(void* hInstance) {
    g_hInst = static_cast<HINSTANCE>(hInstance);
    ensureFont();
}

void show(const std::wstring& text) {
    if (text.empty()) return;
    ensureWindow();
    if (!g_hwnd) return;
    g_text = text;
    SIZE textSize = measureText(text);
    int width = textSize.cx + kPadX * 2;
    int height = textSize.cy + kPadY * 2;
    positionWindow(width, height);
    InvalidateRect(g_hwnd, nullptr, TRUE);
    SetTimer(g_hwnd, kTimerHide, kHideDelayMs, nullptr);
}

void hide() {
    if (!g_hwnd || !IsWindow(g_hwnd)) return;
    KillTimer(g_hwnd, kTimerHide);
    ShowWindow(g_hwnd, SW_HIDE);
    g_text.clear();
}

void cleanup() {
    if (g_hwnd && IsWindow(g_hwnd)) {
        KillTimer(g_hwnd, kTimerHide);
        DestroyWindow(g_hwnd);
    }
    g_hwnd = nullptr;
    g_text.clear();
    if (g_font && g_font != static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT))) {
        DeleteObject(g_font);
    }
    g_font = nullptr;
    g_hInst = nullptr;
}

} // namespace overlay_ui
