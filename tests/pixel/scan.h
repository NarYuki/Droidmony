// Read-only checks on a synthetic image or an explicitly selected test page.
// Keep three rows of brightness sums. Ignore padding and alpha.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#if defined(__aarch64__)
#include <arm_neon.h>
#endif
namespace pixel_scan {

struct Counts {
    uint32_t pixels = 0, dark = 0, bright = 0, blackDot = 0, whiteDot = 0;
    uint32_t change = 0;
};

static inline uint16_t value(const uint8_t *p, bool ten) {
    if (!ten)
        return uint16_t(p[0] + p[1] + p[2]);
    uint32_t v;
    memcpy(&v, p, 4);
    return uint16_t(((v >> 2) & 255) + ((v >> 12) & 255) + ((v >> 22) & 255));
}
static void row(const uint8_t *src, uint16_t *y, int width, bool ten) {
    int x = 0;
#if defined(__aarch64__)
    if (!ten)
        for (; x + 16 <= width; x += 16) {
            uint8x16x4_t c = vld4q_u8(src + x * 4);
            auto q = vaddl_u8(vget_low_u8(c.val[0]), vget_low_u8(c.val[1]));
            auto r = vaddl_high_u8(c.val[0], c.val[1]);
            vst1q_u16(y + x, vaddw_u8(q, vget_low_u8(c.val[2])));
            vst1q_u16(y + x + 8, vaddw_high_u8(r, c.val[2]));
        }
#endif
    for (; x < width; x++)
        y[x] = value(src + x * 4, ten);
}

static inline void dot(Counts &s, const uint16_t *a, const uint16_t *b, const uint16_t *c, int i) {
    if (b[i] < 60 && b[i - 1] > 630 && b[i + 1] > 630 && a[i - 1] > 630 && a[i] > 630 && a[i + 1] > 630 &&
        c[i - 1] > 630 && c[i] > 630 && c[i + 1] > 630)
        s.blackDot++;
    if (b[i] > 725 && b[i - 1] < 275 && b[i + 1] < 275 && a[i - 1] < 275 && a[i] < 275 && a[i + 1] < 275 &&
        c[i - 1] < 275 && c[i] < 275 && c[i + 1] < 275)
        s.whiteDot++;
}

static Counts inspect(const void *data, int width, int height, int stride, bool ten = false) {
    Counts s;
    if (!data || width < 80 || width > 4096 || height < 80 || height > 8192 || stride < width || stride > 16384)
        return s;
    alignas(64) uint16_t rows[3][4096];
    const int lo = width / 40, hi = width * 19 / 20, top = height * 23 / 100, end = height * 92 / 100;
    auto read = [&](int i) { row((const uint8_t *)data + (size_t)i * stride * 4, rows[i % 3], width, ten); };
    read(top - 1);
    read(top);
    s.pixels = (hi - lo) * (end - top);
#if defined(__aarch64__)
    uint32x4_t dark = {}, bright = {}, mix = {};
#endif
    for (int y = top; y < end; y++) {
        read(y + 1);
        const uint16_t *a = rows[(y - 1) % 3], *b = rows[y % 3], *c = rows[(y + 1) % 3];
        int x = lo;
#if defined(__aarch64__)
        for (; x + 8 <= hi; x += 8) {
            uint16x8_t v = vld1q_u16(b + x), prev = vld1q_u16(b + x - 1);
            dark = vpadalq_u16(dark, vshrq_n_u16(vcltq_u16(v, vdupq_n_u16(18)), 15));
            bright = vpadalq_u16(bright, vshrq_n_u16(vcgtq_u16(v, vdupq_n_u16(690)), 15));
            auto neg = vandq_u16(vcltq_u16(v, vdupq_n_u16(60)), vcgtq_u16(prev, vdupq_n_u16(630)));
            auto pos = vandq_u16(vcgtq_u16(v, vdupq_n_u16(725)), vcltq_u16(prev, vdupq_n_u16(275)));
            if (vmaxvq_u16(vorrq_u16(pos, neg)))
                for (int k = 0; k < 8; k++)
                    dot(s, a, b, c, x + k);
            mix = vmlaq_n_u32(vreinterpretq_u32_u16(v), mix, 65599u);
        }
#endif
        for (; x < hi; x++) {
            s.dark += b[x] < 18;
            s.bright += b[x] > 690;
            dot(s, a, b, c, x);
            s.change = s.change * 65599u + b[x];
        }
    }
#if defined(__aarch64__)
    s.dark += vaddvq_u32(dark);
    s.bright += vaddvq_u32(bright);
    alignas(16) uint32_t parts[4];
    vst1q_u32(parts, mix);
    for (auto i : parts)
        s.change = s.change * 65599u + i;
#endif
    return s;
}
} // namespace pixel_scan
