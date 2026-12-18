// json.cpp
#include "json.h"
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <cstdio>

namespace {

struct Parser {
    const char* p;
    const char* end;
    std::string err;
    int depth = 0;

    void SkipWs() {
        while (p < end) {
            char c = *p;
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { p++; continue; }
            // 容忍 BOM
            if ((unsigned char)c == 0xEF && p + 2 < end && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) {
                p += 3;
                continue;
            }
            break;
        }
    }

    bool Fail(const char* msg) {
        if (err.empty()) err = msg;
        return false;
    }

    static void AppendUtf8(std::string& out, unsigned cp) {
        if (cp < 0x80) out.push_back((char)cp);
        else if (cp < 0x800) {
            out.push_back((char)(0xC0 | (cp >> 6)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back((char)(0xE0 | (cp >> 12)));
            out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
        } else {
            out.push_back((char)(0xF0 | (cp >> 18)));
            out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
        }
    }

    bool ParseString(std::string& out) {
        if (p >= end || *p != '"') return Fail("期望字符串");
        p++;
        out.clear();
        while (p < end) {
            unsigned char c = (unsigned char)*p++;
            if (c == '"') return true;
            if (c == '\\') {
                if (p >= end) return Fail("转义不完整");
                char e = *p++;
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        if (p + 4 > end) return Fail("\\u 不完整");
                        unsigned cp = 0;
                        for (int i = 0; i < 4; i++) {
                            char h = *p++;
                            cp <<= 4;
                            if (h >= '0' && h <= '9') cp |= (unsigned)(h - '0');
                            else if (h >= 'a' && h <= 'f') cp |= (unsigned)(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') cp |= (unsigned)(h - 'A' + 10);
                            else return Fail("\\u 非法字符");
                        }
                        // 代理对
                        if (cp >= 0xD800 && cp <= 0xDBFF && p + 6 <= end && p[0] == '\\' && p[1] == 'u') {
                            unsigned lo = 0;
                            const char* save = p;
                            p += 2;
                            bool ok = true;
                            for (int i = 0; i < 4; i++) {
                                char h = *p++;
                                lo <<= 4;
                                if (h >= '0' && h <= '9') lo |= (unsigned)(h - '0');
                                else if (h >= 'a' && h <= 'f') lo |= (unsigned)(h - 'a' + 10);
                                else if (h >= 'A' && h <= 'F') lo |= (unsigned)(h - 'A' + 10);
                                else { ok = false; break; }
                            }
                            if (ok && lo >= 0xDC00 && lo <= 0xDFFF) {
                                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                            } else {
                                p = save;
                            }
                        }
                        AppendUtf8(out, cp);
                        break;
                    }
                    default: return Fail("未知转义");
                }
            } else {
                out.push_back((char)c);
            }
        }
        return Fail("字符串未闭合");
    }

    bool ParseNumber(JValue& v) {
        const char* start = p;
        if (p < end && (*p == '-' || *p == '+')) p++;
        while (p < end && ((*p >= '0' && *p <= '9') || *p == '.' || *p == 'e' || *p == 'E' || *p == '+' || *p == '-')) p++;
        if (p == start) return Fail("数字非法");
        std::string tmp(start, (size_t)(p - start));
        v.type = JValue::Number;
        v.number = atof(tmp.c_str());
        return true;
    }

    bool ParseValue(JValue& v) {
        if (depth > 200) return Fail("嵌套过深");
        SkipWs();
        if (p >= end) return Fail("意外的结尾");
        char c = *p;
        if (c == '{') return ParseObject(v);
        if (c == '[') return ParseArray(v);
        if (c == '"') {
            v.type = JValue::String;
            return ParseString(v.string);
        }
        if (c == 't') {
            if (end - p >= 4 && memcmp(p, "true", 4) == 0) { p += 4; v.type = JValue::Bool; v.boolean = true; return true; }
            return Fail("非法字面量");
        }
        if (c == 'f') {
            if (end - p >= 5 && memcmp(p, "false", 5) == 0) { p += 5; v.type = JValue::Bool; v.boolean = false; return true; }
            return Fail("非法字面量");
        }
        if (c == 'n') {
            if (end - p >= 4 && memcmp(p, "null", 4) == 0) { p += 4; v.type = JValue::Null; return true; }
            return Fail("非法字面量");
        }
        return ParseNumber(v);
    }

    bool ParseObject(JValue& v) {
        v.type = JValue::Object;
        p++;  // {
        depth++;
        SkipWs();
        if (p < end && *p == '}') { p++; depth--; return true; }
        while (p < end) {
            SkipWs();
            std::string key;
            if (!ParseString(key)) return false;
            SkipWs();
            if (p >= end || *p != ':') return Fail("对象缺少冒号");
            p++;
            JValue child;
            if (!ParseValue(child)) return false;
            v.object.emplace_back(std::move(key), std::move(child));
            SkipWs();
            if (p < end && *p == ',') { p++; continue; }
            if (p < end && *p == '}') { p++; depth--; return true; }
            return Fail("对象未闭合");
        }
        return Fail("对象意外结束");
    }

    bool ParseArray(JValue& v) {
        v.type = JValue::Array;
        p++;  // [
        depth++;
        SkipWs();
        if (p < end && *p == ']') { p++; depth--; return true; }
        while (p < end) {
            JValue child;
            if (!ParseValue(child)) return false;
            v.array.push_back(std::move(child));
            SkipWs();
            if (p < end && *p == ',') { p++; continue; }
            if (p < end && *p == ']') { p++; depth--; return true; }
            return Fail("数组未闭合");
        }
        return Fail("数组意外结束");
    }
};

int LowerCmp(const char* a, const char* b) {
    while (*a && *b) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = (char)(y - 'A' + 'a');
        if (x != y) return (int)(unsigned char)x - (int)(unsigned char)y;
        a++; b++;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

}  // namespace

const JValue* JValue::Find(const char* key) const {
    if (type != Object || !key) return nullptr;
    for (const auto& kv : object) {
        if (kv.first == key) return &kv.second;
    }
    return nullptr;
}

const JValue* JValue::FindCI(const char* key) const {
    const JValue* v = Find(key);
    if (v) return v;
    if (type != Object || !key) return nullptr;
    for (const auto& kv : object) {
        if (LowerCmp(kv.first.c_str(), key) == 0) return &kv.second;
    }
    return nullptr;
}

double JValue::AsNum(double def) const {
    if (type == Number) return number;
    if (type == Bool) return boolean ? 1 : 0;
    if (type == String) return atof(string.c_str());
    return def;
}

int JValue::AsInt(int def) const {
    if (type == Number) return (int)llround(number);
    if (type == String) return atoi(string.c_str());
    if (type == Bool) return boolean ? 1 : 0;
    return def;
}

std::string JValue::AsStr(const char* def) const {
    if (type == String) return string;
    if (type == Number) { char b[64]; snprintf(b, sizeof(b), "%g", number); return b; }
    if (type == Bool) return boolean ? "true" : "false";
    return def;
}

bool JValue::AsBool(bool def) const {
    if (type == Bool) return boolean;
    if (type == Number) return number != 0;
    if (type == String) return string == "true" || string == "1";
    return def;
}

bool ParseJson(const std::string& text, JValue* out, std::string* err) {
    if (!out) return false;
    Parser ps;
    ps.p = text.data();
    ps.end = text.data() + text.size();
    JValue v;
    if (!ps.ParseValue(v)) {
        if (err) *err = ps.err.empty() ? "JSON 解析失败" : ps.err;
        return false;
    }
    *out = std::move(v);
    return true;
}
