// tex.cpp - 按 RePKG 的 TEXV0005/TEXI0001/TEXB0004 结构解析
#include "tex.h"
#include "lz4.h"
#include "etc2.h"
#include <cstring>
#include <cstdlib>
#include <windows.h>

namespace {

inline uint32_t RdU32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

bool ReadWholeFile(const std::wstring& path, std::vector<uint8_t>& out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(f, &sz) || sz.QuadPart <= 0 || sz.QuadPart > (LONGLONG)512 * 1024 * 1024) {
        CloseHandle(f);
        return false;
    }
    out.resize((size_t)sz.QuadPart);
    size_t done = 0;
    bool ok = true;
    while (done < out.size()) {
        DWORD got = 0;
        DWORD want = (DWORD)((out.size() - done) > 0x10000000u ? 0x10000000u : (out.size() - done));
        if (!ReadFile(f, out.data() + done, want, &got, nullptr) || got == 0) { ok = false; break; }
        done += got;
    }
    CloseHandle(f);
    return ok;
}

// TEXI0001 里的全局 Format 字段映射（WE 官方枚举）
TexFmt MapFormat(int f) {
    switch (f) {
        case 0: return TexFmt::RGBA8;
        case 4: return TexFmt::BC3;   // DXT5
        case 6: return TexFmt::BC2;   // DXT3
        case 5: return TexFmt::ETC2;  // ETC2 RGBA8（EAC alpha + ETC2 RGB）
        case 7: return TexFmt::BC1;   // DXT1
        case 8: return TexFmt::RG8;
        case 9: return TexFmt::R8;
        default: return TexFmt::Unknown;
    }
}

size_t FindTexb(const uint8_t* data, size_t size) {
    size_t scanEnd = size < 1024 ? size : 1024;
    for (size_t i = 46; i + 4 <= scanEnd; i++) {
        if (memcmp(data + i, "TEXB", 4) == 0) return i;
    }
    return (size_t)-1;
}

}  // namespace

bool ParseTex(const uint8_t* data, size_t size, TexImage* out, std::string* err) {
    if (!out) return false;
    *out = TexImage();
    if (size < 64 || memcmp(data, "TEXV0005", 8) != 0) {
        if (err) *err = "不是 TEX 纹理";
        return false;
    }
    if (memcmp(data + 9, "TEXI0001", 8) != 0) {
        if (err) *err = "TEX 头部结构不认识";
        return false;
    }
    const int globalFormat = (int)RdU32(data + 18);
    out->sourceFormat = globalFormat;

    size_t idx = FindTexb(data, size);
    if (idx == (size_t)-1) {
        if (err) *err = "缺少 TEXB 数据块";
        return false;
    }
    size_t pos = idx + 8;               // 跳过 "TEXB0004"
    if (pos < size && data[pos] == 0) pos++;   // 魔数结尾的 NUL

    bool parsed = false;
    // 主结构：imageCount, [imageFormat, isVideoMp4, mipCount, mips...]
    // 旧结构：imageCount, [mipCount, mips...]
    for (int variant = 0; variant < 2 && !parsed; variant++) {
        size_t p = pos;
        if (p + 4 > size) break;
        uint32_t imageCount = RdU32(data + p);
        p += 4;
        if (imageCount == 0 || imageCount > 64) continue;

        bool bad = false;
        for (uint32_t img = 0; img < imageCount && !bad; img++) {
            uint32_t mipCount = 0;
            if (variant == 0) {
                if (p + 12 > size) { bad = true; break; }
                uint32_t imageFormat = RdU32(data + p);
                p += 4;
                (void)imageFormat;
                p += 4;                       // isVideoMp4
                mipCount = RdU32(data + p);
                p += 4;
            } else {
                if (p + 4 > size) { bad = true; break; }
                mipCount = RdU32(data + p);
                p += 4;
            }
            if (mipCount == 0 || mipCount > 24) { bad = true; break; }

            for (uint32_t m = 0; m < mipCount; m++) {
                if (p + 20 > size) { bad = true; break; }
                uint32_t w = RdU32(data + p);
                uint32_t h = RdU32(data + p + 4);
                uint32_t isLZ4 = RdU32(data + p + 8);
                uint32_t uncomp = RdU32(data + p + 12);
                uint32_t comp = RdU32(data + p + 16);
                p += 20;
                if (w == 0 || h == 0 || w > 16384 || h > 16384 || comp == 0 || comp > size ||
                    p + comp > size || uncomp == 0 || uncomp > (uint32_t)512 * 1024 * 1024) {
                    bad = true;
                    break;
                }
                if (img == 0 && m == 0) {
                    std::vector<uint8_t> raw(uncomp);
                    if (isLZ4 == 0 && comp == uncomp) {
                        memcpy(raw.data(), data + p, comp);
                    } else {
                        size_t written = 0;
                        if (!Lz4Decompress(data + p, comp, raw.data(), raw.size(), &written) ||
                            written != raw.size()) {
                            bad = true;
                            break;
                        }
                    }
                    out->width = (int)w;
                    out->height = (int)h;
                    out->mipFormat = -1;
                    out->fmt = MapFormat(globalFormat);
                    out->unsupported = (out->fmt == TexFmt::Unknown);
                    out->mip0.swap(raw);
                }
                p += comp;
            }
        }
        if (!bad && out->width > 0 && out->height > 0 && !out->mip0.empty()) parsed = true;
    }

    if (!parsed) {
        if (err) *err = "TEX 解析失败（结构不识别或数据损坏）";
        *out = TexImage();
        return false;
    }
    if (out->unsupported) {
        if (err) *err = "TEX 纹理格式暂不支持（format 字段 = " + std::to_string(out->sourceFormat) + "）";
        return false;   // 已填好 width/height/mip0，供上层判断
    }
    if (out->fmt == TexFmt::ETC2) {
        // format 5 = ETC2_RGBA8：软件解码成 RGBA8，后续渲染路径与 RGBA8 贴图一致
        std::vector<uint8_t> rgba;
        if (!Etc2DecodeRgba8(out->mip0.data(), out->mip0.size(), out->width, out->height, rgba)) {
            if (err) *err = "ETC2 纹理解码失败（数据长度不足）";
            *out = TexImage();
            return false;
        }
        out->mip0.swap(rgba);
        out->fmt = TexFmt::RGBA8;
    }
    return true;
}

