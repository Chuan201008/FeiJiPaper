// settings.cpp - 配置读写（用户配置目录，旧版配置自动迁移一次）
#include "settings.h"
#include <shlobj.h>
#include <cstdio>
#include <cstdarg>

// 历史遗留的配置目录（按迁移优先级排列）
static std::vector<std::wstring> LegacyDirs() {
    std::vector<std::wstring> v;
    wchar_t buf[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, buf))) {
        std::wstring base = buf;
        v.push_back(base + L"\\FeiJiPaper\\");      // v1.2 及之前
        v.push_back(base + L"\\VideoWallpaper\\");  // 更早的名字
    }
    return v;
}

// 迁移旧配置：只复制 config.ini / history.ini，旧文件保留；任何失败都静默忽略
static void MigrateLegacyConfig(const std::wstring& dir) {
    if (FileExists(dir + L"config.ini")) return;
    for (const auto& old : LegacyDirs()) {
        if (old == dir) continue;
        bool hasCfg = FileExists(old + L"config.ini");
        bool hasHist = FileExists(old + L"history.ini");
        if (!hasCfg && !hasHist) continue;
        if (hasCfg) CopyFileW((old + L"config.ini").c_str(), (dir + L"config.ini").c_str(), FALSE);
        if (hasHist && !FileExists(dir + L"history.ini"))
            CopyFileW((old + L"history.ini").c_str(), (dir + L"history.ini").c_str(), FALSE);
        break;
    }
}

std::wstring ConfigDir() {
    static std::wstring dir;
    if (!dir.empty()) return dir;
    wchar_t buf[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA | CSIDL_FLAG_CREATE, nullptr, 0, buf))) {
        std::wstring d = buf;
        d += L"\\低耗印画\\";
        CreateDirectoryW(d.c_str(), nullptr);
        if (GetFileAttributesW(d.c_str()) == INVALID_FILE_ATTRIBUTES) {
            dir = ExeDir() + L"\\";   // 目录建不出来（权限异常）→ 回退程序目录，别崩
            return dir;
        }
        MigrateLegacyConfig(d);
        dir = d;
    } else {
        dir = ExeDir() + L"\\";
    }
    return dir;
}

std::wstring LegacyConfigDir() {
    for (const auto& d : LegacyDirs()) {
        DWORD a = GetFileAttributesW(d.c_str());
        if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)) return d;
    }
    return std::wstring();
}

std::wstring ConfigPath()  { return ConfigDir() + L"config.ini"; }
std::wstring HistoryPath() { return ConfigDir() + L"history.ini"; }

static std::wstring OldIniPath() { return ExeDir() + L"\\settings.ini"; }

