// host.h - mpkg 壁纸宿主（窗口 + 渲染器 + 时段/天气状态控制器）
#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <utility>
#include "scene.h"
#include "render.h"

enum class MpkgKind {
    Failed = 0,
    Scene,
    Video,       // project.json type=video：单个内嵌视频
    VideoScene,  // 场景里的「视频纹理」：按时段切换内嵌视频
};

class MpkgHost {
public:
    MpkgHost();
    ~MpkgHost();

    // 只做解包 + 读 project.json/scene.json，判断类型；video 时回填内嵌视频路径
    static MpkgKind Probe(const std::wstring& mpkgPath, std::wstring* videoFile,
                          std::wstring* cacheDir, std::string* err);

    bool Open(const std::wstring& mpkgPath, HWND parent, std::string* err);
    void Close();
    bool IsOpen() const { return m_hwnd != nullptr; }
    HWND Window() const { return m_hwnd; }
    MpkgScene& Scene() { return m_scene; }

    void ResizeToParent();
    void SetVisible(bool show);

    // 时段阈值覆盖（-1 表示用 mpkg 自带）
    void SetTimeThresholds(int morning, int day, int sunset, int night);
    // 天气：手动指定状态值
    bool SetWeatherValue(const std::string& value);
    // 恢复到 mpkg 默认天气
    void UseWeatherDefault();

    void Tick();          // 每秒调用，检查时段档位并驱动过渡
    void Invalidate() { m_dirty = true; }

    bool HasWeather() const { return !m_scene.weatherProp.empty(); }
    std::string WeatherProp() const { return m_scene.weatherProp; }
    std::vector<std::pair<std::string, std::string>> WeatherOptions() const { return m_scene.weatherOptions; }
    int BandOfNow() const;
    int CurrentWeatherState() const;   // 0..4，未知 -1

private:
    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT Handle(HWND, UINT, WPARAM, LPARAM);
    void RenderNow();
    void BeginTransition(float target);
    void StepTransition();

    HWND m_hwnd = nullptr;
    MpkgScene m_scene;
    MpkgRenderer m_renderer;
    std::wstring m_cacheDir;

    float m_stage = 0.0f;
    float m_from = 0.0f;
    float m_target = 0.0f;
    bool m_animating = false;
    DWORD m_animStart = 0;
    int m_lastBand = -1;
    bool m_dirty = true;

    int m_ov[4] = {-1, -1, -1, -1};
};
