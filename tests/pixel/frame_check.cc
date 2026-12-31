// Diagnostic build only. It never opens any device or writes a frame.
// Arm and disarm it in an isolated test around one controlled animation.
#include <android/hardware_buffer.h>
#include <android/log.h>
#include <pthread.h>
#include <time.h>
#include "scan.h"
#include "scroll.h"

namespace {
using Ns = unsigned long long;
static Ns now() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return Ns(ts.tv_sec) * 1000000000 + ts.tv_nsec;
}
struct Scan {
    Ns start, first, last, sum, slowest;
    unsigned calls, good, skip, failed, repeated, black, white, withDot, largest, peakDark, peakBright;
    unsigned prev, mindark, maxdark, minbright, maxbright, lastDark, lastBright;
};
static Scan s;
static bool scroll;
static pixel_scroll::Profile profiles[2];
static unsigned up, down, still, unsure, peak;
static int totalShift;
static Ns lockNs, profileNs, matchNs;
static void step(void *data, int w, int h, int stride, bool ten, Ns seq) {
    auto &cur = profiles[s.good & 1];
    Ns start = now();
    bool valid = cur.build(data, w, h, stride, ten);
    const Ns built = now();
    profileNs += built - start;
    if (!valid) {
        ++s.skip;
        return;
    }
    if (s.good) {
        auto q = cur.match(profiles[1 - (s.good & 1)]);
        matchNs += now() - built;
        __android_log_print(ANDROID_LOG_INFO, "PixelShift", "%llu %d %u", seq, q.pixels, q.quality);
        if (q.quality < 50) ++unsure;
        else {
            if (q.pixels < 0) ++up;
            else if (q.pixels > 0) ++down;
            else ++still;
            totalShift += q.pixels;
            unsigned mag = unsigned(q.pixels < 0 ? -q.pixels : q.pixels);
            if (mag > peak) peak = mag;
        }
    }
    ++s.good;
}
static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
static bool armed;
static void report() {
    if (scroll) {
        if (s.good)
            __android_log_print(ANDROID_LOG_INFO, "PixelCheck",
                                "costUs lock=%llu profile=%llu match=%llu",
                                lockNs / 1000 / s.good, profileNs / 1000 / s.good, matchNs / 1000 / s.good);
        __android_log_print(ANDROID_LOG_INFO, "PixelCheck",
                            "scroll frames=%u inspected=%u skipped=%u failed=%u first=%llu last=%llu "
                            "up=%u down=%u still=%u unsure=%u max=%u total=%d meanUs=%llu maxUs=%llu",
                            s.calls, s.good, s.skip, s.failed, s.first, s.last, up, down, still, unsure,
                            peak, totalShift, s.good ? s.sum / 1000 / s.good : 0, s.slowest / 1000);
        memset(profiles[0].samples, 0, sizeof(profiles[0].samples));
        memset(profiles[1].samples, 0, sizeof(profiles[1].samples));
        return;
    }
    __android_log_print(ANDROID_LOG_INFO, "PixelCheck",
                        "done frames=%u inspected=%u skipped=%u failed=%u first=%llu last=%llu "
                        "same=%u black=%u white=%u marked=%u peak=%u dark=%u..%u bright=%u..%u "
                        "jump=%u,%u meanUs=%llu maxUs=%llu",
                        s.calls, s.good, s.skip, s.failed, s.first, s.last, s.repeated, s.black, s.white,
                        s.withDot, s.largest, s.mindark, s.maxdark, s.minbright, s.maxbright, s.peakDark,
                        s.peakBright, s.good ? s.sum / 1000 / s.good : 0, s.slowest / 1000);
}
static unsigned higher(unsigned a, unsigned b) { return a > b ? a : b; }
static unsigned diff(unsigned a, unsigned b) { return a > b ? a - b : b - a; }
} // namespace

extern "C" __attribute__((visibility("default"))) void Java_moe_n4tsu_ash_Main_testScan(void *, void *,
                                                                                        int enable) {
    pthread_mutex_lock(&m);
    if (armed)
        report();
    if (enable) {
        s = {};
        scroll = enable == 2;
        up = down = still = unsure = peak = 0;
        totalShift = 0;
        lockNs = profileNs = matchNs = 0;
        s.start = now();
        __android_log_print(ANDROID_LOG_INFO, "PixelCheck", "start");
    }
    __atomic_store_n(&armed, enable != 0, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&m);
}

