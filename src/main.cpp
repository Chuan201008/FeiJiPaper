// main.cpp - 入口 / 单实例 / 托盘 / 状态机 / 桌面就绪等待 / 主界面联动
#include "common.h"
#include "settings.h"
#include "player.h"
#include "wallpaper.h"
#include "monitor.h"
#include "shellreg.h"
#include "history.h"
#include "ui.h"
#include <shellapi.h>
#include <commdlg.h>
#include <mfapi.h>
#include <cstdio>

#define ID_TOGGLE     101
#define ID_OPEN       102
#define ID_FIT        103
#define ID_FILL       104
#define ID_AUTOSTART  105
#define ID_REGMENU    106
#define ID_UNREGMENU  107
#define ID_EXIT       108
#define ID_UI         109

#define TIMER_POLL    1
#define TIMER_WATCH   2
#define TIMER_EMBED   3

static Settings   g_set;
static Player     g_player;
static Wallpaper  g_wall;
static Monitor    g_mon;
static History    g_hist;
static Ui         g_ui;
static HWND       g_main = nullptr;
static HINSTANCE  g_inst = nullptr;
static UINT       g_taskbarMsg = 0;
static bool       g_manualPause = false;  // 手动暂停（托盘/界面）
static bool       g_autoPause = false;    // 前台规则自动暂停
static NOTIFYICONDATAW g_nid = {};

// 桌面层（WorkerW）就绪状态与待恢复的壁纸
static bool         g_desktopReady = false;
static std::wstring g_pendingVideo;
static bool         g_pendingQuiet = false;
static int          g_waitPhase = 0;    // 0=未等待 1=200ms/次 2=5s/次
static int          g_waitTries = 0;
static int          g_pollTick = 0;

// ---------------------------------------------------------------- 基础状态

static void ApplyState() {
    if (!g_player.IsOpen()) return;
    if (g_manualPause || g_autoPause) g_player.Pause();
    else g_player.Resume();
}

static void EvalForeground() {
    if (!g_player.IsOpen()) return;
    bool na = !g_mon.Evaluate();
    if (na != g_autoPause) {
        DbgLog(L"AutoPause -> %d", na ? 1 : 0);
        g_autoPause = na;
        ApplyState();
    }
}

static void Relayout() {
    if (g_player.IsOpen() && g_wall.Host()) {
        SIZE s = g_player.DisplaySize();
        g_wall.Layout(g_player.VideoHwnd(), s.cx, s.cy, g_set.scaleMode);
    }
}

static void RefreshUi() {
    if (g_ui.IsVisible()) g_ui.Refresh();
}

