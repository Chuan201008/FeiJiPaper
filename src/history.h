// history.h - 用过的壁纸记录（%APPDATA%\FeiJiPaper\history.ini）
#pragma once
#include "common.h"

struct HistItem {
    std::wstring path;
    std::wstring time;   // yyyy-MM-dd HH:mm
    int kind = 0;        // 0=视频 1=mpkg 壁纸
};

class History {
public:
    void Load(int maxItems);
    void Save();
    // 置顶 + 更新时间；同一路径（忽略大小写）不重复堆积；超出上限裁剪
    void Touch(const std::wstring& path, int kind = 0);
    void Set(const std::wstring& path, const std::wstring& time, int kind = 0);
    bool Remove(size_t index);
    void Clear();
    const std::vector<HistItem>& Items() const { return m_items; }
    void SetMax(int n) { m_max = n < 1 ? 1 : n; Trim(); }
    int  Max() const { return m_max; }

private:
    void Trim();
    std::vector<HistItem> m_items;
    int m_max = 50;
};
