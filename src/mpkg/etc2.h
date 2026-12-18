// etc2.h - ETC2 RGBA8（EAC alpha + ETC2 RGB）软件解码器
// 算法移植自 Texture2DDecoder（MIT License, Copyright (c) 2020 K0lb3）
// 用于解码 Wallpaper Engine TEX format=5 贴图；输出紧凑 RGBA8（行优先）。
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

// data 为完整的 ETC2_RGBA8 块数据（每块 16 字节：前 8 字节 EAC alpha，后 8 字节 ETC2 RGB）。
// 输出 out 大小 = w * h * 4，按 R,G,B,A 排列，行优先，无行对齐填充。
bool Etc2DecodeRgba8(const uint8_t* data, size_t size, int w, int h, std::vector<uint8_t>& out);