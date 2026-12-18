// host.cpp
#include "../common.h"
#include "host.h"
#include "cache.h"
#include "transcode.h"
#include "../settings.h"
#include <cstdio>
#include <cmath>
#include <algorithm>

static const wchar_t* kMpkgClass = L"FJPMpkgWnd";

namespace {

int StageOfBand(int band) {
    // band: 0 夜 1 晨 2 昼 3 暮
    return band == 0 ? 0 : band;
}

int BandOfMinutes(int m, int morning, int day, int sunset, int night) {
    if (m < morning) return 0;
    if (m < day) return 1;
    if (m < sunset) return 2;
    if (m < night) return 3;
    return 0;
}

// 引擎时间（小时，0..24）：默认取本地系统时间；FJP_FAKE_HOUR 环境变量可伪造（测试用）
float NowHourFloat() {
    wchar_t v[32] = {};
    DWORD n = GetEnvironmentVariableW(L"FJP_FAKE_HOUR", v, 32);
    if (n > 0 && n < 32) {
        wchar_t* end = nullptr;
        double h = wcstod(v, &end);
        if (end && end != v) return (float)h;
    }
    SYSTEMTIME st;
    GetLocalTime(&st);
    return st.wHour + st.wMinute / 60.0f + (st.wSecond + st.wMilliseconds / 1000.0f) / 3600.0f;
}

float EaseInOutQuad(float x) {
    return x < 0.5f ? 2.0f * x * x : 1.0f - powf(-2.0f * x + 2.0f, 2.0f) / 2.0f;
}

}  // namespace

MpkgHost::MpkgHost() {}
MpkgHost::~MpkgHost() { Close(); }

MpkgKind MpkgHost::Probe(const std::wstring& mpkgPath, std::wstring* videoFile,
                         std::wstring* cacheDir, std::string* err) {
    bool fromCache = false;
    std::wstring dir = EnsureMpkgCache(mpkgPath, err, &fromCache);
    if (dir.empty()) return MpkgKind::Failed;
    if (cacheDir) *cacheDir = dir;

    MpkgScene scene;
    std::string lerr;
    if (!scene.Load(dir, &lerr)) {
        if (err) *err = lerr;
        return MpkgKind::Failed;
    }
    if (scene.type == "video") {
        std::wstring rel;
        int n = MultiByteToWideChar(CP_UTF8, 0, scene.videoFile.c_str(), (int)scene.videoFile.size(), nullptr, 0);
        rel.resize((size_t)n);
        if (n) MultiByteToWideChar(CP_UTF8, 0, scene.videoFile.c_str(), (int)scene.videoFile.size(), &rel[0], n);
        for (auto& c : rel) if (c == L'/') c = L'\\';
        std::wstring full = dir + rel;
        if (!FileExists(full)) {
            if (err) *err = "mpkg 内嵌视频未解出";
            return MpkgKind::Failed;
        }
        // 4K/60fps 这类过重片源在老电脑上解码会周期性花屏：
        // 首次播放前自动转一份 ≤1080p/≤30fps 的流畅副本（同目录 xxx.play.mp4），之后直接播副本
        if (videoFile) *videoFile = EnsurePlayableVideo(full);
        return MpkgKind::Video;
    }

    // 「视频纹理」型场景：贴图本身是 H.264，缓存里会有同名 .mp4
    if (!scene.textures.empty()) {
        std::wstring first = dir;
        if (!first.empty() && first.back() != L'\\') first += L'\\';
        first += L"materials\\";
        int n = MultiByteToWideChar(CP_UTF8, 0, scene.textures[0].c_str(), (int)scene.textures[0].size(), nullptr, 0);
        std::wstring nm((size_t)n, L'\0');
        if (n) MultiByteToWideChar(CP_UTF8, 0, scene.textures[0].c_str(), (int)scene.textures[0].size(), &nm[0], n);
        if (FileExists(first + nm + L".mp4")) return MpkgKind::VideoScene;
    }
    return MpkgKind::Scene;
}

