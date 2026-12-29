#define _WIN32_WINNT 0x0601
#define WINVER 0x0601

#include <windows.h>
#include <shellapi.h>
#include <objidl.h>
#include <gdiplus.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "resource.h"
#include "copy_burst.h"
#include "clipboard_formats.h"
#include "rich_transform.h"
#include "text_transform.h"

namespace {

constexpr UINT WM_TRAYICON = WM_APP + 1;
constexpr UINT WM_OPEN_SETTINGS = WM_APP + 2;
constexpr UINT_PTR TIMER_CLIPBOARD = 1;
constexpr UINT_PTR TIMER_NOTIFY = 2;
constexpr UINT_PTR TIMER_DEBOUNCE = 3;
constexpr UINT_PTR TIMER_REPAIR = 4;
constexpr UINT_PTR TIMER_THIRDHOLD = 5;
constexpr UINT_PTR TIMER_REPAIR_RETRY = 6;
constexpr UINT TRAY_ID = 1;

// The settle wait after a burst must cover the configured press interval:
// otherwise a press that still counts as part of the burst by IntervalMs can
// arrive after the settle timer already fired. Keep a small margin for timer
// granularity and a floor so short intervals still feel responsive.
constexpr UINT kMinDebounceMs = 220;
constexpr UINT kDebounceSlackMs = 40;
// After a cleanup, extra presses that copy the same text again are undone for
// this long.
constexpr ULONGLONG kRepairWindowMs = 1500;

constexpr int kMinInterval = 150;
constexpr int kMaxInterval = 3000;
constexpr int kDefaultInterval = 230;
constexpr int kDefaultThirdHold = 600;
constexpr int kMinThirdHold = 100;
constexpr int kMaxThirdHold = 10000;
constexpr DWORD kVkC = 'C';

const wchar_t kWndClass[] = L"ClipReplaceHiddenWindow";
const wchar_t kMutexName[] = L"Local\\ClipReplace.SingleInstance";
const wchar_t kConfigName[] = L"ClipReplace.ini";
const wchar_t kLegacyConfigName[] = L"TripleCopy.ini";
const wchar_t kRunKeyPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const wchar_t kRunValueName[] = L"ClipReplace";
const wchar_t kLegacyRunValueName[] = L"TripleCopy";
const wchar_t kToastClass[] = L"ClipReplaceToast";

constexpr DWORD kToastDurationMs = 2000;
constexpr DWORD kToastFadeMs = 110;

enum MenuId {
    IDM_ENABLE = 40001,
    IDM_SETTINGS = 40002,
    IDM_RELOAD = 40003,
    IDM_OPEN_DIR = 40004,
    IDM_EXIT = 40005,
    IDM_AUTOSTART = 40006,
};

struct Config {
    bool enabled = true;
    bool singlePress = false;
    int intervalMs = kDefaultInterval;
    int thirdHoldMs = kDefaultThirdHold;
    bool accents = true;
    bool fullwidth = true;
    bool collapseSpaces = true;
    bool trimSpaces = false;
    bool applyCustom = true;
    bool notify = true;
    triplecopy::Replacements replacements;

    bool operator==(const Config& o) const {
        return enabled == o.enabled && singlePress == o.singlePress &&
               intervalMs == o.intervalMs && thirdHoldMs == o.thirdHoldMs && accents == o.accents &&
               fullwidth == o.fullwidth && collapseSpaces == o.collapseSpaces &&
               trimSpaces == o.trimSpaces && applyCustom == o.applyCustom &&
               notify == o.notify && replacements == o.replacements;
    }
    bool operator!=(const Config& o) const { return !(*this == o); }
};

HINSTANCE g_inst = nullptr;
HWND g_hwnd = nullptr;
HHOOK g_hook = nullptr;
UINT g_msgTaskbarCreated = 0;

std::wstring g_exeDir;
std::wstring g_iniPath;
std::string g_lastSaved;

Config g_cfg;

bool g_cDown = false;
bool g_suppressCRepeatUntilUp = false;
triplecopy::CopyBurst g_copyBurst;
DWORD g_burstSeq = 0;
HWND g_burstSourceWindow = nullptr;
bool g_burstSourceConsistent = false;
DWORD g_thirdSeq = 0;
DWORD g_thirdOwnerPid = 0;
HWND g_thirdSourceWindow = nullptr;
HWND g_thirdOwnerWindow = nullptr;
DWORD g_thirdObservedSeq = 0;
bool g_thirdInvalid = false;
bool g_suppressVUntilUp = false;
DWORD g_triggerSeq = 0;
int g_waitMs = 0;
bool g_dialogOpen = false;
// Retain the exact requested cleanup until delayed clipboard data arrives.
triplecopy::CopyAction g_pendingAction = triplecopy::CopyAction::None;
bool g_waitingClipboard = false;

// Text of the last cleanup, kept for the repair window.
std::wstring g_lastOriginal;
std::wstring g_lastCleaned;
ULONGLONG g_repairUntil = 0;
ULONGLONG g_repairRetryUntil = 0;
DWORD g_repairOwnerPid = 0;
HWND g_repairOwnerWindow = nullptr;
HWND g_repairSourceWindow = nullptr;
bool g_repairDeferred = false;
DWORD g_deferredRepairSeq = 0;

HWND g_toast = nullptr;
HDC g_toastDC = nullptr;
HBITMAP g_toastBmp = nullptr;
HBITMAP g_toastOldBmp = nullptr;
void* g_toastBits = nullptr;
SIZE g_toastSize{};
POINT g_toastPos{};
DWORD g_toastStart = 0;
ULONG_PTR g_gdiplusToken = 0;

// ---------------------------------------------------------------- utilities

std::wstring GetExePath() {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        DWORD n = GetModuleFileNameW(nullptr, &buf[0], static_cast<DWORD>(buf.size()));
        if (n == 0) return std::wstring();
        if (n < buf.size() - 1) {
            buf.resize(n);
            break;
        }
        if (buf.size() >= 32768) {
            buf.resize(n);
            break;
        }
        buf.resize(buf.size() * 2);
    }
    return buf;
}

std::wstring GetExeDir() {
    const std::wstring exe = GetExePath();
    if (exe.empty()) return L".";
    size_t pos = exe.find_last_of(L"\\/");
    return pos == std::wstring::npos ? std::wstring(L".") : exe.substr(0, pos);
}

std::wstring WinErrorText(DWORD err) {
    wchar_t* buf = nullptr;
    DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                 FORMAT_MESSAGE_IGNORE_INSERTS,
                             nullptr, err, 0, reinterpret_cast<LPWSTR>(&buf), 0, nullptr);
    std::wstring s = (n && buf) ? std::wstring(buf, n) : (L"错误代码 " + std::to_wstring(err));
    if (buf) LocalFree(buf);
    while (!s.empty() && (s.back() == L'\r' || s.back() == L'\n' || s.back() == L' ')) s.pop_back();
    return s;
}

// ---------------------------------------------------------------- autostart
// Per-user startup entry (HKCU\...\Run); requires no administrator rights.

std::wstring AutoStartCommand() {
    return L"\"" + GetExePath() + L"\"";
}

bool ReadRunValue(const wchar_t* name, std::wstring& out) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0;
    DWORD size = 0;
    LONG r = RegQueryValueExW(key, name, nullptr, &type, nullptr, &size);
    if (r != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ) ||
        size <= sizeof(wchar_t) || size > 33000 * sizeof(wchar_t)) {
        RegCloseKey(key);
        return false;
    }
    std::wstring val(size / sizeof(wchar_t), L'\0');
    r = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&val[0]), &size);
    RegCloseKey(key);
    if (r != ERROR_SUCCESS) return false;
    val.resize(wcsnlen(val.c_str(), val.size()));
    out = val;
    return true;
}

void DeleteRunValue(const wchar_t* name) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) {
        return;
    }
    RegDeleteValueW(key, name);
    RegCloseKey(key);
}

// True only when the startup entry exists and points to this executable.
bool IsAutoStartEnabled() {
    std::wstring val;
    if (!ReadRunValue(kRunValueName, val)) return false;
    const std::wstring cmd = AutoStartCommand();
    return CompareStringOrdinal(val.c_str(), -1, cmd.c_str(), -1, TRUE) == CSTR_EQUAL;
}

bool SetAutoStart(bool enable, std::wstring& err);

// Moves the startup entry from the old "TripleCopy" name when the old exe
// lived in the same directory as this one.
void MigrateLegacyAutoStart() {
    std::wstring oldCmd;
    if (!ReadRunValue(kLegacyRunValueName, oldCmd)) return;

    std::wstring path = oldCmd;
    if (path.size() >= 2 && path.front() == L'"' && path.back() == L'"') {
        path = path.substr(1, path.size() - 2);
    }
    const size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return;
    const std::wstring oldDir = path.substr(0, slash);
    if (CompareStringOrdinal(oldDir.c_str(), -1, g_exeDir.c_str(), -1, TRUE) != CSTR_EQUAL) return;

    if (!IsAutoStartEnabled()) {
        std::wstring err;
        if (!SetAutoStart(true, err)) return;
    }
    DeleteRunValue(kLegacyRunValueName);
}

bool SetAutoStart(bool enable, std::wstring& err) {
    if (enable) {
        HKEY key = nullptr;
        LONG r = RegCreateKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, nullptr, 0, KEY_SET_VALUE,
                                 nullptr, &key, nullptr);
        if (r != ERROR_SUCCESS) {
            err = WinErrorText(static_cast<DWORD>(r));
            return false;
        }
        const std::wstring cmd = AutoStartCommand();
        r = RegSetValueExW(key, kRunValueName, 0, REG_SZ,
                           reinterpret_cast<const BYTE*>(cmd.c_str()),
                           static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(key);
        if (r != ERROR_SUCCESS) {
            err = WinErrorText(static_cast<DWORD>(r));
            return false;
        }
        return true;
    }

    HKEY key = nullptr;
    LONG r = RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_SET_VALUE, &key);
    if (r == ERROR_FILE_NOT_FOUND) return true;
    if (r != ERROR_SUCCESS) {
        err = WinErrorText(static_cast<DWORD>(r));
        return false;
    }
    r = RegDeleteValueW(key, kRunValueName);
    RegCloseKey(key);
    if (r != ERROR_SUCCESS && r != ERROR_FILE_NOT_FOUND) {
        err = WinErrorText(static_cast<DWORD>(r));
        return false;
    }
    return true;
}

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &w[0], n);
    return w;
}

std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0,
                                      nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}

// ---------------------------------------------------------------- config

void TrimAscii(std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t')) --b;
    if (a > 0 || b < s.size()) s = s.substr(a, b - a);
}

bool EqualsNoCase(const std::string& a, const char* b) {
    const size_t n = std::strlen(b);
    if (a.size() != n) return false;
    for (size_t i = 0; i < n; ++i) {
        unsigned char x = static_cast<unsigned char>(a[i]);
        unsigned char y = static_cast<unsigned char>(b[i]);
        if (x >= 'A' && x <= 'Z') x = static_cast<unsigned char>(x + 32);
        if (y >= 'A' && y <= 'Z') y = static_cast<unsigned char>(y + 32);
        if (x != y) return false;
    }
    return true;
}

bool ParseBool(const std::string& v, bool& out) {
    if (v == "1" || EqualsNoCase(v, "true") || EqualsNoCase(v, "yes") || EqualsNoCase(v, "on")) {
        out = true;
        return true;
    }
    if (v == "0" || EqualsNoCase(v, "false") || EqualsNoCase(v, "no") || EqualsNoCase(v, "off")) {
        out = false;
        return true;
    }
    return false;
}

bool ReadSmallFile(const std::wstring& path, std::string& data) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(h, &size) || size.QuadPart < 0 || size.QuadPart > 64 * 1024) {
        CloseHandle(h);
        return false;
    }
    data.assign(static_cast<size_t>(size.QuadPart), '\0');
    DWORD read = 0;
    if (size.QuadPart > 0 &&
        (!ReadFile(h, &data[0], static_cast<DWORD>(size.QuadPart), &read, nullptr) ||
         read != static_cast<DWORD>(size.QuadPart))) {
        CloseHandle(h);
        return false;
    }
    CloseHandle(h);
    data.resize(read);
    return true;
}

