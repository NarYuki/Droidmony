// clang++ -std=c++17 -pthread tests/present_test.cc && ./a.out
#include "../drivers/display/present.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <initializer_list>
#include <thread>
#include <type_traits>

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
using msh_gpu::Present;
static_assert(!std::is_copy_constructible_v<Present> && !std::is_move_constructible_v<Present>);

int main() {
    pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
    int errors = 0;
    auto check = [&](bool valid, const char *name) {
        if (!valid) { std::fprintf(stderr,"FAIL %s\n",name); ++errors; }
    };
    msh_gpu::VBlankClock vsync;
    check(vsync.next(300000000, 292000000)==292000000, "first host pulse");
    check(vsync.next(299999999, 0)==0, "stale watchdog observation");
    check(vsync.next(500000000, 0)==0, "watchdog timeout boundary");
    check(vsync.next(500000001, 0)==500000001, "idle pulse");
    check(vsync.next(501000000, 493000000)==0, "pre-wake host pulse");
    check(vsync.next(509000000, 501000000)==501000000, "resumed host pulse");
    check(vsync.next(509100000, 501000000)==0, "duplicate host pulse");
    for (uint64_t i=1; i<50000; ++i) {
        auto t=501000000+i*8333333;
        check(vsync.next(t+10000000, t)==t, "host pulse");
        check(vsync.next(t+10000001, 0)==0, "no duplicate idle pulse");
    }

    Present p;
    pthread_mutex_lock(&mutex);
    check(p.wait(mutex, 0), "no frame");
    check(!p.wait(mutex, 1, 0), "poll only");
    auto before = Clock::now();
    check(!p.wait(mutex, 1, 8) && Clock::now()-before >= 7ms, "missing frame times out");
    p.finish(3);
    p.finish(2);
    check(!p.wait(mutex, 1, 0) && !p.wait(mutex, 3, 0), "cannot skip missing acknowledgement");
    p.finish(1);
    p.finish(1);
    check(p.wait(mutex, 3, 0), "out-of-order acknowledgements and duplicate");
    check(!p.wait(mutex, 4, 0), "cannot reuse early");
    pthread_mutex_unlock(&mutex);

    // Each increment happens with the mutex held. Once main reacquires it
    // after the last increment, every waiter has entered cond_timedwait.
    for (bool drop : {false, true}) {
        std::atomic<int> entered{0}, passed{0};
        std::thread workers[4];
        for (auto& worker : workers) worker = std::thread([&] {
            pthread_mutex_lock(&mutex);
            ++entered;
            if (p.wait(mutex, drop ? 5 : 4, 3000) != drop) ++passed;
            pthread_mutex_unlock(&mutex);
        });
        while (entered != 4) std::this_thread::yield();
        pthread_mutex_lock(&mutex);
        before = Clock::now();
        if (drop) p.disconnect(); else p.finish(4);
        pthread_mutex_unlock(&mutex);
        for (auto& worker : workers) worker.join();
        check(passed == 4 && Clock::now()-before < 1500ms, drop ? "broadcast drop" : "broadcast done");
    }
    pthread_mutex_lock(&mutex);
    p.finish(5);
    check(p.disconnected() && !p.wait(mutex, 4, 0) && !p.wait(mutex, 5, 0), "late reply ignored");
    Present next;
    check(!next.wait(mutex, 1, 0), "new session");
    next.finish(64);
    for (unsigned i = 1; i <= 63; ++i) next.finish(i);
    check(next.wait(mutex, 64, 0), "end of reorder window");
    next.finish(129);
    check(next.disconnected(), "overflow fails closed");
    Present timed;
    std::thread progress([&] {
        for (unsigned i = 1; i <= 6; ++i) {
            std::this_thread::sleep_for(20ms);
            pthread_mutex_lock(&mutex);
            timed.finish(i);
            pthread_mutex_unlock(&mutex);
        }
    });
    before = Clock::now();
    check(!timed.wait(mutex, 7, 80) && Clock::now()-before < 160ms, "intermediate frames do not reset timeout");
    pthread_mutex_unlock(&mutex);
    progress.join();
    pthread_mutex_destroy(&mutex);
    return errors ? 1 : 0;
}
