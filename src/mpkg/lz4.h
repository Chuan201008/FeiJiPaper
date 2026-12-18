// lz4.h - 极简 LZ4 block 解压（够用即可，不引第三方库）
#pragma once
#include <cstdint>
#include <cstddef>

// 返回 true 表示成功；outSize 为实际写入字节数
bool Lz4Decompress(const uint8_t* src, size_t srcSize,
                   uint8_t* dst, size_t dstCapacity, size_t* outSize);