// Replacement mappings use a line-based "src=dst" form, so control characters
// cannot be stored literally. They are written with backslash escapes:
//   \t tab, \n line feed, \r carriage return, \s space (keys only),
//   \\ backslash, \xHH any other control character.
// Unknown escapes are kept verbatim so ordinary backslashes stay intact.
int HexDigit(wchar_t ch) {
    if (ch >= L'0' && ch <= L'9') return ch - L'0';
    if (ch >= L'a' && ch <= L'f') return ch - L'a' + 10;
    if (ch >= L'A' && ch <= L'F') return ch - L'A' + 10;
    return -1;
}

std::wstring EscapeMappingText(const std::wstring& text, bool escapeAllSpaces) {
    static const wchar_t kHex[] = L"0123456789ABCDEF";
    std::wstring out;
    out.reserve(text.size() + 4);
    for (size_t i = 0; i < text.size(); ++i) {
        const wchar_t ch = text[i];
        switch (ch) {
            case L'\\': out += L"\\\\"; break;
            case L'\t': out += L"\\t"; break;
            case L'\n': out += L"\\n"; break;
            case L'\r': out += L"\\r"; break;
            case L' ':
                // Keys escape every space; values only the leading/trailing ones
                // so "a b" stays readable but " " survives the trim on load.
                if (escapeAllSpaces || i == 0 || i + 1 == text.size()) out += L"\\s";
                else out.push_back(L' ');
                break;
            default:
                if (ch < 0x20 || ch == 0x7F) {
                    out += L"\\x";
                    out.push_back(kHex[(ch >> 4) & 0xF]);
                    out.push_back(kHex[ch & 0xF]);
                } else {
                    out.push_back(ch);
                }
        }
    }
    return out;
}

std::wstring UnescapeMappingText(const std::wstring& text) {
    std::wstring out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        const wchar_t ch = text[i];
        if (ch != L'\\' || i + 1 >= text.size()) {
            out.push_back(ch);
            continue;
        }
        switch (text[i + 1]) {
            case L'\\': out.push_back(L'\\'); ++i; break;
            case L't': out.push_back(L'\t'); ++i; break;
            case L'n': out.push_back(L'\n'); ++i; break;
            case L'r': out.push_back(L'\r'); ++i; break;
            case L's': out.push_back(L' '); ++i; break;
            case L'x': {
                const int hi = i + 2 < text.size() ? HexDigit(text[i + 2]) : -1;
                const int lo = i + 3 < text.size() ? HexDigit(text[i + 3]) : -1;
                if (hi >= 0 && lo >= 0) {
                    out.push_back(static_cast<wchar_t>((hi << 4) | lo));
                    i += 3;
                } else {
                    out.push_back(ch);
                }
                break;
            }
            default: out.push_back(ch); break;
        }
    }
    return out;
}

