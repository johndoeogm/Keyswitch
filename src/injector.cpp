#include "injector.h"

#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace injector {

namespace {

void addKey(std::vector<INPUT>& inputs, WORD vk, bool keyup) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    DWORD flags = keyup ? KEYEVENTF_KEYUP : 0;
    switch (vk) {
        case VK_RCONTROL: case VK_RMENU:
        case VK_LWIN: case VK_RWIN:
        case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END:
        case VK_PRIOR: case VK_NEXT:
        case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN:
            flags |= KEYEVENTF_EXTENDEDKEY;
            break;
        default:
            break;
    }
    in.ki.dwFlags = flags;
    in.ki.dwExtraInfo = static_cast<ULONG_PTR>(KEYSWITCH_INJECT_TAG);
    inputs.push_back(in);
}

void addHeldModifierReleases(std::vector<INPUT>& inputs) {
    auto isDown = [](int vk) {
        return (GetAsyncKeyState(vk) & 0x8000) != 0;
    };
    if (isDown(VK_CONTROL)) {
        addKey(inputs, VK_LCONTROL, true);
        addKey(inputs, VK_RCONTROL, true);
    }
    if (isDown(VK_SHIFT)) {
        addKey(inputs, VK_LSHIFT, true);
        addKey(inputs, VK_RSHIFT, true);
    }
    if (isDown(VK_MENU)) {
        addKey(inputs, VK_LMENU, true);
        addKey(inputs, VK_RMENU, true);
    }
    if (isDown(VK_LWIN) || isDown(VK_RWIN)) {
        addKey(inputs, VK_LWIN, true);
        addKey(inputs, VK_RWIN, true);
    }
}

void addUnicode(std::vector<INPUT>& inputs, wchar_t ch, bool keyup) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = 0;
    in.ki.wScan = ch;
    in.ki.dwFlags = KEYEVENTF_UNICODE | (keyup ? KEYEVENTF_KEYUP : 0);
    in.ki.dwExtraInfo = static_cast<ULONG_PTR>(KEYSWITCH_INJECT_TAG);
    inputs.push_back(in);
}

bool flush(std::vector<INPUT>& inputs) {
    if (inputs.empty()) return true;
    UINT sent = SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
    inputs.clear();
    return sent == static_cast<UINT>(inputs.size()) || sent > 0;
}

} // namespace

bool sendReplacement(size_t backspaces, const std::wstring& text,
                     wchar_t trailingChar, unsigned trailingVk,
                     bool releaseModifiers) {
    std::vector<INPUT> inputs;
    inputs.reserve(backspaces * 2 + text.size() * 2 + 24);
    if (releaseModifiers) addHeldModifierReleases(inputs);
    for (size_t i = 0; i < backspaces; ++i) {
        addKey(inputs, VK_BACK, false);
        addKey(inputs, VK_BACK, true);
    }
    for (wchar_t c : text) {
        addUnicode(inputs, c, false);
        addUnicode(inputs, c, true);
    }
    if (trailingChar != 0) {
        addUnicode(inputs, trailingChar, false);
        addUnicode(inputs, trailingChar, true);
    }
    if (trailingVk != 0) {
        addKey(inputs, static_cast<WORD>(trailingVk), false);
        addKey(inputs, static_cast<WORD>(trailingVk), true);
    }
    if (inputs.empty()) return true;
    UINT total = static_cast<UINT>(inputs.size());
    UINT sent = SendInput(total, inputs.data(), sizeof(INPUT));
    return sent == total;
}

bool sendKey(unsigned vk) {
    std::vector<INPUT> inputs;
    addKey(inputs, static_cast<WORD>(vk), false);
    addKey(inputs, static_cast<WORD>(vk), true);
    UINT total = static_cast<UINT>(inputs.size());
    return SendInput(total, inputs.data(), sizeof(INPUT)) == total;
}

bool sendCtrlKey(unsigned vk) {
    std::vector<INPUT> inputs;
    addKey(inputs, VK_CONTROL, false);
    addKey(inputs, static_cast<WORD>(vk), false);
    addKey(inputs, static_cast<WORD>(vk), true);
    addKey(inputs, VK_CONTROL, true);
    UINT total = static_cast<UINT>(inputs.size());
    return SendInput(total, inputs.data(), sizeof(INPUT)) == total;
}

} // namespace injector
