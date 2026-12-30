// Foreground GNSS subset of the OpenHarmony location vendor interface.
// arm64 layout for the validated Pura firmware. See docs/pixel.md.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace pixel_gnss {
constexpr uint32_t fixMagic = 0x31465850;
struct Fix {
    uint64_t size;
    uint32_t fields, reserved;
    double latitude, longitude, altitude;
    float speed, bearing, accuracy, vertical, speedAccuracy, bearingAccuracy;
    int64_t utcMs;
    uint64_t elapsedNs, uncertainty;
};
struct Message { uint32_t version, subscription; Fix fix; };
enum Field : uint32_t {
    Coordinates=3, Altitude=4, Speed=8, Bearing=16, Accuracy=32,
    Vertical=64, SpeedAccuracy=128, BearingAccuracy=256,
    Utc=512, Elapsed=1024, Uncertainty=2048
};
struct Callbacks {
    size_t size, basicSize;
    void (*position)(Fix*);
    void (*status)(uint16_t*);
    void (*satellites)(void*);
    void (*nmea)(int64_t,const char*,int);
    void (*capability)(uint32_t);
    void (*reference)(int);
    void (*ephemeris)();
    size_t cacheSize;
    void (*cache)(const Fix**,size_t);
};
struct Configuration {
    size_t size;
    uint32_t category;
    uint32_t pad;
    size_t basicSize;
    uint32_t intervalMs;
    int32_t mode;
};
struct Interface {
    size_t size;
    int (*enable)(Callbacks*);
    int (*disable)();
    int (*start)(uint32_t);
    int (*stop)(uint32_t);
    int (*reference)(int,void*);
    int (*configure)(Configuration*);
    void (*clear)(uint16_t);
    int (*assist)(char*,int);
    int (*capacity)();
    void (*flush)();
    const void* (*module)(int);
};
struct Device { size_t size; const Interface* (*get)(); };
static_assert(sizeof(Fix)==88 && sizeof(Message)==96 && offsetof(Fix,utcMs)==64);
static_assert(offsetof(Fix,accuracy)==48 && offsetof(Fix,latitude)==16);
static_assert(sizeof(Configuration)==32 && sizeof(Callbacks)==88);
static_assert(offsetof(Callbacks,position)==16 && sizeof(Interface)==96 && sizeof(Device)==16);

inline bool valid(const Fix& f) {
    constexpr unsigned required = Coordinates|Accuracy|Utc|Elapsed;
    if (f.size!=sizeof f || f.reserved || (f.fields & required)!=required
        || (f.fields & ~4095u) || f.utcMs<=0 || !f.elapsedNs) return false;
    if (!(f.latitude>=-90 && f.latitude<=90 && f.longitude>=-180 && f.longitude<=180))
        return false;
    if (!__builtin_isfinite(f.altitude) || !__builtin_isfinite(f.accuracy) || f.accuracy<0 ||
        !__builtin_isfinite(f.speed) || f.speed<0 || !(f.bearing>=0 && f.bearing<360) ||
        !__builtin_isfinite(f.vertical) || f.vertical<0 ||
        !__builtin_isfinite(f.speedAccuracy) || f.speedAccuracy<0 ||
        !__builtin_isfinite(f.bearingAccuracy) || f.bearingAccuracy<0) return false;
    return true;
}
}