// Returns false only when the file cannot be read. Missing keys keep defaults.
bool LoadConfig(const std::wstring& path, Config& cfg) {
    std::string raw;
    if (!ReadSmallFile(path, raw)) return false;

    cfg = Config{};
    size_t pos = 0;
    if (raw.size() >= 3 && static_cast<unsigned char>(raw[0]) == 0xEF &&
        static_cast<unsigned char>(raw[1]) == 0xBB && static_cast<unsigned char>(raw[2]) == 0xBF) {
        pos = 3;
    }

    bool inReplace = false;
    while (pos <= raw.size()) {
        size_t eol = raw.find('\n', pos);
        if (eol == std::string::npos) eol = raw.size();
        std::string line = raw.substr(pos, eol - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        TrimAscii(line);

        if (!line.empty() && line[0] == '[' && line.back() == ']' &&
            line.find('=') == std::string::npos) {
            inReplace = EqualsNoCase(line, "[Replace]");
        } else if (!line.empty()) {
            size_t eq = line.find('=');
            if (inReplace) {
                // Inside [Replace], every "src=dst" line is a mapping, even if the
                // character is ';', '#' or '['. The '=' character is written "==dst".
                std::string key, val;
                if (line.size() >= 2 && line[0] == '=' && line[1] == '=') {
                    key = "=";
                    val = line.substr(2);
                } else if (eq != std::string::npos) {
                    key = line.substr(0, eq);
                    val = line.substr(eq + 1);
                }
                if (!key.empty()) {
                    TrimAscii(key);
                    TrimAscii(val);
                    const std::wstring wk = UnescapeMappingText(Utf8ToWide(key));
                    const std::wstring wv = UnescapeMappingText(Utf8ToWide(val));
                    if (wk.size() == 1 && cfg.replacements.size() < 256) {
                        bool found = false;
                        for (auto& kv : cfg.replacements) {
                            if (kv.first == wk[0]) {
                                kv.second = wv;
                                found = true;
                                break;
                            }
                        }
                        if (!found) cfg.replacements.emplace_back(wk[0], wv);
                    }
                }
            } else if (line[0] != ';' && line[0] != '#' && eq != std::string::npos) {
                std::string key = line.substr(0, eq);
                std::string val = line.substr(eq + 1);
                TrimAscii(key);
                TrimAscii(val);

                if (EqualsNoCase(key, "Enabled")) {
                    bool b;
                    if (ParseBool(val, b)) cfg.enabled = b;
                } else if (EqualsNoCase(key, "SinglePress")) {
                    bool b;
                    if (ParseBool(val, b)) cfg.singlePress = b;
                } else if (EqualsNoCase(key, "IntervalMs")) {
                    char* end = nullptr;
                    long n = std::strtol(val.c_str(), &end, 10);
                    if (end != val.c_str() && *end == '\0' && n >= kMinInterval && n <= kMaxInterval) {
                        cfg.intervalMs = static_cast<int>(n);
                    }
                } else if (EqualsNoCase(key, "ThirdHoldMs")) {
                    char* end = nullptr;
                    long n = std::strtol(val.c_str(), &end, 10);
                    if (end != val.c_str() && *end == '\0' && n >= kMinThirdHold && n <= kMaxThirdHold) {
                        cfg.thirdHoldMs = static_cast<int>(n);
                    }
                } else if (EqualsNoCase(key, "Accents")) {
                    bool b;
                    if (ParseBool(val, b)) cfg.accents = b;
                } else if (EqualsNoCase(key, "Fullwidth")) {
                    bool b;
                    if (ParseBool(val, b)) cfg.fullwidth = b;
                } else if (EqualsNoCase(key, "CollapseSpaces")) {
                    bool b;
                    if (ParseBool(val, b)) cfg.collapseSpaces = b;
                } else if (EqualsNoCase(key, "TrimSpaces")) {
                    bool b;
                    if (ParseBool(val, b)) cfg.trimSpaces = b;
                } else if (EqualsNoCase(key, "CustomReplace")) {
                    bool b;
                    if (ParseBool(val, b)) cfg.applyCustom = b;
                } else if (EqualsNoCase(key, "Notify")) {
                    bool b;
                    if (ParseBool(val, b)) cfg.notify = b;
                }
            }
        }

        if (eol == raw.size()) break;
        pos = eol + 1;
    }
    return true;
}

std::string SerializeConfig(const Config& c) {
    std::string s;
    s += "[General]\r\n";
    s += "Enabled=";
    s += c.enabled ? "1" : "0";
    s += "\r\nSinglePress=";
    s += c.singlePress ? "1" : "0";
    s += "\r\nIntervalMs=";
    s += std::to_string(c.intervalMs);
    s += "\r\nThirdHoldMs=";
    s += std::to_string(c.thirdHoldMs);
    s += "\r\nAccents=";
    s += c.accents ? "1" : "0";
    s += "\r\nFullwidth=";
    s += c.fullwidth ? "1" : "0";
    s += "\r\nCollapseSpaces=";
    s += c.collapseSpaces ? "1" : "0";
    s += "\r\nTrimSpaces=";
    s += c.trimSpaces ? "1" : "0";
    s += "\r\nCustomReplace=";
    s += c.applyCustom ? "1" : "0";
    s += "\r\nNotify=";
    s += c.notify ? "1" : "0";
    if (!c.replacements.empty()) {
        s += "\r\n[Replace]\r\n";
        for (const auto& kv : c.replacements) {
            s += WideToUtf8(EscapeMappingText(std::wstring(1, kv.first), true));
            s += "=";
            s += WideToUtf8(EscapeMappingText(kv.second, false));
            s += "\r\n";
        }
    } else {
        s += "\r\n";
    }
    return s;
}

// Writes only when the serialized settings differ from the last known file state.
bool SaveConfig(const Config& c, std::wstring& err) {
    const std::string text = SerializeConfig(c);
    if (text == g_lastSaved) return true;

    const std::wstring tmp = g_iniPath + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        err = WinErrorText(GetLastError());
        return false;
    }

    DWORD written = 0;
    BOOL ok = WriteFile(h, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    if (ok && written == text.size()) ok = FlushFileBuffers(h);
    const DWORD writeErr = ok ? 0 : GetLastError();
    CloseHandle(h);

    if (!ok || written != text.size()) {
        DeleteFileW(tmp.c_str());
        err = WinErrorText(writeErr ? writeErr : ERROR_WRITE_FAULT);
        return false;
    }
    if (!MoveFileExW(tmp.c_str(), g_iniPath.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD moveErr = GetLastError();
        DeleteFileW(tmp.c_str());
        err = WinErrorText(moveErr);
        return false;
    }

    g_lastSaved = text;
    return true;
}

// ---------------------------------------------------------------- tray

std::wstring TrayTip() {
    std::wstring tip = g_cfg.singlePress ? L"ClipReplace：Ctrl+C 整理文本"
                                         : L"ClipReplace：三连 Ctrl+C 整理文本";
    tip += g_cfg.enabled ? L"（已启用）" : L"（已暂停）";
    return tip;
}

bool AddTrayIcon() {
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_hwnd;
    nid.uID = TRAY_ID;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.hIcon = static_cast<HICON>(LoadImageW(g_inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                              GetSystemMetrics(SM_CXSMICON),
                                              GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
    if (!nid.hIcon) nid.hIcon = LoadIconW(g_inst, MAKEINTRESOURCEW(IDI_APP));
    const std::wstring tip = TrayTip();
    lstrcpynW(nid.szTip, tip.c_str(), ARRAYSIZE(nid.szTip));
    return Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
}

void UpdateTrayTip() {
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_hwnd;
    nid.uID = TRAY_ID;
    nid.uFlags = NIF_TIP;
    const std::wstring tip = TrayTip();
    lstrcpynW(nid.szTip, tip.c_str(), ARRAYSIZE(nid.szTip));
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void RemoveTrayIcon() {
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_hwnd;
    nid.uID = TRAY_ID;
    Shell_NotifyIconW(NIM_DELETE, &nid);
}

// ---------------------------------------------------------------- notification

void EnsureGdiplus() {
    if (g_gdiplusToken != 0) return;
    Gdiplus::GdiplusStartupInput input;
    Gdiplus::GdiplusStartup(&g_gdiplusToken, &input, nullptr);
}

void FreeToastBuffers() {
    if (g_toastDC) {
        if (g_toastOldBmp) SelectObject(g_toastDC, g_toastOldBmp);
        DeleteDC(g_toastDC);
        g_toastDC = nullptr;
        g_toastOldBmp = nullptr;
    }
    if (g_toastBmp) {
        DeleteObject(g_toastBmp);
        g_toastBmp = nullptr;
    }
    g_toastBits = nullptr;
    g_toastSize = {};
}

void AddRoundRect(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& r, float radius) {
    const float d = radius * 2.0f;
    path.AddArc(r.X, r.Y, d, d, 180.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y, d, d, 270.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0.0f, 90.0f);
    path.AddArc(r.X, r.Y + r.Height - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

bool HasCjk(const std::wstring& text) {
    for (const wchar_t ch : text) {
        const unsigned cp = static_cast<unsigned>(ch);
        if ((cp >= 0x2E80 && cp <= 0x9FFF) || (cp >= 0xAC00 && cp <= 0xD7AF) ||
            (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFF00 && cp <= 0xFFEF)) {
            return true;
        }
    }
    return false;
}

// Picks the first installed font family from a candidate list. Latin text uses
// Segoe UI (the Windows shell font) so it matches native UI; CJK text uses
// Microsoft YaHei, whose slightly heavier strokes read better on dark cards.
const wchar_t* ResolveFamily(const std::wstring& text) {
    static const wchar_t* const kLatin[] = {L"Segoe UI", L"Tahoma", L"Arial"};
    static const wchar_t* const kCjk[] = {L"Microsoft YaHei", L"Microsoft YaHei UI",
                                          L"SimSun"};
    const wchar_t* const* list = HasCjk(text) ? kCjk : kLatin;
    for (size_t i = 0; i < 3; ++i) {
        Gdiplus::FontFamily probe(list[i]);
        if (probe.IsAvailable()) return list[i];
    }
    return list[2];
}

void RenderToast(const std::wstring& subtitle) {
    HDC screenDC = GetDC(nullptr);
    if (!screenDC) return;

    const int dpi = GetDeviceCaps(screenDC, LOGPIXELSX);
    const float scale = (dpi > 0 ? dpi : 96) / 96.0f;
    const int cardW = static_cast<int>(std::lround(252 * scale));
    const int cardH = static_cast<int>(std::lround(64 * scale));
    const int shadow = static_cast<int>(std::lround(8 * scale));
    const int margin = static_cast<int>(std::lround(20 * scale));
    const int w = cardW + shadow * 2;
    const int h = cardH + shadow * 2;

    if (g_toastDC && (g_toastSize.cx != w || g_toastSize.cy != h)) FreeToastBuffers();
    if (!g_toastDC) {
        g_toastDC = CreateCompatibleDC(screenDC);
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        g_toastBmp = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, &g_toastBits, nullptr, 0);
        if (!g_toastBmp) {
            DeleteDC(g_toastDC);
            g_toastDC = nullptr;
            ReleaseDC(nullptr, screenDC);
            return;
        }
        g_toastOldBmp = static_cast<HBITMAP>(SelectObject(g_toastDC, g_toastBmp));
        g_toastSize = {w, h};
    }
    ReleaseDC(nullptr, screenDC);

    POINT cursor{};
    GetCursorPos(&cursor);
    HMONITOR mon = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    RECT work{};
    if (mon && GetMonitorInfoW(mon, &mi)) {
        work = mi.rcWork;
    } else {
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    }
    g_toastPos.x = work.right - margin - cardW - shadow;
    g_toastPos.y = work.bottom - margin - cardH - shadow;
    if (g_toastPos.x < work.left) g_toastPos.x = work.left;
    if (g_toastPos.y < work.top) g_toastPos.y = work.top;

    {
        Gdiplus::Bitmap bmp(w, h, w * 4, PixelFormat32bppPARGB,
                            static_cast<BYTE*>(g_toastBits));
        Gdiplus::Graphics g(&bmp);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        g.Clear(Gdiplus::Color(0, 0, 0, 0));

        const Gdiplus::RectF card(static_cast<float>(shadow), static_cast<float>(shadow),
                                  static_cast<float>(cardW), static_cast<float>(cardH));
        const float radius = 14.0f * scale;

        // Soft shadow made of expanding translucent rounded rects.
        for (int i = 4; i >= 1; --i) {
            const float grow = i * 1.4f * scale;
            Gdiplus::RectF sr(card.X - grow, card.Y - grow + 1.0f * scale,
                              card.Width + grow * 2, card.Height + grow * 2);
            Gdiplus::GraphicsPath sp;
            AddRoundRect(sp, sr, radius + grow);
            Gdiplus::SolidBrush sb(Gdiplus::Color(9, 0, 0, 0));
            g.FillPath(&sb, &sp);
        }

        Gdiplus::GraphicsPath cardPath;
        AddRoundRect(cardPath, card, radius);
        Gdiplus::SolidBrush cardBrush(Gdiplus::Color(248, 28, 30, 34));
        g.FillPath(&cardBrush, &cardPath);
        Gdiplus::Pen borderPen(Gdiplus::Color(36, 255, 255, 255), 1.0f * scale);
        g.DrawPath(&borderPen, &cardPath);

        // Blue accent circle with a white check mark.
        const float iconD = 28.0f * scale;
        const float iconX = card.X + 15.0f * scale;
        const float iconY = card.Y + (card.Height - iconD) / 2.0f;
        Gdiplus::LinearGradientBrush iconBrush(
            Gdiplus::PointF(iconX, iconY), Gdiplus::PointF(iconX + iconD, iconY + iconD),
            Gdiplus::Color(255, 92, 158, 255), Gdiplus::Color(255, 45, 104, 232));
        g.FillEllipse(&iconBrush, iconX, iconY, iconD, iconD);
        Gdiplus::Pen checkPen(Gdiplus::Color(255, 255, 255, 255), 2.4f * scale);
        checkPen.SetStartCap(Gdiplus::LineCapRound);
        checkPen.SetEndCap(Gdiplus::LineCapRound);
        checkPen.SetLineJoin(Gdiplus::LineJoinRound);
        Gdiplus::PointF pts[3] = {
            Gdiplus::PointF(iconX + iconD * 0.28f, iconY + iconD * 0.52f),
            Gdiplus::PointF(iconX + iconD * 0.44f, iconY + iconD * 0.68f),
            Gdiplus::PointF(iconX + iconD * 0.73f, iconY + iconD * 0.35f),
        };
        g.DrawLines(&checkPen, pts, 3);

        const float textX = card.X + 54.0f * scale;
        const float textW = card.Width - 54.0f * scale - 15.0f * scale;

        const std::wstring title = L"ClipReplace";
        Gdiplus::FontFamily titleFamily(ResolveFamily(title));
        Gdiplus::FontFamily bodyFamily(ResolveFamily(subtitle));
        Gdiplus::Font titleFont(&titleFamily, 15.0f * scale, Gdiplus::FontStyleBold,
                                Gdiplus::UnitPixel);
        Gdiplus::Font bodyFont(&bodyFamily, 13.0f * scale, Gdiplus::FontStyleRegular,
                               Gdiplus::UnitPixel);

        Gdiplus::StringFormat fmt;
        fmt.SetAlignment(Gdiplus::StringAlignmentNear);
        fmt.SetLineAlignment(Gdiplus::StringAlignmentNear);
        fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        fmt.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

        // Measure both lines so the block stays vertically centred at any DPI.
        const Gdiplus::RectF probe(0, 0, textW, 200.0f * scale);
        Gdiplus::RectF titleBox, bodyBox;
        g.MeasureString(title.c_str(), -1, &titleFont, probe, &fmt, &titleBox);
        g.MeasureString(subtitle.c_str(), -1, &bodyFont, probe, &fmt, &bodyBox);
        const float gap = 1.0f * scale;
        const float total = titleBox.Height + gap + bodyBox.Height;
        float y = card.Y + (card.Height - total) / 2.0f;

        Gdiplus::SolidBrush titleBrush(Gdiplus::Color(255, 250, 251, 253));
        Gdiplus::SolidBrush bodyBrush(Gdiplus::Color(255, 199, 206, 217));
        g.DrawString(title.c_str(), -1, &titleFont,
                     Gdiplus::RectF(textX, y, textW, titleBox.Height), &fmt, &titleBrush);
        y += titleBox.Height + gap;
        g.DrawString(subtitle.c_str(), -1, &bodyFont,
                     Gdiplus::RectF(textX, y, textW, bodyBox.Height), &fmt, &bodyBrush);
    }
}

void PresentToast(BYTE alpha) {
    if (!g_toast || !g_toastDC) return;
    POINT src{0, 0};
    SIZE size{g_toastSize.cx, g_toastSize.cy};
    BLENDFUNCTION blend{};
    blend.BlendOp = AC_SRC_OVER;
    blend.BlendFlags = 0;
    blend.SourceConstantAlpha = alpha;
    blend.AlphaFormat = AC_SRC_ALPHA;
    HDC screenDC = GetDC(nullptr);
    if (!screenDC) return;
    UpdateLayeredWindow(g_toast, screenDC, &g_toastPos, &size, g_toastDC, &src, 0, &blend,
                        ULW_ALPHA);
    ReleaseDC(nullptr, screenDC);
}

void UpdateToastAnimation() {
    const DWORD elapsed = GetTickCount() - g_toastStart;
    if (elapsed >= kToastDurationMs) {
        KillTimer(g_toast, TIMER_NOTIFY);
        ShowWindow(g_toast, SW_HIDE);
        return;
    }
    float t;
    if (elapsed < kToastFadeMs) {
        t = static_cast<float>(elapsed) / kToastFadeMs;
    } else if (elapsed < kToastDurationMs - kToastFadeMs) {
        t = 1.0f;
    } else {
        t = static_cast<float>(kToastDurationMs - elapsed) / kToastFadeMs;
    }
    const float smooth = t * t * (3.0f - 2.0f * t);
    PresentToast(static_cast<BYTE>(smooth * 255.0f + 0.5f));
}

LRESULT CALLBACK ToastProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_TIMER && wParam == TIMER_NOTIFY) {
        UpdateToastAnimation();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void ShowToast(const std::wstring& subtitle) {
    if (!g_cfg.notify) return;
    EnsureGdiplus();
    if (g_gdiplusToken == 0) return;
    if (!g_toast) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = ToastProc;
        wc.hInstance = g_inst;
        wc.lpszClassName = kToastClass;
        RegisterClassExW(&wc);
        g_toast = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW |
                                      WS_EX_NOACTIVATE | WS_EX_TOPMOST,
                                  kToastClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                                  g_inst, nullptr);
        if (!g_toast) return;
    }
    RenderToast(subtitle);
    if (!g_toastDC) return;
    g_toastStart = GetTickCount();
    PresentToast(0);
    SetWindowPos(g_toast, HWND_TOPMOST, g_toastPos.x, g_toastPos.y, g_toastSize.cx,
                 g_toastSize.cy, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetTimer(g_toast, TIMER_NOTIFY, 15, nullptr);
}

// ---------------------------------------------------------------- clipboard

bool OpenClipboardWithRetry(int tries = 10) {
    for (int i = 0; i < tries; ++i) {
        if (OpenClipboard(g_hwnd)) return true;
        if (i + 1 < tries) Sleep(10);
    }
    return false;
}

enum class ClipRead { Failed, NoText, Text, Protected, ExcelSingle, Unrelated };
enum class ClipWrite { Ok, Memory, Busy, Write, Protected };

static_assert(CF_TEXT == 1 && CF_OEMTEXT == 7 && CF_UNICODETEXT == 13 && CF_LOCALE == 16);

// The caller holds the clipboard open. Fail closed if format enumeration
// fails: a format not understood by ClipReplace may be essential to its owner.
bool ClipboardHasOnlyPlainTextFormats() {
    triplecopy::ClipboardFormatScan scan;
    UINT format = 0;
    for (;;) {
        SetLastError(ERROR_SUCCESS);
        format = EnumClipboardFormats(format);
        if (!format) return GetLastError() == ERROR_SUCCESS && scan.CanRewrite();
        scan.Add(format);
        if (scan.hasOther) return false;
    }
}

// Called only with the clipboard open. A single Excel cell is recognized
// by the source/native format plus the HTML range shape AND the Unicode TSV
// shape. A one-cell web table or any independent trailing cell must never
// be confused with one selected Excel cell; verified merges count as one.
bool ClipboardOwnerIsExcel() {
    HWND owner = GetClipboardOwner(); DWORD pid = 0;
    if (!owner || !GetWindowThreadProcessId(owner, &pid) || !pid) return false;
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return false;
    wchar_t path[1024]{}; DWORD n = static_cast<DWORD>(sizeof(path) / sizeof(path[0]));
    const BOOL ok = QueryFullProcessImageNameW(process, 0, path, &n);
    CloseHandle(process);
    if (!ok) return false;
    const wchar_t* base = wcsrchr(path, L'\\');
    return _wcsicmp(base ? base + 1 : path, L"EXCEL.EXE") == 0;
}

bool ReadUnicodeTextLocked(std::wstring& text) {
    text.clear();
    HANDLE hData = GetClipboardData(CF_UNICODETEXT);
    if (!hData) return false;
    const wchar_t* p = static_cast<const wchar_t*>(GlobalLock(hData));
    if (!p) return false;
    const SIZE_T maxChars = GlobalSize(hData) / sizeof(wchar_t);
    SIZE_T len = 0;
    while (len < maxChars && p[len] != L'\0') ++len;
    const bool ok = len < maxChars;
    if (ok) text.assign(p, len);
    GlobalUnlock(hData);
    return ok;
}

bool ClipboardIsExcelSingleCell(std::wstring* cellText = nullptr) {
    bool excel = ClipboardOwnerIsExcel(); UINT html = 0, f = 0;
    for (;;) {
        SetLastError(ERROR_SUCCESS); f = EnumClipboardFormats(f);
        if (!f) { if (GetLastError() != ERROR_SUCCESS) return false; break; }
        wchar_t name[256]{};
        if (!GetClipboardFormatNameW(f, name, 256)) continue;
        if (_wcsicmp(name, L"HTML Format") == 0) html = f;
        if (_wcsicmp(name, L"Biff12") == 0 || _wcsicmp(name, L"Biff8") == 0 ||
            _wcsicmp(name, L"Biff5") == 0 || _wcsicmp(name, L"Biff4") == 0 ||
            _wcsicmp(name, L"Biff3") == 0 || _wcsicmp(name, L"Biff") == 0 ||
            _wcsicmp(name, L"XML Spreadsheet") == 0) excel = true;
    }
    if (!excel || !html) return false;
    HANDLE h = GetClipboardData(html); if (!h) return false;
    const SIZE_T bytes = GlobalSize(h);
    // A single cell has a bounded textual payload; fail closed on a huge one.
    if (!bytes || bytes > 2 * 1024 * 1024) return false;
    const auto* p = static_cast<const char*>(GlobalLock(h)); if (!p) return false;
    SIZE_T len = 0; while (len < bytes && p[len] != '\0') ++len;
    std::string data(p, len); GlobalUnlock(h);
    std::wstring text, extracted;
    if (!ReadUnicodeTextLocked(text) ||
        !triplecopy::ExtractSingleExcelCellText(data, text, extracted)) return false;
    if (cellText) *cellText = std::move(extracted);
    return true;
}

DWORD WindowProcess(HWND hwnd) {
    DWORD pid = 0;
    if (hwnd) GetWindowThreadProcessId(hwnd, &pid);
    return pid;
}

DWORD ClipboardOwnerProcess() {
    return WindowProcess(GetClipboardOwner());
}

// The clipboard owner can be a hidden window (e.g. Office or Chromium).
// Bind the owner from the preceding verified copy of this same burst if
// possible; otherwise require its root-owner window to match the source.
bool SameRootOwner(HWND a, HWND b) {
    if (!a || !b) return false;
    if (a == b) return true;
    const HWND ra = GetAncestor(a, GA_ROOTOWNER);
    const HWND rb = GetAncestor(b, GA_ROOTOWNER);
    return ra && rb && ra == rb;
}

bool ObserveSpecialClipboard() {
    if (g_thirdInvalid || !g_thirdOwnerPid || !g_thirdSourceWindow) return false;
    const DWORD seq = GetClipboardSequenceNumber();
    if (seq == g_thirdSeq) return false;
    const HWND owner = GetClipboardOwner();
    if (!owner || !WindowProcess(owner)) return false;  // temporarily unverifiable
    if (WindowProcess(owner) != g_thirdOwnerPid ||
        (g_thirdOwnerWindow ? owner != g_thirdOwnerWindow
                            : !SameRootOwner(owner, g_thirdSourceWindow)) ||
        (seq != g_thirdObservedSeq &&
         GetForegroundWindow() != g_thirdSourceWindow)) {
        // A different owner window, or a new write after the source lost
        // foreground, cannot safely be attributed to the third Ctrl+C.
        g_thirdInvalid = true;
        return false;
    }
    g_thirdOwnerWindow = owner;
    g_thirdObservedSeq = seq;
    return true;
}

ClipRead ReadClipboardText(std::wstring& text, DWORD& seq, int tries = 10, bool full = false,
                           bool allowSingleExcel = false, std::wstring* excelCellText = nullptr,
                           DWORD requiredOwnerPid = 0, bool* nonPlain = nullptr,
                           DWORD beforeCopySeq = 0, HWND requiredOwnerWindow = nullptr,
                           DWORD expectedReadSeq = 0) {
    text.clear();
    seq = 0;
    if (!OpenClipboardWithRetry(tries)) return ClipRead::Failed;
    seq = GetClipboardSequenceNumber();
    // Authenticate clipboard ownership and freshness while locked, not just
    // when scheduling the cleanup. Never strip an unrelated application's text.
    if (requiredOwnerPid && (ClipboardOwnerProcess() != requiredOwnerPid ||
                             (requiredOwnerWindow && GetClipboardOwner() != requiredOwnerWindow) ||
                             seq == beforeCopySeq)) {
        CloseClipboard();
        return ClipRead::Unrelated;
    }
    if (expectedReadSeq && seq != expectedReadSeq) {
        // Changed after the owner observation: retry only after attribution.
        CloseClipboard();
        return ClipRead::Failed;
    }
    if (nonPlain) *nonPlain = !ClipboardHasOnlyPlainTextFormats();
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) {
        CloseClipboard();
        return ClipRead::NoText;
    }
    bool excelSingle = false;
    if (!full && !ClipboardHasOnlyPlainTextFormats()) {
        if (!allowSingleExcel || !ClipboardIsExcelSingleCell(excelCellText)) {
            CloseClipboard();
            return ClipRead::Protected;
        }
        excelSingle = true;
    }
    const bool hasText = ReadUnicodeTextLocked(text);
    if (excelSingle || requiredOwnerPid) seq = GetClipboardSequenceNumber();
    if (requiredOwnerPid && (ClipboardOwnerProcess() != requiredOwnerPid ||
        (requiredOwnerWindow && GetClipboardOwner() != requiredOwnerWindow))) {
        CloseClipboard();
        return ClipRead::Unrelated;
    }

    // Release the clipboard before doing any work so large texts cannot block other apps.
    CloseClipboard();
    return hasText ? (excelSingle ? ClipRead::ExcelSingle : ClipRead::Text)
        : (requiredOwnerPid ? ClipRead::Failed : ClipRead::NoText);
}

// Only rewrite the same verified clipboard. The deliberate full-cleanup
// action can flatten rich formats; ordinary cleanup and repair cannot.
ClipWrite WriteClipboardText(const std::wstring& text, DWORD expectedSeq, int tries = 10, bool full = false,
                             bool excelSingle = false, DWORD requiredOwnerPid = 0,
                             HWND requiredOwnerWindow = nullptr) {
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!hMem) return ClipWrite::Memory;
    void* dst = GlobalLock(hMem);
    if (!dst) {
        GlobalFree(hMem);
        return ClipWrite::Memory;
    }
    std::memcpy(dst, text.c_str(), bytes);
    GlobalUnlock(hMem);

    if (!OpenClipboardWithRetry(tries)) {
        GlobalFree(hMem);
        return ClipWrite::Busy;
    }
    if (expectedSeq == 0 || GetClipboardSequenceNumber() != expectedSeq ||
        (requiredOwnerPid && (ClipboardOwnerProcess() != requiredOwnerPid ||
        (requiredOwnerWindow && GetClipboardOwner() != requiredOwnerWindow)))) {
        CloseClipboard();
        GlobalFree(hMem);
        return ClipWrite::Busy;
    }
    // For a single press/repair, recheck formats under the same lock as
    // EmptyClipboard. Only a deliberate triple press or a verified single
    // Excel cell can flatten rich data.
    if (!full && (excelSingle ? !ClipboardIsExcelSingleCell() : !ClipboardHasOnlyPlainTextFormats())) {
        CloseClipboard();
        GlobalFree(hMem);
        return ClipWrite::Protected;
    }
    if (GetClipboardSequenceNumber() != expectedSeq || !EmptyClipboard()) {
        CloseClipboard();
        GlobalFree(hMem);
        return ClipWrite::Busy;
    }
    if (!SetClipboardData(CF_UNICODETEXT, hMem)) {
        GlobalFree(hMem);
        CloseClipboard();
        return ClipWrite::Write;
    }
    CloseClipboard();
    return ClipWrite::Ok;
}

// Single-press rich cleanup stages every supported format before writing.
// Unknown/private formats are left untouched as a group; never discard them.
enum class RichKind { Text, Ansi, Oem, Locale, Html, Rtf, Keep, Unsupported };
struct RichItem { UINT id; RichKind kind; std::vector<char> data; std::vector<char> changed; };

RichKind IdentifyRichFormat(UINT f) {
    if (f == CF_UNICODETEXT) return RichKind::Text;
    if (f == CF_TEXT) return RichKind::Ansi;
    if (f == CF_OEMTEXT) return RichKind::Oem;
    if (f == CF_LOCALE) return RichKind::Locale;
    if (f == CF_DIB || f == CF_DIBV5) return RichKind::Keep;
    wchar_t name[256]{};
    if (!GetClipboardFormatNameW(f, name, 256)) return RichKind::Unsupported;
    const std::wstring n(name);
    if (n == L"HTML Format") return RichKind::Html;
    if (n == L"Rich Text Format" || n == L"Rich Text Format Without Objects") return RichKind::Rtf;
    // Well-known non-content metadata; preserve their bytes exactly.
    if (n == L"CanIncludeInClipboardHistory" || n == L"CanUploadToCloudClipboard" ||
        n == L"ExcludeClipboardContentFromMonitorProcessing" || n == L"Chromium internal source URL")
        return RichKind::Keep;
    return RichKind::Unsupported;
}

bool CaptureRichItems(DWORD expectedSeq, DWORD& seq, std::vector<RichItem>& items, int tries) {
    if (!OpenClipboardWithRetry(tries)) return false;
    if (!expectedSeq || GetClipboardSequenceNumber() != expectedSeq) { CloseClipboard(); return false; }
    bool ok = true, rich = false;
    UINT f = 0;
    // Enumerate first, before requesting any delayed clipboard data. If a
    // native Excel/Office or unknown format is present, do not touch it.
    for (;;) {
        SetLastError(ERROR_SUCCESS);
        f = EnumClipboardFormats(f);
        if (!f) { if (GetLastError() != ERROR_SUCCESS) ok = false; break; }
        RichKind kind = IdentifyRichFormat(f);
        if (kind == RichKind::Unsupported) { ok = false; break; }
        rich |= kind == RichKind::Html || kind == RichKind::Rtf;
        items.push_back({f, kind, {}, {}});
    }
    if (ok && rich) {
        std::size_t total = 0;
        constexpr std::size_t limit = 8 * 1024 * 1024;
        const bool hasUnicode = std::any_of(items.begin(), items.end(), [](const RichItem& x){return x.kind==RichKind::Text;});
        if (!hasUnicode) ok = false; // no trustworthy Unicode representation
        for (auto& item : items) {
            if (!ok) break;
            HANDLE h = GetClipboardData(item.id);
            SIZE_T size = h ? GlobalSize(h) : 0;
            if (!size || size > limit - total) { ok = false; break; }
            const auto* p = static_cast<const char*>(GlobalLock(h));
            if (!p) { ok = false; break; }
            item.data.assign(p, p + size);
            GlobalUnlock(h);
            total += size;
        }
        // No new formats may have appeared during delayed rendering.
        if (ok) {
            UINT next = 0; std::size_t count = 0;
            for (;;) {
                SetLastError(ERROR_SUCCESS); next = EnumClipboardFormats(next);
                if (!next) { ok = GetLastError() == ERROR_SUCCESS && count == items.size(); break; }
                if (std::none_of(items.begin(),items.end(),[&](const RichItem& x){return x.id==next;})) { ok=false; break; }
                ++count;
            }
        }
    } else ok = false;
    seq = GetClipboardSequenceNumber();
    CloseClipboard();
    return ok && seq != 0;
}

bool UnicodeFromItem(const RichItem& item, std::wstring& text) {
    if (item.data.size() < sizeof(wchar_t) || item.data.size() % sizeof(wchar_t)) return false;
    text.resize(item.data.size() / sizeof(wchar_t));
    std::memcpy(&text[0], item.data.data(), item.data.size());
    const auto n = text.find(L'\0');
    if (n == std::wstring::npos) return false;
    text.resize(n); return true;
}

UINT ClipboardCodePage(const std::vector<RichItem>& items, bool oem) {
    for (const auto& item : items) if (item.kind == RichKind::Locale && item.data.size() >= sizeof(LCID)) {
        LCID id; std::memcpy(&id,item.data.data(),sizeof(id));
        wchar_t buf[16]{};
        if (GetLocaleInfoW(id, oem ? LOCALE_IDEFAULTCODEPAGE : LOCALE_IDEFAULTANSICODEPAGE, buf, 16)) {
            const long cp = wcstol(buf,nullptr,10); if (cp > 0) return static_cast<UINT>(cp);
        }
    }
    return oem ? GetOEMCP() : GetACP();
}

HGLOBAL AllocClipboardBytes(const std::vector<char>& bytes) {
    if (bytes.empty()) return nullptr;
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes.size()); if (!h) return nullptr;
    void* p=GlobalLock(h); if(!p){GlobalFree(h);return nullptr;}
    std::memcpy(p,bytes.data(),bytes.size()); GlobalUnlock(h); return h;
}

void FreeClipboardHandles(std::vector<HGLOBAL>& handles) {
    for(auto& h:handles) if(h){GlobalFree(h);h=nullptr;}
}

bool WriteRichItems(const std::vector<RichItem>& items, DWORD seq, int tries) {
    std::vector<HGLOBAL> next(items.size(),nullptr), backup(items.size(),nullptr);
    bool ok=true;
    for(std::size_t i=0;i<items.size();++i) {
        next[i]=AllocClipboardBytes(items[i].changed.empty()?items[i].data:items[i].changed);
        backup[i]=AllocClipboardBytes(items[i].data);
        if(!next[i]||!backup[i]){ok=false;break;}
    }
    if(ok && OpenClipboardWithRetry(tries)) {
        ok = seq != 0 && GetClipboardSequenceNumber() == seq;
        // Unknown/new formats or a changed sequence cancel the entire write.
        if(ok){UINT f=0;std::size_t n=0;for(;;){SetLastError(ERROR_SUCCESS);f=EnumClipboardFormats(f);if(!f){ok=GetLastError()==ERROR_SUCCESS&&n==items.size();break;}if(std::none_of(items.begin(),items.end(),[&](const RichItem& x){return x.id==f;})){ok=false;break;}++n;}}
        if(ok) {
            ok=EmptyClipboard()!=FALSE;
            if(ok) {
                for(std::size_t i=0;i<items.size();++i) {
                    if(!SetClipboardData(items[i].id,next[i])) {ok=false;break;}
                    next[i]=nullptr; // ownership transferred to Windows
                }
                // Unexpected Win32 failure: restore the original snapshot.
                if(!ok && EmptyClipboard()) for(std::size_t i=0;i<items.size();++i) {
                    if(SetClipboardData(items[i].id,backup[i])) backup[i]=nullptr;
                }
            }
        }
        CloseClipboard();
    } else ok=false;
    FreeClipboardHandles(next);FreeClipboardHandles(backup);return ok;
}

void ProcessRichClipboard(DWORD expectedSeq, const triplecopy::TransformOptions& opts,
                          const triplecopy::Replacements& replacements, int tries) {
    if (!expectedSeq || GetClipboardSequenceNumber() != expectedSeq) return;
    std::vector<RichItem> items; DWORD seq=0;
    if (!CaptureRichItems(expectedSeq,seq,items,tries)) return;
    // Delayed rendering can change the sequence while holding the lock;
    // only process a complete snapshot from the same clipboard contents.
    if(GetClipboardSequenceNumber()!=seq)return;
    std::wstring text;
    for(const auto& item:items) if(item.kind==RichKind::Text && !UnicodeFromItem(item,text)) return;
    const auto clean=triplecopy::TransformText(text,opts,replacements);
    bool changed=clean!=text;
    for(auto& item:items) {
        if(item.kind!=RichKind::Html && item.kind!=RichKind::Rtf)continue;
        auto end=std::find(item.data.begin(),item.data.end(),'\0');
        std::string original(item.data.begin(),end), rewritten;
        const bool ok=item.kind==RichKind::Html ? triplecopy::RewriteHtmlClipboard(original,opts,replacements,rewritten)
                                               : triplecopy::RewriteRtfClipboard(original,opts,replacements,rewritten);
        if(!ok)return; // no partial cleanup if any representation is unsupported
        if(original!=rewritten){item.changed.assign(rewritten.begin(),rewritten.end());item.changed.push_back('\0');changed=true;}
    }
    if(!changed)return;
    for(auto& item:items){
        if(item.kind==RichKind::Text){const auto n=(clean.size()+1)*sizeof(wchar_t);item.changed.resize(n);std::memcpy(item.changed.data(),clean.c_str(),n);}
        else if(item.kind==RichKind::Ansi||item.kind==RichKind::Oem){
            const UINT cp=ClipboardCodePage(items,item.kind==RichKind::Oem);
            if(clean.size()>=static_cast<std::size_t>(INT_MAX))return;
            const int count=static_cast<int>(clean.size()+1);
            const int n=WideCharToMultiByte(cp,0,clean.c_str(),count,nullptr,0,nullptr,nullptr);if(n<=0)return;
            item.changed.resize(static_cast<std::size_t>(n));
            if(WideCharToMultiByte(cp,0,clean.c_str(),count,item.changed.data(),n,nullptr,nullptr)!=n)return;
        }
    }
    WriteRichItems(items,seq,tries);
}

// ---------------------------------------------------------------- repair window
// Right after a cleanup, extra Ctrl+C presses copy the original text again and
// would undo the result. For a short window we watch the clipboard and put the
// cleaned text back, but only when the new content is exactly the text we just
// cleaned. Anything else is a fresh copy and is left untouched.

void ArmRepairWindow() {
    g_repairDeferred = false;
    g_repairUntil = GetTickCount64() + kRepairWindowMs;
    if (g_hwnd) SetTimer(g_hwnd, TIMER_REPAIR, static_cast<UINT>(kRepairWindowMs + 50), nullptr);
}

void CancelRepairRetry() {
    g_repairRetryUntil = 0;
    if (g_hwnd) KillTimer(g_hwnd, TIMER_REPAIR_RETRY);
}

void ClearRepairWindow() {
    CancelRepairRetry();
    g_repairUntil = 0;
    g_repairOwnerPid = 0;
    g_repairOwnerWindow = g_repairSourceWindow = nullptr;
    g_repairDeferred = false;
    g_lastOriginal.clear();
    g_lastCleaned.clear();
    if (g_hwnd) KillTimer(g_hwnd, TIMER_REPAIR);
}

// A temporarily unavailable clipboard must not allow a queued repeat's
// uncleaned text to escape through immediate paste. Keep a bounded retry
// only for the special gesture. Return false to suppress this paste.
bool DeferSpecialRepair() {
    const ULONGLONG now = GetTickCount64();
    if (!g_repairRetryUntil) {
        g_repairRetryUntil = now + 600;
        ArmRepairWindow();
    }
    if (now >= g_repairRetryUntil || !g_hwnd ||
        !SetTimer(g_hwnd, TIMER_REPAIR_RETRY, 60, nullptr)) {
        ClearRepairWindow();
        ShowToast(L"特殊整理修复超时，请重新复制");
    }
    return false;
}

bool RepairClipboardIfNeeded() {
    if (g_repairUntil == 0 || !g_cfg.enabled || g_dialogOpen) return true;
    const bool special = g_repairOwnerPid != 0;
    // A qualified long hold suppresses subsequent C repeat keydowns; keep
    // its owner-restricted repair guard alive for delayed repeats already
    // delivered to the source application.
    if (special && g_suppressCRepeatUntilUp && g_cDown &&
        GetForegroundWindow() == g_repairSourceWindow && GetTickCount64() >= g_repairUntil) {
        ArmRepairWindow();
    }
    // A clipboard change observed during the previous repair window can be
    // deferred while deciding whether the first press becomes a raw copy.
    const bool deferred = g_repairDeferred &&
                          GetClipboardSequenceNumber() == g_deferredRepairSeq;
    g_repairDeferred = false;
    if (GetTickCount64() >= g_repairUntil && !deferred) {
        ClearRepairWindow();
        return true;
    }
    std::wstring text;
    DWORD seq = 0;
    // The special-mode repair window may only repair a repeat from the
    // original copying process/window. Ignore our own clipboard update.
    if (special) {
        const HWND owner = GetClipboardOwner();
        if (owner == g_hwnd) {
            CancelRepairRetry();
            return true;
        }
        if (!owner) return DeferSpecialRepair();
        if (WindowProcess(owner) != g_repairOwnerPid || owner != g_repairOwnerWindow ||
            GetForegroundWindow() != g_repairSourceWindow) {
            ClearRepairWindow();
            return true;
        }
    }
    bool nonPlain = false;
    const ClipRead r = ReadClipboardText(text, seq, 10, special,
                                         false, nullptr, g_repairOwnerPid,
                                         special ? &nonPlain : nullptr, 0, g_repairOwnerWindow);
    if (r == ClipRead::Unrelated) {
        ClearRepairWindow();
        return true;
    }
    if (r == ClipRead::Failed) {
        if (special) return DeferSpecialRepair();
        if (GetTickCount64() >= g_repairUntil) ClearRepairWindow();
        return true;
    }
    if (GetTickCount64() >= g_repairUntil && (!deferred || seq != g_deferredRepairSeq)) {
        ClearRepairWindow();
        return !special;
    }
    if (r == ClipRead::NoText || r == ClipRead::Protected) {
        ClearRepairWindow();
        return true;
    }
    if (text == g_lastCleaned && !nonPlain) {
        if (special && (GetClipboardSequenceNumber() != seq ||
                        GetClipboardOwner() != g_repairOwnerWindow))
            return DeferSpecialRepair();
        CancelRepairRetry();
        if (GetTickCount64() >= g_repairUntil) ClearRepairWindow();
        return true;
    }
    if (text != g_lastOriginal) {             // different text: a fresh copy
        ClearRepairWindow();
        return true;
    }
    const ClipWrite wr = WriteClipboardText(g_lastCleaned, seq, 10, special,
                                            false, g_repairOwnerPid, g_repairOwnerWindow);
    if (wr == ClipWrite::Ok) {
        CancelRepairRetry();
        ArmRepairWindow();
        return true;
    }
    if (special && wr == ClipWrite::Busy) return DeferSpecialRepair();
    ClearRepairWindow();
    if (special) ShowToast(L"特殊整理修复失败，请重新复制");
    return !special;
}

bool ProcessClipboard(bool quiet, int tries, triplecopy::CopyAction action,
                      bool* retry = nullptr) {
    if (retry) *retry = false;
    const bool full = triplecopy::IsFullCleanup(action);
    const bool alnum = action == triplecopy::CopyAction::AlnumCleanup;
    if (alnum && (!g_thirdOwnerPid || g_thirdInvalid)) {
        if (!quiet) ShowToast(L"剪贴板来源已改变，已取消整理");
        return false;
    }
    if (alnum && !ObserveSpecialClipboard()) {
        if (retry) *retry = !g_thirdInvalid;
        if (!quiet && g_thirdInvalid) ShowToast(L"剪贴板来源已改变，已取消整理");
        return false;
    }
    bool nonPlain = false;
    std::wstring text;
    DWORD seq = 0;
    std::wstring excelCellText;
    const ClipRead r = ReadClipboardText(text, seq, tries, full, !full, &excelCellText,
                                         alnum ? g_thirdOwnerPid : 0,
                                         alnum ? &nonPlain : nullptr,
                                         alnum ? g_thirdSeq : 0,
                                         alnum ? g_thirdOwnerWindow : nullptr,
                                         alnum ? g_thirdObservedSeq : 0);
    if (r == ClipRead::Failed || r == ClipRead::Unrelated) {
        if (retry && alnum && r == ClipRead::Failed) *retry = true;
        if (alnum && !quiet && !(retry && *retry)) ShowToast(r == ClipRead::Unrelated
            ? L"剪贴板来源已改变，已取消整理" : L"剪贴板被占用，请重试");
        return false;
    }
    if (r == ClipRead::Protected) {
        ClearRepairWindow();
        triplecopy::TransformOptions opts;
        opts.accents = g_cfg.accents; opts.fullwidth = g_cfg.fullwidth;
        opts.collapseSpaces = g_cfg.collapseSpaces; opts.trimSpaces = g_cfg.trimSpaces;
        opts.custom = g_cfg.applyCustom;
        ProcessRichClipboard(seq, opts, g_cfg.replacements, tries);
        return false;
    }
    if (r == ClipRead::NoText) {
        if (alnum && (GetClipboardSequenceNumber() != seq ||
                      GetClipboardOwner() != g_thirdOwnerWindow)) {
            if (retry) *retry = true;
            return false;
        }
        // Single-press cleanup runs on every copy, so stay silent when there is
        // no text (for example copying a file in Explorer).
        if (!quiet && full) ShowToast(L"剪贴板中没有文本");
        // No text is not a failed conversion: do not disrupt e.g. file paste.
        return true;
    }

    const bool excelSingle = r == ClipRead::ExcelSingle;
    if (excelSingle) ClearRepairWindow();
    const bool repairing = g_repairUntil != 0 && GetTickCount64() < g_repairUntil;
    if (!alnum && repairing && text == g_lastCleaned) return true;  // already cleaned by an earlier press

    triplecopy::TransformOptions opts;
    if (full || excelSingle) {
        // Triple press or confirmed one-cell Excel copy uses every rule.
        opts.accents = true;
        opts.fullwidth = true;
        opts.collapseSpaces = true;
        opts.trimSpaces = true;
        opts.custom = true;
    } else {
        opts.accents = g_cfg.accents;
        opts.fullwidth = g_cfg.fullwidth;
        opts.collapseSpaces = g_cfg.collapseSpaces;
        opts.trimSpaces = g_cfg.trimSpaces;
        opts.custom = g_cfg.applyCustom;
    }
    const std::wstring out = alnum ? triplecopy::TransformAlphanumeric(text)
        : triplecopy::TransformText(excelSingle ? excelCellText : text, opts, g_cfg.replacements);
    const bool sameAsLast = repairing && out == g_lastCleaned;
    if (out == text && !nonPlain) {
        if (alnum && (GetClipboardSequenceNumber() != seq ||
                      GetClipboardOwner() != g_thirdOwnerWindow)) {
            if (retry) *retry = true;
            return false;
        }
        if (alnum) {
            // Already-clean text may later be copied again with rich formats
            // by an auto-repeat that was delivered just before the threshold.
            g_lastOriginal = text;
            g_lastCleaned = out;
            g_repairOwnerPid = g_thirdOwnerPid;
            g_repairOwnerWindow = g_thirdOwnerWindow;
            g_repairSourceWindow = g_thirdSourceWindow;
            ArmRepairWindow();
        }
        if (!quiet && full) ShowToast(L"文本无需整理");
        return true;
    }

    // Do not overwrite the clipboard if another application changed it meanwhile.
    if (GetClipboardSequenceNumber() != seq) {
        if (retry && alnum) *retry = true;
        return false;
    }

    const ClipWrite wr = WriteClipboardText(out, seq, tries, full, excelSingle,
                                           alnum ? g_thirdOwnerPid : 0, alnum ? g_thirdOwnerWindow : nullptr);
    if (wr == ClipWrite::Protected) {
        ClearRepairWindow();
        return false;
    }
    if (wr != ClipWrite::Ok) {
        if (retry && alnum && wr == ClipWrite::Busy) *retry = true;
        // Single-press cleanup is silent; only triple-press reports failures.
        if (!quiet && full && !(retry && *retry)) {
            ShowToast(wr == ClipWrite::Memory   ? L"整理失败：内存不足"
                      : wr == ClipWrite::Busy   ? L"整理失败：剪贴板被占用"
                                                : L"整理失败：无法写入剪贴板");
        }
        return false;
    }
    g_lastOriginal = text;
    g_lastCleaned = out;
    g_repairOwnerPid = alnum ? g_thirdOwnerPid : 0;
    g_repairOwnerWindow = alnum ? g_thirdOwnerWindow : nullptr;
    g_repairSourceWindow = alnum ? g_thirdSourceWindow : nullptr;
    ArmRepairWindow();
    // Single-press cleanup never shows a toast; triple-press keeps its messages.
    if (!quiet && full && !sameAsLast) ShowToast(alnum ? L"已仅保留字母和数字" : L"已整理剪贴板文本");
    return true;
}

// ---------------------------------------------------------------- trigger

UINT DebounceMs() {
    const UINT fromInterval = static_cast<UINT>(g_cfg.intervalMs) + kDebounceSlackMs;
    return fromInterval > kMinDebounceMs ? fromInterval : kMinDebounceMs;
}

void CancelPendingClipboard() {
    g_waitingClipboard = false;
    if (g_hwnd) KillTimer(g_hwnd, TIMER_CLIPBOARD);
}

void OnCtrlCPressed() {
    if (!g_cfg.enabled || g_dialogOpen) return;

    // A later copy supersedes a delayed cleanup of an earlier copy.
    CancelPendingClipboard();
    const ULONGLONG now = GetTickCount64();
    const HWND sourceWindow = GetForegroundWindow();
    if (!g_copyBurst.Press(now, static_cast<unsigned>(g_cfg.intervalMs))) {
        CancelRepairRetry();
        g_burstSourceWindow = sourceWindow;
        g_burstSourceConsistent = sourceWindow != nullptr;
        // A new gesture supersedes the previous deferred clipboard change.
        g_repairDeferred = false;
        if (g_hwnd) {
            KillTimer(g_hwnd, TIMER_DEBOUNCE);
            KillTimer(g_hwnd, TIMER_THIRDHOLD);
        }
        g_burstSeq = GetClipboardSequenceNumber();
    } else if (!sourceWindow || sourceWindow != g_burstSourceWindow) {
        // A preceding copy in another window, even with the same PID,
        // cannot establish the hidden clipboard owner of this third press.
        g_burstSourceConsistent = false;
    }

    // Capture the sequence immediately before the third copy so the
    // long-press mode never falls back to an earlier clipboard result.
    if (g_copyBurst.thirdDown) {
        g_thirdSeq = GetClipboardSequenceNumber();
        g_thirdObservedSeq = g_thirdSeq;
        g_thirdSourceWindow = sourceWindow;
        g_thirdOwnerPid = WindowProcess(g_thirdSourceWindow);
        const HWND owner = GetClipboardOwner();
        g_thirdOwnerWindow = (g_burstSourceConsistent && g_thirdSeq != g_burstSeq &&
            WindowProcess(owner) == g_thirdOwnerPid) ? owner : nullptr;
        g_thirdInvalid = !g_thirdOwnerPid || !g_burstSourceConsistent;
        // Independent from ordinary burst debounce: long hold starts as
        // soon as the configured deadline is reached, while C is still down.
        if (g_hwnd) SetTimer(g_hwnd, TIMER_THIRDHOLD, static_cast<UINT>(g_cfg.thirdHoldMs), nullptr);
    }
    const auto action = g_copyBurst.Action(g_cfg.singlePress);
    if (action == triplecopy::CopyAction::Bypass) {
        // Before the second Ctrl+C reaches the source app, stop the old
        // repair window too. Otherwise it can silently restore cleaned text
        // and remove other clipboard formats from the raw copy.
        ClearRepairWindow();
    }
    if (action != triplecopy::CopyAction::None || g_repairUntil != 0) {
        // Wait for the burst to finish, including exactly two presses. A
        // third (or further) press still requests the usual full cleanup.
        SetTimer(g_hwnd, TIMER_DEBOUNCE, DebounceMs(), nullptr);
    }
}

void OnThirdReleased() {
    const ULONGLONG now = GetTickCount64();
    if (!g_copyBurst.ReleaseThird(now, static_cast<unsigned>(g_cfg.thirdHoldMs))) return;
    if (g_hwnd) KillTimer(g_hwnd, TIMER_THIRDHOLD);
    if (g_hwnd && g_cfg.enabled && !g_dialogOpen) {
        if (g_copyBurst.longThird) {
            // Threshold reached but the timer callback was delayed. Trigger
            // on the next message rather than reverting to full cleanup.
            if (g_cDown) g_suppressCRepeatUntilUp = true;
            SetTimer(g_hwnd, TIMER_THIRDHOLD, 1, nullptr);
        } else {
            const UINT remaining = g_copyBurst.SettleRemaining(now, DebounceMs());
            SetTimer(g_hwnd, TIMER_DEBOUNCE, remaining ? remaining : 1, nullptr);
        }
    }
}

void CancelBurst() {
    g_copyBurst.Clear();
    if (g_hwnd) {
        KillTimer(g_hwnd, TIMER_DEBOUNCE);
        KillTimer(g_hwnd, TIMER_THIRDHOLD);
    }
    CancelPendingClipboard();
}

// Preserve a late third copy rather than dropping it on immediate paste.
void WaitForSpecialClipboard() {
    g_pendingAction = triplecopy::CopyAction::AlnumCleanup;
    g_triggerSeq = g_thirdSeq;
    g_waitMs = 0;
    g_waitingClipboard = SetTimer(g_hwnd, TIMER_CLIPBOARD, 60, nullptr) != 0;
}

// Consume the qualified burst once, before keyup. The physical third C
// keydown already reached the source; suppress only subsequent auto-repeat
// keydowns until that C is released. Any queued repeats are repaired using
// the original-owner, same-original guard; no synthetic keys are injected.
void ActivateLongHold() {
    if (g_cDown) g_suppressCRepeatUntilUp = true;
    g_copyBurst.Clear();
    if (g_hwnd) {
        KillTimer(g_hwnd, TIMER_DEBOUNCE);
        KillTimer(g_hwnd, TIMER_THIRDHOLD);
    }
    if (g_thirdInvalid) {
        ShowToast(L"剪贴板来源已改变，已取消整理");
        return;
    }
    if (GetClipboardSequenceNumber() == g_thirdSeq) {
        WaitForSpecialClipboard();
        return;
    }
    bool retry = false;
    ProcessClipboard(false, 3, triplecopy::CopyAction::AlnumCleanup, &retry);
    if (retry) WaitForSpecialClipboard();
}

// The keyboard hook must not stall for an indefinite Office/browser copy.
// Wait briefly for an already requested copy to land. If it is still pending,
// suppress just this explicit Ctrl+V rather than pasting stale content or
// injecting a delayed paste into a possibly different window. The existing
// asynchronous clipboard timer continues, and the user can paste again.
bool TryImmediateSpecialPaste() {
    constexpr unsigned kMaxPasteWaitMs = 150;
    const ULONGLONG until = GetTickCount64() + kMaxPasteWaitMs;
    while (!g_thirdInvalid && GetClipboardSequenceNumber() == g_thirdSeq &&
           GetTickCount64() < until) Sleep(10);
    if (!g_thirdInvalid && GetClipboardSequenceNumber() != g_thirdSeq) {
        bool retry = false;
        if (ProcessClipboard(true, 3, triplecopy::CopyAction::AlnumCleanup, &retry)) {
            CancelPendingClipboard();
            return true;
        }
        if (retry) {
            if (!g_waitingClipboard) WaitForSpecialClipboard();
            ShowToast(L"等待复制完成，请稍后再粘贴");
        } else {
            CancelPendingClipboard();
            ShowToast(L"整理未完成，请重新复制后粘贴");
        }
    } else if (!g_thirdInvalid) {
        if (!g_waitingClipboard) WaitForSpecialClipboard();
        ShowToast(L"等待复制完成，请稍后再粘贴");
    } else {
        CancelPendingClipboard();
        ShowToast(L"剪贴板来源已改变，请重新复制");
    }
    g_suppressVUntilUp = true;
    return false;
}

bool IsModifierKey(DWORD vk) {
    switch (vk) {
        case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
        case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT:
        case VK_MENU: case VK_LMENU: case VK_RMENU:
        case VK_LWIN: case VK_RWIN:
            return true;
        default:
            return false;
    }
}

LRESULT CALLBACK KeyboardProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode == HC_ACTION) {
        const auto* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
        if (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN) {
            if (k->vkCode == 'V' && g_suppressVUntilUp) return 1;
            if (k->vkCode == kVkC) {
                // Once special cleanup has triggered, the source must not
                // receive further repeated Ctrl+C keydowns that undo it.
                if (g_cDown && g_suppressCRepeatUntilUp) return 1;
                // Ignore auto-repeat while C is held down.
                if (!(k->flags & LLKHF_UP) && !g_cDown) {
                    g_cDown = true;
                    const bool ctrlDown = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
                    const bool altDown = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
                    if (ctrlDown && !altDown) {
                        OnCtrlCPressed();
                    } else {
                        CancelBurst();
                    }
                }
            } else if (!IsModifierKey(k->vkCode)) {
                // An immediate paste or other non-modifier ends the hold.
                OnThirdReleased();
                const auto action = g_copyBurst.Action(g_cfg.singlePress);
                const bool isPaste = k->vkCode == 'V' &&
                    (GetAsyncKeyState(VK_CONTROL) & 0x8000) &&
                    !(GetAsyncKeyState(VK_MENU) & 0x8000) &&
                    !(GetAsyncKeyState(VK_SHIFT) & 0x8000) &&
                    !(GetAsyncKeyState(VK_LWIN) & 0x8000) &&
                    !(GetAsyncKeyState(VK_RWIN) & 0x8000);
                if (isPaste && g_copyBurst.count == 0 && !g_waitingClipboard &&
                    g_repairOwnerPid && g_repairUntil) {
                    // A delayed repeat from before the hold threshold may
                    // have landed just before this paste's hook callback.
                    if (!RepairClipboardIfNeeded()) {
                        g_suppressVUntilUp = true;
                        ShowToast(L"等待剪贴板整理，请稍后再粘贴");
                        return 1;
                    }
                }
                if (isPaste && (action == triplecopy::CopyAction::AlnumCleanup ||
                    (g_waitingClipboard && g_pendingAction == triplecopy::CopyAction::AlnumCleanup))) {
                    g_copyBurst.Clear();
                    if (g_hwnd) {
                        KillTimer(g_hwnd, TIMER_DEBOUNCE);
                        KillTimer(g_hwnd, TIMER_THIRDHOLD);
                    }
                    if (!TryImmediateSpecialPaste()) return 1;
                } else if (g_copyBurst.count > 0) {
                    // End the burst now for an immediate paste. Exactly two
                    // presses are a bypass, not a single-press cleanup.
                    const bool single = g_copyBurst.count == 1;
                    CancelBurst();
                    if (single && GetClipboardSequenceNumber() != g_burstSeq) {
                        RepairClipboardIfNeeded();
                    }
                    if (triplecopy::IsCleanup(action)) {
                        if (action == triplecopy::CopyAction::AlnumCleanup &&
                            GetClipboardSequenceNumber() == g_thirdSeq && !g_thirdInvalid) {
                            WaitForSpecialClipboard();
                        } else {
                            bool retry = false;
                            ProcessClipboard(true, 3, action, &retry);
                            if (retry) WaitForSpecialClipboard();
                        }
                    }
                }
            }
        } else if (wParam == WM_KEYUP || wParam == WM_SYSKEYUP) {
            if (k->vkCode == 'V' && g_suppressVUntilUp) {
                g_suppressVUntilUp = false;
                return 1;
            }
            if (k->vkCode == kVkC) {
                const bool wasSpecial = g_suppressCRepeatUntilUp;
                g_cDown = false;
                g_suppressCRepeatUntilUp = false;
                OnThirdReleased();
                if (wasSpecial && g_repairOwnerPid && g_repairUntil &&
                    GetForegroundWindow() == g_repairSourceWindow) ArmRepairWindow();
            } else if (k->vkCode == VK_CONTROL ||
                       (k->vkCode == VK_LCONTROL && !(GetAsyncKeyState(VK_RCONTROL) & 0x8000)) ||
                       (k->vkCode == VK_RCONTROL && !(GetAsyncKeyState(VK_LCONTROL) & 0x8000))) {
                // Releasing Ctrl before C also ends the chord.
                OnThirdReleased();
            }
        }
    }
    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

// ---------------------------------------------------------------- settings UI

void ApplyConfig(const Config& nc, bool persist, HWND owner) {
    const bool changed = (nc != g_cfg);
    g_cfg = nc;
    CancelBurst();
    ClearRepairWindow();

    if (persist && changed) {
        std::wstring err;
        if (!SaveConfig(g_cfg, err)) {
            const std::wstring msg = L"设置已生效，但无法写入配置文件：\n" + g_iniPath +
                                     L"\n\n" + err;
            MessageBoxW(owner ? owner : g_hwnd, msg.c_str(), L"ClipReplace",
                        MB_ICONWARNING | MB_OK);
        }
    }
    UpdateTrayTip();
}

bool LoadConfigWithFallback(const std::wstring& path, Config& cfg) {
    if (LoadConfig(path, cfg)) return true;
    return LoadConfig(g_exeDir + L"\\" + kLegacyConfigName, cfg);
}

void ReloadConfigFromDisk() {
    Config nc;
    if (LoadConfigWithFallback(g_iniPath, nc)) {
        g_lastSaved = SerializeConfig(nc);
    } else {
        nc = Config{};
        g_lastSaved.clear();
    }
    g_cfg = nc;
    CancelBurst();
    ClearRepairWindow();
    UpdateTrayTip();
}

std::wstring ReplacementsToText(const triplecopy::Replacements& list) {
    std::wstring text;
    for (size_t i = 0; i < list.size(); ++i) {
        if (i) text += L"\r\n";
        text += EscapeMappingText(std::wstring(1, list[i].first), true);
        text += L"=";
        text += EscapeMappingText(list[i].second, false);
    }
    return text;
}

void FillDialogDefaults(HWND hDlg, const Config& c) {
    CheckDlgButton(hDlg, IDC_ENABLED, c.enabled ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hDlg, IDC_SINGLE, c.singlePress ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hDlg, IDC_ACCENTS, c.accents ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hDlg, IDC_FULLWIDTH, c.fullwidth ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hDlg, IDC_COLLAPSE, c.collapseSpaces ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hDlg, IDC_TRIM, c.trimSpaces ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hDlg, IDC_CUSTOM, c.applyCustom ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hDlg, IDC_NOTIFY, c.notify ? BST_CHECKED : BST_UNCHECKED);
    SetDlgItemInt(hDlg, IDC_INTERVAL, c.intervalMs, FALSE);
    SetDlgItemInt(hDlg, IDC_THIRDHOLD, c.thirdHoldMs, FALSE);
    SetDlgItemTextW(hDlg, IDC_REPLACE, ReplacementsToText(c.replacements).c_str());
}

// Parses "src=dst" lines from the dialog. Returns false and sets `badLine` on error.
bool ParseReplacementsText(const std::wstring& text, triplecopy::Replacements& out,
                           std::wstring& badLine) {
    out.clear();
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t eol = text.find(L'\n', pos);
        if (eol == std::wstring::npos) eol = text.size();
        std::wstring line = text.substr(pos, eol - pos);
        while (!line.empty() && line.back() == L'\r') line.pop_back();
        // Trim spaces only: a literal tab is a valid character to replace.
        size_t a = 0;
        while (a < line.size() && line[a] == L' ') ++a;
        size_t b = line.size();
        while (b > a && line[b - 1] == L' ') --b;
        line = line.substr(a, b - a);

        if (!line.empty()) {
            std::wstring keyText, valText;
            if (line.size() >= 2 && line[0] == L'=' && line[1] == L'=') {
                keyText = L"=";
                valText = line.substr(2);
            } else {
                const size_t eq = line.find(L'=');
                if (eq == std::wstring::npos) {
                    badLine = line;
                    return false;
                }
                keyText = line.substr(0, eq);
                valText = line.substr(eq + 1);
            }
            while (!keyText.empty() && keyText.back() == L' ') keyText.pop_back();
            const std::wstring key = UnescapeMappingText(keyText);
            const std::wstring val = UnescapeMappingText(valText);
            if (key.size() != 1 || out.size() >= 256) {
                badLine = EscapeMappingText(line, false);
                return false;
            }
            bool found = false;
            for (auto& kv : out) {
                if (kv.first == key[0]) {
                    kv.second = val;
                    found = true;
                    break;
                }
            }
            if (!found) out.emplace_back(key[0], val);
        }
        if (eol == text.size()) break;
        pos = eol + 1;
    }
    return true;
}

