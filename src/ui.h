// ui.h - 主界面（Win32 原生控件，无皮肤无动画，空闲 0 CPU）
#pragma once
#include "common.h"
#include "history.h"

struct UiCallbacks {
    void (*pickVideo)();
    void (*pickMpkg)();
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

    // ---- mpkg ----
    bool (*mpkgActive)();                // 当前壁纸是否 mpkg
    bool (*mpkgHasWeather)();            // 当前 mpkg 是否支持天气切换
    int (*mpkgWeatherMode)();            // 0 不干预 / 1 手动 / 2 随系统
    std::wstring (*mpkgWeatherValue)();  // 当前天气状态值
    std::wstring (*city)();
    bool (*ipAuto)();
    void (*setWeatherMode)(int mode);
    void (*setWeatherValue)(const std::wstring& value);
    void (*setCity)(const std::wstring& city, bool ipAuto);
    void (*setTimeThresholds)(bool useDefault, int morning, int day, int sunset, int night);
    void (*timeInfo)(bool* useDefault, int* morning, int* day, int* sunset, int* night);
    int (*weatherOptionCount)();
    bool (*weatherOption)(int index, std::wstring* value, std::wstring* label);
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
    void ApplyWeatherMode();
    void ApplyWeatherState();
    void ApplyCity();
    void ApplyTimeEdits(bool useDefault);

    HINSTANCE m_inst = nullptr;
    HWND m_hwnd = nullptr;
    HWND m_btnPick = nullptr, m_btnToggle = nullptr, m_chkAuto = nullptr;
    HWND m_btnExit = nullptr, m_btnClear = nullptr, m_list = nullptr;
    HWND m_btnMpkg = nullptr;
    HWND m_lblWeather = nullptr, m_cbWMode = nullptr, m_cbWState = nullptr;
    HWND m_lblCity = nullptr, m_editCity = nullptr, m_chkIp = nullptr;
    HWND m_lblTime = nullptr, m_chkTsDef = nullptr;
    HWND m_lblT[4] = {};
    HWND m_editT[4] = {};
    HFONT m_font = nullptr;
    History* m_hist = nullptr;
    UiCallbacks m_cb = {};
    bool m_filling = false;
    bool m_syncing = false;
};