static void Balloon(const wchar_t* title, const wchar_t* text) {
    if (!g_nid.hWnd) return;
    NOTIFYICONDATAW n = g_nid;
    n.uFlags = NIF_INFO;
    n.dwInfoFlags = NIIF_INFO;
    lstrcpynW(n.szInfoTitle, title, 64);
    lstrcpynW(n.szInfo, text, 256);
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

static void NotifyUser(const std::wstring& text, bool quiet) {
    if (quiet) {
        Balloon(L"低耗印画", text.c_str());
    } else {
        HWND owner = g_ui.IsVisible() ? GetForegroundWindow() : g_main;
        MessageBoxW(owner, text.c_str(), L"低耗印画", MB_OK | MB_ICONWARNING);
    }
}

// ---------------------------------------------------------------- 桌面层等待

static void OnDesktopReady();

static void StartDesktopWait() {
    if (!g_main) return;
    g_desktopReady = false;
    g_waitPhase = 1;
    g_waitTries = 0;
    KillTimer(g_main, TIMER_EMBED);
    SetTimer(g_main, TIMER_EMBED, 200, nullptr);   // 200ms 轮询，开销可忽略
}

static void DesktopWaitTick(HWND h) {
    if (g_wall.EnsureEmbedded(false)) {
        KillTimer(h, TIMER_EMBED);
        g_waitPhase = 0;
        DbgLog(L"DesktopReady after %d tries", g_waitTries);
        OnDesktopReady();
        return;
    }
    g_waitTries++;
    if (g_waitPhase == 1 && g_waitTries >= 150) {       // 30 秒仍未就绪 → 降频
        g_waitPhase = 2;
        g_waitTries = 0;
        KillTimer(h, TIMER_EMBED);
        SetTimer(h, TIMER_EMBED, 5000, nullptr);        // 5 秒/次，最多 6 次
        DbgLog(L"DesktopWait: slow retry");
    } else if (g_waitPhase == 2 && g_waitTries >= 6) {  // 再 30 秒 → 放弃，不空转
        KillTimer(h, TIMER_EMBED);
        g_waitPhase = 0;
        DbgLog(L"DesktopWait: give up");
        if (g_wall.EnsureEmbedded(true)) {
            OnDesktopReady();
        } else {
            Balloon(L"低耗印画", L"桌面尚未就绪，壁纸暂未嵌入。可在托盘菜单重新选择视频。");
        }
    }
}

static void OnDesktopReady() {
    g_desktopReady = true;
    if (!g_pendingVideo.empty()) {
        std::wstring p = g_pendingVideo;
        bool q = g_pendingQuiet;
        g_pendingVideo.clear();
        g_pendingQuiet = false;
        // 用 zero-delay 定时器把开播放到消息循环里，避免在 WM_TIMER 中重入
        wchar_t* s = new wchar_t[p.size() + 1];
        wcscpy(s, p.c_str());
        PostMessageW(g_main, WM_APP_OPENFILE, q ? 1 : 0, (LPARAM)s);
    }
}

// explorer 重启 / 宿主失效：销毁重建，稍后自动恢复上次壁纸
static void RebuildEmbedding() {
    KillTimer(g_main, TIMER_WATCH);
    g_player.Close();
    g_wall.Destroy();
    g_desktopReady = false;
    if (!g_set.lastVideo.empty()) {
        g_pendingVideo = g_set.lastVideo;
        g_pendingQuiet = true;
    }
    DbgLog(L"RebuildEmbedding");
    StartDesktopWait();
}

// ---------------------------------------------------------------- 播放

static void OpenVideo(const std::wstring& path, bool quiet) {
    if (!g_desktopReady || !g_wall.Host()) {     // 桌面还没就绪，排队
        g_pendingVideo = path;
        g_pendingQuiet = quiet;
        return;
    }
    if (!FileExists(path)) {
        NotifyUser(L"视频文件不存在或已被移动，无法设为壁纸。", quiet);
        if (quiet) {                              // 开机恢复时清掉失效记录，避免每次开机都试
            g_set.lastVideo.clear();
            SaveSettings(g_set);
        }
        RefreshUi();
        return;
    }

    HRESULT hr = g_player.Open(path.c_str(), g_wall.Host(), g_main);
    DbgLog(L"OpenVideo: hr=0x%08X path=%s", (unsigned)hr, path.c_str());
    if (SUCCEEDED(hr)) {
        g_wall.Show(true);
        Relayout();
        g_set.lastVideo = path;
        g_set.paused = g_manualPause;
        SaveSettings(g_set);                      // 每次成功设置都落盘
        g_hist.Touch(path);
        g_hist.Save();
        KillTimer(g_main, TIMER_WATCH);
        SetTimer(g_main, TIMER_WATCH, 5000, nullptr);   // 解码就绪看门狗
        g_autoPause = !g_mon.Evaluate();
        ApplyState();
        RefreshUi();
    } else {
        if (!g_player.IsOpen()) g_wall.Show(false);     // 回退静态壁纸
        wchar_t msg[512];
        if (hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND))
            wcscpy(msg, L"文件不存在，无法设为壁纸。");
        else
            swprintf(msg, 512,
                     L"无法播放该视频（系统缺少对应解码器或文件损坏，代码 0x%08X）。\n"
                     L"建议转换为 H.264 编码的 MP4 后重试。", (unsigned)hr);
        NotifyUser(msg, quiet);
        RefreshUi();
    }
}

