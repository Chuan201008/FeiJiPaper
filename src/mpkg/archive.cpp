// archive.cpp - PKGM 容器解析实现
#include "archive.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>

namespace {

inline uint32_t RdU32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

bool LooksLikePkgm(const char* p, size_t n) {
    return n >= 4 && p[0] == 'P' && p[1] == 'K' && p[2] == 'G' && p[3] == 'M';
}

}  // namespace

bool MpkgArchive::ReadAt(uint64_t pos, void* buf, size_t n) const {
    if (m_file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER li;
    li.QuadPart = (LONGLONG)pos;
    if (!SetFilePointerEx(m_file, li, nullptr, FILE_BEGIN)) return false;
    size_t done = 0;
    uint8_t* p = (uint8_t*)buf;
    while (done < n) {
        DWORD want = (DWORD)((n - done) > 0x10000000u ? 0x10000000u : (n - done));
        DWORD got = 0;
        if (!ReadFile(m_file, p + done, want, &got, nullptr) || got == 0) return false;
        done += got;
    }
    return true;
}

void MpkgArchive::Close() {
    if (m_file != INVALID_HANDLE_VALUE) {
        CloseHandle(m_file);
        m_file = INVALID_HANDLE_VALUE;
    }
    m_entries.clear();
    m_magic.clear();
    m_dataStart = 0;
    m_fileSize = 0;
    m_version = 0;
}

bool MpkgArchive::Open(const std::wstring& path, std::string* err) {
    Close();
    m_path = path;
    m_file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (m_file == INVALID_HANDLE_VALUE) {
        if (err) *err = "无法打开文件";
        return false;
    }
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(m_file, &sz) || sz.QuadPart < 16) {
        if (err) *err = "文件过小";
        Close();
        return false;
    }
    m_fileSize = (uint64_t)sz.QuadPart;

    uint8_t head[64] = {};
    size_t headLen = m_fileSize < sizeof(head) ? (size_t)m_fileSize : sizeof(head);
    if (!ReadAt(0, head, headLen)) {
        if (err) *err = "读取头部失败";
        Close();
        return false;
    }

    // 两种布局：
    //  A: [u32 len=8]["PKGM00xx"][u32 count]...
    //  B: ["PKGM00xx"][u32 count]...
    size_t magicPos = 0, magicLen = 0;
    uint32_t first = RdU32(head);
    if (first >= 4 && first <= 32 && LooksLikePkgm((const char*)head + 4, headLen - 4)) {
        magicLen = first;
        magicPos = 4;
    } else if (LooksLikePkgm((const char*)head, headLen)) {
        magicLen = 8;
        magicPos = 0;
    } else {
        if (err) *err = "不是 PKGM 容器（魔数不匹配）";
        Close();
        return false;
    }
    if (magicPos + magicLen + 4 > headLen) {
        if (err) *err = "头部不完整";
        Close();
        return false;
    }
    m_magic.assign((const char*)head + magicPos, magicLen);
    if (m_magic.size() > 4) {
        int v = atoi(m_magic.c_str() + 4);
        m_version = v;
    }

    uint64_t pos = magicPos + magicLen;
    uint32_t count = RdU32(head + pos);
    pos += 4;
    if (count == 0 || count > 200000) {
        if (err) *err = "文件条目数异常";
        Close();
        return false;
    }

    m_entries.reserve(count);
    for (uint32_t i = 0; i < count; i++) {
        uint8_t b4[4];
        if (pos + 4 > m_fileSize || !ReadAt(pos, b4, 4)) {
            if (err) *err = "目录表越界（名称长度）";
            Close();
            return false;
        }
        uint32_t nameLen = RdU32(b4);
        pos += 4;
        if (nameLen == 0 || nameLen > 4096 || pos + nameLen + 8 > m_fileSize) {
            if (err) *err = "目录表条目损坏";
            Close();
            return false;
        }
        std::string name(nameLen, '\0');
        if (!ReadAt(pos, &name[0], nameLen)) {
            if (err) *err = "读取条目名失败";
            Close();
            return false;
        }
        pos += nameLen;
        uint8_t b8[8];
        if (!ReadAt(pos, b8, 8)) {
            if (err) *err = "读取条目偏移失败";
            Close();
            return false;
        }
        Entry e;
        e.name = name;
        e.offset = RdU32(b8);
        e.size = RdU32(b8 + 4);
        pos += 8;
        m_entries.push_back(std::move(e));
    }

    m_dataStart = (uint32_t)pos;
    // 校验：每个条目必须落在数据区内
    for (const auto& e : m_entries) {
        if ((uint64_t)m_dataStart + e.offset + e.size > m_fileSize) {
            if (err) *err = "条目越界，容器可能不完整";
            Close();
            return false;
        }
    }
    return true;
}

const MpkgArchive::Entry* MpkgArchive::Find(const std::string& name) const {
    for (const auto& e : m_entries) {
        if (e.name == name) return &e;
    }
    // 有些包在名称前带 "/"，做一次宽松匹配
    for (const auto& e : m_entries) {
        const std::string& n = e.name;
        if (n.size() == name.size() + 1 && n[0] == '/' && n.compare(1, std::string::npos, name) == 0)
            return &e;
    }
    return nullptr;
}

bool MpkgArchive::Read(const Entry& e, std::vector<uint8_t>& out) const {
    out.resize(e.size);
    if (e.size == 0) return true;
    return ReadAt((uint64_t)m_dataStart + e.offset, out.data(), e.size);
}

bool MpkgArchive::ReadName(const std::string& name, std::vector<uint8_t>& out) const {
    const Entry* e = Find(name);
    if (!e) return false;
    return Read(*e, out);
}
