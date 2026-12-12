// ui.h - 主界面（Win32 原生控件，无皮肤无动画，空闲 0 CPU）
#pragma once
#include "common.h"
#include "history.h"

struct UiCallbacks {
    void (*pickVideo)();
    void (*togglePause)();
    void (*setAutostart)(bool on);
    void (*openHistory)(size_t index);
    void (*deleteHistory)(size_t index);
    void (*clearHistory)();
    void (*exitApp)();
    bool (*isPaused)();
    bool (*isAutostart)();
    std::wstring (*currentVideo)();
    void (*saveRect)(int x, int y, int w, int h);
};

class Ui {
public:
    bool Init(HINSTANCE inst, const UiCallbacks& cb, History* hist);
    void Show(int x, int y, int w, int h);
    void Hide();
    bool IsVisible() const;
    void Refresh();        // 重填列表 + 同步按钮/勾选状态
    void Shutdown();       // 真退出时销毁窗口

private:
    static LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT Handle(HWND h, UINT msg, WPARAM wp, LPARAM lp);
    void LayoutChildren(int cw, int ch);
    void FillList();
    void SyncState();

    HINSTANCE m_inst = nullptr;
    HWND m_hwnd = nullptr;
    HWND m_btnPick = nullptr, m_btnToggle = nullptr, m_chkAuto = nullptr;
    HWND m_btnExit = nullptr, m_btnClear = nullptr, m_list = nullptr;
    HFONT m_font = nullptr;
    History* m_hist = nullptr;
    UiCallbacks m_cb = {};
    bool m_filling = false;
};