int MpkgHost::BandOfNow() const {
    SYSTEMTIME st;
    GetLocalTime(&st);
    int m = st.wHour * 60 + st.wMinute;
    int morning = m_ov[0] >= 0 ? m_ov[0] : m_scene.tsMorning;
    int day = m_ov[1] >= 0 ? m_ov[1] : m_scene.tsDaytime;
    int sunset = m_ov[2] >= 0 ? m_ov[2] : m_scene.tsSunset;
    int night = m_ov[3] >= 0 ? m_ov[3] : m_scene.tsNight;
    return BandOfMinutes(m, morning, day, sunset, night);
}

int MpkgHost::CurrentWeatherState() const {
    if (m_scene.weatherProp.empty()) return -1;
    std::string v = m_scene.GetUserProp(m_scene.weatherProp);
    if (v.empty()) return -1;
    return atoi(v.c_str());
}

bool MpkgHost::Open(const std::wstring& mpkgPath, HWND parent, std::string* err) {
    Close();

    bool fromCache = false;
    std::wstring dir = EnsureMpkgCache(mpkgPath, err, &fromCache);
    if (dir.empty()) return false;
    m_cacheDir = dir;

    std::string lerr;
    if (!m_scene.Load(dir, &lerr)) {
        if (err) *err = lerr;
        return false;
    }
    if (m_scene.type == "video") {
        if (err) *err = "这是 video 类型 mpkg，应交给视频播放器";
        return false;
    }
    m_scene.Analyze();
    if (m_scene.hasScriptTime) {
        m_scene.timeHour = NowHourFloat();
        m_scene.RecomputeVisibility();
        DbgLog(L"mpkg: script time hour=%.2f visible layers updated", m_scene.timeHour);
    }
    DbgLog(L"mpkg: %s", L"scene loaded");

    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kMpkgClass;
    RegisterClassW(&wc);

    RECT rc = {0, 0, 1920, 1080};
    if (parent) GetClientRect(parent, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w < 16) w = GetSystemMetrics(SM_CXSCREEN);
    if (h < 16) h = GetSystemMetrics(SM_CYSCREEN);

    m_hwnd = CreateWindowExW(0, kMpkgClass, L"", WS_CHILD | WS_VISIBLE,
                             0, 0, w, h, parent, nullptr, GetModuleHandleW(nullptr), this);
    if (!m_hwnd) {
        if (err) *err = "创建 mpkg 渲染窗口失败";
        return false;
    }
    DbgLog(L"mpkg: create child %dx%d parent=%p", w, h, (void*)parent);

    if (!m_renderer.Init(m_hwnd, err)) {
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
        return false;
    }
    if (!m_renderer.UploadScene(m_scene, dir, err)) {
        m_renderer.Shutdown();
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
        return false;
    }

    int band = BandOfNow();
    m_lastBand = band;
    m_stage = (float)StageOfBand(band);
    m_animating = false;
    m_dirty = true;
    SetTimer(m_hwnd, 1, 1000, nullptr);   // 时段检查
    RenderNow();
    return true;
}

void MpkgHost::Close() {
    if (m_hwnd) {
        KillTimer(m_hwnd, 1);
        KillTimer(m_hwnd, 2);
        if (IsWindow(m_hwnd)) DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }
    m_renderer.Shutdown();
    m_scene = MpkgScene();
    m_stage = 0;
    m_target = 0;
    m_animating = false;
    m_lastBand = -1;
    m_dirty = true;
    m_cacheDir.clear();
}

void MpkgHost::ResizeToParent() {
    if (!m_hwnd || !IsWindow(m_hwnd)) return;
    HWND parent = GetParent(m_hwnd);
    if (!parent) return;
    RECT rc = {};
    GetClientRect(parent, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w < 16 || h < 16) return;
    // 视频宿主窗口可能后置顶，这里保证 mpkg 渲染窗口始终在宿主之上
    SetWindowPos(m_hwnd, HWND_TOP, 0, 0, w, h, SWP_NOACTIVATE);
    m_renderer.Resize((UINT)w, (UINT)h);
    m_dirty = true;
}