static void RequestVideo(const std::wstring& path) {
    if (g_desktopReady && g_wall.Host()) OpenVideo(path, false);
    else {
        g_pendingVideo = path;
        g_pendingQuiet = false;
    }
}

static void PickVideo() {
    wchar_t file[4096] = {};
    wchar_t filter[] = L"视频文件\0*.mp4;*.mkv;*.avi;*.mov;*.wmv;*.flv;*.webm;*.m4v;*.mpg;*.mpeg\0"
                       L"所有文件\0*.*\0";
    OPENFILENAMEW ofn = {sizeof(ofn)};
    ofn.hwndOwner = g_ui.IsVisible() ? GetForegroundWindow() : g_main;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = file;
    ofn.nMaxFile = 4096;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    ofn.lpstrTitle = L"选择视频作为桌面壁纸";
    if (GetOpenFileNameW(&ofn)) RequestVideo(file);
}

// ---------------------------------------------------------------- 状态操作

static void TogglePause() {
    g_manualPause = !g_manualPause;
    ApplyState();
    g_set.paused = g_manualPause;
    SaveSettings(g_set);
    RefreshUi();
}

static void SetAutoRecover(bool on) {
    g_set.autostart = on;
    SetAutostart(on, ExePath());
    SaveSettings(g_set);
    RefreshUi();
}

static void ShowUi() {
    g_ui.Show(g_set.uiX, g_set.uiY, g_set.uiW, g_set.uiH);
}

static void QuitApp() {
    g_set.paused = g_manualPause;
    SaveSettings(g_set);
    g_hist.Save();
    if (g_main) DestroyWindow(g_main);
}

// ---- 界面回调 ----
static void UiOpenHistory(size_t idx) {
    if (idx >= g_hist.Items().size()) return;
    const std::wstring path = g_hist.Items()[idx].path;
    if (!FileExists(path)) {
        MessageBoxW(g_ui.IsVisible() ? GetForegroundWindow() : g_main,
                    L"这个视频文件不存在或已被移动，无法设为壁纸。\n"
                    L"记录已标记为「文件不存在」，可以右键删除它。",
                    L"低耗印画", MB_OK | MB_ICONINFORMATION);
        return;
    }
    RequestVideo(path);
}

static void UiDeleteHistory(size_t idx) {
    if (g_hist.Remove(idx)) {
        g_hist.Save();
        g_ui.Refresh();
    }
}

static void UiClearHistory() {
    if (g_hist.Items().empty()) return;
    if (MessageBoxW(GetForegroundWindow(), L"清空“用过的壁纸”记录？\n"
                    L"只清除记录，不会删除任何视频文件，也不影响当前壁纸。",
                    L"低耗印画", MB_YESNO | MB_ICONQUESTION) == IDYES) {
        g_hist.Clear();
        g_hist.Save();
        g_ui.Refresh();
    }
}

static void UiSaveRect(int x, int y, int w, int h) {
    g_set.uiX = x;
    g_set.uiY = y;
    g_set.uiW = w;
    g_set.uiH = h;
    SaveUiRect(x, y, w, h);
}

// ---------------------------------------------------------------- 托盘

