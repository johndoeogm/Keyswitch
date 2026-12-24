#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <objbase.h>
#include <shellapi.h>
#include <winver.h>

#include <cstdlib>
#include <cwchar>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr UINT kPayloadResourceId = 301;
constexpr UINT kUninstallIconResourceId = 102;
constexpr UINT kSetupIconGroupId = 101;
constexpr const wchar_t* kUninstallKey =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Keyswitch";
constexpr const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr const wchar_t* kRunValue = L"Keyswitch";
constexpr const wchar_t* kAppExeName = L"Keyswitch.exe";
constexpr const wchar_t* kUninstallExeName = L"uninstall.exe";
constexpr const wchar_t* kInstallStateName = L"Keyswitch.install.ini";

struct InstallState {
    bool desktopShortcut = false;
    bool startMenu = true;
    bool autostart = false;
};

enum ControlId : int {
    IDC_HEADER = 1001,
    IDC_DESC = 1002,
    IDC_DIR_LABEL = 1003,
    IDC_EDIT_DIR = 1004,
    IDC_BTN_BROWSE = 1005,
    IDC_CHK_DESKTOP = 1006,
    IDC_CHK_AUTOSTART = 1007,
    IDC_CHK_RUN = 1008,
    IDC_STATUS = 1009,
    IDC_PROGRESS = 1010,
    IDC_BTN_PRIMARY = IDOK,
    IDC_BTN_CANCEL = IDCANCEL,
};

struct UiState {
    HINSTANCE hInst = nullptr;
    HWND hwnd = nullptr;
    HWND header = nullptr;
    HWND desc = nullptr;
    HWND dirLabel = nullptr;
    HWND editDir = nullptr;
    HWND btnBrowse = nullptr;
    HWND chkDesktop = nullptr;
    HWND chkAutostart = nullptr;
    HWND chkRun = nullptr;
    HWND status = nullptr;
    HWND progress = nullptr;
    HWND btnPrimary = nullptr;
    HWND btnCancel = nullptr;
    HFONT font = nullptr;
    HFONT fontTitle = nullptr;
    int dpi = 96;
    int page = 0; // 0 = options, 1 = installing, 2 = finished
    std::wstring installDir;
    bool updating = false;
    std::wstring installedVersion;
    std::wstring targetVersion;
};

UiState g_ui;

int scale(int v) {
    return MulDiv(v, g_ui.dpi, 96);
}

std::wstring selfPath() {
    std::wstring buf(32768, L'\0');
    DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (n == 0 || n >= buf.size()) return L"";
    buf.resize(n);
    return buf;
}

std::wstring trim(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'\r' || s[a] == L'\n')) ++a;
    while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t' || s[b - 1] == L'\r' || s[b - 1] == L'\n')) --b;
    return s.substr(a, b - a);
}

std::wstring toLower(std::wstring s) {
    for (auto& c : s) {
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
    }
    return s;
}

bool startsWithNoCase(const std::wstring& s, const std::wstring& prefix) {
    if (s.size() < prefix.size()) return false;
    return toLower(s.substr(0, prefix.size())) == toLower(prefix);
}

std::wstring joinPath(const std::wstring& dir, const std::wstring& name) {
    if (dir.empty()) return name;
    wchar_t last = dir.back();
    if (last == L'\\' || last == L'/') return dir + name;
    return dir + L"\\" + name;
}

std::wstring parentDir(const std::wstring& path) {
    size_t pos = path.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return L"";
    if (pos == 2 && path[1] == L':') return path.substr(0, 3);
    return path.substr(0, pos);
}

std::wstring baseName(const std::wstring& path) {
    size_t pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? path : path.substr(pos + 1);
}

bool fileExists(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool dirExists(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

bool ensureDir(const std::wstring& path) {
    if (path.empty()) return false;
    if (dirExists(path)) return true;
    std::wstring parent = parentDir(path);
    if (!parent.empty() && parent != path && !ensureDir(parent)) return false;
    if (CreateDirectoryW(path.c_str(), nullptr)) return true;
    return GetLastError() == ERROR_ALREADY_EXISTS && dirExists(path);
}

void deleteFileIfExists(const std::wstring& path) {
    if (fileExists(path)) DeleteFileW(path.c_str());
}

bool getFolderPath(int csidl, std::wstring& out) {
    wchar_t buf[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, csidl | CSIDL_FLAG_CREATE, nullptr, SHGFP_TYPE_CURRENT, buf)))
        return false;
    out = buf;
    return !out.empty();
}

std::wstring defaultInstallDir() {
    std::wstring pf;
    if (getFolderPath(CSIDL_PROGRAM_FILES, pf)) return joinPath(pf, L"Keyswitch");
    wchar_t drive[MAX_PATH] = {};
    if (GetEnvironmentVariableW(L"SystemDrive", drive, MAX_PATH) > 0)
        return std::wstring(drive) + L"\\Program Files\\Keyswitch";
    return L"C:\\Program Files\\Keyswitch";
}

bool validateInstallDir(const std::wstring& input, std::wstring& out, std::wstring& err) {
    out = trim(input);
    if (out.empty()) {
        err = L"Укажите папку установки.";
        return false;
    }
    std::vector<wchar_t> full(32768);
    DWORD n = GetFullPathNameW(out.c_str(), static_cast<DWORD>(full.size()), full.data(), nullptr);
    if (n == 0 || n >= full.size()) {
        err = L"Некорректный путь установки.";
        return false;
    }
    out.assign(full.data(), n);
    for (auto& c : out) {
        if (c == L'/') c = L'\\';
    }
    while (out.size() > 3 && out.back() == L'\\') out.pop_back();
    if (out.size() <= 3 || (out.size() == 3 && out[1] == L':')) {
        err = L"Нельзя установить программу в корень диска. Укажите папку.";
        return false;
    }
    if (out[1] != L':' && out.rfind(L"\\\\", 0) != 0) {
        err = L"Укажите полный путь к папке установки.";
        return false;
    }
    wchar_t winDir[MAX_PATH] = {};
    UINT wn = GetWindowsDirectoryW(winDir, MAX_PATH);
    if (wn > 0 && wn < MAX_PATH) {
        std::wstring windowsDir(winDir, wn);
        while (windowsDir.size() > 3 && windowsDir.back() == L'\\') windowsDir.pop_back();
        if (toLower(out) == toLower(windowsDir)) {
            err = L"Нельзя установить программу в папку Windows.";
            return false;
        }
    }
    return true;
}

