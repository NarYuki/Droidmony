// vendorGnssAdapter.so: HarmonyOS GNSS vendor adapter for Droidmony.
// Implements OpenHarmony's GnssVendorDevice ABI (drivers_peripheral/location/gnss/hdi_service/location_vendor_lib.h)
// and bridges location fixes and satellite status from Android's LocationManager via /dev/msh/gps{.req,.sv}.
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

extern "C" int HiLogPrint(int type, int level, unsigned domain, const char* tag, const char* fmt, ...);
#define LOGI(...) HiLogPrint(3, 4, 0xD002300, "msh.gps", __VA_ARGS__)
#define LOGW(...) HiLogPrint(3, 5, 0xD002300, "msh.gps", __VA_ARGS__)
#define LOGE(...) HiLogPrint(3, 6, 0xD002300, "msh.gps", __VA_ARGS__)
#define EXPORT __attribute__((visibility("default")))

namespace {

constexpr int SATELLITE_NUM_MAX = 128;
constexpr int APN_LEN_MAX = 64;

enum {
    VALID_LAT = 1u << 0,
    VALID_LON = 1u << 1,
    VALID_ALT = 1u << 2,
    VALID_SPEED = 1u << 3,
    VALID_BEARING = 1u << 4,
    VALID_HACC = 1u << 5,
    VALID_VACC = 1u << 6,
    VALID_SACC = 1u << 7,
    VALID_BACC = 1u << 8,
    VALID_TIME = 1u << 9,
    VALID_BOOT = 1u << 10,
    VALID_TUNC = 1u << 11,
};

enum {
    WORK_NULL = 0,
    WORK_NAV_BEGIN = 1,
    WORK_NAV_END = 2,
    WORK_POWER_ON = 3,
    WORK_POWER_OFF = 4,
};

struct GnssLocation {
    size_t size;
    uint32_t fieldValidity;
    double latitude;
    double longitude;
    double altitude;
    float speed;
    float bearing;
    float horizontalAccuracy;
    float verticalAccuracy;
    float speedAccuracy;
    float bearingAccuracy;
    int64_t timeForFix;
    uint64_t timeSinceBoot;
    uint64_t timeUncertainty;
};
static_assert(sizeof(GnssLocation) == 88);
static_assert(offsetof(GnssLocation, fieldValidity) == 8);
static_assert(offsetof(GnssLocation, latitude) == 16);
static_assert(offsetof(GnssLocation, longitude) == 24);
static_assert(offsetof(GnssLocation, speed) == 40);
static_assert(offsetof(GnssLocation, timeForFix) == 64);
static_assert(offsetof(GnssLocation, timeSinceBoot) == 72);
static_assert(offsetof(GnssLocation, timeUncertainty) == 80);

struct SatelliteStatusInfo {
    size_t size;
    int16_t satelliteId;
    uint8_t constellationCategory;
    float cn0;
    float elevation;
    float azimuth;
    float carrierFrequency;
    uint32_t satelliteAdditionalInfo;
};
static_assert(sizeof(SatelliteStatusInfo) == 32);
static_assert(offsetof(SatelliteStatusInfo, satelliteId) == 8);
static_assert(offsetof(SatelliteStatusInfo, constellationCategory) == 10);
static_assert(offsetof(SatelliteStatusInfo, cn0) == 12);
static_assert(offsetof(SatelliteStatusInfo, satelliteAdditionalInfo) == 28);

struct GnssSatelliteStatus {
    size_t size;
    uint32_t satellitesNum;
    SatelliteStatusInfo satellitesList[SATELLITE_NUM_MAX];
};
static_assert(offsetof(GnssSatelliteStatus, satellitesNum) == 8);
static_assert(offsetof(GnssSatelliteStatus, satellitesList) == 16);

struct GnssBasicConfigPara {
    size_t size;
    uint32_t minInterval;
    int gnssMode;
};

struct GnssCachingConfig {
    size_t size;
    uint32_t interval;
    bool fifoFullNotify;
};

struct GnssConfigParameter {
    size_t size;
    uint32_t startCategory;
    union {
        GnssBasicConfigPara gnssBasicConfig;
        GnssCachingConfig gnssCacheConfig;
    } u;
};

struct GnssRefTime {
    size_t size;
    int64_t time;
    int64_t elapsedRealtime;
    int uncertaintyOfTime;
};

struct GnssReferenceInfo {
    size_t size;
    int category;
    union {
        GnssRefTime time;
        GnssLocation gnssLocation;
        GnssLocation bestLocation;
    } u;
};

typedef void (*OnLocationChange)(GnssLocation* location);
typedef void (*OnGnssWorkingStatusChange)(uint16_t* status);
typedef void (*OnSatelliteStatusChange)(GnssSatelliteStatus* status);
typedef void (*OnGnssNmeaChange)(int64_t time, const char* nmea, int length);
typedef void (*OnCapabilitiesChange)(uint32_t capabilities);
typedef void (*RequestGnssReferenceInfo)(int category);
typedef void (*RequestExtendedEphemeris)(void);
typedef void (*OnCachedLocationsChange)(const GnssLocation** locationArray, size_t arrayLength);

struct GnssBasicCallbackIfaces {
    size_t size;
    OnLocationChange locationUpdate;
    OnGnssWorkingStatusChange gnssWorkingStatusUpdate;
    OnSatelliteStatusChange satelliteStatusUpdate;
    OnGnssNmeaChange nmeaUpdate;
    OnCapabilitiesChange capabilitiesUpdate;
    RequestGnssReferenceInfo requestRefInfo;
    RequestExtendedEphemeris requestExtendedEphemeris;
};
static_assert(sizeof(GnssBasicCallbackIfaces) == 64);

struct GnssCacheCallbackIfaces {
    size_t size;
    OnCachedLocationsChange cachedLocationUpdate;
};
static_assert(sizeof(GnssCacheCallbackIfaces) == 16);

struct GnssCallbackStruct {
    size_t size;
    GnssBasicCallbackIfaces gnssCallback;
    GnssCacheCallbackIfaces gnssCacheCallback;
};
static_assert(sizeof(GnssCallbackStruct) == 88);

struct GnssVendorInterface {
    size_t size;
    int (*enableGnss)(GnssCallbackStruct* callbacks);
    int (*disableGnss)(void);
    int (*startGnss)(uint32_t category);
    int (*stopGnss)(uint32_t category);
    int (*injectsGnssReferenceInfo)(int category, GnssReferenceInfo* info);
    int (*setGnssConfigPara)(GnssConfigParameter* para);
    void (*removeAuxiliaryData)(uint16_t flags);
    int (*injectExtendedEphemeris)(char* data, int length);
    int (*getCachedLocationsSize)();
    void (*flushCachedGnssLocations)();
    const void* (*getGnssModuleIface)(int iface);
};
static_assert(sizeof(GnssVendorInterface) == 96);

} // namespace

