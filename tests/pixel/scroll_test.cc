#include "scroll.h"
#include <assert.h>
#include <stdio.h>
#include <vector>

using pixel_scroll::Profile;
static uint32_t shade(int y, int dx, bool ten) {
    unsigned n = unsigned(y + 16384) * 47663u;
    unsigned s = 32 + ((n ^ (n >> 5) ^ (n >> 13)) + unsigned(dx)) % 156;
    if (ten) return 0xc0000000u + (s << 2) + (s << 12) + (s << 22);
    return 0xff000000u + 0x10101u * s;
}
static void trial(int w, int h, int stride, bool ten) {
    Profile p, q;
    std::vector<uint32_t> buffer(size_t(h) * stride, 0);
    auto fill = [&](int n) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                buffer[size_t(y) * stride + x] = shade(y - n, x / 80, ten);
    };
    fill(0);
    assert(p.build(buffer.data(), w, h, stride, ten));
    assert(!q.match(p).quality);
    for (int d : {0, 1, 2, 6, 35, 92, 127, 128, -128, -127, -54, -7, -2, -1}) {
        fill(d);
        assert(q.build(buffer.data(), w, h, stride, ten));
        auto m = q.match(p);
        assert(m.pixels == d && m.quality == 100);
        if (d && d != 128 && d != -128) {
            // Alter a two-row strip. Matching should still favour the true shift.
            memset(buffer.data() + size_t(h / 2) * stride, 0, 8 * w);
            assert(q.build(buffer.data(), w, h, stride, ten));
            m = q.match(p);
            assert(m.pixels == d && m.quality >= 75);
        }
    }
    memset(buffer.data(), 255, buffer.size() * 4);
    assert(p.build(buffer.data(), w, h, stride, ten));
    assert(p.match(p).quality == 0);
    assert(!p.build(buffer.data(), w, h, w - 1));
    assert(!p.build(nullptr, w, h, w));
    assert(!p.build(buffer.data(), w, 4097, stride));
    assert(!p.build(buffer.data(), w, 479, stride));
    assert(!p.match(q).quality);
}
int main() {
    trial(160,480,161,false);
    trial(391,817,428,true);
    trial(1344,2992,1344,false);
    trial(621,4096,624,true);
    puts("scroll: positive/negative motion, repeats, outliers, 8/10-bit, odd strides OK");
}
