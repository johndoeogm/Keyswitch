#pragma once

#include <string>

struct HWND__;
typedef HWND__* HWND;

namespace rules {

// E2: headline-like double capital at the start of a word:
// "ПРивет" -> "Привет", "HEllo" -> "Hello".
// Returns true and fills `fixed` when the word should be fixed.
bool fixDoubleCapital(const std::wstring& word, std::wstring& fixed);

// H1: tokens that must never be auto-converted (digits, URLs, emails, paths).
bool hasForbiddenTokenChars(const std::wstring& word);
bool isUrlLikeToken(const std::wstring& word);
bool isSafeForAutoSwitch(const std::wstring& word);
// Manual conversion additionally accepts single letters (but not single
// symbols/digits), while auto-switching never touches one-character tokens.
bool isSafeForManualSwitch(const std::wstring& word);

// Best-effort foreground context checks (Win32).
bool isPasswordField(HWND foreground);
bool isFullscreenApp(HWND foreground);
// Combined check: true when automatic/manual editing must not happen.
bool isBlockedContext(HWND foreground);

} // namespace rules