struct GnssVendorDevice {
    size_t size;
    const void* (*getGnssInterface)();
};
static_assert(sizeof(GnssVendorDevice) == 16);

namespace {

struct AgnssReferenceInfo;
struct AgnssReferenceInfo2_1;
struct NetworkState {
    size_t size;
    uint32_t netId;
    uint32_t apnIpCategory;
    char apn[APN_LEN_MAX];
    uint8_t state;
};
struct AgnssCallbackIfaces {
    size_t size;
    void (*requestSetupDataLink)(const void* request);
    void (*requestSetid)(uint16_t setidCategory);
    void (*requestRefInfo)(uint32_t category);
};
struct AgnssModuleInterface {
    size_t size;
    bool (*setAgnssCallback)(AgnssCallbackIfaces* callbacks);
    bool (*setAgnssReferenceInfo)(const AgnssReferenceInfo* refInfo);
    bool (*setSetid)(uint16_t category, const char* setid, size_t length);
    bool (*setAgnssServer)(uint16_t category, const char* server, size_t length, int32_t port);
    void (*onNetworkStateChange)(const NetworkState* state);
    void (*setSuplDnsResult)(const char* ipAddr);
    bool (*setAgnssReferenceInfo2_1)(const AgnssReferenceInfo2_1* cellId);
};
static_assert(sizeof(AgnssModuleInterface) == 64);

struct GeofenceCallbackIfaces {
    size_t size;
    void (*geofenceAvailabilityUpdate)(bool isAvailable);
    void (*geofenceEventUpdate)(int32_t geofenceId, GnssLocation* location, int32_t event, int64_t timestamp);
    void (*geofenceOperateResultUpdate)(int32_t geofenceId, int32_t operateCategory, int32_t result);
};
struct GeofenceModuleInterface {
    size_t size;
    bool (*setCallback)(GeofenceCallbackIfaces* callbacks);
    bool (*addGnssGeofence)(int32_t geofenceId, double latitude, double longitude, double radius, int32_t monitorEvent);
    bool (*deleteGnssGeofence)(int32_t geofenceId);
};
static_assert(sizeof(GeofenceModuleInterface) == 32);

struct GnssNetInitiatedInterface {
    size_t size;
    void (*setCallback)(void* callbacks);
    void (*sendUserResponse)(int32_t gnssNiNotificationId, int32_t userResponse);
    void (*sendNetworkInitiatedMsg)(uint8_t* msg, size_t length);
};
static_assert(sizeof(GnssNetInitiatedInterface) == 32);

struct GnssMeasurementInterface {
    size_t size;
    bool (*enable)(void* callbacks);
    void (*disable)();
};
static_assert(sizeof(GnssMeasurementInterface) == 24);

// ---- Driver state ----
pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
GnssBasicCallbackIfaces g_cb = {};
GnssCacheCallbackIfaces g_cache_cb = {};
bool g_enabled = false;
bool g_running = false;
bool g_thread_alive = false;
pthread_t g_thread;
uint32_t g_interval_ms = 1000;
uint64_t g_last_fix_seq = 0;
uint64_t g_last_sv_seq = 0;

uint64_t now_realtime_ms() {
    struct timespec ts {};
    clock_gettime(CLOCK_REALTIME, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL;
}

uint64_t now_boottime_ns() {
    struct timespec ts {};
    clock_gettime(CLOCK_BOOTTIME, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

void write_req(bool on, uint32_t interval_ms) {
    char buf[64];
    int len = on ? snprintf(buf, sizeof(buf), "1 %u\n", interval_ms)
                 : snprintf(buf, sizeof(buf), "0\n");
    if (len <= 0) return;
    int fd = open("/dev/msh/gps.req.new", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
    if (fd < 0) {
        LOGW("open /dev/msh/gps.req.new failed: %s", strerror(errno));
        return;
    }
    ssize_t w = write(fd, buf, (size_t)len);
    close(fd);
    if (w == len) {
        if (rename("/dev/msh/gps.req.new", "/dev/msh/gps.req") != 0) {
            unlink("/dev/msh/gps.req.new");
        }
    } else {
        unlink("/dev/msh/gps.req.new");
    }
}

void notify_status(OnGnssWorkingStatusChange fn, uint16_t status) {
    if (!fn) return;
    uint16_t s = status;
    fn(&s);
}

int nmea_checksum(const char* body, char* out, size_t cap) {
    uint8_t cs = 0;
    for (const char* p = body; *p; p++) cs ^= (uint8_t)*p;
    return snprintf(out, cap, "$%s*%02X\r\n", body, cs);
}

void emit_nmea(OnGnssNmeaChange nmea_fn, const GnssLocation& loc) {
    if (!nmea_fn) return;
    time_t sec = (time_t)(loc.timeForFix / 1000LL);
    struct tm tm_utc {};
    if (!gmtime_r(&sec, &tm_utc)) return;

    double lat_abs = fabs(loc.latitude);
    int lat_deg = (int)lat_abs;
    double lat_min = (lat_abs - lat_deg) * 60.0;
    char ns = loc.latitude >= 0 ? 'N' : 'S';

    double lon_abs = fabs(loc.longitude);
    int lon_deg = (int)lon_abs;
    double lon_min = (lon_abs - lon_deg) * 60.0;
    char ew = loc.longitude >= 0 ? 'E' : 'W';

    double hdop = (loc.fieldValidity & VALID_HACC) ? fmax(0.5, loc.horizontalAccuracy / 5.0) : 1.0;
    double alt = (loc.fieldValidity & VALID_ALT) ? loc.altitude : 0.0;
    double knots = (loc.fieldValidity & VALID_SPEED) ? loc.speed * 1.943844 : 0.0;
    double course = (loc.fieldValidity & VALID_BEARING) ? loc.bearing : 0.0;

    char body[160];
    char line[192];
    snprintf(body, sizeof(body),
             "GPGGA,%02d%02d%02d.00,%02d%07.4f,%c,%03d%07.4f,%c,1,08,%.1f,%.1f,M,0.0,M,,",
             tm_utc.tm_hour, tm_utc.tm_min, tm_utc.tm_sec,
             lat_deg, lat_min, ns, lon_deg, lon_min, ew, hdop, alt);
    int n = nmea_checksum(body, line, sizeof(line));
    if (n > 0) nmea_fn(loc.timeForFix, line, n);

    snprintf(body, sizeof(body),
             "GPRMC,%02d%02d%02d.00,A,%02d%07.4f,%c,%03d%07.4f,%c,%.2f,%.2f,%02d%02d%02d,,,A",
             tm_utc.tm_hour, tm_utc.tm_min, tm_utc.tm_sec,
             lat_deg, lat_min, ns, lon_deg, lon_min, ew, knots, course,
             tm_utc.tm_mday, tm_utc.tm_mon + 1, (tm_utc.tm_year + 1900) % 100);
    n = nmea_checksum(body, line, sizeof(line));
    if (n > 0) nmea_fn(loc.timeForFix, line, n);
}

bool read_fix(GnssLocation& loc, uint64_t& seq_out) {
    int fd = open("/dev/msh/gps", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    char buf[1024];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return false;
    buf[n] = '\0';

    memset(&loc, 0, sizeof(loc));
    loc.size = sizeof(GnssLocation);
    uint64_t seq = 0;
    bool has_lat = false, has_lon = false;
    bool has_alt = false, has_acc = false, has_vacc = false;
    bool has_speed = false, has_sacc = false, has_bearing = false, has_bacc = false;

    for (char* line = buf; *line;) {
        char* nl = strchr(line, '\n');
        if (nl) *nl = '\0';
        char* eq = strchr(line, '=');
        if (eq) {
            *eq++ = '\0';
            if (!strcmp(line, "seq")) seq = strtoull(eq, nullptr, 10);
            else if (!strcmp(line, "lat")) { loc.latitude = strtod(eq, nullptr); has_lat = true; }
            else if (!strcmp(line, "lon")) { loc.longitude = strtod(eq, nullptr); has_lon = true; }
            else if (!strcmp(line, "alt")) loc.altitude = strtod(eq, nullptr);
            else if (!strcmp(line, "has_alt")) has_alt = atoi(eq) != 0;
            else if (!strcmp(line, "acc")) loc.horizontalAccuracy = strtof(eq, nullptr);
            else if (!strcmp(line, "has_acc")) has_acc = atoi(eq) != 0;
            else if (!strcmp(line, "vacc")) loc.verticalAccuracy = strtof(eq, nullptr);
            else if (!strcmp(line, "has_vacc")) has_vacc = atoi(eq) != 0;
            else if (!strcmp(line, "speed")) loc.speed = strtof(eq, nullptr);
            else if (!strcmp(line, "has_speed")) has_speed = atoi(eq) != 0;
            else if (!strcmp(line, "sacc")) loc.speedAccuracy = strtof(eq, nullptr);
            else if (!strcmp(line, "has_sacc")) has_sacc = atoi(eq) != 0;
            else if (!strcmp(line, "bearing")) loc.bearing = strtof(eq, nullptr);
            else if (!strcmp(line, "has_bearing")) has_bearing = atoi(eq) != 0;
            else if (!strcmp(line, "bacc")) loc.bearingAccuracy = strtof(eq, nullptr);
            else if (!strcmp(line, "has_bacc")) has_bacc = atoi(eq) != 0;
            else if (!strcmp(line, "time_ms")) loc.timeForFix = strtoll(eq, nullptr, 10);
            else if (!strcmp(line, "elapsed_ns")) loc.timeSinceBoot = strtoull(eq, nullptr, 10);
        }
        if (!nl) break;
        line = nl + 1;
    }

    if (!seq || !has_lat || !has_lon) return false;
    if (loc.timeForFix <= 0) loc.timeForFix = (int64_t)now_realtime_ms();
    if (loc.timeSinceBoot == 0) loc.timeSinceBoot = now_boottime_ns();
    loc.timeUncertainty = 10000000ULL;

    uint32_t v = VALID_LAT | VALID_LON | VALID_TIME | VALID_BOOT | VALID_TUNC;
    if (has_alt) v |= VALID_ALT;
    if (has_acc) v |= VALID_HACC;
    if (has_vacc) v |= VALID_VACC;
    if (has_speed) v |= VALID_SPEED;
    if (has_sacc) v |= VALID_SACC;
    if (has_bearing) v |= VALID_BEARING;
    if (has_bacc) v |= VALID_BACC;
    loc.fieldValidity = v;
    seq_out = seq;
    return true;
}

bool read_sv(GnssSatelliteStatus& sv, uint64_t& seq_out) {
    int fd = open("/dev/msh/gps.sv", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    char buf[8192];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return false;
    buf[n] = '\0';

    memset(&sv, 0, sizeof(sv));
    sv.size = sizeof(GnssSatelliteStatus);
    uint64_t seq = 0;

    for (char* line = buf; *line;) {
        char* nl = strchr(line, '\n');
        if (nl) *nl = '\0';
        if (!strncmp(line, "seq=", 4)) {
            seq = strtoull(line + 4, nullptr, 10);
        } else if (!strncmp(line, "sv=", 3) && sv.satellitesNum < SATELLITE_NUM_MAX) {
            int svid = 0, ctype = 0;
            float cn0 = 0, elev = 0, azim = 0, freq = 0;
            uint32_t flags = 0;
            if (sscanf(line + 3, "%d,%d,%f,%f,%f,%f,%u",
                       &svid, &ctype, &cn0, &elev, &azim, &freq, &flags) >= 6) {
                SatelliteStatusInfo& s = sv.satellitesList[sv.satellitesNum++];
                s.size = sizeof(SatelliteStatusInfo);
                s.satelliteId = (int16_t)svid;
                s.constellationCategory = (uint8_t)ctype;
                s.cn0 = cn0;
                s.elevation = elev;
                s.azimuth = azim;
                s.carrierFrequency = freq;
                s.satelliteAdditionalInfo = flags;
            }
        }
        if (!nl) break;
        line = nl + 1;
    }

    if (!seq) return false;
    seq_out = seq;
    return true;
}

void* gps_worker(void*) {
    LOGI("gps worker started");
    GnssSatelliteStatus* sv = (GnssSatelliteStatus*)calloc(1, sizeof(GnssSatelliteStatus));
    while (true) {
        pthread_mutex_lock(&g_mu);
        bool run = g_running;
        OnLocationChange loc_fn = g_cb.locationUpdate;
        OnGnssNmeaChange nmea_fn = g_cb.nmeaUpdate;
        OnSatelliteStatusChange sv_fn = g_cb.satelliteStatusUpdate;
        uint64_t last_fix = g_last_fix_seq;
        uint64_t last_sv = g_last_sv_seq;
        pthread_mutex_unlock(&g_mu);

        if (!run) break;

        GnssLocation loc {};
        uint64_t fix_seq = 0;
        if (loc_fn && read_fix(loc, fix_seq) && fix_seq != last_fix) {
            pthread_mutex_lock(&g_mu);
            bool still_run = g_running;
            if (still_run) g_last_fix_seq = fix_seq;
            pthread_mutex_unlock(&g_mu);
            if (still_run) {
                loc_fn(&loc);
                emit_nmea(nmea_fn, loc);
            }
        }

        uint64_t sv_seq = 0;
        if (sv && sv_fn && read_sv(*sv, sv_seq) && sv_seq != last_sv) {
            pthread_mutex_lock(&g_mu);
            bool still_run = g_running;
            if (still_run) g_last_sv_seq = sv_seq;
            pthread_mutex_unlock(&g_mu);
            if (still_run) sv_fn(sv);
        }

        usleep(200000);
    }
    free(sv);
    LOGI("gps worker stopped");
    return nullptr;
}

int enable_gnss(GnssCallbackStruct* callbacks) {
    if (!callbacks) return -1;
    OnCapabilitiesChange cap_fn = nullptr;
    pthread_mutex_lock(&g_mu);
    g_cb = callbacks->gnssCallback;
    g_cache_cb = callbacks->gnssCacheCallback;
    g_enabled = true;
    cap_fn = g_cb.capabilitiesUpdate;
    pthread_mutex_unlock(&g_mu);
    LOGI("enableGnss");
    if (cap_fn) cap_fn(0);
    return 0;
}

int stop_gnss(uint32_t category);

int disable_gnss() {
    LOGI("disableGnss");
    stop_gnss(1);
    pthread_mutex_lock(&g_mu);
    g_enabled = false;
    memset(&g_cb, 0, sizeof(g_cb));
    memset(&g_cache_cb, 0, sizeof(g_cache_cb));
    pthread_mutex_unlock(&g_mu);
    return 0;
}

int start_gnss(uint32_t category) {
    LOGI("startGnss category=%u", category);
    OnGnssWorkingStatusChange status_fn = nullptr;
    bool need_spawn = false;
    uint32_t interval = 1000;

    pthread_mutex_lock(&g_mu);
    if (!g_enabled) {
        pthread_mutex_unlock(&g_mu);
        LOGW("startGnss called before enableGnss");
        return -1;
    }
    g_running = true;
    g_last_fix_seq = 0;
    g_last_sv_seq = 0;
    interval = g_interval_ms;
    status_fn = g_cb.gnssWorkingStatusUpdate;
    if (!g_thread_alive) {
        if (pthread_create(&g_thread, nullptr, gps_worker, nullptr) == 0) {
            g_thread_alive = true;
            need_spawn = true;
        } else {
            LOGE("pthread_create failed: %s", strerror(errno));
        }
    }
    pthread_mutex_unlock(&g_mu);

    write_req(true, interval);
    notify_status(status_fn, WORK_POWER_ON);
    notify_status(status_fn, WORK_NAV_BEGIN);
    (void)need_spawn;
    return 0;
}

int stop_gnss(uint32_t category) {
    LOGI("stopGnss category=%u", category);
    OnGnssWorkingStatusChange status_fn = nullptr;
    bool join_thread = false;
    pthread_t th {};

    pthread_mutex_lock(&g_mu);
    bool was_running = g_running;
    g_running = false;
    status_fn = g_cb.gnssWorkingStatusUpdate;
    if (g_thread_alive) {
        th = g_thread;
        g_thread_alive = false;
        join_thread = true;
    }
    pthread_mutex_unlock(&g_mu);

    write_req(false, 0);
    if (join_thread) pthread_join(th, nullptr);
    if (was_running) {
        notify_status(status_fn, WORK_NAV_END);
        notify_status(status_fn, WORK_POWER_OFF);
    }
    return 0;
}

int injects_ref_info(int, GnssReferenceInfo*) { return 0; }

int set_gnss_config(GnssConfigParameter* para) {
    if (!para) return -1;
    uint32_t iv = 1000;
    if (para->startCategory == 1) iv = para->u.gnssBasicConfig.minInterval;
    else if (para->startCategory == 2) iv = para->u.gnssCacheConfig.interval;
    if (iv < 500) iv = 500;
    if (iv > 60000) iv = 60000;

    pthread_mutex_lock(&g_mu);
    g_interval_ms = iv;
    bool run = g_running;
    pthread_mutex_unlock(&g_mu);

    if (run) write_req(true, iv);
    return 0;
}

void remove_aux_data(uint16_t) {}
int inject_ext_eph(char*, int) { return 0; }
int get_cached_size() { return 0; }
void flush_cached() {}

// ---- Optional module stubs ----
bool agnss_set_cb(AgnssCallbackIfaces*) { return true; }
bool agnss_set_ref(const AgnssReferenceInfo*) { return true; }
bool agnss_set_setid(uint16_t, const char*, size_t) { return true; }
bool agnss_set_server(uint16_t, const char*, size_t, int32_t) { return true; }
void agnss_net_change(const NetworkState*) {}
void agnss_dns_res(const char*) {}
bool agnss_set_ref21(const AgnssReferenceInfo2_1*) { return true; }

const AgnssModuleInterface g_agnss = {
    sizeof(AgnssModuleInterface),
    agnss_set_cb,
    agnss_set_ref,
    agnss_set_setid,
    agnss_set_server,
    agnss_net_change,
    agnss_dns_res,
    agnss_set_ref21,
};

bool geofence_set_cb(GeofenceCallbackIfaces* cb) {
    if (cb && cb->geofenceAvailabilityUpdate) cb->geofenceAvailabilityUpdate(false);
    return true;
}
bool geofence_add(int32_t, double, double, double, int32_t) { return false; }
bool geofence_del(int32_t) { return false; }

const GeofenceModuleInterface g_geofence = {
    sizeof(GeofenceModuleInterface),
    geofence_set_cb,
    geofence_add,
    geofence_del,
};

void ni_set_cb(void*) {}
void ni_user_resp(int32_t, int32_t) {}
void ni_msg(uint8_t*, size_t) {}

const GnssNetInitiatedInterface g_ni = {
    sizeof(GnssNetInitiatedInterface),
    ni_set_cb,
    ni_user_resp,
    ni_msg,
};

bool meas_enable(void*) { return true; }
void meas_disable() {}

const GnssMeasurementInterface g_meas = {
    sizeof(GnssMeasurementInterface),
    meas_enable,
    meas_disable,
};

const void* get_module_iface(int iface) {
    switch (iface) {
        case 1: return &g_agnss;
        case 2: return &g_geofence;
        case 3: return &g_ni;
        case 4: return &g_meas;
        default: return nullptr;
    }
}

const GnssVendorInterface g_vendor_iface = {
    sizeof(GnssVendorInterface),
    enable_gnss,
    disable_gnss,
    start_gnss,
    stop_gnss,
    injects_ref_info,
    set_gnss_config,
    remove_aux_data,
    inject_ext_eph,
    get_cached_size,
    flush_cached,
    get_module_iface,
};

const void* get_gnss_interface() {
    return &g_vendor_iface;
}

} // namespace

extern "C" EXPORT GnssVendorDevice GnssVendorInterface = {
    sizeof(GnssVendorDevice),
    get_gnss_interface,
};
