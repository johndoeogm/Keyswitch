#pragma once

#include <cstddef>
#include <string>

// Marker stored in INPUT::ki.dwExtraInfo so our own injected events are
// ignored by the keyboard hook.
constexpr unsigned long long KEYSWITCH_INJECT_TAG = 0x4B535749ULL; // "KSWI"

namespace injector {

// Sends N backspaces and optional text in a single SendInput batch.
// If trailingVk != 0, a key press/release of that VK is appended (e.g. Enter).
// If trailingChar != 0, that unicode character is appended (e.g. space/punct).
// If releaseModifiers is true, currently held Ctrl/Shift/Alt/Win are released
// first in the same batch so the injected keys are not treated as shortcuts.
bool sendReplacement(size_t backspaces, const std::wstring& text,
                     wchar_t trailingChar = 0, unsigned trailingVk = 0,
                     bool releaseModifiers = false);

// Sends a single key press/release (e.g. Enter/Tab).
bool sendKey(unsigned vk);

// Sends Ctrl+<vk> (used for clipboard copy/paste). If releaseModifiers is
// true, held modifiers are released for the combo and restored afterwards.
bool sendCtrlKey(unsigned vk, bool releaseModifiers = false);

} // namespace injector
