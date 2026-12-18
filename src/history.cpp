// history.cpp
#include "history.h"
#include "settings.h"

static std::wstring NowStamp() {
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t b[40];
    swprintf(b, 40, L"%04d-%02d-%02d %02d:%02d",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    return b;
}

static bool SamePath(const std::wstring& a, const std::wstring& b) {
    return _wcsicmp(a.c_str(), b.c_str()) == 0;
}

void History::Load(int maxItems) {
    SetMax(maxItems);
    m_items.clear();
    std::wstring ini = HistoryPath();
    bool migrated = false;
    if (!FileExists(ini)) {                       // 从旧名字目录迁移一次
        std::wstring legacy = LegacyConfigDir();
        if (!legacy.empty() && FileExists(legacy + L"history.ini")) {
            ini = legacy + L"history.ini";
            migrated = true;
        }
    }
    int n = GetPrivateProfileIntW(L"meta", L"count", 0, ini.c_str());
    if (n < 0) n = 0;
    if (n > 1000) n = 1000;
    for (int i = 0; i < n; i++) {
        wchar_t kp[64], kt[64], kk[64], buf[4096];
        swprintf(kp, 64, L"item%d_path", i);
        swprintf(kt, 64, L"item%d_time", i);
        swprintf(kk, 64, L"item%d_kind", i);
        GetPrivateProfileStringW(L"list", kp, L"", buf, 4096, ini.c_str());
        if (!buf[0]) continue;
        HistItem it;
        it.path = buf;
        GetPrivateProfileStringW(L"list", kt, L"", buf, 64, ini.c_str());
        it.time = buf;
        it.kind = GetPrivateProfileIntW(L"list", kk, 0, ini.c_str());
        m_items.push_back(it);
    }
    Trim();
    if (migrated) Save();                          // 写到新位置
}

void History::Save() {
    const std::wstring ini = HistoryPath();
    DeleteFileW(ini.c_str());   // 先删再写，避免条数变少时残留旧键
    EnsureUnicodeIni(ini);
    wchar_t num[32];
    swprintf(num, 32, L"%d", (int)m_items.size());
    WritePrivateProfileStringW(L"meta", L"count", num, ini.c_str());
    for (size_t i = 0; i < m_items.size(); i++) {
        wchar_t kp[64], kt[64], kk[64];
        swprintf(kp, 64, L"item%d_path", (int)i);
        swprintf(kt, 64, L"item%d_time", (int)i);
        swprintf(kk, 64, L"item%d_kind", (int)i);
        WritePrivateProfileStringW(L"list", kp, m_items[i].path.c_str(), ini.c_str());
        WritePrivateProfileStringW(L"list", kt, m_items[i].time.c_str(), ini.c_str());
        wchar_t kbuf[16];
        swprintf(kbuf, 16, L"%d", m_items[i].kind);
        WritePrivateProfileStringW(L"list", kk, kbuf, ini.c_str());
    }
}

void History::Touch(const std::wstring& path, int kind) {
    if (path.empty()) return;
    Set(path, NowStamp(), kind);
}

void History::Set(const std::wstring& path, const std::wstring& time, int kind) {
    if (path.empty()) return;
    for (size_t i = 0; i < m_items.size(); i++) {
        if (SamePath(m_items[i].path, path)) {
            m_items.erase(m_items.begin() + i);
            break;
        }
    }
    HistItem it;
    it.path = path;
    it.time = time.empty() ? NowStamp() : time;
    it.kind = kind;
    m_items.insert(m_items.begin(), it);
    Trim();
}

bool History::Remove(size_t index) {
    if (index >= m_items.size()) return false;
    m_items.erase(m_items.begin() + index);
    return true;
}

void History::Clear() {
    m_items.clear();
}

void History::Trim() {
    if ((int)m_items.size() > m_max) m_items.resize(m_max);
}