bool writeEmbeddedPayload(const std::wstring& target, std::wstring& err) {
    HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(kPayloadResourceId), RT_RCDATA);
    if (!res) {
        err = L"В установщике отсутствуют файлы программы.";
        return false;
    }
    HGLOBAL handle = LoadResource(nullptr, res);
    if (!handle) {
        err = L"Не удалось прочитать встроенные файлы.";
        return false;
    }
    DWORD size = SizeofResource(nullptr, res);
    const void* data = LockResource(handle);
    if (!data && size > 0) {
        err = L"Не удалось прочитать встроенные файлы.";
        return false;
    }
    HANDLE file = CreateFileW(target.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        err = L"Не удалось записать файл:\n" + target;
        return false;
    }
    const BYTE* p = static_cast<const BYTE*>(data);
    DWORD left = size;
    bool ok = true;
    while (left > 0) {
        DWORD written = 0;
        if (!WriteFile(file, p, left, &written, nullptr) || written == 0) {
            ok = false;
            break;
        }
        p += written;
        left -= written;
    }
    if (ok) FlushFileBuffers(file);
    CloseHandle(file);
    if (!ok) {
        DeleteFileW(target.c_str());
        err = L"Не удалось записать файл:\n" + target;
    }
    return ok;
}

// Replaces the icon resources (RT_GROUP_ICON 101 / RT_ICON 1..N) of the
// written file with the orange icon embedded as RCDATA kUninstallIconResourceId.
// The installation setup exe keeps its blue icon; only the copied uninstaller
// is patched.
bool applyUninstallerIcon(const std::wstring& target, std::wstring& err) {
    HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(kUninstallIconResourceId), RT_RCDATA);
    if (!res) {
        err = L"В установщике отсутствует значок средства удаления.";
        return false;
    }
    HGLOBAL handle = LoadResource(nullptr, res);
    DWORD size = SizeofResource(nullptr, res);
    const BYTE* data = handle ? static_cast<const BYTE*>(LockResource(handle)) : nullptr;
    if (!data || size < 6 + 16) {
        err = L"Не удалось прочитать значок средства удаления.";
        return false;
    }
    auto rd16 = [](const BYTE* p) -> WORD { return static_cast<WORD>(p[0] | (p[1] << 8)); };
    auto rd32 = [](const BYTE* p) -> DWORD {
        return static_cast<DWORD>(p[0]) | (static_cast<DWORD>(p[1]) << 8) |
               (static_cast<DWORD>(p[2]) << 16) | (static_cast<DWORD>(p[3]) << 24);
    };
    const WORD count = rd16(data + 4);
    if (rd16(data) != 0 || rd16(data + 2) != 1 || count == 0 || count > 32 ||
        size < 6u + static_cast<DWORD>(count) * 16u) {
        err = L"Некорректный значок средства удаления.";
        return false;
    }

    // Build RT_GROUP_ICON (GRPICONDIR + GRPICONDIRENTRY, 14 bytes each).
    std::vector<BYTE> group(6 + static_cast<size_t>(count) * 14, 0);
    group[2] = 1;
    group[4] = static_cast<BYTE>(count);
    group[5] = static_cast<BYTE>(count >> 8);
    std::vector<std::pair<WORD, std::pair<const BYTE*, DWORD>>> images;
    for (WORD i = 0; i < count; ++i) {
        const BYTE* e = data + 6 + static_cast<size_t>(i) * 16;
        DWORD imgSize = rd32(e + 8);
        DWORD imgOff = rd32(e + 12);
        if (imgOff > size || imgSize > size - imgOff) {
            err = L"Некорректный значок средства удаления.";
            return false;
        }
        const WORD id = static_cast<WORD>(i + 1);
        images.push_back({id, {data + imgOff, imgSize}});
        BYTE* g = group.data() + 6 + static_cast<size_t>(i) * 14;
        g[0] = e[0];
        g[1] = e[1];
        g[2] = e[2];
        g[3] = e[3];
        g[4] = e[4];
        g[5] = e[5];
        g[6] = e[6];
        g[7] = e[7];
        g[8] = e[8];
        g[9] = e[9];
        g[10] = e[10];
        g[11] = e[11];
        g[12] = static_cast<BYTE>(id);
        g[13] = static_cast<BYTE>(id >> 8);
    }

    WORD lang = static_cast<WORD>(MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL));
    if (HMODULE self = GetModuleHandleW(nullptr)) {
        ENUMRESLANGPROCW cb = [](HMODULE, LPCWSTR, LPCWSTR, WORD l, LPARAM p) -> BOOL {
            *reinterpret_cast<WORD*>(p) = l;
            return FALSE;
        };
        WORD found = 0;
        EnumResourceLanguagesW(self, RT_GROUP_ICON, MAKEINTRESOURCEW(kSetupIconGroupId), cb,
                               reinterpret_cast<LPARAM>(&found));
        if (found != 0) {
            lang = found;
        } else {
            EnumResourceLanguagesW(self, RT_ICON, MAKEINTRESOURCEW(1), cb,
                                   reinterpret_cast<LPARAM>(&found));
            if (found != 0) lang = found;
        }
    }

    HANDLE update = BeginUpdateResourceW(target.c_str(), FALSE);
    if (!update) {
        err = L"Не удалось обновить значок средства удаления:\n" + target;
        return false;
    }
    bool ok = true;
    for (const auto& img : images) {
        if (!UpdateResourceW(update, RT_ICON, MAKEINTRESOURCEW(img.first), lang,
                             const_cast<BYTE*>(img.second.first), img.second.second)) {
            ok = false;
            break;
        }
    }
    if (ok && !UpdateResourceW(update, RT_GROUP_ICON, MAKEINTRESOURCEW(kSetupIconGroupId), lang,
                               group.data(), static_cast<DWORD>(group.size())))
        ok = false;
    if (!EndUpdateResourceW(update, ok ? FALSE : TRUE)) ok = false;
    if (!ok) {
        err = L"Не удалось обновить значок средства удаления:\n" + target;
        return false;
    }
    return true;
}

bool getProcessPath(DWORD pid, std::wstring& out) {
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return false;
    wchar_t buf[32768] = {};
    DWORD size = static_cast<DWORD>(std::size(buf));
    bool ok = QueryFullProcessImageNameW(p, 0, buf, &size) != FALSE;
    CloseHandle(p);
    if (ok) out.assign(buf, size);
    return ok;
}