INT_PTR CALLBACK SettingsProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_INITDIALOG: {
            g_dialogOpen = true;
            const auto* c = reinterpret_cast<const Config*>(lParam);
            FillDialogDefaults(hDlg, *c);
            CheckDlgButton(hDlg, IDC_AUTOSTART,
                           IsAutoStartEnabled() ? BST_CHECKED : BST_UNCHECKED);
            SendDlgItemMessageW(hDlg, IDC_INTERVAL, EM_SETLIMITTEXT, 4, 0);
            SendDlgItemMessageW(hDlg, IDC_THIRDHOLD, EM_SETLIMITTEXT, 5, 0);
            // Escape hints are set here so the resource compiler cannot turn
            // the backslash sequences into real control characters.
            SetDlgItemTextW(hDlg, IDC_HINT_ESC1,
                            L"原字符支持转义：\\t 制表符、\\s 空格、\\n 换行");
            SetDlgItemTextW(hDlg, IDC_HINT_ESC2,
                            L"\\r 回车、\\\\ 反斜杠（也可直接粘贴制表符）");

            RECT rc{};
            GetWindowRect(hDlg, &rc);
            const int w = rc.right - rc.left;
            const int h = rc.bottom - rc.top;
            const int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
            const int y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
            SetWindowPos(hDlg, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            return TRUE;
        }
        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case IDOK: {
                    BOOL ok = FALSE;
                    const UINT interval = GetDlgItemInt(hDlg, IDC_INTERVAL, &ok, FALSE);
                    if (!ok || interval < static_cast<UINT>(kMinInterval) ||
                        interval > static_cast<UINT>(kMaxInterval)) {
                        const std::wstring msg = L"连按间隔请输入 " + std::to_wstring(kMinInterval) +
                                                 L"–" + std::to_wstring(kMaxInterval) +
                                                 L" 之间的整数（毫秒）。";
                        MessageBoxW(hDlg, msg.c_str(), L"ClipReplace", MB_ICONINFORMATION | MB_OK);
                        SetFocus(GetDlgItem(hDlg, IDC_INTERVAL));
                        SendDlgItemMessageW(hDlg, IDC_INTERVAL, EM_SETSEL, 0, -1);
                        return TRUE;
                    }
                    const UINT hold = GetDlgItemInt(hDlg, IDC_THIRDHOLD, &ok, FALSE);
                    if (!ok || hold < static_cast<UINT>(kMinThirdHold) ||
                        hold > static_cast<UINT>(kMaxThirdHold)) {
                        const std::wstring msg = L"第三次长按阈值请输入 " + std::to_wstring(kMinThirdHold) +
                                                 L"–" + std::to_wstring(kMaxThirdHold) + L" 之间的整数（毫秒）。";
                        MessageBoxW(hDlg, msg.c_str(), L"ClipReplace", MB_ICONINFORMATION | MB_OK);
                        SetFocus(GetDlgItem(hDlg, IDC_THIRDHOLD));
                        SendDlgItemMessageW(hDlg, IDC_THIRDHOLD, EM_SETSEL, 0, -1);
                        return TRUE;
                    }
                    const int replaceLen = GetWindowTextLengthW(GetDlgItem(hDlg, IDC_REPLACE));
                    std::wstring replaceText(static_cast<size_t>(replaceLen) + 1, L'\0');
                    GetDlgItemTextW(hDlg, IDC_REPLACE, &replaceText[0],
                                    static_cast<int>(replaceText.size()));
                    replaceText.resize(static_cast<size_t>(replaceLen));
                    triplecopy::Replacements reps;
                    std::wstring badLine;
                    if (!ParseReplacementsText(replaceText, reps, badLine)) {
                        const std::wstring msg =
                            L"自定义替换格式有误：\n" + badLine +
                            L"\n\n每行应为「原字符=替换文本」，原字符只能是一个字符；"
                            L"替换文本留空表示删除该字符。\n"
                            L"原字符可用 \\t（制表符）、\\s（空格）、\\n（换行）、"
                            L"\\r（回车）、\\\\（反斜杠）表示。";
                        MessageBoxW(hDlg, msg.c_str(), L"ClipReplace", MB_ICONINFORMATION | MB_OK);
                        SetFocus(GetDlgItem(hDlg, IDC_REPLACE));
                        return TRUE;
                    }
                    Config nc;
                    nc.enabled = IsDlgButtonChecked(hDlg, IDC_ENABLED) == BST_CHECKED;
                    nc.singlePress = IsDlgButtonChecked(hDlg, IDC_SINGLE) == BST_CHECKED;
                    nc.intervalMs = static_cast<int>(interval);
                    nc.thirdHoldMs = static_cast<int>(hold);
                    nc.accents = IsDlgButtonChecked(hDlg, IDC_ACCENTS) == BST_CHECKED;
                    nc.fullwidth = IsDlgButtonChecked(hDlg, IDC_FULLWIDTH) == BST_CHECKED;
                    nc.collapseSpaces = IsDlgButtonChecked(hDlg, IDC_COLLAPSE) == BST_CHECKED;
                    nc.trimSpaces = IsDlgButtonChecked(hDlg, IDC_TRIM) == BST_CHECKED;
                    nc.applyCustom = IsDlgButtonChecked(hDlg, IDC_CUSTOM) == BST_CHECKED;
                    nc.notify = IsDlgButtonChecked(hDlg, IDC_NOTIFY) == BST_CHECKED;
                    nc.replacements = reps;
                    const bool wantAutoStart =
                        IsDlgButtonChecked(hDlg, IDC_AUTOSTART) == BST_CHECKED;
                    const bool hadAutoStart = IsAutoStartEnabled();
                    g_dialogOpen = false;
                    ApplyConfig(nc, true, hDlg);
                    if (wantAutoStart != hadAutoStart) {
                        std::wstring err;
                        if (!SetAutoStart(wantAutoStart, err)) {
                            const std::wstring msg =
                                L"无法修改开机自启动设置：\n" + err;
                            MessageBoxW(hDlg, msg.c_str(), L"ClipReplace",
                                        MB_ICONWARNING | MB_OK);
                        }
                    }
                    EndDialog(hDlg, IDOK);
                    return TRUE;
                }
                case IDCANCEL:
                    g_dialogOpen = false;
                    EndDialog(hDlg, IDCANCEL);
                    return TRUE;
                case IDC_DEFAULTS:
                    FillDialogDefaults(hDlg, Config{});
                    return TRUE;
            }
            break;
        case WM_CLOSE:
            g_dialogOpen = false;
            EndDialog(hDlg, IDCANCEL);
            return TRUE;
        case WM_DESTROY:
            g_dialogOpen = false;
            break;
    }
    return FALSE;
}

