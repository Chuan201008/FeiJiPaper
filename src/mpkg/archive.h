// archive.h - PKGM 容器解析（PKGM0014 ~ PKGM0019，含两种头部布局）
#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include <windows.h>

class MpkgArchive {
public:
    struct Entry {
        std::string name;      // UTF-8，包内路径
        uint32_t offset = 0;   // 相对数据区起点
        uint32_t size = 0;
    };

    ~MpkgArchive() { Close(); }

    // 打开并解析目录表。失败时 err 里带原因。
    bool Open(const std::wstring& path, std::string* err);
    void Close();
    bool IsOpen() const { return m_file != INVALID_HANDLE_VALUE; }

    const std::string& Magic() const { return m_magic; }
    int  Version() const { return m_version; }
    const std::vector<Entry>& Entries() const { return m_entries; }
    const Entry* Find(const std::string& name) const;

    bool Read(const Entry& e, std::vector<uint8_t>& out) const;
    bool ReadName(const std::string& name, std::vector<uint8_t>& out) const;

    const std::wstring& Path() const { return m_path; }
    uint64_t FileSize() const { return m_fileSize; }

private:
    bool ReadAt(uint64_t pos, void* buf, size_t n) const;

    HANDLE        m_file = INVALID_HANDLE_VALUE;
    std::wstring  m_path;
    std::string   m_magic;
    int           m_version = 0;
    uint32_t      m_dataStart = 0;
    uint64_t      m_fileSize = 0;
    std::vector<Entry> m_entries;
};