bool LoadTexFile(const std::wstring& path, TexImage* out, std::string* err) {
    std::vector<uint8_t> buf;
    if (!ReadWholeFile(path, buf)) {
        if (err) *err = "读取纹理文件失败";
        return false;
    }
    return ParseTex(buf.data(), buf.size(), out, err);
}

bool ProbeTexFormat(const std::wstring& path, int* format, int* width, int* height) {
    std::vector<uint8_t> buf;
    if (!ReadWholeFile(path, buf)) return false;
    if (buf.size() < 46 || memcmp(buf.data(), "TEXV0005", 8) != 0) return false;
    if (format) *format = (int)RdU32(buf.data() + 18);
    if (width) *width = (int)RdU32(buf.data() + 26);
    if (height) *height = (int)RdU32(buf.data() + 30);
    return true;
}

bool TexVideoPayload(const uint8_t* data, size_t size, size_t* mp4Offset, int* width, int* height) {
    if (!data || size < 64 || memcmp(data, "TEXV0005", 8) != 0) return false;
    size_t idx = FindTexb(data, size);
    if (idx == (size_t)-1) return false;
    size_t p = idx + 8;
    if (p < size && data[p] == 0) p++;
    if (p + 20 > size) return false;
    p += 4;                                   // imageCount
    p += 4;                                   // ImageFormat
    int32_t isVideo = (int32_t)RdU32(data + p);
    p += 4;
    if (isVideo != 1) return false;
    int w = (int)RdU32(data + p);
    int h = (int)RdU32(data + p + 4);
    p += 8;
    p += 8;                                   // 保留字段
    // 数据区以 ftyp box 起始（前面可能有 4 字节附加信息）
    for (size_t i = p; i + 8 <= size && i < p + 64; i++) {
        if (memcmp(data + i, "ftyp", 4) == 0) {
            if (i < 4) return false;
            if (mp4Offset) *mp4Offset = i - 4;
            if (width) *width = w;
            if (height) *height = h;
            return true;
        }
    }
    return false;
}