static void AddTray() {
    g_nid = {};
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = g_main;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_APP_TRAY;
    // 托盘用小尺寸位图，避免 32px 缩放糊掉
    g_nid.hIcon = (HICON)LoadImageW(g_inst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                    GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    if (!g_nid.hIcon) g_nid.hIcon = LoadIconW(g_inst, MAKEINTRESOURCEW(1));
    if (!g_nid.hIcon) g_nid.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    lstrcpynW(g_nid.szTip, L"低耗印画（左键暂停/继续，右键菜单）", 128);
    Shell_NotifyIconW(NIM_ADD, &g_nid);
}

static void ShowTrayMenu() {
    POINT pt;
    GetCursorPos(&pt);
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, ID_TOGGLE, g_manualPause ? L"继续播放" : L"暂停播放");
    AppendMenuW(m, MF_STRING, ID_UI, L"打开主界面");
    AppendMenuW(m, MF_STRING, ID_OPEN, L"更换壁纸…");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | (g_set.scaleMode == 0 ? MF_CHECKED : 0), ID_FIT, L"完整显示（黑边）");
    AppendMenuW(m, MF_STRING | (g_set.scaleMode == 1 ? MF_CHECKED : 0), ID_FILL, L"铺满裁剪");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | (g_set.autostart ? MF_CHECKED : 0), ID_AUTOSTART,
                L"开机自动恢复上次壁纸");
    AppendMenuW(m, MF_STRING, ID_REGMENU, L"注册右键菜单");
    AppendMenuW(m, MF_STRING, ID_UNREGMENU, L"移除右键菜单");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, ID_EXIT, L"退出");
    SetForegroundWindow(g_main);  // 保证点菜单外部可关闭
    TrackPopupMenu(m, TPM_RIGHTBUTTON, pt.x, pt.y, 0, g_main, nullptr);
    PostMessageW(g_main, WM_NULL, 0, 0);
    DestroyMenu(m);
}

// ---------------------------------------------------------------- 主窗口

static LRESULT CALLBACK MainProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_taskbarMsg && msg == g_taskbarMsg) {
        // explorer 重启：重新嵌入 + 重建托盘图标
        RebuildEmbedding();
        AddTray();
        return 0;
    }
    switch (msg) {
    case WM_APP_TRAY:
        switch (LOWORD(lp)) {
        case WM_RBUTTONUP: ShowTrayMenu(); break;
        case WM_LBUTTONUP: TogglePause(); break;
        case WM_LBUTTONDBLCLK: ShowUi(); break;
        }
        return 0;
    case WM_APP_SHOWUI:
        ShowUi();
        return 0;
    case WM_APP_FG_EVAL:
        EvalForeground();
        return 0;
    case WM_APP_VIDEOSIZE:
        Relayout();
        return 0;
    case WM_APP_OPENFILE: {
        wchar_t* p = (wchar_t*)lp;
        if (p) {
            bool quiet = wp != 0;
            OpenVideo(p, quiet);
            delete[] p;
        }
        return 0;
    }
    case WM_TIMER:
        if (wp == TIMER_POLL) {
            EvalForeground();
            if (++g_pollTick >= 5) {           // 约每 2.5 秒校验一次桌面层是否还在
                g_pollTick = 0;
                if (g_desktopReady && !g_wall.IsEmbedded()) RebuildEmbedding();
            }
        } else if (wp == TIMER_WATCH) {
            KillTimer(h, TIMER_WATCH);
            if (g_player.IsOpen() && !g_player.IsReady()) {
                DbgLog(L"Watchdog: decode not ready, fallback");
                g_player.Close();
                g_wall.Show(false);
                NotifyUser(L"视频解码超时（系统解码器异常），已回退到静态壁纸。\n"
                           L"建议转换为 H.264 编码的 MP4 后重试。", false);
            }
        } else if (wp == TIMER_EMBED) {
            DesktopWaitTick(h);
        }
        return 0;
    case WM_APP_MF_ERROR:
        g_player.Close();
        g_wall.Show(false);  // 解码异常：回退静态壁纸，不崩溃
        NotifyUser(L"视频解码出错（文件可能损坏），已回退到静态壁纸。", false);
        return 0;
    case WM_COPYDATA: {
        COPYDATASTRUCT* cds = (COPYDATASTRUCT*)lp;
        if (!cds) return TRUE;
        if (cds->dwData == 2) {                    // 已有实例：打开主界面
            ShowUi();
            return TRUE;
        }
        if (cds->dwData == 1 && cds->lpData && cds->cbData > 0 && cds->cbData < 65536) {
            size_t n = cds->cbData / sizeof(wchar_t);
            wchar_t* p = new wchar_t[n + 1];
            memcpy(p, cds->lpData, cds->cbData);
            p[n] = 0;
            PostMessageW(h, WM_APP_OPENFILE, 0, (LPARAM)p);
        }
        return TRUE;
    }
    case WM_DISPLAYCHANGE:
        g_wall.ResizeToScreen();
        Relayout();
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_TOGGLE: TogglePause(); break;
        case ID_UI: ShowUi(); break;
        case ID_OPEN: PickVideo(); break;
        case ID_FIT:
            g_set.scaleMode = 0; SaveSettings(g_set); Relayout(); break;
        case ID_FILL:
            g_set.scaleMode = 1; SaveSettings(g_set); Relayout(); break;
        case ID_AUTOSTART: SetAutoRecover(!g_set.autostart); break;
        case ID_REGMENU:
            MessageBoxW(h, RegisterContextMenu(ExePath())
                        ? L"右键菜单已注册：右键视频文件可见“设为桌面壁纸”。"
                        : L"注册失败，请检查注册表权限。", L"低耗印画", MB_OK);
            break;
        case ID_UNREGMENU:
            MessageBoxW(h, UnregisterContextMenu()
                        ? L"右键菜单已移除。" : L"移除失败。", L"低耗印画", MB_OK);
            break;
        case ID_EXIT: QuitApp(); break;
        }
        return 0;
    case WM_DESTROY:
        KillTimer(h, TIMER_POLL);
        KillTimer(h, TIMER_WATCH);
        KillTimer(h, TIMER_EMBED);
        g_mon.Stop();
        g_player.Close();
        g_wall.Destroy();
        g_ui.Shutdown();
        Shell_NotifyIconW(NIM_DELETE, &g_nid);
        MFShutdown();
        CoUninitialize();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static HWND FindExistingMain() {
    HWND h = FindWindowW(L"FJPMainWnd", nullptr);
    if (h) return h;
    HWND found = nullptr;
    EnumWindows([](HWND w, LPARAM lp) -> BOOL {
        wchar_t cls[64] = {};
        GetClassNameW(w, cls, 64);
        if (!wcscmp(cls, L"FJPMainWnd")) {
            *(HWND*)lp = w;
            return FALSE;
        }
        return TRUE;
    }, (LPARAM)&found);
    return found;
}

