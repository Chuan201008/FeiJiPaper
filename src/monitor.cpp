// monitor.cpp
#include "monitor.h"
#include <dwmapi.h>
#include <psapi.h>

static void CALLBACK WinEventCb(HWINEVENTHOOK, DWORD, HWND hwnd, LONG idObject,
                                LONG, DWORD, DWORD) {
    if (idObject != OBJID_WINDOW || !hwnd) return;
    // 事件只做一件事：通知主线程重新判定（不在钩子里做重活）
    HWND notify = FindWindowW(L"FJPMainWnd", nullptr);
    if (notify) PostMessageW(notify, WM_APP_FG_EVAL, 0, 0);
}

void Monitor::Start(HWND notify, int threshold, const std::vector<std::wstring>& players) {
    m_notify = notify;
    m_threshold = threshold;
    m_players = players;
    m_ownPid = GetCurrentProcessId();
    const DWORD events[] = {EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_MINIMIZESTART,
                            EVENT_SYSTEM_MINIMIZEEND, EVENT_SYSTEM_MOVESIZEEND};
    for (int i = 0; i < 4; i++) {
        m_hooks[i] = SetWinEventHook(events[i], events[i], nullptr, WinEventCb,
                                     0, 0, WINEVENT_OUTOFCONTEXT);
    }
}

void Monitor::Stop() {
    for (auto& h : m_hooks) {
        if (h) { UnhookWinEvent(h); h = nullptr; }
    }
}

std::wstring Monitor::ProcessName(DWORD pid) {
    if (pid == m_cachedPid) return m_cachedName;
    m_cachedPid = pid;
    m_cachedName.clear();
    HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (hp) {
        wchar_t buf[MAX_PATH * 2];
        DWORD len = MAX_PATH * 2;
        if (QueryFullProcessImageNameW(hp, 0, buf, &len)) {
            m_cachedName = LowerBaseName(buf);
        }
        CloseHandle(hp);
    }
    return m_cachedName;
}

static bool RectCovers(const RECT& inner, const RECT& outer) {
    return inner.left <= outer.left && inner.top <= outer.top &&
           inner.right >= outer.right && inner.bottom >= outer.bottom;
}

bool Monitor::Evaluate() {
    HWND fg = GetForegroundWindow();
    if (!fg) return true;                                   // 无前台 => 桌面

    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    if (pid == m_ownPid) return true;                       // 自己（托盘/菜单）不暂停自己

    wchar_t cls[64] = {};
    GetClassNameW(fg, cls, 64);
    // 桌面 / 任务栏
    if (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") ||
        !wcscmp(cls, L"Shell_TrayWnd") || !wcscmp(cls, L"Shell_SecondaryTrayWnd"))
        return true;

    std::wstring name = ProcessName(pid);
    // 开始菜单 / 搜索等系统壳层
    if (!wcscmp(cls, L"Windows.UI.Core.CoreWindow") &&
        (name == L"searchapp.exe" || name == L"startmenuexperiencehost.exe" ||
         name == L"shellexperiencehost.exe" || name == L"searchhost.exe" ||
         name == L"textinputhost.exe"))
        return true;

    // 播放器白名单：无论窗口大小一律暂停
    for (const auto& p : m_players)
        if (name == p) return false;

    // 最大化
    if (IsZoomed(fg)) return false;

    // 真全屏：窗口盖住其所在显示器整个屏幕（含任务栏区域）
    RECT wr = {};
    if (FAILED(DwmGetWindowAttribute(fg, DWMWA_EXTENDED_FRAME_BOUNDS, &wr, sizeof(wr))))
        GetWindowRect(fg, &wr);
    HMONITOR mon = MonitorFromWindow(fg, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = {sizeof(mi)};
    if (GetMonitorInfoW(mon, &mi) && RectCovers(wr, mi.rcMonitor))
        return false;

    // 小窗判定：与主屏工作区的相交可见面积 < 阈值% => 继续播放
    RECT wa = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    LONG iw = (wr.right < wa.right ? wr.right : wa.right) - (wr.left > wa.left ? wr.left : wa.left);
    LONG ih = (wr.bottom < wa.bottom ? wr.bottom : wa.bottom) - (wr.top > wa.top ? wr.top : wa.top);
    double inter = (iw > 0 && ih > 0) ? (double)iw * ih : 0.0;
    double area = (double)(wa.right - wa.left) * (wa.bottom - wa.top);
    if (area > 0 && inter / area * 100.0 < m_threshold) return true;
    return false;
}