Settings LoadSettings() {
    Settings s;
    const std::wstring ini = ConfigPath();
    wchar_t buf[4096];

    // 首次运行：从旧位置迁移一次（旧配置目录 / 旧版 exe 同目录 settings.ini），旧文件保留不动
    std::wstring src = ini;
    if (!FileExists(ini)) {
        std::wstring legacy = LegacyConfigDir();
        if (!legacy.empty() && FileExists(legacy + L"config.ini"))
            src = legacy + L"config.ini";
        else if (FileExists(OldIniPath()))
            src = OldIniPath();
    }

    GetPrivateProfileStringW(L"wallpaper", L"lastvideo", L"", buf, 4096, src.c_str());
    s.lastVideo = buf;
    GetPrivateProfileStringW(L"wallpaper", L"scale", L"fit", buf, 64, src.c_str());
    s.scaleMode = (_wcsicmp(buf, L"fill") == 0) ? 1 : 0;
    s.threshold = GetPrivateProfileIntW(L"wallpaper", L"threshold", 70, src.c_str());
    if (s.threshold < 10) s.threshold = 10;
    if (s.threshold > 100) s.threshold = 100;
    s.pollMs = GetPrivateProfileIntW(L"wallpaper", L"pollms", 500, src.c_str());
    if (s.pollMs < 300) s.pollMs = 300;
    if (s.pollMs > 800) s.pollMs = 800;
    GetPrivateProfileStringW(L"wallpaper", L"players", kDefaultPlayers, buf, 4096, src.c_str());
    s.players = buf;
    s.paused = GetPrivateProfileIntW(L"wallpaper", L"paused", 0, src.c_str()) ? true : false;

    s.autostart = GetPrivateProfileIntW(L"startup", L"autostart", 1, src.c_str()) ? true : false;
    s.histMax = GetPrivateProfileIntW(L"history", L"max", 50, src.c_str());
    if (s.histMax < 1) s.histMax = 1;
    if (s.histMax > 500) s.histMax = 500;

    s.uiW = GetPrivateProfileIntW(L"ui", L"w", 780, src.c_str());
    s.uiH = GetPrivateProfileIntW(L"ui", L"h", 500, src.c_str());
    s.uiX = GetPrivateProfileIntW(L"ui", L"x", -1, src.c_str());
    s.uiY = GetPrivateProfileIntW(L"ui", L"y", -1, src.c_str());
    if (s.uiW < 560) s.uiW = 560;
    if (s.uiH < 380) s.uiH = 380;

    // ---- mpkg ----
    s.weatherMode = GetPrivateProfileIntW(L"mpkg", L"weather_mode", 0, src.c_str());
    if (s.weatherMode < 0 || s.weatherMode > 2) s.weatherMode = 0;
    GetPrivateProfileStringW(L"mpkg", L"weather_value", L"", buf, 4096, src.c_str());
    s.weatherValue = buf;
    GetPrivateProfileStringW(L"mpkg", L"city", L"", buf, 4096, src.c_str());
    s.city = buf;
    s.ipAuto = GetPrivateProfileIntW(L"mpkg", L"ip_auto", 0, src.c_str()) ? true : false;
    s.tsOverride = GetPrivateProfileIntW(L"mpkg", L"ts_override", 0, src.c_str()) ? true : false;
    s.tsM = GetPrivateProfileIntW(L"mpkg", L"ts_morning", 330, src.c_str());
    s.tsD = GetPrivateProfileIntW(L"mpkg", L"ts_daytime", 450, src.c_str());
    s.tsS = GetPrivateProfileIntW(L"mpkg", L"ts_sunset", 1050, src.c_str());
    s.tsN = GetPrivateProfileIntW(L"mpkg", L"ts_night", 1140, src.c_str());
    if (s.tsM < 0 || s.tsM > 1439) s.tsM = 330;
    if (s.tsD < 0 || s.tsD > 1439) s.tsD = 450;
    if (s.tsS < 0 || s.tsS > 1439) s.tsS = 1050;
    if (s.tsN < 0 || s.tsN > 1439) s.tsN = 1140;

    if (!FileExists(ini)) SaveSettings(s);  // 首次运行生成默认配置
    return s;
}

void EnsureUnicodeIni(const std::wstring& path) {
    if (FileExists(path)) return;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    const WORD bom = 0xFEFF;
    DWORD written = 0;
    WriteFile(f, &bom, sizeof(bom), &written, nullptr);
    CloseHandle(f);
}