// Closes the running Keyswitch instance. If onlyDir is non-empty, only an
// instance whose executable lives under onlyDir is closed; an empty onlyDir
// closes any running instance (used during install to stop a portable copy).
void closeKeyswitchInstance(const std::wstring& onlyDir) {
    HWND h = FindWindowW(L"KeyswitchHiddenWnd", nullptr);
    if (!h) return;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (!pid) return;
    if (!onlyDir.empty()) {
        std::wstring procPath;
        if (!getProcessPath(pid, procPath)) return;
        if (!startsWithNoCase(procPath, onlyDir)) return;
    }
    PostMessageW(h, WM_CLOSE, 0, 0);
    for (int i = 0; i < 30 && IsWindow(h); ++i) Sleep(100);
    if (IsWindow(h)) {
        HANDLE p = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid);
        if (p) {
            TerminateProcess(p, 0);
            WaitForSingleObject(p, 2000);
            CloseHandle(p);
        }
    }
    Sleep(100);
}

bool createShortcut(const std::wstring& lnk, const std::wstring& target,
                    const std::wstring& args, const std::wstring& desc,
                    const std::wstring& icon, int iconIndex) {
    IShellLinkW* link = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_IShellLinkW, reinterpret_cast<void**>(&link));
    if (FAILED(hr) || !link) return false;
    link->SetPath(target.c_str());
    if (!args.empty()) link->SetArguments(args.c_str());
    if (!desc.empty()) link->SetDescription(desc.c_str());
    if (!icon.empty()) link->SetIconLocation(icon.c_str(), iconIndex);
    std::wstring work = parentDir(target);
    if (!work.empty()) link->SetWorkingDirectory(work.c_str());
    IPersistFile* pf = nullptr;
    hr = link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&pf));
    if (SUCCEEDED(hr) && pf) {
        hr = pf->Save(lnk.c_str(), TRUE);
        pf->Release();
    }
    link->Release();
    return SUCCEEDED(hr);
}

bool setRunAutostart(const std::wstring& exePath) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS)
        return false;
    std::wstring value = L"\"" + exePath + L"\"";
    LONG r = RegSetValueExW(key, kRunValue, 0, REG_SZ,
                            reinterpret_cast<const BYTE*>(value.c_str()),
                            static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    return r == ERROR_SUCCESS;
}

std::wstring readRunAutostart() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_READ, &key) != ERROR_SUCCESS)
        return L"";
    wchar_t buf[2048] = {};
    DWORD size = sizeof(buf);
    DWORD type = 0;
    LONG r = RegQueryValueExW(key, kRunValue, nullptr, &type, reinterpret_cast<BYTE*>(buf), &size);
    RegCloseKey(key);
    if (r != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) return L"";
    return std::wstring(buf);
}

void removeRunAutostart() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS)
        return;
    RegDeleteValueW(key, kRunValue);
    RegCloseKey(key);
}

void removeRunAutostartIfOurs(const std::wstring& dir) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_READ | KEY_SET_VALUE, &key) != ERROR_SUCCESS)
        return;
    wchar_t buf[2048] = {};
    DWORD size = sizeof(buf);
    DWORD type = 0;
    LONG r = RegQueryValueExW(key, kRunValue, nullptr, &type, reinterpret_cast<BYTE*>(buf), &size);
    if (r == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ)) {
        std::wstring value(buf);
        std::wstring expected = L"\"" + joinPath(dir, kAppExeName) + L"\"";
        std::wstring unquoted = joinPath(dir, kAppExeName);
        if (toLower(value) == toLower(expected) || toLower(value) == toLower(unquoted))
            RegDeleteValueW(key, kRunValue);
    }
    RegCloseKey(key);
}

std::wstring fileVersionString(const std::wstring& path);
std::wstring selfVersionString();

bool writeUninstallRegistry(const std::wstring& dir, DWORD estimatedKB) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, kUninstallKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS)
        return false;

    auto setStr = [&](const wchar_t* name, const std::wstring& value) {
        RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                       static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    };
    auto setDword = [&](const wchar_t* name, DWORD value) {
        RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
    };

    std::wstring exe = joinPath(dir, kAppExeName);
    std::wstring uninstaller = joinPath(dir, kUninstallExeName);
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t dateBuf[16] = {};
    swprintf(dateBuf, 16, L"%04u%02u%02u", now.wYear, now.wMonth, now.wDay);

    setStr(L"DisplayName", L"Keyswitch");
    std::wstring version = selfVersionString();
    setStr(L"DisplayVersion", version.empty() ? L"1.0.0" : version);
    setStr(L"Publisher", L"Keyswitch");
    setStr(L"Comment", L"Офлайн-переключатель раскладки ru/en");
    setStr(L"InstallDate", dateBuf);
    setStr(L"InstallLocation", dir);
    setStr(L"DisplayIcon", L"\"" + exe + L"\",0");
    setStr(L"UninstallString", L"\"" + uninstaller + L"\"");
    setStr(L"QuietUninstallString", L"\"" + uninstaller + L"\" /S");
    setDword(L"NoModify", 1);
    setDword(L"NoRepair", 1);
    setDword(L"EstimatedSize", estimatedKB);
    RegCloseKey(key);
    return true;
}

void removeUninstallRegistry() {
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, kUninstallKey);
    RegDeleteKeyW(HKEY_LOCAL_MACHINE, kUninstallKey);
}

std::wstring readInstalledDir() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kUninstallKey, 0, KEY_READ, &key) != ERROR_SUCCESS)
        return L"";
    wchar_t buf[2048] = {};
    DWORD size = sizeof(buf);
    DWORD type = 0;
    LONG r = RegQueryValueExW(key, L"InstallLocation", nullptr, &type,
                              reinterpret_cast<BYTE*>(buf), &size);
    RegCloseKey(key);
    if (r != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) return L"";
    return std::wstring(buf);
}

