// monitor.h - 前台窗口监测（事件驱动 + 低频兜底定时器）
#pragma once
#include "common.h"

class Monitor {
public:
    void Start(HWND notify, int threshold, const std::vector<std::wstring>& players);
    void Stop();
    // 返回 true=应播放, false=应暂停。开销：几次 Win32 调用，进程名按 pid 缓存。
    bool Evaluate();

private:
    HWND m_notify = nullptr;
    HWINEVENTHOOK m_hooks[4] = {};
    int m_threshold = 70;
    std::vector<std::wstring> m_players;
    DWORD m_ownPid = 0;
    DWORD m_cachedPid = 0;
    std::wstring m_cachedName;
    std::wstring ProcessName(DWORD pid);
};