void SaveSettings(const Settings& s) {
    const std::wstring ini = ConfigPath();
    EnsureUnicodeIni(ini);   // 首次创建时带 UTF-16 BOM，中文路径不乱码
    WritePrivateProfileStringW(L"wallpaper", L"lastvideo", s.lastVideo.c_str(), ini.c_str());
    WritePrivateProfileStringW(L"wallpaper", L"scale", s.scaleMode == 1 ? L"fill" : L"fit", ini.c_str());
    wchar_t num[32];
    swprintf(num, 32, L"%d", s.threshold);
    WritePrivateProfileStringW(L"wallpaper", L"threshold", num, ini.c_str());
    swprintf(num, 32, L"%d", s.pollMs);
    WritePrivateProfileStringW(L"wallpaper", L"pollms", num, ini.c_str());
    WritePrivateProfileStringW(L"wallpaper", L"players", s.players.c_str(), ini.c_str());
    WritePrivateProfileStringW(L"wallpaper", L"paused", s.paused ? L"1" : L"0", ini.c_str());
    WritePrivateProfileStringW(L"startup", L"autostart", s.autostart ? L"1" : L"0", ini.c_str());
    swprintf(num, 32, L"%d", s.histMax);
    WritePrivateProfileStringW(L"history", L"max", num, ini.c_str());

    // ---- mpkg ----
    swprintf(num, 32, L"%d", s.weatherMode);
    WritePrivateProfileStringW(L"mpkg", L"weather_mode", num, ini.c_str());
    WritePrivateProfileStringW(L"mpkg", L"weather_value", s.weatherValue.c_str(), ini.c_str());
    WritePrivateProfileStringW(L"mpkg", L"city", s.city.c_str(), ini.c_str());
    WritePrivateProfileStringW(L"mpkg", L"ip_auto", s.ipAuto ? L"1" : L"0", ini.c_str());
    WritePrivateProfileStringW(L"mpkg", L"ts_override", s.tsOverride ? L"1" : L"0", ini.c_str());
    swprintf(num, 32, L"%d", s.tsM); WritePrivateProfileStringW(L"mpkg", L"ts_morning", num, ini.c_str());
    swprintf(num, 32, L"%d", s.tsD); WritePrivateProfileStringW(L"mpkg", L"ts_daytime", num, ini.c_str());
    swprintf(num, 32, L"%d", s.tsS); WritePrivateProfileStringW(L"mpkg", L"ts_sunset", num, ini.c_str());
    swprintf(num, 32, L"%d", s.tsN); WritePrivateProfileStringW(L"mpkg", L"ts_night", num, ini.c_str());
}

void SaveUiRect(int x, int y, int w, int h) {
    const std::wstring ini = ConfigPath();
    wchar_t num[32];
    swprintf(num, 32, L"%d", x); WritePrivateProfileStringW(L"ui", L"x", num, ini.c_str());
    swprintf(num, 32, L"%d", y); WritePrivateProfileStringW(L"ui", L"y", num, ini.c_str());
    swprintf(num, 32, L"%d", w); WritePrivateProfileStringW(L"ui", L"w", num, ini.c_str());
    swprintf(num, 32, L"%d", h); WritePrivateProfileStringW(L"ui", L"h", num, ini.c_str());
}

void DbgLog(const wchar_t* fmt, ...) {
    static int enabled = -1;
    if (enabled < 0)
        enabled = GetPrivateProfileIntW(L"wallpaper", L"debug", 0, ConfigPath().c_str()) ? 1 : 0;
    if (!enabled) return;
    wchar_t buf[1024];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(buf, 1020, fmt, ap);
    va_end(ap);
    buf[1020] = 0;
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t head[48];
    swprintf(head, 48, L"[%02d:%02d:%02d.%03d] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    std::wstring line = head;
    line += buf;
    line += L"\r\n";
    const std::wstring path = ConfigDir() + L"debug.log";
    HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(f, line.c_str(), (DWORD)(line.size() * sizeof(wchar_t)), &written, nullptr);
        CloseHandle(f);
    }
}

std::vector<std::wstring> SplitPlayers(const std::wstring& s) {
    std::vector<std::wstring> v;
    size_t start = 0;
    while (start <= s.size()) {
        size_t end = s.find(L';', start);
        if (end == std::wstring::npos) end = s.size();
        std::wstring item = s.substr(start, end - start);
        // trim
        size_t b = item.find_first_not_of(L" \t\r\n");
        size_t e = item.find_last_not_of(L" \t\r\n");
        if (b != std::wstring::npos) {
            item = item.substr(b, e - b + 1);
            for (auto& c : item) c = (wchar_t)towlower(c);
            if (!item.empty()) v.push_back(item);
        }
        if (end == s.size()) break;
        start = end + 1;
    }
    return v;
}
