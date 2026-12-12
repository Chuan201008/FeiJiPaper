// wallpaper.h - 桌面壁纸层宿主窗口（WorkerW 方式）
#pragma once
#include "common.h"

class Wallpaper {
public:
    bool Init(HINSTANCE inst);          // 只注册窗口类，不建窗口（等桌面就绪再建）
    // 尝试找到桌面层并建立/校验宿主窗口。
    // allowFallback=false 只在真正的 WorkerW 上嵌入（开机等待阶段用）；
    // true 时允许退化到 Progman（等待超时兜底，保证还能看到视频）。
    bool EnsureEmbedded(bool allowFallback);
    bool IsEmbedded() const;            // 宿主存在且父窗口仍是桌面层
    void ResizeToScreen();
    // 按模式摆放视频子窗口：0=完整显示(等比缩放居中黑边) 1=铺满裁剪(等比放大裁边)
    void Layout(HWND video, int vw, int vh, int mode);
    void Show(bool visible);
    HWND Host() const { return m_host; }
    void Destroy();

private:
    HINSTANCE m_inst = nullptr;
    HWND m_host = nullptr;
    int m_offX = 0, m_offY = 0;  // 主屏相对虚拟屏原点的偏移
};
