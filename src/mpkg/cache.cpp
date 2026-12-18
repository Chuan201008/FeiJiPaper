// cache.cpp
#include "cache.h"
#include "archive.h"
#include "tex.h"
#include "../settings.h"
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <algorithm>

namespace {

uint64_t Fnv1a(const std::string& s) {
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ull;
    }
    return h;
}

void CreateDirTree(const std::wstring& path) {
    std::wstring cur;
    for (size_t i = 0; i < path.size(); i++) {
        wchar_t c = path[i];
        cur.push_back(c);
        if (c == L'\\' || c == L'/') {
            if (cur.size() > 3) CreateDirectoryW(cur.c_str(), nullptr);
        }
    }
    CreateDirectoryW(path.c_str(), nullptr);
}

bool WriteWholeFile(const std::wstring& path, const uint8_t* data, size_t size) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    size_t done = 0;
    bool ok = true;
    while (done < size) {
        DWORD wrote = 0;
        DWORD want = (DWORD)((size - done) > 0x1000000u ? 0x1000000u : (size - done));
        if (!WriteFile(f, data + done, want, &wrote, nullptr) || wrote == 0) { ok = false; break; }
        done += wrote;
    }
    CloseHandle(f);
    return ok;
}

std::wstring DirOf(const std::wstring& p) {
    size_t s = p.find_last_of(L"\\/");
    return s == std::wstring::npos ? std::wstring() : p.substr(0, s);
}

bool EndsWithNoCase(const std::string& s, const char* suffix) {
    size_t n = strlen(suffix);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; i++) {
        char a = (char)tolower((unsigned char)s[s.size() - n + i]);
        char b = (char)tolower((unsigned char)suffix[i]);
        if (a != b) return false;
    }
    return true;
}

bool WantedEntry(const std::string& name) {
    return EndsWithNoCase(name, ".json") || EndsWithNoCase(name, ".tex") ||
           EndsWithNoCase(name, ".mp4") || EndsWithNoCase(name, ".webm");
}

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    if (n) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

}  // namespace

std::wstring MpkgCacheRoot() {
    return ConfigDir() + L"mpkg_cache\\";
}

std::wstring EnsureMpkgCache(const std::wstring& mpkgPath, std::string* err, bool* fromCache) {
    if (fromCache) *fromCache = false;
    WIN32_FILE_ATTRIBUTE_DATA fad = {};
    if (!GetFileAttributesExW(mpkgPath.c_str(), GetFileExInfoStandard, &fad)) {
        if (err) *err = "找不到 mpkg 文件";
        return std::wstring();
    }
    uint64_t size = ((uint64_t)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
    uint64_t mtime = ((uint64_t)fad.ftLastWriteTime.dwHighDateTime << 32) | fad.ftLastWriteTime.dwLowDateTime;

    std::wstring lowerPath = mpkgPath;
    for (auto& c : lowerPath) c = (wchar_t)towlower(c);
    std::string keySrc;
    keySrc.reserve(lowerPath.size() * 2 + 32);
    for (wchar_t c : lowerPath) {
        keySrc.push_back((char)(c & 0xFF));
        keySrc.push_back((char)((c >> 8) & 0xFF));
    }
    char nums[64];
    snprintf(nums, sizeof(nums), "|%llu|%llu", (unsigned long long)size, (unsigned long long)mtime);
    keySrc += nums;

    char hex[32];
    snprintf(hex, sizeof(hex), "%016llx", (unsigned long long)Fnv1a(keySrc));

    const std::wstring root = MpkgCacheRoot();
    CreateDirTree(root);
    std::wstring dir = root + Utf8ToWide(hex) + L"\\";
    std::wstring ok = dir + L"ok.txt";

    if (FileExists(ok)) {
        if (fromCache) *fromCache = true;
        return dir;
    }

    MpkgArchive ar;
    std::string aerr;
    if (!ar.Open(mpkgPath, &aerr)) {
        if (err) *err = aerr;
        return std::wstring();
    }

    RemoveDirTree(dir);
    CreateDirTree(dir);

    std::vector<uint8_t> buf;
    int written = 0;
    for (const auto& e : ar.Entries()) {
        if (!WantedEntry(e.name)) continue;
        std::wstring rel = Utf8ToWide(e.name);
        for (auto& c : rel) if (c == L'/') c = L'\\';
        // 去掉开头的斜杠/盘符，防止越界写
        while (!rel.empty() && (rel[0] == L'\\' || rel[0] == L'/')) rel.erase(rel.begin());
        if (rel.find(L"..") != std::wstring::npos) continue;
        std::wstring full = dir + rel;
        std::wstring sub = DirOf(full);
        if (!sub.empty()) CreateDirTree(sub);
        if (!ar.Read(e, buf)) continue;
        if (!WriteWholeFile(full, buf.data(), buf.size())) continue;
        // 视频纹理：把内嵌的 mp4 单独抽出来，交给系统播放器
        if (EndsWithNoCase(e.name, ".tex")) {
            size_t off = 0;
            int vw = 0, vh = 0;
            if (TexVideoPayload(buf.data(), buf.size(), &off, &vw, &vh) && off > 0 && off < buf.size()) {
                std::wstring mp4 = full.substr(0, full.size() - 4) + L".mp4";
                if (WriteWholeFile(mp4, buf.data() + off, buf.size() - off)) written++;
            }
        }
        written++;
    }
    ar.Close();

    if (written == 0) {
        if (err) *err = "mpkg 内没有可用的场景文件";
        RemoveDirTree(dir);
        return std::wstring();
    }
    const char* marker = "FJPMPKG2";
    WriteWholeFile(ok, (const uint8_t*)marker, strlen(marker));
    if (err) {
        char b[128];
        snprintf(b, sizeof(b), "解包完成，提取 %d 个文件", written);
        *err = b;
    }
    return dir;
}

void RemoveDirTree(const std::wstring& dir) {
    WIN32_FIND_DATAW fd;
    std::wstring pattern = dir + L"*";
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) {
        RemoveDirectoryW(dir.c_str());
        return;
    }
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        std::wstring full = dir + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            RemoveDirTree(full + L"\\");
        } else {
            SetFileAttributesW(full.c_str(), FILE_ATTRIBUTE_NORMAL);
            DeleteFileW(full.c_str());
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    RemoveDirectoryW(dir.c_str());
}

void PruneMpkgCache(int maxDirs) {
    const std::wstring root = MpkgCacheRoot();
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((root + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    struct Item { std::wstring path; FILETIME t; };
    std::vector<Item> dirs;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
            Item it;
            it.path = root + fd.cFileName + L"\\";
            it.t = fd.ftLastWriteTime;
            dirs.push_back(it);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);

    if ((int)dirs.size() <= maxDirs) return;
    std::sort(dirs.begin(), dirs.end(), [](const Item& a, const Item& b) {
        return CompareFileTime(&a.t, &b.t) < 0;
    });
    int drop = (int)dirs.size() - maxDirs;
    for (int i = 0; i < drop; i++) RemoveDirTree(dirs[i].path);
}
