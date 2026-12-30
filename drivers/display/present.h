// Mali has no KGSL timeline. Wait for the Android release acknowledgement
// before returning -1 (already signalled) to HarmonyOS.
#pragma once
#include <pthread.h>
#include <stdint.h>
#include <time.h>

namespace msh_gpu {
// Serialize both sources with the display mutex. A delayed host callback
// after wake must not move the clock behind the last synthetic vblank.
class VBlankClock {
    uint64_t received = 0;
    uint64_t delivered = 0;
public:
    uint64_t next(uint64_t now, uint64_t host) {
        if (!host && (now <= received || now - received <= 200000000)) return 0;
        received = now;
        uint64_t stamp = host ? host : now;
        if (stamp <= delivered) return 0;
        delivered = stamp;
        return stamp;
    }
};

// One instance per display connection. All operations use the same queue
// mutex. Disconnect is terminal. A new composer process gets fresh state.
// Join waiters before destroying this object.
class Present {
    pthread_cond_t wake{};
    bool ready = false;
    bool closed = false;
    uint64_t completed = 0;
    uint64_t pending = 0;

public:
    Present() {
        pthread_condattr_t attr;
        if (pthread_condattr_init(&attr) == 0) {
            ready = pthread_condattr_setclock(&attr, CLOCK_MONOTONIC) == 0 &&
                    pthread_cond_init(&wake, &attr) == 0;
            pthread_condattr_destroy(&attr);
        }
        closed = !ready;
    }
    ~Present() { if (ready) pthread_cond_destroy(&wake); }
    Present(const Present&) = delete;
    Present& operator=(const Present&) = delete;
    bool disconnected() const { return closed; }

    void disconnect() {
        if (closed) return;
        closed = true;
        pthread_cond_broadcast(&wake);
    }
    // SurfaceControl callbacks can complete out of order. Never release a
    // buffer on the strength of an acknowledgement for a later frame.
    void finish(uint64_t seq) {
        if (closed || seq <= completed) return;
        const auto distance = seq - completed;
        if (distance > 64) { disconnect(); return; }
        pending |= uint64_t{1} << (distance - 1);
        if (!(pending & 1)) return;
        do {
            ++completed;
            pending >>= 1;
        } while (pending & 1);
        pthread_cond_broadcast(&wake);
    }
    // Frame 0 means no submissions. A closed connection cannot release any
    // frame, even one that was submitted before the disconnect.
    bool wait(pthread_mutex_t &lock, uint64_t seq, unsigned timeout_ms = 2500) {
        if (closed || completed >= seq || !timeout_ms) return !closed && completed >= seq;
        timespec deadline{};
        if (clock_gettime(CLOCK_MONOTONIC, &deadline) != 0) return false;
        deadline.tv_sec += timeout_ms / 1000;
        deadline.tv_nsec += (timeout_ms % 1000) * 1000000L;
        if (deadline.tv_nsec >= 1000000000L) {
            deadline.tv_nsec -= 1000000000L;
            ++deadline.tv_sec;
        }
        while (!closed && completed < seq)
            if (pthread_cond_timedwait(&wake, &lock, &deadline) != 0) break;
        return !closed && completed >= seq;
    }
};
} // namespace msh_gpu
