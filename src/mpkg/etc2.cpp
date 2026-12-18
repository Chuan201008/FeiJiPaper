// etc2.cpp - ETC2 RGBA8 软件解码实现
// 移植自 Texture2DDecoder (https://github.com/K0lb3/Texture2DDecoder) 的 etc.cpp，
// MIT License, Copyright (c) 2020 K0lb3。仅保留 ETC2 RGB + EAC alpha(ETC2A8) 解码所需部分。
#include "etc2.h"
#include <cstring>

namespace {

const uint8_t kWriteOrder[16] = {0, 4, 8, 12, 1, 5, 9, 13, 2, 6, 10, 14, 3, 7, 11, 15};
const uint8_t kWriteOrderRev[16] = {15, 11, 7, 3, 14, 10, 6, 2, 13, 9, 5, 1, 12, 8, 4, 0};
const uint8_t kModifierTable[8][2] = {{2, 8},   {5, 17},  {9, 29},   {13, 42},
                                      {18, 60}, {24, 80}, {33, 106}, {47, 183}};
const uint8_t kSubblockTable[2][16] = {{0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1},
                                       {0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1}};
const uint8_t kDistanceTable[8] = {3, 6, 11, 16, 23, 32, 41, 64};
const int8_t kAlphaModTable[16][8] = {
    {-3, -6, -9, -15, 2, 5, 8, 14}, {-3, -7, -10, -13, 2, 6, 9, 12}, {-2, -5, -8, -13, 1, 4, 7, 12},
    {-2, -4, -6, -13, 1, 3, 5, 12}, {-3, -6, -8, -12, 2, 5, 7, 11},  {-3, -7, -9, -11, 2, 6, 8, 10},
    {-4, -7, -8, -11, 3, 6, 7, 10}, {-3, -5, -8, -11, 2, 4, 7, 10},  {-2, -6, -8, -10, 1, 5, 7, 9},
    {-2, -5, -8, -10, 1, 4, 7, 9},  {-2, -4, -8, -10, 1, 3, 7, 9},   {-2, -5, -7, -10, 1, 4, 6, 9},
    {-3, -4, -7, -10, 2, 3, 6, 9},  {-1, -2, -3, -10, 0, 1, 2, 9},   {-4, -6, -8, -9, 3, 5, 7, 8},
    {-3, -5, -7, -9, 2, 4, 6, 8}};

inline uint8_t Clamp8(int v) { return v < 0 ? 0 : (v > 255 ? 255 : (uint8_t)v); }

// 写入一个像素（px 为 4x4 行优先，pos = y*4 + x；通道顺序 R,G,B,A）
inline void SetRGB(uint8_t* px, int pos, int r, int g, int b) {
    px[pos * 4 + 0] = (uint8_t)r;
    px[pos * 4 + 1] = (uint8_t)g;
    px[pos * 4 + 2] = (uint8_t)b;
    px[pos * 4 + 3] = 255;
}

// 解码 8 字节 ETC2 RGB 块 → px（行优先 4x4 RGBA，alpha 先置 255）
void DecodeColorBlock(const uint8_t* d, uint8_t* px) {
    uint16_t j = (uint16_t)((d[6] << 8) | d[7]);   // 低 16 位：2-bit 索引的低位平面
    uint32_t k = (uint32_t)((d[4] << 8) | d[5]);   // 高 16 位：2-bit 索引的高位平面
    uint8_t c[2][3] = {};

    if (d[3] & 2) {
        // differential（或 ETC2 扩展模式）
        int r = d[0] & 0xf8;
        int dr = ((d[0] << 3) & 0x18) - ((d[0] << 3) & 0x20);
        int g = d[1] & 0xf8;
        int dg = ((d[1] << 3) & 0x18) - ((d[1] << 3) & 0x20);
        int b = d[2] & 0xf8;
        int db = ((d[2] << 3) & 0x18) - ((d[2] << 3) & 0x20);
        if (r + dr < 0 || r + dr > 255) {
            // T 模式
            c[0][0] = (uint8_t)(((d[0] << 3) & 0xc0) | ((d[0] << 4) & 0x30) | ((d[0] >> 1) & 0xc) | (d[0] & 3));
            c[0][1] = (uint8_t)((d[1] & 0xf0) | (d[1] >> 4));
            c[0][2] = (uint8_t)((d[1] & 0x0f) | (d[1] << 4));
            c[1][0] = (uint8_t)((d[2] & 0xf0) | (d[2] >> 4));
            c[1][1] = (uint8_t)((d[2] & 0x0f) | (d[2] << 4));
            c[1][2] = (uint8_t)((d[3] & 0xf0) | (d[3] >> 4));
            const uint8_t dd = kDistanceTable[((d[3] >> 1) & 6) | (d[3] & 1)];
            uint8_t cs[4][3];
            cs[0][0] = c[0][0]; cs[0][1] = c[0][1]; cs[0][2] = c[0][2];
            for (int ch = 0; ch < 3; ch++) {
                cs[1][ch] = Clamp8(c[1][ch] + dd);
                cs[2][ch] = c[1][ch];
                cs[3][ch] = Clamp8(c[1][ch] - dd);
            }
            k <<= 1;
            for (int i = 0; i < 16; i++, j >>= 1, k >>= 1) {
                int idx = (int)((k & 2) | (j & 1));
                int pos = kWriteOrder[i];
                SetRGB(px, pos, cs[idx][0], cs[idx][1], cs[idx][2]);
            }
        } else if (g + dg < 0 || g + dg > 255) {
            // H 模式
            c[0][0] = (uint8_t)(((d[0] << 1) & 0xf0) | ((d[0] >> 3) & 0xf));
            c[0][1] = (uint8_t)(((d[0] << 5) & 0xe0) | (d[1] & 0x10));
            c[0][1] |= (uint8_t)(c[0][1] >> 4);
            c[0][2] = (uint8_t)((d[1] & 8) | ((d[1] << 1) & 6) | (d[2] >> 7));
            c[0][2] |= (uint8_t)(c[0][2] << 4);
            c[1][0] = (uint8_t)(((d[2] << 1) & 0xf0) | ((d[2] >> 3) & 0xf));
            c[1][1] = (uint8_t)(((d[2] << 5) & 0xe0) | ((d[3] >> 3) & 0x10));
            c[1][1] |= (uint8_t)(c[1][1] >> 4);
            c[1][2] = (uint8_t)(((d[3] << 1) & 0xf0) | ((d[3] >> 3) & 0xf));
            uint8_t dd = (uint8_t)((d[3] & 4) | ((d[3] << 1) & 2));
            if (c[0][0] > c[1][0] ||
                (c[0][0] == c[1][0] &&
                 (c[0][1] > c[1][1] || (c[0][1] == c[1][1] && c[0][2] >= c[1][2]))))
                ++dd;
            dd = kDistanceTable[dd];
            uint8_t cs[4][3];
            for (int ch = 0; ch < 3; ch++) {
                cs[0][ch] = Clamp8(c[0][ch] + dd);
                cs[1][ch] = Clamp8(c[0][ch] - dd);
                cs[2][ch] = Clamp8(c[1][ch] + dd);
                cs[3][ch] = Clamp8(c[1][ch] - dd);
            }
            k <<= 1;
            for (int i = 0; i < 16; i++, j >>= 1, k >>= 1) {
                int idx = (int)((k & 2) | (j & 1));
                int pos = kWriteOrder[i];
                SetRGB(px, pos, cs[idx][0], cs[idx][1], cs[idx][2]);
            }
        } else if (b + db < 0 || b + db > 255) {
            // planar 模式
            c[0][0] = (uint8_t)(((d[0] << 1) & 0xfc) | ((d[0] >> 5) & 3));
            c[0][1] = (uint8_t)(((d[0] << 7) & 0x80) | (d[1] & 0x7e) | (d[0] & 1));
            c[0][2] = (uint8_t)(((d[1] << 7) & 0x80) | ((d[2] << 2) & 0x60) | ((d[2] << 3) & 0x18) | ((d[3] >> 5) & 4));
            c[0][2] |= (uint8_t)(c[0][2] >> 6);
            c[1][0] = (uint8_t)(((d[3] << 1) & 0xf8) | ((d[3] << 2) & 4) | ((d[3] >> 5) & 3));
            c[1][1] = (uint8_t)((d[4] & 0xfe) | (d[4] >> 7));
            c[1][2] = (uint8_t)(((d[4] << 7) & 0x80) | ((d[5] >> 1) & 0x7c));
            c[1][2] |= (uint8_t)(c[1][2] >> 6);
            c[2][0] = (uint8_t)(((d[5] << 5) & 0xe0) | ((d[6] >> 3) & 0x1c) | ((d[5] >> 1) & 3));
            c[2][1] = (uint8_t)(((d[6] << 3) & 0xf8) | ((d[7] >> 5) & 0x6) | ((d[6] >> 4) & 1));
            c[2][2] = (uint8_t)((d[7] << 2) | ((d[7] >> 4) & 3));
            for (int y = 0, i = 0; y < 4; y++) {
                for (int x = 0; x < 4; x++, i++) {
                    int rr = Clamp8((x * (c[1][0] - c[0][0]) + y * (c[2][0] - c[0][0]) + 4 * c[0][0] + 2) >> 2);
                    int gg = Clamp8((x * (c[1][1] - c[0][1]) + y * (c[2][1] - c[0][1]) + 4 * c[0][1] + 2) >> 2);
                    int bb = Clamp8((x * (c[1][2] - c[0][2]) + y * (c[2][2] - c[0][2]) + 4 * c[0][2] + 2) >> 2);
                    SetRGB(px, i, rr, gg, bb);
                }
            }
        } else {
            // 普通 differential
            const uint8_t code[2] = {(uint8_t)(d[3] >> 5), (uint8_t)((d[3] >> 2) & 7)};
            const uint8_t* table = kSubblockTable[d[3] & 1];
            uint8_t base[2][3];
            base[0][0] = (uint8_t)(r | (r >> 5));
            base[0][1] = (uint8_t)(g | (g >> 5));
            base[0][2] = (uint8_t)(b | (b >> 5));
            base[1][0] = (uint8_t)((r + dr) | ((r + dr) >> 5));
            base[1][1] = (uint8_t)((g + dg) | ((g + dg) >> 5));
            base[1][2] = (uint8_t)((b + db) | ((b + db) >> 5));
            for (int i = 0; i < 16; i++, j >>= 1, k >>= 1) {
                int s = table[i];
                int m = kModifierTable[code[s]][j & 1];
                if (k & 1) m = -m;
                int pos = kWriteOrder[i];
                SetRGB(px, pos, Clamp8(base[s][0] + m), Clamp8(base[s][1] + m), Clamp8(base[s][2] + m));
            }
        }
    } else {
        // individual（diff bit == 0）
        const uint8_t code[2] = {(uint8_t)(d[3] >> 5), (uint8_t)((d[3] >> 2) & 7)};
        const uint8_t* table = kSubblockTable[d[3] & 1];
        uint8_t base[2][3];
        base[0][0] = (uint8_t)((d[0] & 0xf0) | (d[0] >> 4));
        base[1][0] = (uint8_t)((d[0] & 0x0f) | (d[0] << 4));
        base[0][1] = (uint8_t)((d[1] & 0xf0) | (d[1] >> 4));
        base[1][1] = (uint8_t)((d[1] & 0x0f) | (d[1] << 4));
        base[0][2] = (uint8_t)((d[2] & 0xf0) | (d[2] >> 4));
        base[1][2] = (uint8_t)((d[2] & 0x0f) | (d[2] << 4));
        for (int i = 0; i < 16; i++, j >>= 1, k >>= 1) {
            int s = table[i];
            int m = kModifierTable[code[s]][j & 1];
            if (k & 1) m = -m;
            int pos = kWriteOrder[i];
            SetRGB(px, pos, Clamp8(base[s][0] + m), Clamp8(base[s][1] + m), Clamp8(base[s][2] + m));
        }
    }
}

inline uint64_t Be64(const uint8_t* p) {
    return ((uint64_t)p[0] << 56) | ((uint64_t)p[1] << 48) | ((uint64_t)p[2] << 40) | ((uint64_t)p[3] << 32) |
           ((uint64_t)p[4] << 24) | ((uint64_t)p[5] << 16) | ((uint64_t)p[6] << 8) | (uint64_t)p[7];
}

// 解码 8 字节 EAC alpha 块，写入 px 各像素 alpha
void DecodeAlphaBlock(const uint8_t* d, uint8_t* px) {
    if (d[1] & 0xf0) {
        const int multiplier = d[1] >> 4;
        const int8_t* table = kAlphaModTable[d[1] & 0xf];
        uint64_t l = Be64(d);
        for (int i = 0; i < 16; i++, l >>= 3) {
            int v = d[0] + multiplier * table[l & 7];
            px[kWriteOrderRev[i] * 4 + 3] = Clamp8(v);
        }
    } else {
        // multiplier == 0：所有像素恒等于 base
        for (int i = 0; i < 16; i++) px[i * 4 + 3] = d[0];
    }
}

}  // namespace

