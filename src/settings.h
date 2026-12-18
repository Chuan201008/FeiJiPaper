// settings.h - 配置（%APPDATA%\FeiJiPaper\config.ini，只在改动时写盘）
#pragma once
#include "common.h"

struct Settings {
    std::wstring lastVideo;          // 上次壁纸路径（完整路径，视频或 mpkg）
    int  scaleMode = 1;              // 0=完整显示(黑边) 1=铺满裁剪
    int  threshold = 70;             // 小窗阈值：相交可见面积占工作区百分比
    int  pollMs    = 500;            // 兜底检测间隔 300~800ms
    std::wstring players;            // 播放器白名单（分号分隔小写进程名）
    bool paused    = false;          // 退出时是否处于手动暂停
    bool autostart = true;           // 开机自动恢复上次壁纸（默认开）
    int  histMax   = 50;             // 历史保留条数
    int  uiX = -1, uiY = -1;         // 主窗口位置（-1=居中）
    int  uiW = 780, uiH = 500;       // 主窗口大小

    // ---- mpkg ----
    int  weatherMode = 0;            // 0=不干预 1=手动指定 2=随系统同步
    std::wstring weatherValue;       // 手动指定的天气状态值（mpkg 属性值）
    std::wstring city;               // 天气城市（手填）
    bool ipAuto = false;             // 按 IP 自动定位（可选开关）
    bool tsOverride = false;         // 是否覆盖 mpkg 自带时段阈值
    int  tsM = 5 * 60 + 30;          // 晨
    int  tsD = 7 * 60 + 30;          // 昼
    int  tsS = 17 * 60 + 30;         // 暮
    int  tsN = 19 * 60;              // 夜
};

// 默认白名单：命中即暂停（无论窗口大小）
static const wchar_t* kDefaultPlayers =
    L"potplayer.exe;potplayer64.exe;potplayermini.exe;potplayermini64.exe;"
    L"vlc.exe;mpc-hc.exe;mpc-hc64.exe;mpchc.exe;mpchc64.exe;"
    L"mpc-be.exe;mpc-be64.exe;mpcbe.exe;mpcbe64.exe;"
    L"wmplayer.exe;mpv.exe;kmplayer.exe;qqplayer.exe;qqlive.exe;"
    L"video.ui.exe;microsoft.media.player.exe";

std::wstring ConfigDir();       // %APPDATA%\低耗印画\ ，自动创建，带尾部反斜杠
std::wstring LegacyConfigDir(); // 旧配置目录（FeiJiPaper / VideoWallpaper），仅用于迁移
std::wstring ConfigPath();      // config.ini
std::wstring HistoryPath();     // history.ini

Settings LoadSettings();
void SaveSettings(const Settings& s);
void SaveUiRect(int x, int y, int w, int h);
// 新建 ini 时写入 UTF-16 BOM：中文路径不会因编码转换变成乱码
void EnsureUnicodeIni(const std::wstring& path);

std::vector<std::wstring> SplitPlayers(const std::wstring& s);

// 调试日志：config.ini [wallpaper] debug=1 时写 debug.log，默认关闭、零写盘
void DbgLog(const wchar_t* fmt, ...);
