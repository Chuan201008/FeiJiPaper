// json.h - 极简 JSON DOM（保序键值对，避免大小写冲突丢字段）
#pragma once
#include <string>
#include <vector>
#include <utility>

class JValue {
public:
    enum Type { Null = 0, Bool, Number, String, Array, Object };

    Type type = Null;
    bool boolean = false;
    double number = 0;
    std::string string;
    std::vector<JValue> array;
    std::vector<std::pair<std::string, JValue>> object;

    bool IsNull() const { return type == Null; }
    bool IsBool() const { return type == Bool; }
    bool IsNum() const { return type == Number; }
    bool IsStr() const { return type == String; }
    bool IsArr() const { return type == Array; }
    bool IsObj() const { return type == Object; }

    const JValue* Find(const char* key) const;   // 先精确，再忽略大小写
    const JValue* FindCI(const char* key) const;

    double AsNum(double def = 0) const;
    int AsInt(int def = 0) const;
    std::string AsStr(const char* def = "") const;
    bool AsBool(bool def = false) const;
    size_t Size() const { return type == Array ? array.size() : object.size(); }
};

bool ParseJson(const std::string& text, JValue* out, std::string* err);