extern "C" void pixel_check_buffer(void *object, unsigned long long seq, int w, int h) {
    if (!__atomic_load_n(&armed, __ATOMIC_ACQUIRE))
        return;
    pthread_mutex_lock(&m);
    if (!armed) {
        pthread_mutex_unlock(&m);
        return;
    }
    auto t = now();
    if (s.calls >= 1600 || t - s.start >= 20000000000ull) {
        report();
        __atomic_store_n(&armed, false, __ATOMIC_RELEASE);
        pthread_mutex_unlock(&m);
        return;
    }
    ++s.calls;
    if (s.calls == 1)
        s.first = seq;
    s.last = seq;
    auto *buffer = (AHardwareBuffer *)object;
    AHardwareBuffer_Desc d{};
    if (buffer)
        AHardwareBuffer_describe(buffer, &d);
    bool ten = d.format == AHARDWAREBUFFER_FORMAT_R10G10B10A2_UNORM;
    if (!buffer || w < 80 || h < 80 || d.width < unsigned(w) || d.height < unsigned(h) || d.layers != 1 ||
        d.stride < d.width || d.stride > 16384 || !(d.usage & AHARDWAREBUFFER_USAGE_CPU_READ_MASK) ||
        (d.usage & AHARDWAREBUFFER_USAGE_PROTECTED_CONTENT) ||
        (d.format != AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM &&
         d.format != AHARDWAREBUFFER_FORMAT_R8G8B8X8_UNORM && !ten)) {
        if (!s.skip)
            __android_log_print(ANDROID_LOG_INFO, "PixelCheck",
                                "skip crop=%dx%d size=%ux%u stride=%u format=%u", w, h, d.width, d.height,
                                d.stride, d.format);
        s.skip++;
    } else {
        void *data = nullptr;
        ARect rect{w * 9 / 100, h * 26 / 100, (w * 24 / 100) + 16, h * 90 / 100};
        if (AHardwareBuffer_lock(buffer, AHARDWAREBUFFER_USAGE_CPU_READ_RARELY, -1,
                                 scroll ? &rect : nullptr, &data)) {
            s.failed++;
        } else if (scroll) {
            lockNs += now() - t;
            step(data, w, h, int(d.stride), ten, seq);
            if (AHardwareBuffer_unlock(buffer, nullptr)) ++s.failed;
            auto elapsed = now() - t;
            s.sum += elapsed;
            if (elapsed > s.slowest) s.slowest = elapsed;
        } else {
            auto q = pixel_scan::inspect(data, w, h, int(d.stride), ten);
            int err = AHardwareBuffer_unlock(buffer, nullptr);
            auto elapsed = now() - t;
            if (err || !q.pixels)
                s.failed++;
            else {
                if (!s.good) {
                    __android_log_print(ANDROID_LOG_INFO, "PixelCheck",
                                        "scan %dx%d format=%u stride=%u pixels=%u", w, h, d.format, d.stride,
                                        q.pixels);
                    s.mindark = q.dark;
                    s.minbright = q.bright;
                } else {
                    if (q.change == s.prev)
                        s.repeated++;
                    s.peakDark = higher(s.peakDark, diff(q.dark, s.lastDark));
                    s.peakBright = higher(s.peakBright, diff(q.bright, s.lastBright));
                }
                if (q.dark < s.mindark)
                    s.mindark = q.dark;
                if (q.bright < s.minbright)
                    s.minbright = q.bright;
                s.maxdark = higher(s.maxdark, q.dark);
                s.maxbright = higher(s.maxbright, q.bright);
                s.lastDark = q.dark;
                s.lastBright = q.bright;
                s.prev = q.change;
                s.black += q.blackDot;
                s.white += q.whiteDot;
                s.withDot += bool(q.blackDot || q.whiteDot);
                s.largest = higher(s.largest, q.blackDot + q.whiteDot);
                s.sum += elapsed;
                if (elapsed > s.slowest)
                    s.slowest = elapsed;
                s.good++;
            }
        }
    }
    pthread_mutex_unlock(&m);
}
