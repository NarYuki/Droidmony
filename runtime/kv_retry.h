// Per-caller pacing for the guest database's background retry workers.
// Uses only scheduling information. Never reads, drops or alters a parcel.
#pragma once
struct KvRetry {
    unsigned long last, first, recent[8];
    unsigned calls, used, samples;
    bool worker;

    // Background database retries can cycle through several RPCs. Let
    // short bursts, normal traffic and unrelated operations proceed.
    unsigned pause(unsigned long now, unsigned long op) {
        if (!calls || now - last >= 500000000ul ||
            (calls < 96 && now - first > 2000000000ul)) {
            first = now;
            calls = used = 0;
        }
        last = now;
        unsigned i = 0;
        while (i < used && recent[i] != op) ++i;
        if (i == used) {
            if (used == 8 || calls >= 96) {
                calls = used = 0;
                first = now;
            }
            recent[used++] = op;
        }
        // Look for sustained work split among several workers over a
        // two second window. Back off gradually.
        // Only long-lived retry loops reach the final step. Keep at
        // least 180 ms of headroom before a normal idle reset.
        if (calls < 240) ++calls;
        return calls < 96 ? 0 : calls < 112 ? 4 : calls < 128 ? 12 :
               calls < 144 ? 24 : calls < 160 ? 48 : calls < 192 ? 80 :
               calls < 208 ? 144 : calls < 224 ? 192 : calls < 240 ? 240 : 320;
    }
};