static void RelayToExisting(HWND ex, const std::wstring& file, bool showUi) {
    if (!file.empty()) {
        COPYDATASTRUCT cds = {};
        cds.dwData = 1;
        cds.cbData = (DWORD)((file.size() + 1) * sizeof(wchar_t));
        cds.lpData = (void*)file.c_str();
        DWORD_PTR r = 0;
        SendMessageTimeoutW(ex, WM_COPYDATA, 0, (LPARAM)&cds, SMTO_NORMAL, 1500, &r);
    } else if (showUi) {
        PostMessageW(ex, WM_APP_SHOWUI, 0, 0);   // 无参数消息，不必等对端返回
    }
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int) {
    g_inst = inst;
    SetProcessDPIAware();

    // ---- 命令行 ----
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring fileArg, switchArg;
    bool restoreMode = false, wantUi = false;
    if (argv) {
        for (int i = 1; i < argc; i++) {
            std::wstring a = argv[i];
            if (!_wcsicmp(a.c_str(), L"--register-menu") || !_wcsicmp(a.c_str(), L"--unregister-menu"))
                switchArg = a;
            else if (!_wcsicmp(a.c_str(), L"--restore-last-wallpaper"))
                restoreMode = true;
            else if (!_wcsicmp(a.c_str(), L"--open-ui") || !_wcsicmp(a.c_str(), L"--ui"))
                wantUi = true;
            else {
                if (!fileArg.empty()) fileArg += L" ";
                fileArg += a;
            }
        }
        LocalFree(argv);
    }
    if (switchArg == L"--register-menu")
        return RegisterContextMenu(ExePath()) ? 0 : 1;
    if (switchArg == L"--unregister-menu")
        return UnregisterContextMenu() ? 0 : 1;

    // ---- 单实例：已运行则转发参数，不开第二个进程 ----
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\FeiJiPaper_SingleInstance");
    DWORD mutexErr = GetLastError();
    DbgLog(L"wWinMain: mutexErr=%lu file=%d ui=%d restore=%d", mutexErr,
           fileArg.empty() ? 0 : 1, wantUi ? 1 : 0, restoreMode ? 1 : 0);
    if (mutexErr == ERROR_ALREADY_EXISTS) {
        HWND ex = FindExistingMain();
        DbgLog(L"second instance: existing=%p", ex);
        if (ex) RelayToExisting(ex, fileArg, wantUi || (!restoreMode && fileArg.empty()));
        DbgLog(L"second instance: exit");
        if (mutex) CloseHandle(mutex);
        return 0;
    }

    // ---- 初始化 ----
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    HRESULT hr = MFStartup(MF_VERSION);
    if (FAILED(hr)) {
        MessageBoxW(nullptr, L"系统缺少 Media Foundation 组件，无法运行。\n"
                    L"（Windows N 版需安装 Media Feature Pack）", L"低耗印画", MB_ICONERROR);
        CoUninitialize();
        return 1;
    }
    g_taskbarMsg = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSW wc = {};
    wc.lpfnWndProc = MainProc;
    wc.hInstance = inst;
    wc.lpszClassName = L"FJPMainWnd";
    RegisterClassW(&wc);
    // 隐藏顶层窗口（非 message-only，才能收到 TaskbarCreated / DISPLAYCHANGE 广播）
    g_main = CreateWindowExW(0, L"FJPMainWnd", L"低耗印画", WS_OVERLAPPED,
                             0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    if (!g_main) return 1;

    g_set = LoadSettings();
    // 开机自动恢复时总是开始播放（避免“一开机就是暂停的黑屏”）；手动启动才沿用手动暂停状态
    g_manualPause = restoreMode ? false : g_set.paused;

    // 开机自动恢复：默认开启（写入/纠正 Run 项，免管理员）
    if (g_set.autostart) SetAutostart(true, ExePath());
    else if (IsAutostart()) SetAutostart(false, ExePath());
    RemoveLegacyAutostart();          // 清掉旧名字留下的启动项
    EnsureContextMenuPath(ExePath()); // 右键菜单指向当前 exe（改名后自动纠正）

    g_hist.Load(g_set.histMax);
    g_wall.Init(inst);
    g_mon.Start(g_main, g_set.threshold, SplitPlayers(g_set.players));
    SetTimer(g_main, TIMER_POLL, g_set.pollMs, nullptr);
    AddTray();

    UiCallbacks cb = {};
    cb.pickVideo = PickVideo;
    cb.togglePause = TogglePause;
    cb.setAutostart = SetAutoRecover;
    cb.openHistory = UiOpenHistory;
    cb.deleteHistory = UiDeleteHistory;
    cb.clearHistory = UiClearHistory;
    cb.exitApp = QuitApp;
    cb.isPaused = []() -> bool { return g_manualPause; };
    cb.isAutostart = []() -> bool { return g_set.autostart; };
    cb.currentVideo = []() -> std::wstring { return g_set.lastVideo; };
    cb.saveRect = UiSaveRect;
    g_ui.Init(inst, cb, &g_hist);

    // ---- 决定要恢复的壁纸，然后等桌面就绪再嵌入 ----
    if (!fileArg.empty()) {
        g_pendingVideo = fileArg;
        g_pendingQuiet = false;
    } else if (!g_set.lastVideo.empty()) {
        g_pendingVideo = g_set.lastVideo;
        g_pendingQuiet = true;
    }
    StartDesktopWait();

    if (wantUi || (!restoreMode && fileArg.empty())) ShowUi();

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (mutex) { ReleaseMutex(mutex); CloseHandle(mutex); }
    return 0;
}