void ShowSettings() {
    if (g_dialogOpen) return;
    CancelBurst();
    DialogBoxParamW(g_inst, MAKEINTRESOURCEW(IDD_SETTINGS), g_hwnd, SettingsProc,
                    reinterpret_cast<LPARAM>(&g_cfg));
    g_dialogOpen = false;
}

void HandleMenuCommand(int cmd) {
    switch (cmd) {
        case IDM_ENABLE: {
            Config nc = g_cfg;
            nc.enabled = !nc.enabled;
            ApplyConfig(nc, true, g_hwnd);
            break;
        }
        case IDM_AUTOSTART: {
            const bool enable = !IsAutoStartEnabled();
            std::wstring err;
            if (!SetAutoStart(enable, err)) {
                const std::wstring msg = L"无法修改开机自启动设置：\n" + err;
                MessageBoxW(g_hwnd, msg.c_str(), L"ClipReplace", MB_ICONWARNING | MB_OK);
            }
            break;
        }
        case IDM_SETTINGS:
            ShowSettings();
            break;
        case IDM_RELOAD:
            ReloadConfigFromDisk();
            break;
        case IDM_OPEN_DIR: {
            // Open the program folder in Explorer with the exe selected; fall
            // back to simply opening the folder if that fails.
            const std::wstring params = L"/select,\"" + GetExePath() + L"\"";
            const HINSTANCE r = ShellExecuteW(g_hwnd, L"open", L"explorer.exe", params.c_str(),
                                              nullptr, SW_SHOWNORMAL);
            if (reinterpret_cast<INT_PTR>(r) <= 32) {
                ShellExecuteW(g_hwnd, L"open", g_exeDir.c_str(), nullptr, nullptr,
                              SW_SHOWNORMAL);
            }
            break;
        }
        case IDM_EXIT:
            DestroyWindow(g_hwnd);
            break;
    }
}

