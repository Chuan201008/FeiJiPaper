// weather.h - 免费天气接口（Open-Meteo，无需 key）
#pragma once
#include <windows.h>
#include <string>

struct WeatherResult {
    int wmo = -1;            // WMO 天气代码
    int state = -1;          // 归一化状态：0晴 1雨 2暴雨 3雪 4雾
    std::string city;        // 实际使用的城市名
    std::string error;       // 失败原因（成功时为空）
    bool byIp = false;
};

// 同步 HTTP GET（UTF-8 文本）
bool HttpGetUtf8(const std::wstring& url, std::string& out, std::string* err);

// 异步取天气：完成后 PostMessage(notify, WM_APP_WEATHER, 0, WeatherResult*)
// city 为空且 byIp=true 时按 IP 定位
void FetchWeatherAsync(HWND notify, const std::wstring& city, bool byIp);

// WMO -> 归一化状态
int WmoToState(int code);