void MpkgHost::SetVisible(bool show) {
    if (m_hwnd && IsWindow(m_hwnd)) ShowWindow(m_hwnd, show ? SW_SHOWNOACTIVATE : SW_HIDE);
}

void MpkgHost::SetTimeThresholds(int morning, int day, int sunset, int night) {
    m_ov[0] = morning;
    m_ov[1] = day;
    m_ov[2] = sunset;
    m_ov[3] = night;
    m_lastBand = -1;
}

bool MpkgHost::SetWeatherValue(const std::string& value) {
    if (m_scene.weatherProp.empty()) return false;
    m_scene.SetUserProp(m_scene.weatherProp, value);
    m_dirty = true;
    RenderNow();
    return true;
}

void MpkgHost::UseWeatherDefault() {
    if (m_scene.weatherProp.empty()) return;
    // mpkg 默认值在 Load 时读入，恢复它
    auto it = m_scene.props.find(m_scene.weatherProp);
    if (it == m_scene.props.end()) return;
    m_scene.RecomputeVisibility();
    m_dirty = true;
    RenderNow();
}

void MpkgHost::BeginTransition(float target) {
    if (fabsf(target - m_stage) < 0.001f) {
        m_target = target;
        return;
    }
    m_from = m_stage;
    m_target = target;
    m_animStart = GetTickCount();
    m_animating = true;
    if (m_hwnd) SetTimer(m_hwnd, 2, 40, nullptr);
}

void MpkgHost::StepTransition() {
    if (!m_animating) return;
    DWORD elapsed = GetTickCount() - m_animStart;
    float t = elapsed / 3000.0f;
    if (t >= 1.0f) {
        m_stage = m_target;
        m_animating = false;
        if (m_hwnd) KillTimer(m_hwnd, 2);
        if (m_stage >= 4.0f) m_stage = 0.0f;   // 4 与 0 视觉相同，回到基准值
    } else {
        m_stage = m_from + (m_target - m_from) * EaseInOutQuad(t);
    }
    m_dirty = true;
}

void MpkgHost::Tick() {
    if (!m_hwnd) return;
    if (m_animating) StepTransition();

    // 脚本按时段显隐（engine.timeOfDay）：每秒检查一次，可见性变了就重绘
    if (m_scene.hasScriptTime) {
        if (m_scene.SetTimeHour(NowHourFloat())) {
            DbgLog(L"mpkg: time hour=%.2f visibility changed", m_scene.timeHour);
            m_dirty = true;
        }
    }

    int band = BandOfNow();
    if (band != m_lastBand) {
        m_lastBand = band;
        float target;
        if (band == 0) {
            // 从傍晚过来先过渡到 stage 4（傍晚→夜晚），其它情况直接是夜晚 0
            target = (m_stage > 2.5f) ? 4.0f : 0.0f;
        } else {
            target = (float)band;
        }
        BeginTransition(target);
    }
    if (m_dirty) RenderNow();
}

void MpkgHost::RenderNow() {
    if (!m_hwnd || !m_renderer.Ready()) return;
    m_renderer.Render(m_scene, m_stage);
    m_dirty = false;
}

LRESULT CALLBACK MpkgHost::WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    MpkgHost* self = nullptr;
    if (msg == WM_NCCREATE) {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
        self = (MpkgHost*)cs->lpCreateParams;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)self);
    } else {
        self = (MpkgHost*)GetWindowLongPtrW(h, GWLP_USERDATA);
    }
    if (self) return self->Handle(h, msg, wp, lp);
    return DefWindowProcW(h, msg, wp, lp);
}

LRESULT MpkgHost::Handle(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(h, &ps);
            EndPaint(h, &ps);
            RenderNow();
            return 0;
        }
        case WM_SIZE:
            m_renderer.Resize((UINT)LOWORD(lp), (UINT)HIWORD(lp));
            m_dirty = true;
            RenderNow();
            return 0;
        case WM_TIMER:
            if (wp == 1) {
                Tick();
            } else if (wp == 2) {
                StepTransition();
                RenderNow();
            }
            return 0;
        case WM_DESTROY:
            return 0;
        default:
            break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
