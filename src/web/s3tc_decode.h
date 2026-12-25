#ifndef COD2_WEB_S3TC_DECODE_H
#define COD2_WEB_S3TC_DECODE_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { WEB_BC1_RGB = 0x83f0, WEB_BC1_RGBA, WEB_BC2, WEB_BC3 };

static void Web_Unpack565(unsigned int word, uint8_t rgba[4])
{
    unsigned int red = word >> 11, green = (word >> 5) & 63, blue = word & 31;
    rgba[0] = (red << 3) | (red >> 2);
    rgba[1] = (green << 2) | (green >> 4);
    rgba[2] = (blue << 3) | (blue >> 2);
    rgba[3] = 255;
}

/* Six-bit interpolation weights reproduce the hardware palette, including rounding. */
static uint8_t Web_BlendEndpoints(unsigned int a, unsigned int b, unsigned int weight)
{
    return ((64 - weight) * a + weight * b + 32) >> 6;
}

static void Web_DecodeBlock(const uint8_t *block, unsigned int format,
                            uint8_t *dst, size_t stride, int cols, int rows)
{
    const int bc1 = format <= WEB_BC1_RGBA;
    const uint8_t *rgb = block + (bc1 ? 0 : 8);
    unsigned int a = rgb[0] | (rgb[1] << 8), b = rgb[2] | (rgb[3] << 8);
    uint8_t colors[4][4] = {{0}};
    uint8_t alpha[8];
    uint64_t alphaBits = 0;
    Web_Unpack565(a, colors[0]);
    Web_Unpack565(b, colors[1]);
    for (int c = 0; c < 3; ++c) {
        if (bc1 && a <= b) {
            colors[2][c] = Web_BlendEndpoints(colors[0][c], colors[1][c], 32);
        } else {
            colors[2][c] = Web_BlendEndpoints(colors[0][c], colors[1][c], 21);
            colors[3][c] = Web_BlendEndpoints(colors[0][c], colors[1][c], 43);
        }
    }
    colors[2][3] = 255;
    colors[3][3] = (format == WEB_BC1_RGBA && a <= b) ? 0 : 255;
    if (format == WEB_BC3) {
        alpha[0] = block[0];
        alpha[1] = block[1];
        int steps = alpha[0] > alpha[1] ? 7 : 5;
        for (int i = 1; i < steps; ++i)
            alpha[i+1] = Web_BlendEndpoints(alpha[0], alpha[1], (64*i + steps/2) / steps);
        if (steps == 5) {
            alpha[6] = 0;
            alpha[7] = 255;
        }
        for (int i = 0; i < 6; ++i)
            alphaBits |= (uint64_t)block[i+2] << (8*i);
    }
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < cols; ++x) {
            int pixel = 4*y+x;
            uint8_t *out = dst + y*stride + 4*x;
            memcpy(out, colors[(rgb[4+y] >> (2*x)) & 3], 4);
            if (format == WEB_BC2)
                out[3] = ((block[pixel/2] >> (4*(pixel&1))) & 15) * 17;
            else if (format == WEB_BC3)
                out[3] = alpha[(alphaBits >> (3*pixel)) & 7];
        }
    }
}

/* Decode one upload, including partial edge blocks and every volume slice. */
static uint8_t *Web_DecodeS3TC(unsigned int format, int width, int height, int depth,
                               int size, const uint8_t *src)
{
    if (!src || width < 1 || height < 1 || depth < 1 || size < 0 ||
        (size_t)width > SIZE_MAX / 4 / (size_t)height / (size_t)depth)
        return NULL;
    size_t blockSize = format <= WEB_BC1_RGBA ? 8 : 16;
    size_t cols = ((size_t)width + 3) / 4, rows = ((size_t)height + 3) / 4;
    if (cols > (size_t)size / blockSize / rows / (size_t)depth)
        return NULL;
    size_t stride = (size_t)width * 4;
    uint8_t *pixels = malloc(stride * height * depth);
    if (!pixels) return NULL;
    for (int z = 0; z < depth; ++z) {
        for (size_t y = 0; y < rows; ++y) {
            for (size_t x = 0; x < cols; ++x, src += blockSize) {
                size_t offset = ((size_t)z * height + 4*y) * stride + 16*x;
                int w = width - (int)(4*x), h = height - (int)(4*y);
                Web_DecodeBlock(src, format, pixels+offset, stride, w < 4 ? w : 4, h < 4 ? h : 4);
            }
        }
    }
    return pixels;
}

#endif
