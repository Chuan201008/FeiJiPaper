// vscene.cpp
#include "vscene.h"
#include "../common.h"
#include "../settings.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <algorithm>

static const wchar_t* kHostClass = L"FJPVsHostWnd";
static const wchar_t* kFadeClass = L"FJPVsFadeWnd";

namespace {

bool ReadTextFile(const std::wstring& path, std::string& out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(f, &sz) || sz.QuadPart <= 0 || sz.QuadPart > 32 * 1024 * 1024) {
        CloseHandle(f);
        return false;
    }
    out.resize((size_t)sz.QuadPart);
    DWORD got = 0;
    bool ok = ReadFile(f, &out[0], (DWORD)out.size(), &got, nullptr) && got == out.size();
    CloseHandle(f);
    return ok;
}

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    if (n) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

// 抓取 scene.json 里第一处 "textures" 数组：null 位置保留为空串，保证下标对齐
std::vector<std::string> ParseTextureArray(const std::string& js) {
    std::vector<std::string> out;
    size_t k = js.find("\"textures\"");
    if (k == std::string::npos) return out;
    size_t lb = js.find('[', k);
    size_t rb = lb == std::string::npos ? std::string::npos : js.find(']', lb);
    if (lb == std::string::npos || rb == std::string::npos) return out;
    size_t i = lb + 1;
    while (i < rb) {
        while (i < rb && (js[i] == ' ' || js[i] == '\t' || js[i] == '\r' || js[i] == '\n' || js[i] == ',')) i++;
        if (i >= rb) break;
        if (js[i] == '"') {
            size_t q2 = js.find('"', i + 1);
            if (q2 == std::string::npos || q2 > rb) break;
            out.push_back(js.substr(i + 1, q2 - i - 1));
            i = q2 + 1;
        } else if (js.compare(i, 4, "null") == 0) {
            out.push_back(std::string());
            i += 4;
        } else {
            i++;
        }
    }
    return out;
}

// 列出目录下的 *.mp4（不含扩展名）
std::vector<std::string> ListMp4Stems(const std::wstring& dir) {
    std::vector<std::string> names;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"*.mp4").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return names;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring n = fd.cFileName;
        if (n.size() > 4) n.resize(n.size() - 4);
        int len = WideCharToMultiByte(CP_UTF8, 0, n.c_str(), (int)n.size(), nullptr, 0, nullptr, nullptr);
        std::string s((size_t)len, '\0');
        if (len) WideCharToMultiByte(CP_UTF8, 0, n.c_str(), (int)n.size(), &s[0], len, nullptr, nullptr);
        names.push_back(s);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return names;
}

// 抓取脚本里的常量声明（只认 "TOKEN = 数字"，跳过脚本里对常量的引用）
void ParseHourWindows(const std::string& js, std::vector<std::pair<double, double>>* wins) {
    std::vector<double> starts, ends;
    const char* ks = "START_HOUR";
    const char* ke = "END_HOUR";

    auto collect = [&](const char* token, std::vector<double>* out) {
        size_t len = strlen(token);
        size_t p = js.find(token);
        while (p != std::string::npos) {
            size_t q = p + len;
            while (q < js.size() && (js[q] == ' ' || js[q] == '\t')) q++;
            if (q < js.size() && js[q] == '=') out->push_back(atof(js.c_str() + q + 1));
            p = js.find(token, p + 1);
        }
    };
    collect(ks, &starts);
    collect(ke, &ends);

    size_t n = std::min(starts.size(), ends.size());
    for (size_t i = 0; i < n; i++) wins->push_back(std::make_pair(starts[i], ends[i]));
}

}  // namespace

MpkgVideoScene::~MpkgVideoScene() { Close(); }

bool MpkgVideoScene::ParseBands(const std::wstring& dir, std::string* err) {
    std::string js;
    if (!ReadTextFile(dir + L"scene.json", js)) {
        if (err) *err = "读取 scene.json 失败";
        return false;
    }
    std::vector<std::string> names = ParseTextureArray(js);
    if (names.empty()) {
        if (err) *err = "scene.json 里没有找到贴图列表";
        return false;
    }
    std::vector<std::pair<double, double>> wins;
    ParseHourWindows(js, &wins);

    std::wstring matDir = dir + L"materials\\";
    auto fileOf = [&](const std::string& n) { return matDir + Utf8ToWide(n) + L".mp4"; };

    // 覆盖层：textures[1..] 与脚本里的时段窗口按顺序对应
    std::vector<Band> overlays;
    size_t wi = 0;
    for (size_t i = 1; i < names.size() && wi < wins.size(); i++) {
        if (names[i].empty()) continue;
        Band b;
        b.name = names[i];
        b.startH = wins[wi].first;
        b.endH = wins[wi].second;
        b.file = fileOf(b.name);
        wi++;
        if (!FileExists(b.file)) continue;
        overlays.push_back(b);
    }

    // 基础层（其余时段）：优先用 textures[0]，否则取目录里没被覆盖的那段
    std::string baseName = names[0];
    if (baseName.empty() || !FileExists(fileOf(baseName))) {
        std::vector<std::string> all = ListMp4Stems(matDir);
        for (const auto& n : all) {
            bool used = false;
            for (const auto& b : overlays) if (b.name == n) { used = true; break; }
            if (!used) { baseName = n; break; }
        }
    }
    if (baseName.empty() || !FileExists(fileOf(baseName))) {
        if (err) *err = "内嵌视频没有解出来";
        return false;
    }
    Band base;
    base.name = baseName;
    base.startH = -1;
    base.endH = 24;
    base.file = fileOf(baseName);
    m_bands.push_back(base);
    for (const auto& b : overlays) m_bands.push_back(b);

    DbgLog(L"vscene: bands=%d", (int)m_bands.size());
    return true;
}

