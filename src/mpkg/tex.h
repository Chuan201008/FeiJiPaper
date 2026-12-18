// tex.h - Wallpaper Engine TEX 纹理（TEXV0005 / TEXI0001 / TEXB0004）
#pragma once
#include <string>
#include <vector>
#include <cstdint>

enum class TexFmt {
    Unknown = 0,
    BC1,   // DXT1，8 字节/块   (format 7)
    BC2,   // DXT3，16 字节/块  (format 6)
    BC3,   // DXT5，16 字节/块  (format 4)
    BC7,   // BC7，16 字节/块
    RGBA8, // 未压缩 4 字节/像素 (format 0)
    RG8,   // 2 字节/像素       (format 8)
    R8,    // 1 字节/像素       (format 9)
    ETC2   // ETC2 RGBA8（EAC alpha + ETC2 RGB，16 字节/块, format 5）
};

struct TexImage {
    int width = 0;
    int height = 0;
    TexFmt fmt = TexFmt::Unknown;
    int sourceFormat = -1;   // 头部 Format 字段（全局）
    int mipFormat = -1;      // TEXB 内 ImageFormat（一般 -1）
    bool unsupported = false; // 头部格式已知但本机解码器不支持
    std::vector<uint8_t> mip0;  // 最大 mip 的原始字节（BCn 块或 RGBA）

    bool Valid() const { return width > 0 && height > 0 && !mip0.empty() && fmt != TexFmt::Unknown; }
};

// 从内存解析 .tex
bool ParseTex(const uint8_t* data, size_t size, TexImage* out, std::string* err);
// 从文件解析 .tex
bool LoadTexFile(const std::wstring& path, TexImage* out, std::string* err);
// 只读文件头（很快），拿到全局 format 字段；用于导入时快速判断能否渲染
bool ProbeTexFormat(const std::wstring& path, int* format, int* width, int* height);
// 判断是否为「视频纹理」（isVideoMp4=1），成功时给出 mp4 在文件内的偏移
bool TexVideoPayload(const uint8_t* data, size_t size, size_t* mp4Offset, int* width, int* height);
