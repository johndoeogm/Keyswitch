#pragma once

#include <string>
#include <utility>
#include <vector>

struct SavedClipboard {
    std::vector<std::pair<unsigned, std::vector<unsigned char>>> entries;
    bool captured = false;
    bool wasEmpty = true;
};

namespace clipboard_safe {

// Captures all HGLOBAL-backed clipboard formats into RAM (no disk, no network).
bool saveClipboard(SavedClipboard& out);

// Restores a previously saved clipboard snapshot. Returns false on failure.
bool restoreClipboard(const SavedClipboard& saved);

bool readClipboardText(std::wstring& out);
bool setClipboardText(const std::wstring& text);
bool hasClipboardText();

} // namespace clipboard_safe