bool Etc2DecodeRgba8(const uint8_t* data, size_t size, int w, int h, std::vector<uint8_t>& out) {
    if (!data || w <= 0 || h <= 0 || w > 16384 || h > 16384) return false;
    const int bw = (w + 3) / 4, bh = (h + 3) / 4;
    const size_t need = (size_t)bw * (size_t)bh * 16;
    if (size < need) return false;
    out.assign((size_t)w * (size_t)h * 4, 0);
    uint8_t px[16 * 4];
    for (int by = 0; by < bh; by++) {
        for (int bx = 0; bx < bw; bx++) {
            const uint8_t* blk = data + ((size_t)by * bw + bx) * 16;
            DecodeColorBlock(blk + 8, px);
            DecodeAlphaBlock(blk, px);
            for (int row = 0; row < 4; row++) {
                int y = by * 4 + row;
                if (y >= h) break;
                for (int col = 0; col < 4; col++) {
                    int x = bx * 4 + col;
                    if (x >= w) break;
                    const uint8_t* s = px + (row * 4 + col) * 4;
                    uint8_t* dst = out.data() + ((size_t)y * w + x) * 4;
                    dst[0] = s[0]; dst[1] = s[1]; dst[2] = s[2]; dst[3] = s[3];
                }
            }
        }
    }
    return true;
}