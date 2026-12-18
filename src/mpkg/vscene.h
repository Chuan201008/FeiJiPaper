// vscene.h - 「视频纹理」型 mpkg：包内是 4 段同时段视频，按时间交叉播放
#pragma once
#include <string>
#include <vector>
#include <windows.h>
#include "../player.h"

class MpkgVideoScene {
public:
    ~MpkgVideoScene();

    // cacheDir 为解包目录；parent 为壁纸宿主窗口
    bool Open(const std::wstring& cacheDir, HWND parent, std::string* err);
    void Close();
    void SetVisible(bool show);
    void ResizeToParent();
    bool Ready() const { return m_ready; }
    void Pause(bool on);
    // 0=完整显示(留黑边) 1=铺满裁剪（壁纸默认）
    void SetScaleMode(int mode);
    void LayoutVideo();
    // 200ms 定时调用：负责时段判断与淡入淡出
    void Tick();

private:
    struct Band {
        std::string name;
        double startH = -1;   // <0 表示兜底
        double endH = 24;
        std::wstring file;
    };

    bool ParseBands(const std::wstring& dir, std::string* err);
    int PickBand() const;
    void StartSwitch(int idx);
    void ApplyAlpha(int a);

    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT Handle(HWND, UINT, WPARAM, LPARAM);

    std::vector<Band> m_bands;
    int m_cur = -1;
    int m_pending = -1;
    int m_state = 0;       // 0 静止 1 淡出 2 淡入 3 等就绪
    int m_alpha = 0;
    int m_scaleMode = 1;
    DWORD m_waitStart = 0;
    bool m_ready = false;
    bool m_visible = true;
    bool m_paused = false;
    int m_demoTick = 0;

    HWND m_host = nullptr;   // 承接视频的子窗口
    HWND m_fade = nullptr;   // 黑色遮罩（分层窗口）
    HWND m_parent = nullptr;
    Player m_player;
};
