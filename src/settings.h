#pragma once

#include <string>
#include "hotkeys.h"

struct Settings {
    bool enabled = true;
    bool sound = true;
    bool autostart = false;
    bool fix_typos = true;
    bool overlay = true;
    Hotkey hotkeyConvert = defaultHotkeyConvert();
    Hotkey hotkeyUndo = defaultHotkeyUndo();
};

// Pure settings serialization (INI-like, only setting keys, no user text).
void parseSettings(const std::string& content, Settings& out);
std::string serializeSettings(const Settings& s);

// File helpers (Keyswitch.ini next to the executable).
std::wstring settingsFilePath();
bool loadSettingsFile(const std::wstring& path, Settings& out);
bool saveSettingsFile(const std::wstring& path, const Settings& s);