bool MpkgVideoScene::Open(const std::wstring& cacheDir, HWND parent, std::string* err) {
    Close();
    std::wstring dir = cacheDir;
    if (!dir.empty() && dir.back() != L'\\') dir += L'\\';
    m_parent = parent;
    if (!ParseBands(dir, err)) return false;

    HINSTANCE inst = GetModuleHandleW(nullptr);
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = kHostClass;
    RegisterClassW(&wc);
    WNDCLASSW wf = {};
    wf.lpfnWndProc = DefWindowProcW;
    wf.hInstance = inst;
    wf.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wf.lpszClassName = kFadeClass;
    RegisterClassW(&wf);

    RECT rc = {0, 0, 1920, 1080};
    if (parent) GetClientRect(parent, &rc);
    int w = std::max<int>(16, rc.right - rc.left);
    int h = std::max<int>(16, rc.bottom - rc.top);

    m_host = CreateWindowExW(0, kHostClass, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
                             0, 0, w, h, parent, nullptr, inst, this);
    if (!m_host) {
        if (err) *err = "创建视频场景窗口失败";
        return false;
    }
    m_fade = CreateWindowExW(WS_EX_LAYERED, kFadeClass, L"", WS_CHILD | WS_VISIBLE,
                             0, 0, w, h, m_host, nullptr, inst, nullptr);
    if (m_fade) {
        SetLayeredWindowAttributes(m_fade, 0, 0, LWA_ALPHA);
        SetWindowPos(m_fade, HWND_TOP, 0, 0, w, h, SWP_NOACTIVATE);
    }

    int idx = PickBand();
    m_cur = idx;
    m_state = 3;      // 等第一段视频就绪
    m_alpha = 0;
    ApplyAlpha(0);
    HRESULT hr = m_player.Open(m_bands[idx].file.c_str(), m_host, m_host);
    if (FAILED(hr)) {
        if (err) *err = "视频解码器无法打开内嵌视频";
        return false;
    }
    m_ready = true;
    DbgLog(L"vscene: open band=%d file=%s", idx, m_bands[idx].file.c_str());
    return true;
}

void MpkgVideoScene::Close() {
    m_player.Close();
    if (m_fade && IsWindow(m_fade)) DestroyWindow(m_fade);
    m_fade = nullptr;
    if (m_host && IsWindow(m_host)) DestroyWindow(m_host);
    m_host = nullptr;
    m_bands.clear();
    m_cur = -1;
    m_pending = -1;
    m_state = 0;
    m_alpha = 0;
    m_ready = false;
    m_parent = nullptr;
}

void MpkgVideoScene::SetVisible(bool show) {
    m_visible = show;
    if (m_host && IsWindow(m_host)) ShowWindow(m_host, show ? SW_SHOWNOACTIVATE : SW_HIDE);
}

void MpkgVideoScene::ResizeToParent() {
    if (!m_host || !IsWindow(m_host) || !m_parent) return;
    RECT rc = {};
    GetClientRect(m_parent, &rc);
    int w = std::max<int>(16, rc.right - rc.left);
    int h = std::max<int>(16, rc.bottom - rc.top);
    SetWindowPos(m_host, HWND_TOP, 0, 0, w, h, SWP_NOACTIVATE);
    if (m_fade && IsWindow(m_fade)) SetWindowPos(m_fade, HWND_TOP, 0, 0, w, h, SWP_NOACTIVATE);
    LayoutVideo();
}

void MpkgVideoScene::Pause(bool on) {
    m_paused = on;
    if (on) m_player.Pause();
    else m_player.Resume();
}

int MpkgVideoScene::PickBand() const {
    SYSTEMTIME st;
    GetLocalTime(&st);
    double h = st.wHour + st.wMinute / 60.0;
    if (const char* fh = getenv("FJP_FAKE_HOUR")) h = atof(fh);
    for (size_t i = 1; i < m_bands.size(); i++) {
        if (h >= m_bands[i].startH && h < m_bands[i].endH) return (int)i;
    }
    return 0;   // 兜底：基础（夜晚）视频
}

