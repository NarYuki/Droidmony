// Diagnostic only. Estimate *vertical* motion of opaque lists from four
// narrow strips in the central part of the window. Do not retain any image.
// The sign is positive when a row moves toward the bottom of the screen.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#if defined(__aarch64__)
#include <arm_neon.h>
#endif
namespace pixel_scroll {
struct Shift {
    int pixels = 0;
    unsigned quality = 0;  // reduction in error over a different alignment
};
struct Profile {
    static constexpr int limit = 128, extent = 4096;
    int w = 0, h = 0, count = 0;
    // For each row combine two samples from the icon and two from the title.
    // 2 bytes per row, independent of the incoming pixel stride.
    alignas(64) uint8_t samples[extent * 2]{};

    bool build(const void *src, int width, int height, int stride, bool ten = false) {
        count = 0;
        if (!src || width < 160 || width > 8192 || stride < width || stride > 16384 ||
            height < 480 || height > extent) return false;
        w = width;
        h = height;
        int loc[] = {w * 9 / 100, w * 12 / 100, w * 20 / 100, w * 24 / 100};
        for (int y = h * 26 / 100; y < h * 90 / 100; y++) {
            const auto *p = static_cast<const uint8_t *>(src) + size_t(y) * stride * 4;
            auto band = [&](int x) {
                unsigned total = 0;
                const uint8_t *q = p + 4 * x;
#if defined(__aarch64__)
                if (!ten) {
                    auto c = vld4q_u8(q);
                    auto r = vpaddlq_u8(c.val[0]), g = vpaddlq_u8(c.val[1]), b = vpaddlq_u8(c.val[2]);
                    auto rg = vaddq_u16(r, g), gb = vaddq_u16(g, b);
                    return unsigned(vaddvq_u16(vaddq_u16(rg, gb)));
                }
#endif
                for (int j = 0; j < 16; j++, q += 4) {
                    uint32_t c;
                    memcpy(&c, q, 4);
                    if (ten)
                        total += ((c >> 2) & 255) + 2 * ((c >> 12) & 255) + ((c >> 22) & 255);
                    else
                        total += (c & 255) + 2 * ((c >> 8) & 255) + ((c >> 16) & 255);
                }
                return total;
            };
            samples[2 * count] = uint8_t((band(loc[0]) + band(loc[1])) >> 7);
            samples[2 * count + 1] = uint8_t((band(loc[2]) + band(loc[3])) >> 7);
            count++;
        }
        return true;
    }
    static unsigned distance(const uint8_t *a, const uint8_t *b, int n) {
        unsigned total = 0;
        int i = 0;
#if defined(__aarch64__)
        uint32x4_t sum = {};
        for (; i + 16 <= n; i += 16) {
            uint8x16_t delta = vabdq_u8(vld1q_u8(a + i), vld1q_u8(b + i));
            sum = vpadalq_u16(sum, vpaddlq_u8(delta));
        }
        total = vaddvq_u32(sum);
#endif
        for (; i < n; i++)
            total += a[i] < b[i] ? b[i] - a[i] : a[i] - b[i];
        return total;
    }

    Shift match(const Profile &prev) const {
        if (count <= 2 * limit || count != prev.count || w != prev.w || h != prev.h) return {};
        const int n = 2 * (count - 2 * limit);
        unsigned errors[2 * limit + 1];
        int best = 0;
        for (int d = -limit; d <= limit; d++) {
            auto v = distance(prev.samples + 2 * limit, samples + 2 * (limit + d), n);
            errors[d + limit] = v;
            if (v < errors[best] || (v == errors[best] && d == 0)) best = d + limit;
        }
        unsigned second = ~0u;
        // Ignore adjacent positions to tolerate sub-pixel antialiasing.
        for (int i = 0; i <= 2 * limit; i++)
            if ((i + 2 < best || i > best + 2) && errors[i] < second) second = errors[i];
        if (!second || second <= errors[best]) return {};
        return {best - limit, (second - errors[best]) * 100 / second};
    }
};
} // namespace pixel_scroll
