#include "settings.h"

#include <cwctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n'))
        ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n'))
        --b;
    return s.substr(a, b - a);
}

std::wstring asciiToWide(const std::string& s) {
    std::wstring out;
    out.reserve(s.size());
    for (unsigned char c : s)
        out.push_back(static_cast<wchar_t>(c));
    return out;
}

std::string wideToAscii(const std::wstring& s) {
    std::string out;
    out.reserve(s.size());
    for (wchar_t c : s) {
        if (c >= 0x20 && c < 0x7F) out.push_back(static_cast<char>(c));
    }
    return out;
}

} // namespace

void parseSettings(const std::string& content, Settings& out) {
    out = Settings{};
    std::istringstream iss(content);
    std::string line;
    while (std::getline(iss, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[')
            continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trim(line.substr(0, eq));
        std::string val = trim(line.substr(eq + 1));

        if (key == "enabled") {
            out.enabled = (val == "1" || val == "true" || val == "TRUE");
        } else if (key == "sound") {
            out.sound = (val == "1" || val == "true" || val == "TRUE");
        } else if (key == "autostart") {
            out.autostart = (val == "1" || val == "true" || val == "TRUE");
        } else if (key == "fix_typos") {
            out.fix_typos = (val == "1" || val == "true" || val == "TRUE");
        } else if (key == "overlay") {
            out.overlay = (val == "1" || val == "true" || val == "TRUE");
        } else if (key == "hotkey_convert") {
            Hotkey hk;
            if (hotkeyFromString(asciiToWide(val), hk)) out.hotkeyConvert = hk;
        } else if (key == "hotkey_undo") {
            Hotkey hk;
            if (hotkeyFromString(asciiToWide(val), hk)) out.hotkeyUndo = hk;
        }
    }
}

std::string serializeSettings(const Settings& s) {
    std::ostringstream oss;
    oss << "# Keyswitch settings (no user text is stored here)\r\n";
    oss << "enabled=" << (s.enabled ? 1 : 0) << "\r\n";
    oss << "sound=" << (s.sound ? 1 : 0) << "\r\n";
    oss << "autostart=" << (s.autostart ? 1 : 0) << "\r\n";
    oss << "fix_typos=" << (s.fix_typos ? 1 : 0) << "\r\n";
    oss << "overlay=" << (s.overlay ? 1 : 0) << "\r\n";
    oss << "hotkey_convert=" << wideToAscii(hotkeyToString(s.hotkeyConvert)) << "\r\n";
    oss << "hotkey_undo=" << wideToAscii(hotkeyToString(s.hotkeyUndo)) << "\r\n";
    return oss.str();
}

std::wstring settingsFilePath() {
    wchar_t path[MAX_PATH] = {};
    DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return L"Keyswitch.ini";
    std::wstring full(path, n);
    size_t slash = full.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return L"Keyswitch.ini";
    return full.substr(0, slash + 1) + L"Keyswitch.ini";
}

bool loadSettingsFile(const std::wstring& path, Settings& out) {
    out = Settings{};
    std::ifstream ifs(std::filesystem::path(path), std::ios::binary);
    if (!ifs) return false;
    std::ostringstream oss;
    oss << ifs.rdbuf();
    parseSettings(oss.str(), out);
    return true;
}

bool saveSettingsFile(const std::wstring& path, const Settings& s) {
    std::ofstream ofs(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    std::string data = serializeSettings(s);
    ofs.write(data.data(), static_cast<std::streamsize>(data.size()));
    return ofs.good();
}