void MpkgVideoScene::ApplyAlpha(int a) {
    m_alpha = a;
    if (m_fade && IsWindow(m_fade)) {
        SetLayeredWindowAttributes(m_fade, 0, (BYTE)a, LWA_ALPHA);
        ShowWindow(m_fade, a > 0 ? SW_SHOWNA : SW_HIDE);
        if (a > 0) SetWindowPos(m_fade, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

void MpkgVideoScene::StartSwitch(int idx) {
    m_pending = idx;
    m_state = 1;
    DbgLog(L"vscene: switch %d -> %d", m_cur, idx);
}

void MpkgVideoScene::SetScaleMode(int mode) {
    m_scaleMode = mode;
    LayoutVideo();
}

// 按视频真实比例摆放播放器窗口：0=铺满宿主(黑边) 1=按比例放大到盖满再裁剪
void MpkgVideoScene::LayoutVideo() {
    HWND v = m_player.VideoHwnd();
    if (!v || !IsWindow(v) || !m_host || !IsWindow(m_host)) return;
    RECT rc = {};
    GetClientRect(m_host, &rc);
    int sw = rc.right - rc.left;
    int sh = rc.bottom - rc.top;
    if (sw < 16 || sh < 16) return;
    SIZE s = m_player.DisplaySize();
    DbgLog(L"vscene: layout mode=%d host=%dx%d video=%dx%d", m_scaleMode, sw, sh, (int)s.cx, (int)s.cy);
    if (s.cx <= 0 || s.cy <= 0) return;
    if (m_scaleMode == 0) {
        SetWindowPos(v, nullptr, 0, 0, sw, sh, SWP_NOACTIVATE | SWP_NOZORDER);
        m_player.UpdateVideo();
    } else {
        double fill = (sw / (double)s.cx > sh / (double)s.cy) ? sw / (double)s.cx : sh / (double)s.cy;
        int w = (int)(s.cx * fill + 0.5);
        int h = (int)(s.cy * fill + 0.5);
        int x = (sw - w) / 2;
        int y = (sh - h) / 2;
        SetWindowPos(v, nullptr, x, y, w, h, SWP_NOACTIVATE | SWP_NOZORDER);
        m_player.UpdateVideo();
        RECT wr = {};
        GetWindowRect(v, &wr);
        DbgLog(L"vscene: fill -> %d,%d %dx%d (asked hwnd=%p)", (int)wr.left, (int)wr.top,
               (int)(wr.right - wr.left), (int)(wr.bottom - wr.top), (void*)v);
    }
}

void MpkgVideoScene::Tick() {
    if (!m_ready || !m_host) return;
    // 调试用：FJP_VS_DEMO=1 时每 8 秒强制切一段，便于验证淡入淡出
    if (getenv("FJP_VS_DEMO")) {
        if (++m_demoTick >= 80 && m_state == 0 && m_bands.size() > 1) {
            m_demoTick = 0;
            StartSwitch((m_cur + 1) % (int)m_bands.size());
        }
    }
    if (m_state == 0) {
        int idx = PickBand();
        if (idx != m_cur) StartSwitch(idx);
        return;
    }
    if (m_state == 1) {                    // 淡出
        ApplyAlpha(std::min(255, m_alpha + 64));
        if (m_alpha >= 255) {
            if (m_pending >= 0) {
                m_player.Close();
                m_cur = m_pending;
                m_pending = -1;
                m_player.Open(m_bands[m_cur].file.c_str(), m_host, m_host);
            }
            m_state = 3;
            m_waitStart = GetTickCount();
        }
        return;
    }
    if (m_state == 3) {                    // 等新视频就绪（最多 6 秒）
        if (GetTickCount() - m_waitStart > 6000) m_state = 2;
        return;
    }
    if (m_state == 2) {                    // 淡入
        ApplyAlpha(std::max(0, m_alpha - 64));
        if (m_alpha <= 0) m_state = 0;
    }
}

LRESULT CALLBACK MpkgVideoScene::WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    MpkgVideoScene* self = nullptr;
    if (msg == WM_NCCREATE) {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
        self = (MpkgVideoScene*)cs->lpCreateParams;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)self);
    } else {
        self = (MpkgVideoScene*)GetWindowLongPtrW(h, GWLP_USERDATA);
    }
    if (self) return self->Handle(h, msg, wp, lp);
    return DefWindowProcW(h, msg, wp, lp);
}

LRESULT MpkgVideoScene::Handle(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_APP_VIDEOSIZE:
            if (m_state == 3) m_state = 2;     // 新视频就绪，开始淡入
            ResizeToParent();
            LayoutVideo();
            return 0;
        case WM_APP_MF_ERROR:
            DbgLog(L"vscene: mf error");
            if (m_state == 3) m_state = 2;
            return 0;
        default:
            break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