bool readInstallState(const std::wstring& dir, InstallState& state) {
    HANDLE h = CreateFileW(joinPath(dir, kInstallStateName).c_str(), GENERIC_READ, FILE_SHARE_READ,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    char buf[8192];
    DWORD n = 0;
    std::string text;
    while (ReadFile(h, buf, sizeof(buf), &n, nullptr) && n > 0) text.append(buf, n);
    CloseHandle(h);

    auto parseBool = [](const std::wstring& v) {
        return v == L"1" || toLower(v) == L"true" || toLower(v) == L"yes";
    };
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(pos, end - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::wstring wline(line.begin(), line.end());
        wline = trim(wline);
        pos = end + 1;
        if (wline.empty() || wline[0] == L'#' || wline[0] == L';') continue;
        size_t eq = wline.find(L'=');
        if (eq == std::wstring::npos) continue;
        std::wstring key = toLower(trim(wline.substr(0, eq)));
        std::wstring val = trim(wline.substr(eq + 1));
        if (key == L"desktop_shortcut") state.desktopShortcut = parseBool(val);
        else if (key == L"start_menu") state.startMenu = parseBool(val);
        else if (key == L"autostart") state.autostart = parseBool(val);
    }
    return true;
}

bool writeInstallState(const std::wstring& dir, const InstallState& state, std::wstring& err) {
    std::string text;
    text += "desktop_shortcut=";
    text += state.desktopShortcut ? "1\r\n" : "0\r\n";
    text += "start_menu=";
    text += state.startMenu ? "1\r\n" : "0\r\n";
    text += "autostart=";
    text += state.autostart ? "1\r\n" : "0\r\n";
    HANDLE h = CreateFileW(joinPath(dir, kInstallStateName).c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        err = L"Не удалось сохранить параметры установки:\n" +
              joinPath(dir, kInstallStateName);
        return false;
    }
    DWORD written = 0;
    BOOL ok = WriteFile(h, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) &&
              written == text.size();
    if (ok) FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok) {
        deleteFileIfExists(joinPath(dir, kInstallStateName));
        err = L"Не удалось сохранить параметры установки:\n" +
              joinPath(dir, kInstallStateName);
    }
    return ok != FALSE;
}

std::wstring desktopShortcutPath() {
    std::wstring desktop;
    if (!getFolderPath(CSIDL_DESKTOPDIRECTORY, desktop)) return L"";
    return joinPath(desktop, L"Keyswitch.lnk");
}

std::wstring detectInstalledDir() {
    std::wstring dir = readInstalledDir();
    if (dir.empty()) return L"";
    if (!fileExists(joinPath(dir, kAppExeName))) return L"";
    return dir;
}

std::wstring formatXxxVersion(DWORD hi, DWORD lo) {
    const DWORD major = HIWORD(hi);
    const DWORD minor = LOWORD(hi);
    if (major == 0 && minor == 0 && lo == 0) return L"";
    wchar_t buf[32] = {};
    swprintf(buf, 32, L"%u.%03u", major, minor);
    return buf;
}

std::wstring fileVersionString(const std::wstring& path) {
    if (path.empty()) return L"";
    DWORD dummy = 0;
    DWORD size = GetFileVersionInfoSizeW(path.c_str(), &dummy);
    if (size == 0) return L"";
    std::vector<BYTE> data(size);
    if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data())) return L"";
    VS_FIXEDFILEINFO* fi = nullptr;
    UINT len = 0;
    if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&fi), &len) || !fi ||
        len < sizeof(VS_FIXEDFILEINFO) || fi->dwSignature != 0xFEEF04BD)
        return L"";
    return formatXxxVersion(fi->dwFileVersionMS, fi->dwFileVersionLS);
}

std::wstring selfVersionString() {
    return fileVersionString(selfPath());
}

std::wstring registryDisplayVersion() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kUninstallKey, 0, KEY_READ, &key) != ERROR_SUCCESS)
        return L"";
    wchar_t buf[128] = {};
    DWORD size = sizeof(buf);
    DWORD type = 0;
    LONG r = RegQueryValueExW(key, L"DisplayVersion", nullptr, &type,
                              reinterpret_cast<BYTE*>(buf), &size);
    RegCloseKey(key);
    if (r != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) return L"";
    return std::wstring(buf);
}

std::wstring installedVersionString(const std::wstring& dir) {
    // The installed uninstaller is a copy of the setup exe and carries its
    // version resource, so it reliably identifies the installed release.
    std::wstring v = fileVersionString(joinPath(dir, kUninstallExeName));
    if (!v.empty()) return v;
    v = fileVersionString(joinPath(dir, kAppExeName));
    if (!v.empty()) return v;
    return registryDisplayVersion();
}

