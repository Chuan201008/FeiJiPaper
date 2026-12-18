// wallpaper.cpp
#include "wallpaper.h"
#include "settings.h"

static const wchar_t* kHostClass = L"FJPHostWnd";

static LRESULT CALLBACK HostProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ERASEBKGND) {
        RECT rc;
        GetClientRect(h, &rc);
        FillRect((HDC)wp, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
        return 1;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static bool IsDesktopClass(HWND h) {
    if (!h) return false;
    wchar_t cls[64] = {};
    GetClassNameW(h, cls, 64);
    return !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Progman");
}

// 找到桌面图标层后面的 WorkerW：
// 向 Progman 发 0x052C 让系统生成 WorkerW，再枚举含 SHELLDLL_DefView 的窗口，
// 取它后面那个 WorkerW（视频放这里 => 在图标下面）
static HWND FindWallpaperWorkerW() {
    HWND progman = FindWindowW(L"Progman", nullptr);
    if (!progman) return nullptr;
    DWORD_PTR res = 0;
    SendMessageTimeoutW(progman, 0x052C, 0, 0, SMTO_NORMAL, 1000, &res);

    HWND workerw = nullptr;
    EnumWindows([](HWND h, LPARAM lp) -> BOOL {
        if (FindWindowExW(h, nullptr, L"SHELLDLL_DefView", nullptr)) {
            HWND ww = FindWindowExW(nullptr, h, L"WorkerW", nullptr);
            if (ww) {
                *(HWND*)lp = ww;
                return FALSE;
            }
        }
        return TRUE;
    }, (LPARAM)&workerw);
    if (workerw) return workerw;

    // 回退1：DefView 自己所在的 WorkerW（置底，保证图标在上）
    HWND dw = FindWindowW(L"WorkerW", nullptr);
    while (dw) {
        if (FindWindowExW(dw, nullptr, L"SHELLDLL_DefView", nullptr)) return dw;
        dw = FindWindowExW(nullptr, dw, L"WorkerW", nullptr);
    }
    return nullptr;
}

bool Wallpaper::Init(HINSTANCE inst) {
    m_inst = inst;
    WNDCLASSW wc = {};
    wc.lpfnWndProc = HostProc;
    wc.hInstance = inst;
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = kHostClass;
    RegisterClassW(&wc);
    return true;
}

bool Wallpaper::IsEmbedded() const {
    if (!m_host || !IsWindow(m_host)) return false;
    return IsDesktopClass(GetParent(m_host));
}

bool Wallpaper::EnsureEmbedded(bool allowFallback) {
    if (!m_inst) return false;

    if (m_host && IsWindow(m_host)) {
        if (IsDesktopClass(GetParent(m_host))) return true;
        DestroyWindow(m_host);   // 父窗口失效（explorer 重启）→ 重建
        m_host = nullptr;
    }

    HWND workerw = FindWallpaperWorkerW();
    if (!workerw) {
        if (!allowFallback) return false;
        workerw = FindWindowW(L"Progman", nullptr);   // 兜底：挂 Progman，图标仍在上层
        if (!workerw) return false;
    }

    m_offX = -GetSystemMetrics(SM_XVIRTUALSCREEN);
    m_offY = -GetSystemMetrics(SM_YVIRTUALSCREEN);
    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    m_host = CreateWindowExW(WS_EX_NOPARENTNOTIFY, kHostClass, L"", WS_CHILD | WS_CLIPSIBLINGS,
                             m_offX, m_offY, sw, sh, workerw, nullptr, m_inst, nullptr);
    if (!m_host) {
        DbgLog(L"EnsureEmbedded: create failed err=%lu", GetLastError());
        return false;
    }
    SetWindowPos(m_host, HWND_BOTTOM, m_offX, m_offY, sw, sh, SWP_NOACTIVATE);
    DbgLog(L"EnsureEmbedded: host=%p parent=%p", m_host, workerw);
    return true;
}

void Wallpaper::ResizeToScreen() {
    if (!m_host || !IsWindow(m_host)) return;
    m_offX = -GetSystemMetrics(SM_XVIRTUALSCREEN);
    m_offY = -GetSystemMetrics(SM_YVIRTUALSCREEN);
    SetWindowPos(m_host, HWND_BOTTOM, m_offX, m_offY,
                 GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
                 SWP_NOACTIVATE);
}

void Wallpaper::Layout(HWND video, int vw, int vh, int mode) {
    if (!m_host || !video || vw <= 0 || vh <= 0) return;
    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    if (mode == 0) {
        // 完整显示：视频窗口铺满宿主，由 EVR 自动等比缩放居中加黑边
        SetWindowPos(video, nullptr, 0, 0, sw, sh, SWP_NOACTIVATE | SWP_NOZORDER);
    } else {
        // 铺满裁剪：窗口按视频比例放大到盖满屏幕，超出部分被宿主裁剪
        double sFill = (sw / (double)vw > sh / (double)vh) ? sw / (double)vw : sh / (double)vh;
        int w = (int)(vw * sFill + 0.5);
        int h = (int)(vh * sFill + 0.5);
        int x = (sw - w) / 2;
        int y = (sh - h) / 2;
        SetWindowPos(video, nullptr, x, y, w, h, SWP_NOACTIVATE | SWP_NOZORDER);
    }
    if (getenv("FJP_TRACE")) {
        RECT hr = {}, vr = {};
        GetWindowRect(m_host, &hr);
        GetWindowRect(video, &vr);
        DbgLog(L"layout: mode=%d host=%d,%d %dx%d video=%d,%d %dx%d", mode,
               (int)hr.left, (int)hr.top, (int)(hr.right - hr.left), (int)(hr.bottom - hr.top),
               (int)vr.left, (int)vr.top, (int)(vr.right - vr.left), (int)(vr.bottom - vr.top));
    }
    InvalidateRect(m_host, nullptr, FALSE);
}

void Wallpaper::Show(bool visible) {
    if (m_host && IsWindow(m_host)) ShowWindow(m_host, visible ? SW_SHOWNOACTIVATE : SW_HIDE);
}

void Wallpaper::Destroy() {
    if (m_host) {
        if (IsWindow(m_host)) DestroyWindow(m_host);
        m_host = nullptr;
    }
}
