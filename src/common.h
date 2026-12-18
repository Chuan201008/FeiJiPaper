// common.h - 公共定义：应用消息、小工具
#pragma once
#define WINVER 0x0A00
#define _WIN32_WINNT 0x0A00
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <string>
#include <vector>

// 应用自定义消息（主窗口接收）
#define WM_APP_TRAY      (WM_APP + 1)  // 托盘回调
#define WM_APP_MF_ERROR  (WM_APP + 2)  // lParam = 解码 HRESULT
#define WM_APP_FG_EVAL   (WM_APP + 3)  // 前台事件触发重新判定
#define WM_APP_OPENFILE  (WM_APP + 4)  // lParam = wchar_t* 路径（接收方 delete[]）
#define WM_APP_REEMBED   (WM_APP + 5)  // explorer 重启后重新嵌入
#define WM_APP_SHOWUI    (WM_APP + 6)  // 打开主界面（无参数，可跨进程 PostMessage）
#define WM_APP_VIDEOSIZE (WM_APP + 7)  // 视频尺寸就绪，重新布局
#define WM_APP_WEATHER   (WM_APP + 8)  // lParam = WeatherResult*（接收方 delete）
#define WM_APP_MPKGREADY (WM_APP + 9)  // mpkg 解包/解析完成

template <class T> void SafeRelease(T*& p) { if (p) { p->Release(); p = nullptr; } }

inline bool FileExists(const std::wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

inline std::wstring ExePath() {
    wchar_t buf[MAX_PATH * 2];
    GetModuleFileNameW(nullptr, buf, MAX_PATH * 2);
    return buf;
}

inline std::wstring ExeDir() {
    std::wstring p = ExePath();
    size_t s = p.find_last_of(L'\\');
    return s == std::wstring::npos ? L"." : p.substr(0, s);
}

inline std::wstring LowerBaseName(const std::wstring& path) {
    size_t s = path.find_last_of(L"\\/");
    std::wstring n = (s == std::wstring::npos) ? path : path.substr(s + 1);
    for (auto& c : n) c = (wchar_t)towlower(c);
    return n;
}