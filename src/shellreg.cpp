// shellreg.cpp
#include "shellreg.h"

// 只对视频扩展名注册（SystemFileAssociations 按扩展名生效，不影响其他文件）
static const wchar_t* kExts[] = {
    L".mp4", L".mkv", L".avi", L".mov", L".wmv", L".flv",
    L".webm", L".m4v", L".mpg", L".mpeg"
};
static const wchar_t* kMenuKey = L"SetAsVideoWallpaper";

static std::wstring ShellKey(const wchar_t* ext) {
    return std::wstring(L"Software\\Classes\\SystemFileAssociations\\") + ext +
           L"\\shell\\" + kMenuKey;
}

bool RegisterContextMenu(const std::wstring& exePath) {
    bool ok = true;
    const std::wstring cmd = L"\"" + exePath + L"\" \"%1\"";
    const std::wstring icon = L"\"" + exePath + L"\",0";
    for (const wchar_t* ext : kExts) {
        const std::wstring key = ShellKey(ext);
        HKEY hKey = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, nullptr, 0,
                            KEY_SET_VALUE, nullptr, &hKey, nullptr) != ERROR_SUCCESS) {
            ok = false;
            continue;
        }
        const wchar_t* label = L"设为桌面壁纸";
        RegSetValueExW(hKey, nullptr, 0, REG_SZ, (const BYTE*)label,
                       (DWORD)((wcslen(label) + 1) * sizeof(wchar_t)));
        RegSetValueExW(hKey, L"Icon", 0, REG_SZ, (const BYTE*)icon.c_str(),
                       (DWORD)((icon.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(hKey);

        HKEY hCmd = nullptr;
        const std::wstring cmdKey = key + L"\\command";
        if (RegCreateKeyExW(HKEY_CURRENT_USER, cmdKey.c_str(), 0, nullptr, 0,
                            KEY_SET_VALUE, nullptr, &hCmd, nullptr) == ERROR_SUCCESS) {
            RegSetValueExW(hCmd, nullptr, 0, REG_SZ, (const BYTE*)cmd.c_str(),
                           (DWORD)((cmd.size() + 1) * sizeof(wchar_t)));
            RegCloseKey(hCmd);
        } else {
            ok = false;
        }
    }
    return ok;
}

bool UnregisterContextMenu() {
    bool ok = true;
    for (const wchar_t* ext : kExts) {
        const std::wstring key = ShellKey(ext);
        LSTATUS st = RegDeleteTreeW(HKEY_CURRENT_USER, key.c_str());
        if (st != ERROR_SUCCESS && st != ERROR_FILE_NOT_FOUND) ok = false;
    }
    return ok;
}

static const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t* kRunValue = L"FeiJiPaper";
static const wchar_t* kLegacyRunValue = L"VideoWallpaper";   // 旧名字，启动时清掉

bool SetAutostart(bool on, const std::wstring& exePath) {
    if (!on) {
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS)
            return false;
        LSTATUS st = RegDeleteValueW(hKey, kRunValue);
        RegCloseKey(hKey);
        return st == ERROR_SUCCESS || st == ERROR_FILE_NOT_FOUND;
    }
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0,
                        KEY_SET_VALUE, nullptr, &hKey, nullptr) != ERROR_SUCCESS)
        return false;
    const std::wstring v = L"\"" + exePath + L"\" --restore-last-wallpaper";
    LSTATUS st = RegSetValueExW(hKey, kRunValue, 0, REG_SZ, (const BYTE*)v.c_str(),
                                (DWORD)((v.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(hKey);
    return st == ERROR_SUCCESS;
}

bool IsAutostart() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS)
        return false;
    LSTATUS st = RegQueryValueExW(hKey, kRunValue, nullptr, nullptr, nullptr, nullptr);
    RegCloseKey(hKey);
    return st == ERROR_SUCCESS;
}
// 旧版本写在 Run 里的值名是 VideoWallpaper，改名后要清掉，否则开机会去拉一个不存在的 exe
void RemoveLegacyAutostart() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS)
        return;
    RegDeleteValueW(hKey, kLegacyRunValue);
    RegCloseKey(hKey);
}

// 右键菜单已注册时，把命令里的 exe 路径刷新成当前路径（改名/移动目录后仍然可用）
void EnsureContextMenuPath(const std::wstring& exePath) {
    const std::wstring key = ShellKey(L".mp4") + L"\\command";
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS)
        return;   // 没注册过，不动
    wchar_t cur[2048] = {};
    DWORD cb = sizeof(cur), type = 0;
    LSTATUS st = RegQueryValueExW(hKey, nullptr, nullptr, &type, (BYTE*)cur, &cb);
    RegCloseKey(hKey);
    if (st != ERROR_SUCCESS) return;
    const std::wstring want = L"\"" + exePath + L"\" \"%1\"";
    if (_wcsicmp(cur, want.c_str()) != 0) RegisterContextMenu(exePath);
}
