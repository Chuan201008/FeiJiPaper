// lz4.cpp
#include "lz4.h"
#include <cstring>

bool Lz4Decompress(const uint8_t* src, size_t srcSize,
                   uint8_t* dst, size_t dstCapacity, size_t* outSize) {
    const uint8_t* ip = src;
    const uint8_t* iend = src + srcSize;
    uint8_t* op = dst;
    uint8_t* oend = dst + dstCapacity;
    uint8_t* ostart = dst;

    while (ip < iend) {
        uint32_t token = *ip++;
        size_t litLen = token >> 4;
        if (litLen == 15) {
            uint8_t s;
            do {
                if (ip >= iend) return false;
                s = *ip++;
                litLen += s;
            } while (s == 255);
        }
        if ((size_t)(iend - ip) < litLen) return false;
        if ((size_t)(oend - op) < litLen) return false;
        if (litLen) {
            memcpy(op, ip, litLen);
            ip += litLen;
            op += litLen;
        }
        if (ip >= iend) break;  // 最后一段只有字面量

        if ((size_t)(iend - ip) < 2) return false;
        uint32_t offset = (uint32_t)ip[0] | ((uint32_t)ip[1] << 8);
        ip += 2;
        if (offset == 0 || (size_t)(op - ostart) < offset) return false;

        size_t matchLen = token & 15;
        if (matchLen == 15) {
            uint8_t s;
            do {
                if (ip >= iend) return false;
                s = *ip++;
                matchLen += s;
            } while (s == 255);
        }
        matchLen += 4;
        if ((size_t)(oend - op) < matchLen) return false;

        const uint8_t* mp = op - offset;
        for (size_t i = 0; i < matchLen; i++) *op++ = *mp++;
    }
    if (outSize) *outSize = (size_t)(op - ostart);
    return true;
}
