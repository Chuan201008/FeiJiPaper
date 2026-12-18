// weather.cpp
#include "weather.h"
#include "json.h"
#include "../common.h"
#include <winhttp.h>
#include <cstdio>
#include <thread>

#pragma comment(lib, "winhttp.lib")

namespace {

std::wstring Widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    if (n) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

std::string UrlEncode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : s) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back((char)c);
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 15]);
        }
    }
    return out;
}

bool IsHttps(const std::wstring& url) {
    return url.rfind(L"https://", 0) == 0 || url.rfind(L"HTTPS://", 0) == 0;
}

std::wstring StripScheme(const std::wstring& url) {
    size_t p = url.find(L"://");
    if (p == std::wstring::npos) return url;
    return url.substr(p + 3);
}

bool GeocodeCity(const std::wstring& city, double& lat, double& lon, std::string& name, std::string* err) {
    std::string cityUtf8;
    int n = WideCharToMultiByte(CP_UTF8, 0, city.c_str(), (int)city.size(), nullptr, 0, nullptr, nullptr);
    cityUtf8.resize((size_t)n);
    if (n) WideCharToMultiByte(CP_UTF8, 0, city.c_str(), (int)city.size(), &cityUtf8[0], n, nullptr, nullptr);

    std::wstring url = L"https://geocoding-api.open-meteo.com/v1/search?count=1&language=zh&format=json&name=";
    url += Widen(UrlEncode(cityUtf8));
    std::string body;
    if (!HttpGetUtf8(url, body, err)) return false;

    JValue j;
    if (!ParseJson(body, &j, err)) return false;
    const JValue* results = j.FindCI("results");
    if (!results || !results->IsArr() || results->array.empty()) {
        if (err) *err = "没有找到这个城市";
        return false;
    }
    const JValue& r = results->array[0];
    const JValue* la = r.FindCI("latitude");
    const JValue* lo = r.FindCI("longitude");
    const JValue* nm = r.FindCI("name");
    if (!la || !lo) {
        if (err) *err = "城市坐标解析失败";
        return false;
    }
    lat = la->AsNum(0);
    lon = lo->AsNum(0);
    name = nm ? nm->AsStr("") : "";
    return true;
}

bool GetIpLocation(double& lat, double& lon, std::string& city, std::string* err) {
    std::string body;
    if (!HttpGetUtf8(L"http://ip-api.com/json/?fields=status,city,lat,lon&lang=zh-CN", body, err)) return false;
    JValue j;
    if (!ParseJson(body, &j, err)) return false;
    const JValue* st = j.FindCI("status");
    if (!st || st->AsStr("") != "success") {
        if (err) *err = "IP 定位失败";
        return false;
    }
    const JValue* la = j.FindCI("lat");
    const JValue* lo = j.FindCI("lon");
    const JValue* ct = j.FindCI("city");
    if (!la || !lo) {
        if (err) *err = "IP 定位缺少坐标";
        return false;
    }
    lat = la->AsNum(0);
    lon = lo->AsNum(0);
    city = ct ? ct->AsStr("") : "";
    return true;
}

bool FetchWeatherCode(double lat, double lon, int& code, std::string* err) {
    char url[512];
    snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f&current=weather_code&timezone=auto",
             lat, lon);
    std::string body;
    if (!HttpGetUtf8(Widen(url), body, err)) return false;
    JValue j;
    if (!ParseJson(body, &j, err)) return false;
    const JValue* cur = j.FindCI("current");
    const JValue* c = cur ? cur->FindCI("weather_code") : nullptr;
    if (!c) {
        if (err) *err = "天气接口未返回 weather_code";
        return false;
    }
    code = c->AsInt(-1);
    return code >= 0;
}

}  // namespace

int WmoToState(int code) {
    if (code < 0) return -1;
    if (code == 0 || code == 1) return 0;              // 晴
    if (code == 2 || code == 3) return 0;              // 多云/阴 按用户决定映射为晴
    if (code == 45 || code == 48) return 4;            // 雾
    if (code >= 51 && code <= 67) return 1;            // 毛毛雨/雨
    if (code >= 71 && code <= 77) return 3;            // 雪
    if (code >= 80 && code <= 82) return 1;            // 阵雨
    if (code == 85 || code == 86) return 3;            // 阵雪
    if (code >= 95) return 2;                          // 雷暴
    return 0;
}

bool HttpGetUtf8(const std::wstring& url, std::string& out, std::string* err) {
    out.clear();
    bool https = IsHttps(url);
    std::wstring rest = StripScheme(url);
    size_t slash = rest.find(L'/');
    std::wstring host = (slash == std::wstring::npos) ? rest : rest.substr(0, slash);
    std::wstring path = (slash == std::wstring::npos) ? L"/" : rest.substr(slash);

    HINTERNET session = WinHttpOpen(L"FeiJiPaper/1.3", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        if (err) *err = "WinHTTP 初始化失败";
        return false;
    }
    WinHttpSetTimeouts(session, 5000, 5000, 8000, 8000);

    HINTERNET conn = WinHttpConnect(session, host.c_str(), https ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT, 0);
    if (!conn) {
        WinHttpCloseHandle(session);
        if (err) *err = "网络连接失败";
        return false;
    }
    DWORD flags = https ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET req = WinHttpOpenRequest(conn, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!req) {
        WinHttpCloseHandle(conn);
        WinHttpCloseHandle(session);
        if (err) *err = "请求创建失败";
        return false;
    }
    BOOL ok = WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (ok) ok = WinHttpReceiveResponse(req, nullptr);
    DWORD status = 0;
    DWORD len = sizeof(status);
    if (ok) WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &status, &len, WINHTTP_NO_HEADER_INDEX);
    if (!ok || status != 200) {
        char b[96];
        snprintf(b, sizeof(b), "HTTP 请求失败(status=%lu)", (unsigned long)status);
        if (err) *err = b;
        WinHttpCloseHandle(req);
        WinHttpCloseHandle(conn);
        WinHttpCloseHandle(session);
        return false;
    }

    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(req, &avail)) break;
        if (avail == 0) break;
        if (out.size() + avail > 4 * 1024 * 1024) break;
        size_t old = out.size();
        out.resize(old + avail);
        DWORD got = 0;
        if (!WinHttpReadData(req, &out[old], avail, &got)) { out.resize(old); break; }
        out.resize(old + got);
        if (got == 0) break;
    }

    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    if (out.empty()) {
        if (err) *err = "返回内容为空";
        return false;
    }
    return true;
}

void FetchWeatherAsync(HWND notify, const std::wstring& city, bool byIp) {
    std::thread([notify, city, byIp]() {
        WeatherResult* r = new WeatherResult();
        r->byIp = byIp;
        double lat = 0, lon = 0;
        std::string name;
        std::string err;
        bool located = false;
        if (byIp) {
            located = GetIpLocation(lat, lon, name, &err);
            r->city = name;
        }
        if (!located && !city.empty()) {
            err.clear();
            located = GeocodeCity(city, lat, lon, name, &err);
            r->city = name.empty() ? std::string() : name;
        }
        if (!located) {
            if (r->error.empty()) r->error = err.empty() ? "定位失败" : err;
        } else {
            int code = -1;
            std::string werr;
            if (FetchWeatherCode(lat, lon, code, &werr)) {
                r->wmo = code;
                r->state = WmoToState(code);
            } else {
                r->error = werr.empty() ? "天气获取失败" : werr;
            }
        }
        if (notify) {
            PostMessageW(notify, WM_APP_WEATHER, 0, (LPARAM)r);
        } else {
            delete r;
        }
    }).detach();
}