void ShowTrayMenu() {
    POINT pt{};
    GetCursorPos(&pt);

    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING | (g_cfg.enabled ? MF_CHECKED : 0), IDM_ENABLE, L"启用文本整理");
    AppendMenuW(menu, MF_STRING | (IsAutoStartEnabled() ? MF_CHECKED : 0), IDM_AUTOSTART,
                L"开机自动启动");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_SETTINGS, L"设置...");
    AppendMenuW(menu, MF_STRING, IDM_RELOAD, L"重新加载配置");
    AppendMenuW(menu, MF_STRING, IDM_OPEN_DIR, L"打开程序所在目录");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_EXIT, L"退出");

    SetForegroundWindow(g_hwnd);
    const int cmd = TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y,
                                   0, g_hwnd, nullptr);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);

    if (cmd != 0) HandleMenuCommand(cmd);
}

// ---------------------------------------------------------------- window

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (g_msgTaskbarCreated != 0 && msg == g_msgTaskbarCreated) {
        AddTrayIcon();
        return 0;
    }

    switch (msg) {
        case WM_TRAYICON:
            if (lParam == WM_LBUTTONDBLCLK) {
                ShowSettings();
            } else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
                ShowTrayMenu();
            }
            return 0;

        case WM_OPEN_SETTINGS:
            ShowSettings();
            return 0;

        case WM_TIMER:
            if (wParam == TIMER_THIRDHOLD) {
                KillTimer(hwnd, TIMER_THIRDHOLD);
                if (!g_cfg.enabled || g_dialogOpen || g_copyBurst.count < 3) return 0;
                const ULONGLONG now = GetTickCount64();
                if (g_copyBurst.thirdDown && !g_copyBurst.longThird) {
                    const UINT remaining = g_copyBurst.HoldRemaining(now, g_cfg.thirdHoldMs);
                    if (remaining) {
                        SetTimer(hwnd, TIMER_THIRDHOLD, remaining, nullptr);
                        return 0;
                    }
                    g_copyBurst.PromoteThird(now, g_cfg.thirdHoldMs);
                }
                if (g_copyBurst.longThird) ActivateLongHold();
            } else if (wParam == TIMER_DEBOUNCE) {
                KillTimer(hwnd, TIMER_DEBOUNCE);
                if (!g_cfg.enabled || g_dialogOpen || g_copyBurst.count == 0) return 0;
                // A qualified hold wins even if ordinary debounce was queued
                // before its threshold callback. Short holds keep the original
                // full-cleanup behavior.
                if (g_copyBurst.longThird) {
                    ActivateLongHold();
                    return 0;
                }
                if (g_copyBurst.thirdDown) return 0;
                // A WM_TIMER already queued before a second or third press
                // may survive KillTimer/SetTimer. Never settle the new burst
                // before its own deadline.
                const UINT remaining = g_copyBurst.SettleRemaining(GetTickCount64(), DebounceMs());
                if (remaining != 0) {
                    SetTimer(hwnd, TIMER_DEBOUNCE, remaining, nullptr);
                    return 0;
                }
                const auto action = g_copyBurst.Action(g_cfg.singlePress);
                const bool single = g_copyBurst.count == 1;
                g_copyBurst.Clear();
                if (single && GetClipboardSequenceNumber() != g_burstSeq) {
                    RepairClipboardIfNeeded();
                }
                if (!triplecopy::IsCleanup(action)) return 0;
                g_pendingAction = action;
                if (action == triplecopy::CopyAction::AlnumCleanup && g_thirdInvalid) {
                    ShowToast(L"剪贴板来源已改变，已取消整理");
                    return 0;
                }
                const DWORD expectedSeq = action == triplecopy::CopyAction::AlnumCleanup
                    ? g_thirdSeq : g_burstSeq;
                if (GetClipboardSequenceNumber() == expectedSeq) {
                    // The copy has not landed yet; keep waiting for it.
                    g_triggerSeq = expectedSeq;
                    g_waitMs = 0;
                    g_waitingClipboard = SetTimer(hwnd, TIMER_CLIPBOARD, 60, nullptr) != 0;
                } else {
                    bool retry = false;
                    ProcessClipboard(false, 10, action, &retry);
                    if (retry) WaitForSpecialClipboard();
                }
            } else if (wParam == TIMER_REPAIR) {
                KillTimer(hwnd, TIMER_REPAIR);
                if (GetTickCount64() >= g_repairUntil && !g_repairDeferred) {
                    if (g_repairOwnerPid && g_suppressCRepeatUntilUp && g_cDown &&
                        GetForegroundWindow() == g_repairSourceWindow) ArmRepairWindow();
                    else ClearRepairWindow();
                }
            } else if (wParam == TIMER_REPAIR_RETRY) {
                KillTimer(hwnd, TIMER_REPAIR_RETRY);
                // A later explicit copy gesture can become raw double-copy;
                // let its normal burst logic decide before any repair.
                if (!g_repairRetryUntil || !g_repairOwnerPid ||
                    !g_cfg.enabled || g_dialogOpen || g_copyBurst.count > 0 ||
                    g_waitingClipboard) {
                    CancelRepairRetry();
                    return 0;
                }
                RepairClipboardIfNeeded();
            } else if (wParam == TIMER_CLIPBOARD) {
                if (!g_waitingClipboard || !g_cfg.enabled || g_dialogOpen) {
                    CancelPendingClipboard();
                    return 0;
                }
                const DWORD seq = GetClipboardSequenceNumber();
                if (g_pendingAction == triplecopy::CopyAction::AlnumCleanup && g_thirdInvalid) {
                    CancelPendingClipboard();
                    ShowToast(L"剪贴板来源已改变，已取消整理");
                    return 0;
                }
                if (g_pendingAction == triplecopy::CopyAction::AlnumCleanup) {
                    // In contrast to ordinary cleanup, preserve the bounded
                    // asynchronous wait if the source owns a temporarily
                    // busy clipboard or delayed rendering has not succeeded.
                    if (seq != g_triggerSeq) {
                        bool retry = false;
                        if (ProcessClipboard(true, 3, g_pendingAction, &retry)) {
                            CancelPendingClipboard();
                            ShowToast(L"特殊整理完成");
                            return 0;
                        }
                        if (!retry) {
                            CancelPendingClipboard();
                            ShowToast(L"整理未完成，请重新复制");
                            return 0;
                        }
                    }
                    if (g_waitMs >= 600) {
                        CancelPendingClipboard();
                        ShowToast(L"复制或整理超时，请重新复制");
                    } else {
                        g_waitMs += 60;
                        SetTimer(hwnd, TIMER_CLIPBOARD, 60, nullptr);
                    }
                    return 0;
                }
                if (seq == g_triggerSeq) {
                    if (g_waitMs < 600) {
                        g_waitMs += 60;
                        SetTimer(hwnd, TIMER_CLIPBOARD, 60, nullptr);
                    } else {
                        // No new clipboard content arrived; the copy probably did not happen.
                        CancelPendingClipboard();
                    }
                } else {
                    CancelPendingClipboard();
                    ProcessClipboard(false, 10, g_pendingAction);
                }
            }
            return 0;

        case WM_CLIPBOARDUPDATE:
            // Detect an unrelated owner even if a later auto-repeat copies
            // again. Do not allow the special gesture to modify such data.
            if ((g_copyBurst.thirdDown || g_copyBurst.longThird ||
                 (g_waitingClipboard && g_pendingAction == triplecopy::CopyAction::AlnumCleanup)) &&
                GetClipboardSequenceNumber() != g_thirdSeq) {
                ObserveSpecialClipboard();
            }
            // An explicit first press might become a raw double-copy. Wait
            // until that burst settles instead of rewriting its clipboard.
            if (g_copyBurst.count == 0) {
                RepairClipboardIfNeeded();
            } else if (g_copyBurst.count == 1 && g_repairUntil != 0 &&
                       GetTickCount64() < g_repairUntil) {
                g_repairDeferred = true;
                g_deferredRepairSeq = GetClipboardSequenceNumber();
            }
            return 0;

        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, TIMER_CLIPBOARD);
            KillTimer(hwnd, TIMER_DEBOUNCE);
            KillTimer(hwnd, TIMER_THIRDHOLD);
            ClearRepairWindow();
            RemoveClipboardFormatListener(hwnd);
            if (g_toast) {
                DestroyWindow(g_toast);
                g_toast = nullptr;
            }
            FreeToastBuffers();
            RemoveTrayIcon();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    g_inst = hInst;

    HANDLE mutex = CreateMutexW(nullptr, FALSE, kMutexName);
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND existing = FindWindowW(kWndClass, nullptr)) {
            PostMessageW(existing, WM_OPEN_SETTINGS, 0, 0);
        }
        CloseHandle(mutex);
        return 0;
    }

    g_exeDir = GetExeDir();
    g_iniPath = g_exeDir + L"\\" + kConfigName;

    // Read config once at startup. Never write unless the user changes a setting.
    if (LoadConfigWithFallback(g_iniPath, g_cfg)) {
        g_lastSaved = SerializeConfig(g_cfg);
    } else {
        g_cfg = Config{};
        g_lastSaved.clear();
    }

    MigrateLegacyAutoStart();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APP));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kWndClass;
    if (!RegisterClassExW(&wc)) {
        if (mutex) CloseHandle(mutex);
        return 1;
    }

    g_hwnd = CreateWindowExW(0, kWndClass, L"ClipReplace", WS_OVERLAPPEDWINDOW, 0, 0, 0, 0,
                             nullptr, nullptr, hInst, nullptr);
    if (!g_hwnd) {
        if (mutex) CloseHandle(mutex);
        return 1;
    }

    g_msgTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    AddClipboardFormatListener(g_hwnd);
    AddTrayIcon();

    g_hook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardProc, hInst, 0);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g_hook) UnhookWindowsHookEx(g_hook);
    if (g_gdiplusToken != 0) Gdiplus::GdiplusShutdown(g_gdiplusToken);
    if (mutex) CloseHandle(mutex);
    return static_cast<int>(msg.wParam);
}