void reportProgress(int percent, const wchar_t* text) {
    if (!g_ui.hwnd) return;
    if (g_ui.progress) SendMessageW(g_ui.progress, PBM_SETPOS, static_cast<WPARAM>(percent), 0);
    if (g_ui.status && text) SetWindowTextW(g_ui.status, text);
    UpdateWindow(g_ui.hwnd);
    MSG msg{};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

bool installKeyswitch(const std::wstring& dir, bool desktopShortcut, bool autostart, std::wstring& err) {
    reportProgress(5, L"Создание папки установки...");
    if (!ensureDir(dir)) {
        err = L"Не удалось создать папку:\n" + dir;
        return false;
    }

    // Preserve what previous installations created: a desktop shortcut must not
    // be forgotten simply because the checkbox is unchecked during an update.
    InstallState previousState{};
    bool hadState = readInstallState(dir, previousState);
    std::wstring existingDesktopShortcut = desktopShortcutPath();
    bool desktopShortcutFinal = desktopShortcut ||
                                (hadState && previousState.desktopShortcut) ||
                                (!existingDesktopShortcut.empty() &&
                                 fileExists(existingDesktopShortcut));

    reportProgress(15, L"Подготовка к установке...");
    // Stop both a previously installed copy and any running portable copy so
    // only the freshly installed program remains active.
    closeKeyswitchInstance(L"");

    reportProgress(35, L"Копирование программы...");
    std::wstring exePath = joinPath(dir, kAppExeName);
    if (!writeEmbeddedPayload(exePath, err)) return false;

    reportProgress(55, L"Копирование средства удаления...");
    std::wstring self = selfPath();
    std::wstring uninstallerPath = joinPath(dir, kUninstallExeName);
    if (self.empty() || !CopyFileW(self.c_str(), uninstallerPath.c_str(), FALSE)) {
        err = L"Не удалось создать средство удаления:\n" + uninstallerPath;
        return false;
    }
    if (!applyUninstallerIcon(uninstallerPath, err)) {
        deleteFileIfExists(uninstallerPath);
        return false;
    }

    reportProgress(70, L"Создание ярлыков...");
    std::wstring startMenu;
    if (getFolderPath(CSIDL_COMMON_PROGRAMS, startMenu)) {
        std::wstring group = joinPath(startMenu, L"Keyswitch");
        if (ensureDir(group)) {
            createShortcut(joinPath(group, L"Keyswitch.lnk"), exePath, L"", L"Keyswitch",
                           exePath, 0);
            createShortcut(joinPath(group, L"Удалить Keyswitch.lnk"), uninstallerPath, L"",
                           L"Удалить Keyswitch", uninstallerPath, 0);
        }
    }
    if (desktopShortcutFinal && !existingDesktopShortcut.empty()) {
        // Re-point an inherited shortcut to the new installation location.
        createShortcut(existingDesktopShortcut, exePath, L"", L"Keyswitch", exePath, 0);
    }

    InstallState state;
    state.desktopShortcut = desktopShortcutFinal;
    state.startMenu = true;
    state.autostart = autostart;
    if (!writeInstallState(dir, state, err)) return false;

    reportProgress(85, L"Настройка автозапуска...");
    // Always replace or remove the existing autostart entry (for example one
    // left by a portable copy), so only the installed program can autostart.
    if (autostart) setRunAutostart(exePath);
    else removeRunAutostart();

    reportProgress(95, L"Регистрация программы...");
    LARGE_INTEGER fileSize{};
    HANDLE h = CreateFileW(exePath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        GetFileSizeEx(h, &fileSize);
        CloseHandle(h);
    }
    DWORD estimatedKB = static_cast<DWORD>((fileSize.QuadPart + 1023) / 1024);
    if (!writeUninstallRegistry(dir, estimatedKB)) {
        err = L"Не удалось зарегистрировать программу в системе.";
        return false;
    }

    reportProgress(100, L"Готово.");
    return true;
}

void removeShortcuts(const InstallState* state) {
    // Without a state file (older installations) keep the legacy behaviour
    // and remove both shortcuts; otherwise follow the saved install options.
    if (!state || state->startMenu) {
        std::wstring startMenu;
        if (getFolderPath(CSIDL_COMMON_PROGRAMS, startMenu)) {
            std::wstring group = joinPath(startMenu, L"Keyswitch");
            deleteFileIfExists(joinPath(group, L"Keyswitch.lnk"));
            deleteFileIfExists(joinPath(group, L"Удалить Keyswitch.lnk"));
            RemoveDirectoryW(group.c_str());
        }
    }
    if (!state || state->desktopShortcut) {
        std::wstring desktop;
        if (getFolderPath(CSIDL_DESKTOPDIRECTORY, desktop))
            deleteFileIfExists(joinPath(desktop, L"Keyswitch.lnk"));
    }
}

bool spawnCleanupHelper(const std::wstring& dir) {
    std::wstring self = selfPath();
    wchar_t tempPath[MAX_PATH] = {};
    DWORD n = GetTempPathW(MAX_PATH, tempPath);
    if (self.empty() || n == 0 || n >= MAX_PATH) return false;
    std::wstring helper = std::wstring(tempPath) + L"KeyswitchUninstall_" +
                          std::to_wstring(GetCurrentProcessId()) + L".exe";
    if (!CopyFileW(self.c_str(), helper.c_str(), FALSE)) return false;
    std::wstring cmd = L"\"" + helper + L"\" /cleanup \"" + dir + L"\" " +
                       std::to_wstring(GetCurrentProcessId());
    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(L'\0');
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(helper.c_str(), cmdBuf.data(), nullptr, nullptr, FALSE,
                             CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    if (ok) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    } else {
        DeleteFileW(helper.c_str());
    }
    return ok != FALSE;
}

// Deletes everything except the currently running uninstaller (if it lives
// inside the installation directory; that file is removed by the temp helper).
bool performUninstall(const std::wstring& dir, std::wstring& err) {
    std::wstring self = selfPath();
    bool selfInDir = startsWithNoCase(self, dir + L"\\");

    InstallState state{};
    bool hasState = readInstallState(dir, state);

    closeKeyswitchInstance(dir);
    removeRunAutostartIfOurs(dir);
    removeShortcuts(hasState ? &state : nullptr);
    removeUninstallRegistry();

    deleteFileIfExists(joinPath(dir, kAppExeName));
    deleteFileIfExists(joinPath(dir, L"Keyswitch.ini"));
    deleteFileIfExists(joinPath(dir, kInstallStateName));
    if (!selfInDir) deleteFileIfExists(joinPath(dir, kUninstallExeName));

    if (!selfInDir) {
        // Remove the directory only if it is empty; user files are left intact.
        RemoveDirectoryW(dir.c_str());
    }
    (void)err;
    return true;
}

int runCleanupHelper(const std::wstring& dir, DWORD parentPid) {
    HANDLE parent = OpenProcess(SYNCHRONIZE, FALSE, parentPid);
    if (parent) {
        WaitForSingleObject(parent, 5000);
        CloseHandle(parent);
    }
    std::wstring uninstaller = joinPath(dir, kUninstallExeName);
    bool removed = false;
    for (int i = 0; i < 40; ++i) {
        if (!fileExists(uninstaller) || DeleteFileW(uninstaller.c_str())) {
            removed = true;
            break;
        }
        Sleep(100);
    }
    deleteFileIfExists(joinPath(dir, kAppExeName));
    deleteFileIfExists(joinPath(dir, L"Keyswitch.ini"));
    deleteFileIfExists(joinPath(dir, kInstallStateName));
    if (removed) {
        if (!RemoveDirectoryW(dir.c_str()) && dirExists(dir)) {
            MoveFileExW(dir.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
        }
    } else {
        MoveFileExW(uninstaller.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
        MoveFileExW(dir.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    }
    std::wstring self = selfPath();
    if (!self.empty()) MoveFileExW(self.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    return 0;
}

bool launchUnelevated(const std::wstring& exePath, const std::wstring& workDir) {
    bool ok = false;
    HWND shell = GetShellWindow();
    DWORD pid = 0;
    if (shell) GetWindowThreadProcessId(shell, &pid);
    HANDLE proc = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : nullptr;
    HANDLE tok = nullptr;
    HANDLE dup = nullptr;
    if (proc && OpenProcessToken(proc, TOKEN_DUPLICATE | TOKEN_ASSIGN_PRIMARY | TOKEN_QUERY, &tok) &&
        DuplicateTokenEx(tok, MAXIMUM_ALLOWED, nullptr, SecurityImpersonation, TokenPrimary, &dup)) {
        std::wstring cmd = L"\"" + exePath + L"\"";
        std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
        cmdBuf.push_back(L'\0');
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        if (CreateProcessWithTokenW(dup, LOGON_WITH_PROFILE, exePath.c_str(), cmdBuf.data(), 0,
                                    nullptr, workDir.c_str(), &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            ok = true;
        }
    }
    if (dup) CloseHandle(dup);
    if (tok) CloseHandle(tok);
    if (proc) CloseHandle(proc);
    if (ok) return true;

    // Fallback: normal CreateProcess (works even if the shell token is unavailable).
    std::wstring cmd = L"\"" + exePath + L"\"";
    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(L'\0');
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(exePath.c_str(), cmdBuf.data(), nullptr, nullptr, FALSE, 0, nullptr,
                       workDir.c_str(), &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        ok = true;
    }
    return ok;
}

std::wstring getEditText(HWND edit) {
    int len = GetWindowTextLengthW(edit);
    if (len <= 0) return L"";
    std::wstring text(static_cast<size_t>(len) + 1, L'\0');
    int got = GetWindowTextW(edit, text.data(), len + 1);
    text.resize(got > 0 ? static_cast<size_t>(got) : 0);
    return text;
}

bool isChecked(HWND box) {
    return SendMessageW(box, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

void setVisible(HWND hwnd, bool visible) {
    if (hwnd) ShowWindow(hwnd, visible ? SW_SHOW : SW_HIDE);
}

void setPage(int page) {
    g_ui.page = page;
    bool options = page == 0;
    bool installing = page == 1;
    bool finished = page == 2;

    setVisible(g_ui.header, true);
    setVisible(g_ui.desc, options);
    setVisible(g_ui.dirLabel, options);
    setVisible(g_ui.editDir, options);
    setVisible(g_ui.btnBrowse, options);
    setVisible(g_ui.chkDesktop, options);
    setVisible(g_ui.chkAutostart, options);

    setVisible(g_ui.status, !options);
    setVisible(g_ui.progress, installing);
    setVisible(g_ui.chkRun, finished);
    setVisible(g_ui.btnCancel, !installing && options);

    EnableWindow(g_ui.dirLabel, options);
    EnableWindow(g_ui.editDir, options);
    EnableWindow(g_ui.btnBrowse, options);
    EnableWindow(g_ui.chkDesktop, options);
    EnableWindow(g_ui.chkAutostart, options);

    const wchar_t* header = g_ui.updating
        ? (page == 0 ? L"Обновление Keyswitch"
           : page == 1 ? L"Обновление Keyswitch..."
                       : L"Keyswitch обновлён")
        : (page == 0 ? L"Установка Keyswitch"
           : page == 1 ? L"Установка Keyswitch..."
                       : L"Keyswitch установлен");
    SetWindowTextW(g_ui.header, header);
    SetWindowTextW(g_ui.btnPrimary,
                   finished ? L"Готово" : (g_ui.updating ? L"Обновить" : L"Установить"));
    EnableWindow(g_ui.btnPrimary, !installing);
    if (g_ui.btnPrimary) {
        SendMessageW(g_ui.btnPrimary, BM_SETSTYLE, BS_DEFPUSHBUTTON, TRUE);
        SetFocus(g_ui.btnPrimary);
    }
}

void browseFolder() {
    IFileOpenDialog* dialog = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_IFileOpenDialog, reinterpret_cast<void**>(&dialog));
    if (FAILED(hr) || !dialog) return;
    DWORD opts = 0;
    dialog->GetOptions(&opts);
    dialog->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    dialog->SetTitle(L"Выберите папку установки");

    // Start from the nearest existing folder of the path in the edit box.
    // For the default C:\Program Files\Keyswitch this opens Program Files,
    // even if the "Keyswitch" folder does not exist yet.
    std::wstring cur = trim(getEditText(g_ui.editDir));
    while (!cur.empty() && !dirExists(cur)) {
        std::wstring parent = parentDir(cur);
        if (parent == cur) {
            cur.clear();
            break;
        }
        cur = parent;
    }
    if (cur.empty()) {
        std::wstring fallback = defaultInstallDir();
        while (!fallback.empty() && !dirExists(fallback)) {
            std::wstring parent = parentDir(fallback);
            if (parent == fallback) {
                fallback.clear();
                break;
            }
            fallback = parent;
        }
        cur = fallback;
    }
    IShellItem* current = nullptr;
    if (!cur.empty() &&
        SUCCEEDED(SHCreateItemFromParsingName(cur.c_str(), nullptr, IID_IShellItem,
                                              reinterpret_cast<void**>(&current))) && current) {
        dialog->SetDefaultFolder(current);
        dialog->SetFolder(current);
        current->Release();
    }
    if (SUCCEEDED(dialog->Show(g_ui.hwnd))) {
        IShellItem* result = nullptr;
        if (SUCCEEDED(dialog->GetResult(&result)) && result) {
            PWSTR path = nullptr;
            if (SUCCEEDED(result->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                SetWindowTextW(g_ui.editDir, path);
                CoTaskMemFree(path);
            }
            result->Release();
        }
    }
    dialog->Release();
}

void startInstall() {
    std::wstring dir, err;
    if (!validateInstallDir(getEditText(g_ui.editDir), dir, err)) {
        MessageBoxW(g_ui.hwnd, err.c_str(), L"Keyswitch", MB_OK | MB_ICONWARNING);
        SetFocus(g_ui.editDir);
        return;
    }
    g_ui.installDir = dir;
    bool desktop = isChecked(g_ui.chkDesktop);
    bool autostart = isChecked(g_ui.chkAutostart);

    setPage(1);
    SendMessageW(g_ui.progress, PBM_SETPOS, 0, 0);
    SetWindowTextW(g_ui.status, L"Подготовка...");
    UpdateWindow(g_ui.hwnd);

    if (!installKeyswitch(dir, desktop, autostart, err)) {
        g_ui.page = 0;
        setPage(0);
        MessageBoxW(g_ui.hwnd,
                    ((g_ui.updating ? L"Не удалось обновить Keyswitch:\n\n"
                                    : L"Не удалось установить Keyswitch:\n\n") + err).c_str(),
                    L"Keyswitch", MB_OK | MB_ICONERROR);
        return;
    }

    std::wstring done = g_ui.updating
        ? (L"Keyswitch успешно обновлён" +
           (g_ui.targetVersion.empty() ? L"." : L" до версии " + g_ui.targetVersion + L".") +
           L"\n\nПапка установки:\n" + dir)
        : (L"Keyswitch успешно установлен.\n\nПапка установки:\n" + dir);
    SetWindowTextW(g_ui.status, done.c_str());
    g_ui.page = 2;
    setPage(2);
    SendMessageW(g_ui.chkRun, BM_SETCHECK, BST_CHECKED, 0);
}

void finishInstall() {
    if (g_ui.page == 2 && isChecked(g_ui.chkRun)) {
        std::wstring exe = joinPath(g_ui.installDir, kAppExeName);
        launchUnelevated(exe, g_ui.installDir);
    }
    DestroyWindow(g_ui.hwnd);
}

HWND createControl(const wchar_t* cls, const wchar_t* text, DWORD style, DWORD exStyle,
                   int x, int y, int w, int h, int id = 0) {
    HWND hwnd = CreateWindowExW(exStyle, cls, text, style | WS_CHILD | WS_VISIBLE, scale(x),
                                scale(y), scale(w), scale(h), g_ui.hwnd,
                                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_ui.hInst,
                                nullptr);
    if (hwnd) SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(g_ui.font), TRUE);
    return hwnd;
}

void centerWindow(HWND hwnd) {
    RECT r{};
    GetWindowRect(hwnd, &r);
    int w = r.right - r.left;
    int h = r.bottom - r.top;
    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    SetWindowPos(hwnd, nullptr, (sw - w) / 2, (sh - h) / 2, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        g_ui.hwnd = hwnd;
        HDC hdc = GetDC(hwnd);
        g_ui.dpi = hdc ? GetDeviceCaps(hdc, LOGPIXELSX) : 96;
        if (hdc) ReleaseDC(hwnd, hdc);

        NONCLIENTMETRICSW ncm{};
        ncm.cbSize = sizeof(ncm);
        if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) {
            g_ui.font = CreateFontIndirectW(&ncm.lfMessageFont);
            LOGFONTW lf = ncm.lfMessageFont;
            lf.lfHeight = -scale(19);
            lf.lfWeight = FW_SEMIBOLD;
            wcscpy(lf.lfFaceName, L"Segoe UI");
            g_ui.fontTitle = CreateFontIndirectW(&lf);
        }
        if (!g_ui.font) g_ui.font = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
        if (!g_ui.fontTitle) g_ui.fontTitle = g_ui.font;

        g_ui.header = createControl(L"STATIC", L"Установка Keyswitch", SS_LEFT, 0, 24, 18, 472, 30, IDC_HEADER);
        SendMessageW(g_ui.header, WM_SETFONT, reinterpret_cast<WPARAM>(g_ui.fontTitle), TRUE);
        g_ui.desc = createControl(
            L"STATIC",
            L"Программа будет установлена в указанную папку. Нажмите «Установить», чтобы продолжить.",
            SS_LEFT, 0, 24, 54, 472, 36, IDC_DESC);
        g_ui.dirLabel = createControl(L"STATIC", L"Папка установки:", SS_LEFT, 0, 24, 104, 200, 20, IDC_DIR_LABEL);
        g_ui.editDir = createControl(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
                                     24, 128, 360, 24, IDC_EDIT_DIR);
        g_ui.btnBrowse = createControl(L"BUTTON", L"Обзор...", WS_TABSTOP | BS_PUSHBUTTON, 0,
                                       394, 127, 102, 27, IDC_BTN_BROWSE);
        g_ui.chkDesktop = createControl(L"BUTTON", L"Создать ярлык на рабочем столе",
                                        WS_TABSTOP | BS_AUTOCHECKBOX, 0, 24, 170, 472, 22, IDC_CHK_DESKTOP);
        g_ui.chkAutostart = createControl(L"BUTTON", L"Запускать с Windows",
                                          WS_TABSTOP | BS_AUTOCHECKBOX, 0, 24, 198, 472, 22, IDC_CHK_AUTOSTART);
        g_ui.status = createControl(L"STATIC", L"", SS_LEFT, 0, 24, 108, 472, 100, IDC_STATUS);
        g_ui.progress = createControl(PROGRESS_CLASSW, L"", 0, 0, 24, 226, 472, 18, IDC_PROGRESS);
        SendMessageW(g_ui.progress, PBM_SETRANGE32, 0, 100);
        g_ui.chkRun = createControl(L"BUTTON", L"Запустить Keyswitch", WS_TABSTOP | BS_AUTOCHECKBOX,
                                    0, 24, 236, 472, 22, IDC_CHK_RUN);
        g_ui.btnPrimary = createControl(L"BUTTON", L"Установить", WS_TABSTOP | BS_DEFPUSHBUTTON,
                                        0, 394, 258, 102, 29, IDC_BTN_PRIMARY);
        g_ui.btnCancel = createControl(L"BUTTON", L"Отмена", WS_TABSTOP | BS_PUSHBUTTON, 0,
                                       280, 258, 102, 29, IDC_BTN_CANCEL);

        std::wstring installedDir = detectInstalledDir();
        g_ui.targetVersion = selfVersionString();
        g_ui.updating = !installedDir.empty();
        if (g_ui.updating) {
            g_ui.installedVersion = installedVersionString(installedDir);
            std::wstring desc = L"Установлена версия " +
                (g_ui.installedVersion.empty() ? L"неизвестна" : g_ui.installedVersion) +
                L". Программа будет обновлена до версии " +
                (g_ui.targetVersion.empty() ? L"из установщика" : g_ui.targetVersion) + L".";
            SetWindowTextW(g_ui.desc, desc.c_str());
            SetWindowTextW(hwnd, L"Обновление Keyswitch");
        }
        SetWindowTextW(g_ui.editDir,
                       (installedDir.empty() ? defaultInstallDir() : installedDir).c_str());
        InstallState existingState{};
        bool hasState = !installedDir.empty() && readInstallState(installedDir, existingState);
        std::wstring existingDesktopShortcut = desktopShortcutPath();
        bool desktopShortcutExists =
            (hasState && existingState.desktopShortcut) ||
            (!existingDesktopShortcut.empty() && fileExists(existingDesktopShortcut));
        SendMessageW(g_ui.chkDesktop, BM_SETCHECK,
                     desktopShortcutExists ? BST_CHECKED : BST_UNCHECKED, 0);
        // Preserve an existing autostart choice (including a portable copy's
        // entry); the installer will repoint it to the installed program.
        SendMessageW(g_ui.chkAutostart, BM_SETCHECK,
                     readRunAutostart().empty() ? BST_UNCHECKED : BST_CHECKED, 0);
        SendMessageW(g_ui.chkRun, BM_SETCHECK, BST_CHECKED, 0);
        setPage(0);
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == IDC_BTN_BROWSE) {
            browseFolder();
            return 0;
        }
        if (id == IDC_BTN_PRIMARY) {
            if (g_ui.page == 0) startInstall();
            else if (g_ui.page == 2) finishInstall();
            return 0;
        }
        if (id == IDC_BTN_CANCEL) {
            if (g_ui.page == 0) DestroyWindow(hwnd);
            return 0;
        }
        return 0;
    }
    case WM_CLOSE:
        if (g_ui.page == 1) return 0;
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (g_ui.font && g_ui.font != GetStockObject(DEFAULT_GUI_FONT)) DeleteObject(g_ui.font);
        if (g_ui.fontTitle && g_ui.fontTitle != g_ui.font &&
            g_ui.fontTitle != GetStockObject(DEFAULT_GUI_FONT))
            DeleteObject(g_ui.fontTitle);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int runGui() {
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_STANDARD_CLASSES | ICC_PROGRESS_CLASS};
    InitCommonControlsEx(&icc);

    g_ui.hInst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wndProc;
    wc.hInstance = g_ui.hInst;
    wc.lpszClassName = L"KeyswitchSetupWnd";
    wc.hIcon = LoadIconW(g_ui.hInst, MAKEINTRESOURCEW(101));
    wc.hIconSm = wc.hIcon;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    if (!RegisterClassExW(&wc)) return 1;

    // Determine DPI before creating the window: controls are scaled in
    // WM_CREATE, so the window rect must use the same DPI to avoid clipping.
    HDC screenDc = GetDC(nullptr);
    g_ui.dpi = screenDc ? GetDeviceCaps(screenDc, LOGPIXELSX) : 96;
    if (screenDc) ReleaseDC(nullptr, screenDc);

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rc{0, 0, scale(520), scale(306)};
    AdjustWindowRectEx(&rc, style, FALSE, 0);
    HWND hwnd = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, L"Установка Keyswitch", style,
                                CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left,
                                rc.bottom - rc.top, nullptr, nullptr, g_ui.hInst, nullptr);
    if (!hwnd) return 1;
    centerWindow(hwnd);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    HACCEL accel = nullptr;
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &msg)) {
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
                if (g_ui.page == 0) DestroyWindow(hwnd);
                continue;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (accel) DestroyAcceleratorTable(accel);
    return 0;
}

bool iequals(const wchar_t* a, const wchar_t* b) {
    return _wcsicmp(a, b) == 0;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool silent = false;
    bool uninstallMode = false;
    bool cleanupMode = false;
    std::wstring dirArg;
    std::wstring cleanupDir;
    DWORD cleanupPid = 0;

    std::wstring self = selfPath();
    std::wstring selfName = toLower(baseName(self));
    if (selfName == kUninstallExeName) uninstallMode = true;

    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        std::wstring al = toLower(a);
        if (al == L"/s" || al == L"-s" || al == L"/silent" || al == L"--silent") {
            silent = true;
        } else if (al == L"/uninstall" || al == L"-u" || al == L"--uninstall") {
            uninstallMode = true;
        } else if (al == L"/cleanup") {
            cleanupMode = true;
            if (i + 1 < argc) cleanupDir = argv[++i];
            if (i + 1 < argc) cleanupPid = static_cast<DWORD>(_wtoi(argv[++i]));
        } else if (al.rfind(L"/dir=", 0) == 0) {
            dirArg = a.substr(5);
        } else if (al.rfind(L"/d=", 0) == 0) {
            dirArg = a.substr(3);
        } else if (al == L"/dir" || al == L"/d") {
            if (i + 1 < argc) dirArg = argv[++i];
        }
    }
    if (argv) LocalFree(argv);

    int exitCode = 0;
    if (cleanupMode && !cleanupDir.empty()) {
        exitCode = runCleanupHelper(cleanupDir, cleanupPid);
        CoUninitialize();
        return exitCode;
    }

    if (uninstallMode) {
        std::wstring dir = dirArg;
        if (dir.empty()) {
            dir = readInstalledDir();
            if (dir.empty()) {
                if (selfName == kUninstallExeName) dir = parentDir(self);
                else dir = defaultInstallDir();
            }
        }
        std::wstring validated;
        std::wstring err;
        if (!validateInstallDir(dir, validated, err)) {
            if (!silent) MessageBoxW(nullptr, err.c_str(), L"Keyswitch", MB_OK | MB_ICONERROR);
            CoUninitialize();
            return 1;
        }
        dir = validated;
        if (!silent) {
            std::wstring text = L"Удалить Keyswitch и все его файлы?\n\nПапка установки:\n" + dir;
            if (MessageBoxW(nullptr, text.c_str(), L"Удаление Keyswitch",
                            MB_YESNO | MB_ICONQUESTION) != IDYES) {
                CoUninitialize();
                return 0;
            }
        }
        performUninstall(dir, err);
        bool selfInDir = startsWithNoCase(self, dir + L"\\");
        if (!silent) MessageBoxW(nullptr, L"Keyswitch удалён.", L"Удаление Keyswitch",
                                 MB_OK | MB_ICONINFORMATION);
        if (selfInDir) spawnCleanupHelper(dir);
        CoUninitialize();
        return exitCode;
    }

    // Install mode.
    std::wstring dir = dirArg.empty() ? defaultInstallDir() : dirArg;
    std::wstring validated;
    std::wstring err;
    if (silent) {
        if (!validateInstallDir(dir, validated, err)) {
            CoUninitialize();
            return 1;
        }
        if (!installKeyswitch(validated, false, false, err)) {
            CoUninitialize();
            return 2;
        }
        CoUninitialize();
        return 0;
    }

    exitCode = runGui();
    CoUninitialize();
    return exitCode;
}
