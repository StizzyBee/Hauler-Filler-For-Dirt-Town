// hauler_fill.cpp - Dirt Town Mod Loader 2.x code mod
// Spawns gravel, dirt, or any active site material cleanly into your hauler bed or wheel loader bucket.
// Built for Dirt Town 0.2.0 (5c25db8fe242) with veilednet/DirtTownModLoader 2.4.0+.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "paper.h"
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static const char* const MOD = "hauler_fill";
static const char* const EXPECTED_GAME_ID = "5c25db8fe242";

// Verified offsets & RVAs for Dirt Town 0.2.0 (build 5c25db8fe242, dirttown.exe 32,745,472 bytes)
namespace game_offsets {
constexpr uintptr_t SITE_MATERIALS_VEC   = 0x31D8;   // std::vector<Material> (stride 0x170, GStr name at +0x00)
constexpr size_t    MATERIAL_STRIDE      = 0x170;
constexpr uintptr_t SITE_GRID_CTX_F0     = 0x3208;   // float grid context param 0
constexpr uintptr_t SITE_GRID_CTX_F1     = 0x3278;   // float grid context param 1
constexpr uintptr_t SITE_GRID_CTX_U2     = 0x327C;   // uint64_t grid context param 2 (covers +0x327C..+0x3283)

constexpr uintptr_t SITE_GRAINS          = 0x4A70;   // inline Grains pool inside site
constexpr uintptr_t SITE_GRAINS_LIVE_VEC = 0x4F38;   // std::vector<LiveGrain> (stride 0x30: float pos[3] at +0x00, int32 active at +0x1C)
constexpr size_t    GRAIN_STRIDE         = 0x30;
constexpr uintptr_t GRAIN_ACTIVE_OFFSET  = 0x1C;
constexpr uintptr_t SITE_CONT_OWNERS_VEC = 0x11AF0;  // std::vector<ContainerOwner> (stride 0xC0)
constexpr size_t    CONT_OWNER_STRIDE    = 0xC0;
constexpr uintptr_t CONT_OWNER_MACHINE   = 0x90;     // uintptr_t Machine*
constexpr uintptr_t CONT_OWNER_INDEX     = 0x98;     // int32_t container index

constexpr uintptr_t SITE_MACHINES_VEC    = 0x15770;  // std::vector<Machine*>
constexpr uintptr_t MACHINE_NAME_GSTR    = 0x08;     // GStr name inside Machine
constexpr uintptr_t SITE_SEAT            = 0x15B5C;  // int32_t active seat machine index (<0 when none)
constexpr uintptr_t SITE_CONTROL         = 0x15B60;  // int32_t control mode (2 == on foot)
constexpr uintptr_t SITE_ATTACHMENTS_VEC = 0x159C0;  // std::vector<Attachment> (stride 0xF0)
constexpr size_t    ATTACH_STRIDE        = 0xF0;
constexpr uintptr_t ATTACH_NAME          = 0x20;     // GStr attachment name
constexpr uintptr_t ATTACH_MACH_A        = 0x40;     // int32_t attached machine index
constexpr uintptr_t ATTACH_MACH_B        = 0x44;     // int32_t carrier machine index
constexpr uintptr_t ATTACH_CONTAINER     = 0x48;     // int32_t container index (<0 when none)
constexpr uintptr_t ATT_CARRIER_MACHINE  = 0x11A0;   // uintptr_t carrier Machine* inside attached Machine
constexpr uintptr_t SITE_CONTAINERS_VEC  = 0x16660;  // std::vector<Container> (stride 0x340)
constexpr size_t    CONTAINER_STRIDE     = 0x340;
constexpr uintptr_t CONT_CELLS_VEC       = 0x128;    // std::vector<Cell> (stride 0x20)
constexpr size_t    CONT_CELL_STRIDE     = 0x20;
constexpr uintptr_t CONT_CEIL_GRID_VEC   = 0x148;    // std::vector<float>
constexpr uintptr_t CONT_ROOF_GRID_VEC   = 0x208;    // std::vector<float>

constexpr uint32_t  RVA_GRAINS_SPAWN     = 0x12DC740; // bool __fastcall(void* grains, const float pos[3], const float vel[3], uint32_t matId)
constexpr uint32_t  RVA_CONT_VOLUME_M3   = 0x318810;  // double __fastcall(const void* containerGrid)
constexpr uint32_t  RVA_CONT_FOR_MACHINE = 0x111A050; // int32_t __fastcall(uintptr_t site, uint32_t machineIdx)
constexpr uint32_t  RVA_CONT_SIMULATOR   = 0x111E8C0; // int32_t __fastcall(uintptr_t site, int32_t contIdx)
constexpr uint32_t  RVA_FIND_ATTACHMENT  = 0xC51BE0;  // uintptr_t __fastcall(uintptr_t site, uintptr_t machinePtr)
constexpr uint32_t  RVA_MAT_MASK40       = 0x5BD180;  // uint32_t __fastcall(const void* materialsVec)
constexpr uint32_t  RVA_MAT_MASK48       = 0x5BD1F0;  // uint32_t __fastcall(const void* materialsVec)
constexpr uint32_t  RVA_MAT_MASK50       = 0x5BD270;  // uint32_t __fastcall(const void* materialsVec)
constexpr uint32_t  RVA_CONT_GRID_ADD    = 0x1A22D40; // bool __fastcall(void* grid, int32_t cellIdx, uint32_t matId, double vol, const void* ctx, uintptr_t site)
constexpr double    GRAIN_VOLUME_M3      = 0.00125;
}

#pragma pack(push, 1)
struct GStr {
    const char* p;
    uint64_t n;
};
#pragma pack(pop)

// Partial verified layout of Container (0x340 bytes)
struct GameContainer {
    uint8_t  enabled;        // +0x000
    uint8_t  pad0[0x1F];
    float    axis_x[4];      // +0x020
    float    axis_y[4];      // +0x030
    float    axis_z[4];      // +0x040
    uint8_t  pad1[0x10];     // +0x050..+0x05F
    double   pos[3];         // +0x060..+0x077
    uint8_t  pad2a[0x08];    // +0x078..+0x07F
    float    half_x;         // +0x080 (OBB half-extents for gridless containers)
    float    half_y;         // +0x084
    float    half_z;         // +0x088
    uint8_t  pad2b[0x54];    // +0x08C..+0x0DF
    float    linear_vel[4];  // +0x0E0
    float    angular_vel[4]; // +0x0F0
    uint8_t  pad3[0x08];     // +0x100..+0x107
    int32_t  cols_x;         // +0x108 (start of ContainerGrid)
    int32_t  cols_z;         // +0x10C
    float    x0;             // +0x110
    float    z0;             // +0x114
    float    dx;             // +0x118
    float    dz;             // +0x11C
    uint8_t  pad4[0x20];     // +0x120..+0x13F
    float    ceil;           // +0x140
};

static_assert(offsetof(GameContainer, axis_x) == 0x20, "axis_x offset");
static_assert(offsetof(GameContainer, pos) == 0x60, "pos offset");
static_assert(offsetof(GameContainer, half_x) == 0x80, "half_x offset");
static_assert(offsetof(GameContainer, linear_vel) == 0xE0, "linear_vel offset");
static_assert(offsetof(GameContainer, cols_x) == 0x108, "cols_x offset");
static_assert(offsetof(GameContainer, x0) == 0x110, "x0 offset");
static_assert(offsetof(GameContainer, ceil) == 0x140, "ceil offset");

#pragma pack(push, 1)
struct GridAddCtx {
    uint32_t mask40;
    uint32_t mask48;
    uint32_t mask50;
    float    f3208;
    float    f3278;
    uint64_t u327C;
};
#pragma pack(pop)

static_assert(sizeof(GridAddCtx) == 28, "GridAddCtx size");
static_assert(offsetof(GridAddCtx, f3208) == 0x0C, "GridAddCtx f3208");
static_assert(offsetof(GridAddCtx, u327C) == 0x14, "GridAddCtx u327C");

typedef bool(__fastcall* GrainsSpawnFn)(void* grains, const float pos[3], const float vel[3], uint32_t material_id);
typedef double(__fastcall* ContVolumeM3Fn)(const void* containerGrid);
typedef int32_t(__fastcall* ContForMachineFn)(uintptr_t site, uint32_t machineIdx);
typedef int32_t(__fastcall* ContSimulatorFn)(uintptr_t site, int32_t contIdx);
typedef uintptr_t(__fastcall* FindAttachmentFn)(uintptr_t site, uintptr_t machinePtr);
typedef uint32_t(__fastcall* MatMaskFn)(const void* materialsVec);
typedef bool(__fastcall* ContGridAddFn)(void* containerGrid, int32_t cellIdx, uint32_t matId, double volM3, const void* ctx, uintptr_t site);

static const MLApi* ml = nullptr;
static CRITICAL_SECTION g_lock;
static bool g_lockInit = false;
static bool g_buildSupported = false;
static bool g_faulted = false;
static GrainsSpawnFn g_grainsSpawn = nullptr;
static ContVolumeM3Fn g_contVolumeM3 = nullptr;
static ContForMachineFn g_contForMachine = nullptr;
static ContSimulatorFn g_contSimulator = nullptr;
static FindAttachmentFn g_findAttachment = nullptr;
static MatMaskFn g_matMask40 = nullptr;
static MatMaskFn g_matMask48 = nullptr;
static MatMaskFn g_matMask50 = nullptr;
static ContGridAddFn g_contGridAdd = nullptr;
static uint32_t g_spawnCellIdx = 0;

// Constants & limits
constexpr int MAX_MATERIALS = 64;
constexpr float MIN_SPAWN_HEIGHT = 0.00f;
constexpr float MAX_SPAWN_HEIGHT = 1.50f;
constexpr int MIN_GRAINS_PER_TICK = 5;
constexpr int MAX_GRAINS_PER_TICK = 120;
constexpr int BUCKET_MAX_GRAINS_PER_TICK = 4;
constexpr int MIN_TARGET_PCT = 10;
constexpr int MAX_TARGET_PCT = 100;

enum VehicleKind : int {
    VK_NONE = 0,
    VK_HAULER = 1,
    VK_LOADER = 2
};

struct MaterialInfo {
    uint32_t id;
    char name[48];
};

struct UiSnapshot {
    bool buildSupported;
    bool faulted;
    bool inSite;
    bool inVehicle;
    bool isBucket;
    bool hasGrid;
    bool containerTilted;
    bool mpOnline;
    bool mpGuest;
    bool mpSimBlocked;
    bool mpGuestBucketBlocked;
    bool mpBlocked;
    bool pouring;
    bool hasContainer;
    char machineName[64];
    char attachName[64];
    char statusText[128];
    double currentM3;
    double estCapacityM3;
    double targetFillM3;
    double inFlightM3;
    uint64_t sessionGrainsSpawned;
    int materialCount;
    int selectedMatIdx;
    MaterialInfo materials[MAX_MATERIALS];
    float spawnHeight;
    int grainsPerTick;
    int targetFillPct;
};

// Shared state protected by g_lock (accessed by OnTick and OnFrame)
static UiSnapshot g_state = {};
static uintptr_t g_lastSite = 0;
static uintptr_t g_lastControlled = 0;
static int32_t g_bucketBaselineGrains = 0;
static uint64_t g_grainsSinceIncrease = 0;
static uint32_t g_ticksSinceIncrease = 0;
static double g_gridBaselineM3 = 0.0;
static double g_gridAddedSinceGain = 0.0;
static uint32_t g_gridTicksSinceGain = 0;
static bool g_pourStallLocked = false;
static bool g_pourReleaseLatch = false;
static bool g_prevPouring = false;
static bool g_settingsLoaded = false;
static char g_preferredMaterial[48] = "gravel";
static bool g_preferredAppliedForSite = false;

// UI -> Tick command requests
static std::atomic<int>  g_reqSetMatIdx{ -1 };
static std::atomic<bool> g_reqUiPouring{ false };
static std::atomic<bool> g_reqSaveSettings{ false };
static std::atomic<float> g_pendingSpawnHeight{ 0.02f };
static std::atomic<int>   g_pendingGrainsPerTick{ 30 };
static std::atomic<int>   g_pendingTargetFillPct{ 85 };

// Frame UI local state
static std::atomic<bool> g_menuOpen{ false };
static std::atomic<bool> g_syncSlidersNextFrame{ true };
static bool g_mouseFreed = false; // Accessed only on ML_FRAME thread
static ULONGLONG g_cardUntil = 0;
static ULONGLONG g_lastRefuseToastMs = 0;
static uint32_t g_rngState = 0x13579BDFu;

static float Rand01() {
    uint32_t x = g_rngState;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    if (x == 0) x = 0x9E3779B9u;
    g_rngState = x;
    return (float)(x & 0x00FFFFFFu) / 16777216.0f;
}

static int StrCaseEq(const char* a, const char* b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a + 32) : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b + 32) : *b;
        if (ca != cb) return 0;
        ++a;
        ++b;
    }
    return *a == 0 && *b == 0;
}

static const char* StripDeliveredPrefix(const char* name) {
    if (!name) return "";
    if (strncmp(name, "delivered_", 10) == 0) return name + 10;
    return name;
}

static bool ContainsCaseInsensitive(const char* haystack, const char* needle) {
    if (!haystack || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    for (const char* p = haystack; *p; ++p) {
        size_t i = 0;
        while (i < nlen && p[i]) {
            char ca = (p[i] >= 'A' && p[i] <= 'Z') ? (char)(p[i] + 32) : p[i];
            char cb = (needle[i] >= 'A' && needle[i] <= 'Z') ? (char)(needle[i] + 32) : needle[i];
            if (ca != cb) break;
            ++i;
        }
        if (i == nlen) return true;
    }
    return false;
}

static bool IsMachineVariant(const char* name, const char* base) {
    if (!name || !name[0] || !base || !base[0]) return false;
    const char* s = StripDeliveredPrefix(name);
    size_t blen = strlen(base);
    if (strncmp(s, base, blen) != 0) return false;
    if (s[blen] == 0) return true;
    if (s[blen] == '_') {
        const char* p = s + blen + 1;
        if (!*p) return false;
        while (*p) {
            if (*p < '0' || *p > '9') return false;
            ++p;
        }
        return true;
    }
    return false;
}

static bool IsHaulerName(const char* name) {
    return IsMachineVariant(name, "hauler");
}

static bool IsWheelLoaderName(const char* name) {
    return IsMachineVariant(name, "medium_loader") ||
           IsMachineVariant(name, "large_loader") ||
           IsMachineVariant(name, "loader") ||
           IsMachineVariant(name, "front_loader");
}

static bool IsExcludedMachineName(const char* name) {
    if (!name || !name[0]) return false;
    static const char* const kExcluded[] = {
        "crusher", "screener", "feeder", "breaker", "conveyor",
        "trommel", "wash", "excavator", "dozer", "grader",
        "compactor", "roller", "paver", "chipper", "harvester",
        "dirtbike", "forklift"
    };
    for (size_t i = 0; i < sizeof(kExcluded) / sizeof(kExcluded[0]); ++i) {
        if (ContainsCaseInsensitive(name, kExcluded[i])) return true;
    }
    return false;
}

static bool IsBucketName(const char* name) {
    if (!name || !name[0]) return false;
    return IsMachineVariant(name, "bucket") ||
           IsMachineVariant(name, "large_bucket") ||
           IsMachineVariant(name, "loader_planing_bucket") ||
           IsMachineVariant(name, "loader_rock_bucket") ||
           IsMachineVariant(name, "flipper") ||
           ContainsCaseInsensitive(name, "bucket");
}

static bool IsMatchingCompanionBucket(const char* loaderName, const char* candName) {
    if (!loaderName || !loaderName[0] || !candName || !candName[0]) return false;
    const char* ls = StripDeliveredPrefix(loaderName);
    const char* cs = StripDeliveredPrefix(candName);

    char expected[80];
    snprintf(expected, sizeof(expected), "%s_bucket", ls);
    if (StrCaseEq(cs, expected)) return true;

    // Handle "<base>_<N>" matching "<base>_bucket_<N>"
    const char* lastUnder = strrchr(ls, '_');
    if (lastUnder && lastUnder[1] >= '0' && lastUnder[1] <= '9') {
        bool allDigits = true;
        for (const char* p = lastUnder + 1; *p; ++p) {
            if (*p < '0' || *p > '9') { allDigits = false; break; }
        }
        if (allDigits) {
            size_t baseLen = (size_t)(lastUnder - ls);
            if (baseLen < 48) {
                char alt[80];
                snprintf(alt, sizeof(alt), "%.*s_bucket_%s", (int)baseLen, ls, lastUnder + 1);
                if (StrCaseEq(cs, alt)) return true;
            }
        }
    }
    return false;
}

static float ClampFloat(float v, float lo, float hi) {
    if (!(v == v)) return lo;
    return v < lo ? lo : (v > hi ? hi : v);
}

static int ClampInt(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static void ToastDebounced(const char* msg, ULONGLONG cooldownMs = 1500) {
    ULONGLONG now = GetTickCount64();
    if (now - g_lastRefuseToastMs >= cooldownMs) {
        g_lastRefuseToastMs = now;
        ml->Toast(msg);
    }
}

static void LoadSettingsFromIni() {
    char buf[64] = {};
    if (ml->Setting(MOD, "default material", buf, sizeof(buf)) > 0 && buf[0]) {
        snprintf(g_preferredMaterial, sizeof(g_preferredMaterial), "%s", buf);
    }
    if (ml->Setting(MOD, "spawn height", buf, sizeof(buf)) > 0) {
        char* endp = nullptr;
        float v = strtof(buf, &endp);
        if (endp != buf && v >= 0.0f) g_pendingSpawnHeight.store(ClampFloat(v, MIN_SPAWN_HEIGHT, MAX_SPAWN_HEIGHT));
    }
    if (ml->Setting(MOD, "grains per tick", buf, sizeof(buf)) > 0) {
        int v = atoi(buf);
        if (v > 0) g_pendingGrainsPerTick.store(ClampInt(v, MIN_GRAINS_PER_TICK, MAX_GRAINS_PER_TICK));
    }
    if (ml->Setting(MOD, "target fill pct", buf, sizeof(buf)) > 0) {
        int v = atoi(buf);
        if (v > 0) g_pendingTargetFillPct.store(ClampInt(v, MIN_TARGET_PCT, MAX_TARGET_PCT));
    }
    g_settingsLoaded = true;
}

// ============================================================================
// SEH-guarded pure POD helpers for reading/writing Dirt Town memory
// (No C++ destructors allowed inside functions that use __try / __except)
// ============================================================================

struct SehSiteRead {
    bool ok;
    bool onFoot;
    int32_t vehicleKind;
    int32_t seatIdx;
    int32_t ctrlMode;
    int32_t debugContIdx;
    int32_t contSimPlayer;
    uint8_t debugContEnabled;
    bool debugContValid;
    int32_t matCount;
    MaterialInfo mats[MAX_MATERIALS];
    bool hasContainer;
    bool isBucket;
    bool hasGrid;
    bool nonBucketAttached;
    uintptr_t machinePtr;
    uintptr_t attachMachinePtr;
    char machineName[64];
    char attachName[64];
    GameContainer containerCopy;
    double containerM3;
    double gridCapM3;
    double gridRemainM3;
    int32_t bucketNearbyGrains;
};

static bool IsContainerValid(const GameContainer* c, bool isBucket, bool* outHasGrid) {
    if (outHasGrid) *outHasGrid = false;
    if (!c || !c->enabled) return false;
    for (int i = 0; i < 3; ++i) {
        if (!isfinite(c->pos[i])) return false;
        if (!isfinite(c->axis_x[i]) || !isfinite(c->axis_y[i]) || !isfinite(c->axis_z[i])) return false;
    }
    if (c->cols_x > 0 && c->cols_z > 0) {
        if (c->cols_x > 1024 || c->cols_z > 1024) return false;
        if (!(c->dx > 0.001f && c->dx < 20.0f && c->dz > 0.001f && c->dz < 20.0f)) return false;
        if (!isfinite(c->x0) || !isfinite(c->z0)) return false;
        if (outHasGrid) *outHasGrid = true;
        return true;
    }
    // Wheel loader buckets use a gridless physical scoop container (cols_x == 0, cols_z == 0)
    return isBucket;
}

static void CopyGStrBounded(const GStr* gs, char* dst, size_t dstSize) {
    if (!dst || dstSize == 0) return;
    dst[0] = 0;
    if (!gs || !gs->p || gs->n == 0) return;
    size_t copyLen = (gs->n < dstSize - 1) ? (size_t)gs->n : (dstSize - 1);
    memcpy(dst, gs->p, copyLen);
    dst[copyLen] = 0;
}

static int32_t FindOwnedContainerIdx(
    uintptr_t site,
    uintptr_t ownBegin,
    size_t ownCount,
    uintptr_t machPtr,
    int32_t machIdx
) {
    if (machPtr && ownBegin && ownCount > 0) {
        for (size_t k = 0; k < ownCount; ++k) {
            uintptr_t entry = ownBegin + k * game_offsets::CONT_OWNER_STRIDE;
            if (*(const uintptr_t*)(entry + game_offsets::CONT_OWNER_MACHINE) == machPtr) {
                int32_t idx = *(const int32_t*)(entry + game_offsets::CONT_OWNER_INDEX);
                if (idx >= 0) return idx;
            }
        }
    }
    if (g_contForMachine && machIdx >= 0) {
        return g_contForMachine(site, (uint32_t)machIdx);
    }
    return -1;
}

static int32_t FindMachineIndexByPtr(uintptr_t mBegin, size_t mCount, uintptr_t machPtr) {
    if (!mBegin || !machPtr) return -1;
    for (size_t i = 0; i < mCount; ++i) {
        if (*(const uintptr_t*)(mBegin + i * sizeof(uintptr_t)) == machPtr) {
            return (int32_t)i;
        }
    }
    return -1;
}

static bool TryClassifyAttachedContainer(
    uintptr_t contBegin,
    size_t contCount,
    int32_t candIdx,
    uintptr_t attMachPtr,
    const char* candName,
    SehSiteRead* out,
    int* outVehKind
) {
    if (candIdx < 0 || (size_t)candIdx >= contCount) return false;
    const GameContainer* cc = (const GameContainer*)(contBegin + (size_t)candIdx * game_offsets::CONTAINER_STRIDE);
    bool cGrid = false;
    if (IsContainerValid(cc, false, &cGrid) && cGrid) {
        *outVehKind = VK_HAULER;
        out->isBucket = false;
    } else if (candName && candName[0] && IsBucketName(candName)) {
        *outVehKind = VK_LOADER;
        out->isBucket = true;
    } else {
        return false;
    }
    out->attachMachinePtr = attMachPtr;
    if (candName && candName[0]) {
        snprintf(out->attachName, sizeof(out->attachName), "%s", candName);
    }
    return true;
}

static void SehReadSiteAndContainer(
    uintptr_t site,
    uintptr_t controlledMachine,
    const char* apiMachName,
    SehSiteRead* out
) {
    memset(out, 0, sizeof(*out));
    out->debugContIdx = -1;
    out->contSimPlayer = -1;
    out->bucketNearbyGrains = -1;
    __try {
        out->seatIdx = *(const int32_t*)(site + game_offsets::SITE_SEAT);
        out->ctrlMode = *(const int32_t*)(site + game_offsets::SITE_CONTROL);

        // Resolve active seated Machine* (API pointer first, direct machines[seatIdx] fallback)
        uintptr_t machPtr = controlledMachine;
        if (!machPtr && out->seatIdx >= 0) {
            uintptr_t mBegin = *(const uintptr_t*)(site + game_offsets::SITE_MACHINES_VEC);
            uintptr_t mEnd   = *(const uintptr_t*)(site + game_offsets::SITE_MACHINES_VEC + 8);
            if (mBegin && mEnd > mBegin) {
                size_t mCount = (size_t)(mEnd - mBegin) / sizeof(uintptr_t);
                if ((size_t)out->seatIdx < mCount) {
                    machPtr = *(const uintptr_t*)(mBegin + (size_t)out->seatIdx * sizeof(uintptr_t));
                }
            }
        }
        out->machinePtr = machPtr;
        if (apiMachName && apiMachName[0]) {
            snprintf(out->machineName, sizeof(out->machineName), "%s", apiMachName);
        } else if (machPtr) {
            CopyGStrBounded((const GStr*)(machPtr + game_offsets::MACHINE_NAME_GSTR),
                            out->machineName, sizeof(out->machineName));
        }

        // On build 5c25db8fe242, SITE_CONTROL (+0x15B60) remains 2 while driving;
        // on-foot vs seated is indicated directly by the controlled machine name ("walker").
        out->onFoot = (!machPtr) || (out->seatIdx < 0) ||
                      IsMachineVariant(out->machineName, "walker") ||
                      StrCaseEq(out->machineName, "on_foot");

        int vehicleKind = VK_NONE;
        bool checkAutoDetect = false;
        if (machPtr && !out->onFoot) {
            if (IsHaulerName(out->machineName)) vehicleKind = VK_HAULER;
            else if (IsWheelLoaderName(out->machineName)) vehicleKind = VK_LOADER;
            else if (!IsExcludedMachineName(out->machineName)) checkAutoDetect = true;
        }

        // Read site material palette
        uintptr_t matBegin = *(const uintptr_t*)(site + game_offsets::SITE_MATERIALS_VEC);
        uintptr_t matEnd   = *(const uintptr_t*)(site + game_offsets::SITE_MATERIALS_VEC + 8);
        if (matBegin && matEnd >= matBegin) {
            size_t bytes = (size_t)(matEnd - matBegin);
            if (bytes % game_offsets::MATERIAL_STRIDE == 0) {
                size_t cnt = bytes / game_offsets::MATERIAL_STRIDE;
                if (cnt > (size_t)MAX_MATERIALS) cnt = (size_t)MAX_MATERIALS;
                for (size_t i = 0; i < cnt; ++i) {
                    const GStr* gs = (const GStr*)(matBegin + i * game_offsets::MATERIAL_STRIDE);
                    if (gs->p && gs->n > 0 && gs->n < 47) {
                        out->mats[out->matCount].id = (uint32_t)i;
                        memcpy(out->mats[out->matCount].name, gs->p, (size_t)gs->n);
                        out->mats[out->matCount].name[gs->n] = 0;
                        out->matCount++;
                    }
                }
            }
        }

        // Find owned hauler bed (vanilla or modded) or attached wheel-loader bucket container
        if ((vehicleKind != VK_NONE || checkAutoDetect) && machPtr && !out->onFoot) {
            uintptr_t contBegin = *(const uintptr_t*)(site + game_offsets::SITE_CONTAINERS_VEC);
            uintptr_t contEnd   = *(const uintptr_t*)(site + game_offsets::SITE_CONTAINERS_VEC + 8);
            uintptr_t attBegin  = *(const uintptr_t*)(site + game_offsets::SITE_ATTACHMENTS_VEC);
            uintptr_t attEnd    = *(const uintptr_t*)(site + game_offsets::SITE_ATTACHMENTS_VEC + 8);
            uintptr_t mBegin    = *(const uintptr_t*)(site + game_offsets::SITE_MACHINES_VEC);
            uintptr_t mEnd      = *(const uintptr_t*)(site + game_offsets::SITE_MACHINES_VEC + 8);
            uintptr_t ownBegin  = *(const uintptr_t*)(site + game_offsets::SITE_CONT_OWNERS_VEC);
            uintptr_t ownEnd    = *(const uintptr_t*)(site + game_offsets::SITE_CONT_OWNERS_VEC + 8);

            size_t ownCount = 0;
            if (ownBegin && ownEnd > ownBegin && ((size_t)(ownEnd - ownBegin) % game_offsets::CONT_OWNER_STRIDE) == 0) {
                ownCount = (size_t)(ownEnd - ownBegin) / game_offsets::CONT_OWNER_STRIDE;
                if (ownCount > 256) ownCount = 0;
            }
            size_t mCount = (mBegin && mEnd > mBegin) ? ((size_t)(mEnd - mBegin) / sizeof(uintptr_t)) : 0;
            if (mCount > 256) mCount = 0;

            if (contBegin && contEnd > contBegin) {
                size_t contBytes = (size_t)(contEnd - contBegin);
                if (contBytes % game_offsets::CONTAINER_STRIDE == 0) {
                    size_t contCount = contBytes / game_offsets::CONTAINER_STRIDE;
                    if (contCount <= 256) {
                        int32_t foundIdx = -1;
                        bool allowContainer = true;

                        if (vehicleKind == VK_HAULER) {
                            foundIdx = FindOwnedContainerIdx(site, ownBegin, ownCount, machPtr, out->seatIdx);
                        } else if (vehicleKind == VK_LOADER) {
                            // 1) Scan attachment Machine* entries whose ATT_CARRIER_MACHINE == machPtr
                            if (g_findAttachment && mCount > 0) {
                                for (size_t i = 0; i < mCount; ++i) {
                                    uintptr_t m = *(const uintptr_t*)(mBegin + i * sizeof(uintptr_t));
                                    if (!m || m == machPtr) continue;
                                    uintptr_t att = g_findAttachment(site, m);
                                    if (!att) continue;
                                    uintptr_t carrier = *(const uintptr_t*)(att + game_offsets::ATT_CARRIER_MACHINE);
                                    if (carrier != machPtr) continue;

                                    char candName[64];
                                    CopyGStrBounded((const GStr*)(m + game_offsets::MACHINE_NAME_GSTR), candName, sizeof(candName));
                                    if (candName[0]) {
                                        snprintf(out->attachName, sizeof(out->attachName), "%s", candName);
                                    }
                                    if (!candName[0] || IsBucketName(candName)) {
                                        int32_t cIdx = FindOwnedContainerIdx(site, ownBegin, ownCount, m, (int32_t)i);
                                        if (cIdx >= 0) {
                                            foundIdx = cIdx;
                                            out->attachMachinePtr = m;
                                            out->isBucket = true;
                                            out->nonBucketAttached = false;
                                            break;
                                        }
                                    } else {
                                        out->nonBucketAttached = true;
                                    }
                                }
                            }

                            // 2) Scan companion bucket sub-machines (e.g. 'large_loader' -> 'large_loader_bucket')
                            if (foundIdx < 0 && mCount > 0) {
                                for (size_t i = 0; i < mCount; ++i) {
                                    uintptr_t m = *(const uintptr_t*)(mBegin + i * sizeof(uintptr_t));
                                    if (!m || m == machPtr) continue;
                                    char candName[64];
                                    CopyGStrBounded((const GStr*)(m + game_offsets::MACHINE_NAME_GSTR), candName, sizeof(candName));
                                    if (!IsMatchingCompanionBucket(out->machineName, candName)) continue;

                                    int32_t cIdx = FindOwnedContainerIdx(site, ownBegin, ownCount, m, (int32_t)i);
                                    if (cIdx >= 0) {
                                        snprintf(out->attachName, sizeof(out->attachName), "%s", candName);
                                        foundIdx = cIdx;
                                        out->attachMachinePtr = m;
                                        out->isBucket = true;
                                        out->nonBucketAttached = false;
                                        break;
                                    }
                                }
                            }

                            // 3) Fallback: scan attachment table directly by carrier/attached machine index
                            if (foundIdx < 0 && attBegin && attEnd > attBegin) {
                                size_t attBytes = (size_t)(attEnd - attBegin);
                                if (attBytes % game_offsets::ATTACH_STRIDE == 0) {
                                    size_t attCount = attBytes / game_offsets::ATTACH_STRIDE;
                                    if (attCount <= 256) {
                                        for (size_t i = 0; i < attCount; ++i) {
                                            uintptr_t entry = attBegin + i * game_offsets::ATTACH_STRIDE;
                                            int32_t machA = *(const int32_t*)(entry + game_offsets::ATTACH_MACH_A);
                                            int32_t machB = *(const int32_t*)(entry + game_offsets::ATTACH_MACH_B);
                                            int32_t attContIdx = *(const int32_t*)(entry + game_offsets::ATTACH_CONTAINER);
                                            if (machA == out->seatIdx || machB == out->seatIdx) {
                                                if (attContIdx < 0 && g_contForMachine && machA >= 0 && machA != out->seatIdx) {
                                                    attContIdx = g_contForMachine(site, (uint32_t)machA);
                                                }
                                                if (attContIdx >= 0) {
                                                    int32_t otherIdx = (machA != out->seatIdx) ? machA : machB;
                                                    uintptr_t attMachPtr = (otherIdx >= 0 && (size_t)otherIdx < mCount)
                                                                           ? *(const uintptr_t*)(mBegin + (size_t)otherIdx * sizeof(uintptr_t))
                                                                           : 0;
                                                    char candName[64];
                                                    CopyGStrBounded((const GStr*)(entry + game_offsets::ATTACH_NAME), candName, sizeof(candName));
                                                    if (candName[0]) {
                                                        snprintf(out->attachName, sizeof(out->attachName), "%s", candName);
                                                        if (IsBucketName(candName)) {
                                                            foundIdx = attContIdx;
                                                            out->attachMachinePtr = attMachPtr;
                                                            out->isBucket = true;
                                                            out->nonBucketAttached = false;
                                                            break;
                                                        } else {
                                                            out->nonBucketAttached = true;
                                                        }
                                                    } else {
                                                        foundIdx = attContIdx;
                                                        out->attachMachinePtr = attMachPtr;
                                                        out->isBucket = true;
                                                        break;
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        } else if (checkAutoDetect) {
                            // Auto-detect modded haulers (direct ContainerGrid bed), carried tipper beds, or modded loader buckets
                            int32_t directIdx = FindOwnedContainerIdx(site, ownBegin, ownCount, machPtr, out->seatIdx);
                            if (directIdx >= 0 && (size_t)directIdx < contCount) {
                                const GameContainer* dc = (const GameContainer*)(contBegin + (size_t)directIdx * game_offsets::CONTAINER_STRIDE);
                                bool dcHasGrid = false;
                                if (IsContainerValid(dc, false, &dcHasGrid) && dcHasGrid) {
                                    foundIdx = directIdx;
                                    vehicleKind = VK_HAULER;
                                }
                            }

                            // Check carried/attached sub-machines (e.g. hooklift tipper bed, dump trailer, or modded loader bucket)
                            if (foundIdx < 0 && g_findAttachment) {
                                uintptr_t selfAtt = g_findAttachment(site, machPtr);
                                uintptr_t selfCar = selfAtt ? *(const uintptr_t*)(selfAtt + game_offsets::ATT_CARRIER_MACHINE) : 0;
                                if (selfCar && selfCar != machPtr) {
                                    int32_t carIdx = FindMachineIndexByPtr(mBegin, mCount, selfCar);
                                    int32_t cIdx = FindOwnedContainerIdx(site, ownBegin, ownCount, selfCar, carIdx);
                                    char candName[64];
                                    CopyGStrBounded((const GStr*)(selfCar + game_offsets::MACHINE_NAME_GSTR), candName, sizeof(candName));
                                    if (TryClassifyAttachedContainer(contBegin, contCount, cIdx, selfCar, candName, out, &vehicleKind)) {
                                        foundIdx = cIdx;
                                    }
                                }
                            }

                            if (foundIdx < 0 && g_findAttachment && mCount > 0) {
                                for (size_t i = 0; i < mCount; ++i) {
                                    uintptr_t m = *(const uintptr_t*)(mBegin + i * sizeof(uintptr_t));
                                    if (!m || m == machPtr) continue;
                                    uintptr_t att = g_findAttachment(site, m);
                                    if (!att) continue;
                                    if (*(const uintptr_t*)(att + game_offsets::ATT_CARRIER_MACHINE) != machPtr) continue;

                                    int32_t cIdx = FindOwnedContainerIdx(site, ownBegin, ownCount, m, (int32_t)i);
                                    char candName[64];
                                    CopyGStrBounded((const GStr*)(m + game_offsets::MACHINE_NAME_GSTR), candName, sizeof(candName));
                                    if (TryClassifyAttachedContainer(contBegin, contCount, cIdx, m, candName, out, &vehicleKind)) {
                                        foundIdx = cIdx;
                                        break;
                                    }
                                }
                            }

                            if (foundIdx < 0 && attBegin && attEnd > attBegin) {
                                size_t attBytes = (size_t)(attEnd - attBegin);
                                if (attBytes % game_offsets::ATTACH_STRIDE == 0) {
                                    size_t attCount = attBytes / game_offsets::ATTACH_STRIDE;
                                    if (attCount <= 256) {
                                        for (size_t i = 0; i < attCount; ++i) {
                                            uintptr_t entry = attBegin + i * game_offsets::ATTACH_STRIDE;
                                            int32_t machA = *(const int32_t*)(entry + game_offsets::ATTACH_MACH_A);
                                            int32_t machB = *(const int32_t*)(entry + game_offsets::ATTACH_MACH_B);
                                            int32_t attContIdx = *(const int32_t*)(entry + game_offsets::ATTACH_CONTAINER);
                                            if (machA == out->seatIdx || machB == out->seatIdx) {
                                                int32_t otherIdx = (machA != out->seatIdx) ? machA : machB;
                                                uintptr_t attMachPtr = (otherIdx >= 0 && (size_t)otherIdx < mCount)
                                                                       ? *(const uintptr_t*)(mBegin + (size_t)otherIdx * sizeof(uintptr_t))
                                                                       : 0;
                                                if (attContIdx < 0) {
                                                    attContIdx = FindOwnedContainerIdx(site, ownBegin, ownCount, attMachPtr, otherIdx);
                                                }
                                                char candName[64];
                                                CopyGStrBounded((const GStr*)(entry + game_offsets::ATTACH_NAME), candName, sizeof(candName));
                                                if (!candName[0] && attMachPtr) {
                                                    CopyGStrBounded((const GStr*)(attMachPtr + game_offsets::MACHINE_NAME_GSTR), candName, sizeof(candName));
                                                }
                                                if (TryClassifyAttachedContainer(contBegin, contCount, attContIdx, attMachPtr, candName, out, &vehicleKind)) {
                                                    foundIdx = attContIdx;
                                                    break;
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Fallback to engine ContainerForMachine if still unresolved for explicit vanilla types
                        if (foundIdx < 0 && vehicleKind != VK_NONE && !out->nonBucketAttached && g_contForMachine && out->seatIdx >= 0) {
                            foundIdx = g_contForMachine(site, (uint32_t)out->seatIdx);
                            if (foundIdx >= 0 && vehicleKind == VK_LOADER) {
                                out->isBucket = true;
                                if (attBegin && attEnd > attBegin) {
                                    size_t attBytes = (size_t)(attEnd - attBegin);
                                    if (attBytes % game_offsets::ATTACH_STRIDE == 0) {
                                        size_t attCount = attBytes / game_offsets::ATTACH_STRIDE;
                                        if (attCount <= 256) {
                                            for (size_t i = 0; i < attCount; ++i) {
                                                uintptr_t entry = attBegin + i * game_offsets::ATTACH_STRIDE;
                                                int32_t attContIdx = *(const int32_t*)(entry + game_offsets::ATTACH_CONTAINER);
                                                if (attContIdx == foundIdx) {
                                                    CopyGStrBounded((const GStr*)(entry + game_offsets::ATTACH_NAME),
                                                                    out->attachName, sizeof(out->attachName));
                                                    if (out->attachName[0] && !IsBucketName(out->attachName)) {
                                                        out->nonBucketAttached = true;
                                                        out->isBucket = false;
                                                        allowContainer = false;
                                                    }
                                                    break;
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        out->debugContIdx = foundIdx;
                        if (foundIdx >= 0 && g_contSimulator) {
                            out->contSimPlayer = g_contSimulator(site, foundIdx);
                        }
                        if (allowContainer && foundIdx >= 0 && (size_t)foundIdx < contCount) {
                            const GameContainer* c = (const GameContainer*)(contBegin + (size_t)foundIdx * game_offsets::CONTAINER_STRIDE);
                            out->debugContEnabled = c->enabled;
                            bool hasGrid = false;
                            out->debugContValid = IsContainerValid(c, out->isBucket, &hasGrid);
                            if (out->debugContValid) {
                                memcpy(&out->containerCopy, c, sizeof(GameContainer));
                                out->hasContainer = true;
                                out->hasGrid = hasGrid;
                                if (hasGrid && g_contVolumeM3) {
                                    double vol = g_contVolumeM3((const void*)((const uint8_t*)c + 0x108));
                                    out->containerM3 = isfinite(vol) && vol >= 0.0 ? vol : 0.0;

                                    int32_t nCells = c->cols_x * c->cols_z;
                                    if (nCells > 0 && nCells <= 4096) {
                                        const uint8_t* cp = (const uint8_t*)c;
                                        uintptr_t cellsBegin = *(const uintptr_t*)(cp + game_offsets::CONT_CELLS_VEC);
                                        uintptr_t cellsEnd   = *(const uintptr_t*)(cp + game_offsets::CONT_CELLS_VEC + 8);
                                        uintptr_t ceilBegin  = *(const uintptr_t*)(cp + game_offsets::CONT_CEIL_GRID_VEC);
                                        uintptr_t ceilEnd    = *(const uintptr_t*)(cp + game_offsets::CONT_CEIL_GRID_VEC + 8);
                                        uintptr_t roofBegin  = *(const uintptr_t*)(cp + game_offsets::CONT_ROOF_GRID_VEC);
                                        uintptr_t roofEnd    = *(const uintptr_t*)(cp + game_offsets::CONT_ROOF_GRID_VEC + 8);
                                        if (cellsBegin && cellsEnd >= cellsBegin &&
                                            (size_t)(cellsEnd - cellsBegin) == (size_t)nCells * game_offsets::CONT_CELL_STRIDE &&
                                            ceilBegin && ceilEnd >= ceilBegin && (size_t)(ceilEnd - ceilBegin) >= (size_t)nCells * sizeof(float) &&
                                            roofBegin && roofEnd >= roofBegin && (size_t)(roofEnd - roofBegin) >= (size_t)nCells * sizeof(float)) {
                                            const float* ceilArr = (const float*)ceilBegin;
                                            const float* roofArr = (const float*)roofBegin;
                                            double capSum = 0.0;
                                            double remSum = 0.0;
                                            for (int32_t ci = 0; ci < nCells; ++ci) {
                                                const uint8_t* cell = (const uint8_t*)(cellsBegin + (size_t)ci * game_offsets::CONT_CELL_STRIDE);
                                                float base = *(const float*)(cell + 0x00);
                                                float layers = *(const float*)(cell + 0x10) +
                                                               *(const float*)(cell + 0x14) +
                                                               *(const float*)(cell + 0x18) +
                                                               *(const float*)(cell + 0x1C);
                                                float lim = (ceilArr[ci] < roofArr[ci]) ? ceilArr[ci] : roofArr[ci];
                                                float capSpan = lim - base - 0.001f;
                                                if (capSpan > 0.0f && isfinite(capSpan)) capSum += (double)capSpan;
                                                float remSpan = lim - (base + layers) - 0.001f;
                                                if (remSpan > 0.0005f && isfinite(remSpan)) remSum += (double)remSpan;
                                            }
                                            double cellArea = (double)c->dx * (double)c->dz;
                                            out->gridCapM3 = capSum * cellArea;
                                            out->gridRemainM3 = remSum * cellArea;
                                        }
                                    }
                                } else if (!hasGrid) {
                                    uintptr_t gBegin = *(const uintptr_t*)(site + game_offsets::SITE_GRAINS_LIVE_VEC);
                                    uintptr_t gEnd   = *(const uintptr_t*)(site + game_offsets::SITE_GRAINS_LIVE_VEC + 8);
                                    if (gBegin && gEnd >= gBegin) {
                                        size_t gBytes = (size_t)(gEnd - gBegin);
                                        if (gBytes % game_offsets::GRAIN_STRIDE == 0) {
                                            size_t gCount = gBytes / game_offsets::GRAIN_STRIDE;
                                            if (gCount <= 65536) {
                                                bool useObb = (isfinite(c->half_x) && c->half_x > 0.05f && c->half_x < 10.0f &&
                                                               isfinite(c->half_y) && c->half_y > 0.05f && c->half_y < 10.0f &&
                                                               isfinite(c->half_z) && c->half_z > 0.05f && c->half_z < 10.0f);
                                                int inside = 0;
                                                for (size_t gi = 0; gi < gCount; ++gi) {
                                                    const uint8_t* gr = (const uint8_t*)(gBegin + gi * game_offsets::GRAIN_STRIDE);
                                                    int32_t act = *(const int32_t*)(gr + game_offsets::GRAIN_ACTIVE_OFFSET);
                                                    if (act == 0) continue;
                                                    const float* gp = (const float*)gr;
                                                    double dx = (double)gp[0] - c->pos[0];
                                                    double dy = (double)gp[1] - c->pos[1];
                                                    double dz = (double)gp[2] - c->pos[2];
                                                    if (useObb) {
                                                        double lx = dx * c->axis_x[0] + dy * c->axis_x[1] + dz * c->axis_x[2];
                                                        double ly = dx * c->axis_y[0] + dy * c->axis_y[1] + dz * c->axis_y[2];
                                                        double lz = dx * c->axis_z[0] + dy * c->axis_z[1] + dz * c->axis_z[2];
                                                        if (fabs(lx) <= (double)c->half_x + 0.02 &&
                                                            ly >= -(double)c->half_y && ly <= (double)c->half_y + 0.05 &&
                                                            fabs(lz) <= (double)c->half_z + 0.02) {
                                                            ++inside;
                                                        }
                                                    } else if (dy >= -0.35 && dy <= 1.25 && (dx * dx + dz * dz) <= 3.24) {
                                                        ++inside;
                                                    }
                                                }
                                                out->bucketNearbyGrains = inside;
                                                out->containerM3 = (double)inside * game_offsets::GRAIN_VOLUME_M3;
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        out->vehicleKind = vehicleKind;
        out->ok = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out->ok = false;
    }
}

static int SehSpawnGrainsBatch(
    uintptr_t site,
    const GameContainer* c,
    bool isBucket,
    float fillRatio,
    uint32_t materialId,
    float spawnHeight,
    int count,
    bool* poolFull
) {
    *poolFull = false;
    if (!g_grainsSpawn || !site || !c || count <= 0) return 0;

    int spawned = 0;
    __try {
        void* grains = (void*)(site + game_offsets::SITE_GRAINS);
        bool hasGrid = (c->cols_x > 0 && c->cols_z > 0);
        bool useObb = (!hasGrid && isfinite(c->half_x) && c->half_x > 0.05f && c->half_x < 10.0f &&
                                   isfinite(c->half_y) && c->half_y > 0.05f && c->half_y < 10.0f &&
                                   isfinite(c->half_z) && c->half_z > 0.05f && c->half_z < 10.0f);
        float originX = hasGrid ? c->x0 : (useObb ? -c->half_x : -0.50f);
        float originZ = hasGrid ? c->z0 : (useObb ? -c->half_z : -0.20f);
        float widthX  = hasGrid ? ((float)c->cols_x * c->dx) : (useObb ? (2.0f * c->half_x) : 1.00f);
        float lengthZ = hasGrid ? ((float)c->cols_z * c->dz) : (useObb ? (2.0f * c->half_z) : 0.40f);
        float clampedFill = ClampFloat(fillRatio, 0.0f, 1.0f);
        // Spawn deep inside bucket pocket so grains settle inward rather than bouncing over the rim
        float surfaceY = hasGrid
            ? (((isfinite(c->ceil) && c->ceil > 0.15f) ? c->ceil : 0.6f) * (0.72f + 0.28f * clampedFill))
            : (useObb ? (-0.25f * c->half_y + (0.75f * c->half_y) * clampedFill) : (0.24f * (0.35f + 0.65f * clampedFill)));
        float effHeight = isBucket ? ClampFloat(spawnHeight, 0.0f, 0.05f) : spawnHeight;
        float baseY = surfaceY + effHeight;

        float baseVx = isfinite(c->linear_vel[0]) ? c->linear_vel[0] : 0.0f;
        float baseVy = isfinite(c->linear_vel[1]) ? c->linear_vel[1] : 0.0f;
        float baseVz = isfinite(c->linear_vel[2]) ? c->linear_vel[2] : 0.0f;

        // Stratified 2D sweep well inside container walls/lips to minimize edge roll-off and overspill
        const int gridX = 4;
        const int gridZ = isBucket ? 3 : 5;
        const int cells = gridX * gridZ;
        float insetX = hasGrid ? (isBucket ? 0.25f : 0.20f) : (useObb ? 0.26f : 0.28f);
        float insetZ = hasGrid ? (isBucket ? 0.28f : 0.16f) : (useObb ? 0.28f : 0.30f);
        float spanX  = 1.0f - 2.0f * insetX;
        float spanZ  = 1.0f - 2.0f * insetZ;

        for (int i = 0; i < count; ++i) {
            uint32_t cell = g_spawnCellIdx % (uint32_t)cells;
            g_spawnCellIdx++;
            int cx = (int)(cell % (uint32_t)gridX);
            int cz = (int)(cell / (uint32_t)gridX);

            float ux = ((float)cx + Rand01()) / (float)gridX;
            float uz = ((float)cz + Rand01()) / (float)gridZ;

            float lx = originX + (insetX + spanX * ux) * widthX;
            float lz = originZ + (insetZ + spanZ * uz) * lengthZ;
            float ly = baseY + Rand01() * 0.010f;

            double wx = c->pos[0] + (double)lx * c->axis_x[0] + (double)ly * c->axis_y[0] + (double)lz * c->axis_z[0];
            double wy = c->pos[1] + (double)lx * c->axis_x[1] + (double)ly * c->axis_y[1] + (double)lz * c->axis_z[1];
            double wz = c->pos[2] + (double)lx * c->axis_x[2] + (double)ly * c->axis_y[2] + (double)lz * c->axis_z[2];

            float pos[3] = { (float)wx, (float)wy, (float)wz };
            // Near-zero sideways spread & ultra-gentle drop speed to prevent impact splash
            float jitter = isBucket ? 0.005f : 0.01f;
            float dropVel = isBucket ? 0.08f : 0.22f;
            float vel[3] = {
                baseVx + (Rand01() - 0.5f) * jitter,
                baseVy - dropVel,
                baseVz + (Rand01() - 0.5f) * jitter
            };

            if (!g_grainsSpawn(grains, pos, vel, materialId)) {
                *poolFull = true;
                break;
            }
            ++spawned;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return spawned;
}

static int SehFillGridBatch(
    uintptr_t site,
    int32_t contIdx,
    uint32_t materialId,
    double budgetM3,
    double* outAddedM3
) {
    *outAddedM3 = 0.0;
    if (!g_contGridAdd || !g_matMask40 || !g_matMask48 || !g_matMask50 ||
        !site || contIdx < 0 || materialId > 31 || budgetM3 <= 1e-6) {
        return 0;
    }

    int filledSteps = 0;
    __try {
        uintptr_t contBegin = *(const uintptr_t*)(site + game_offsets::SITE_CONTAINERS_VEC);
        uintptr_t contEnd   = *(const uintptr_t*)(site + game_offsets::SITE_CONTAINERS_VEC + 8);
        if (!contBegin || contEnd <= contBegin) return 0;
        size_t contBytes = (size_t)(contEnd - contBegin);
        if (contBytes % game_offsets::CONTAINER_STRIDE != 0) return 0;
        size_t contCount = contBytes / game_offsets::CONTAINER_STRIDE;
        if ((size_t)contIdx >= contCount) return 0;

        uint8_t* contPtr = (uint8_t*)(contBegin + (size_t)contIdx * game_offsets::CONTAINER_STRIDE);
        const GameContainer* c = (const GameContainer*)contPtr;
        if (!c->enabled || c->cols_x <= 0 || c->cols_z <= 0) return 0;
        if (!(c->dx > 0.001f && c->dz > 0.001f)) return 0;

        int32_t nCells = c->cols_x * c->cols_z;
        constexpr int32_t MAX_GRID_CELLS = 4096;
        if (nCells <= 0 || nCells > MAX_GRID_CELLS) return 0;

        uintptr_t cellsBegin = *(const uintptr_t*)(contPtr + game_offsets::CONT_CELLS_VEC);
        uintptr_t cellsEnd   = *(const uintptr_t*)(contPtr + game_offsets::CONT_CELLS_VEC + 8);
        uintptr_t ceilBegin  = *(const uintptr_t*)(contPtr + game_offsets::CONT_CEIL_GRID_VEC);
        uintptr_t ceilEnd    = *(const uintptr_t*)(contPtr + game_offsets::CONT_CEIL_GRID_VEC + 8);
        uintptr_t roofBegin  = *(const uintptr_t*)(contPtr + game_offsets::CONT_ROOF_GRID_VEC);
        uintptr_t roofEnd    = *(const uintptr_t*)(contPtr + game_offsets::CONT_ROOF_GRID_VEC + 8);
        if (!cellsBegin || cellsEnd < cellsBegin ||
            (size_t)(cellsEnd - cellsBegin) != (size_t)nCells * game_offsets::CONT_CELL_STRIDE) {
            return 0;
        }
        if (!ceilBegin || ceilEnd < ceilBegin || (size_t)(ceilEnd - ceilBegin) < (size_t)nCells * sizeof(float)) return 0;
        if (!roofBegin || roofEnd < roofBegin || (size_t)(roofEnd - roofBegin) < (size_t)nCells * sizeof(float)) return 0;

        const void* matsVec = (const void*)(site + game_offsets::SITE_MATERIALS_VEC);
        GridAddCtx ctx = {};
        ctx.mask40 = g_matMask40(matsVec);
        ctx.mask48 = g_matMask48(matsVec);
        ctx.mask50 = g_matMask50(matsVec);
        ctx.f3208  = *(const float*)(site + game_offsets::SITE_GRID_CTX_F0);
        ctx.f3278  = *(const float*)(site + game_offsets::SITE_GRID_CTX_F1);
        ctx.u327C  = *(const uint64_t*)(site + game_offsets::SITE_GRID_CTX_U2);

        const float* ceilArr = (const float*)ceilBegin;
        const float* roofArr = (const float*)roofBegin;
        void* gridPtr = (void*)(contPtr + offsetof(GameContainer, cols_x));
        double cellArea = (double)c->dx * (double)c->dz;
        double stepSliceVol = cellArea * 0.008;
        if (stepSliceVol < 0.0005) stepSliceVol = 0.0005;

        bool tried[MAX_GRID_CELLS] = {};
        double remain = budgetM3;
        for (int iter = 0; iter < 256 && remain > 1e-6; ++iter) {
            int32_t best = -1;
            float bestH = 0.0f;
            float bestAvailH = 0.0f;
            for (int32_t i = 0; i < nCells; ++i) {
                if (tried[i]) continue;
                const uint8_t* cell = (const uint8_t*)(cellsBegin + (size_t)i * game_offsets::CONT_CELL_STRIDE);
                float h = *(const float*)(cell + 0x00) +
                          *(const float*)(cell + 0x10) +
                          *(const float*)(cell + 0x14) +
                          *(const float*)(cell + 0x18) +
                          *(const float*)(cell + 0x1C);
                float lim = (ceilArr[i] < roofArr[i]) ? ceilArr[i] : roofArr[i];
                float availH = lim - h - 0.001f;
                if (availH > 0.0005f && (best < 0 || h < bestH)) {
                    best = i;
                    bestH = h;
                    bestAvailH = availH;
                }
            }
            if (best < 0) break;

            double cellCapVol = (double)bestAvailH * cellArea;
            double addVol = remain;
            if (addVol > cellCapVol) addVol = cellCapVol;
            if (addVol > stepSliceVol) addVol = stepSliceVol;
            if (addVol <= 1e-6) {
                tried[best] = true;
                continue;
            }

            if (g_contGridAdd(gridPtr, best, materialId, addVol, &ctx, site)) {
                remain -= addVol;
                *outAddedM3 += addVol;
                ++filledSteps;
                if (addVol >= cellCapVol * 0.99) tried[best] = true;
            } else {
                tried[best] = true;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return filledSteps;
}

static void SehLogLoaderDiag(uintptr_t site, uintptr_t loaderMachPtr, int32_t contIdx) {
    __try {
        uintptr_t mBegin = *(const uintptr_t*)(site + game_offsets::SITE_MACHINES_VEC);
        uintptr_t mEnd   = *(const uintptr_t*)(site + game_offsets::SITE_MACHINES_VEC + 8);
        size_t mCount = (mBegin && mEnd > mBegin) ? ((size_t)(mEnd - mBegin) / sizeof(uintptr_t)) : 0;
        if (mCount > 64) mCount = 64;

        uintptr_t cBegin = *(const uintptr_t*)(site + game_offsets::SITE_CONTAINERS_VEC);
        uintptr_t cEnd   = *(const uintptr_t*)(site + game_offsets::SITE_CONTAINERS_VEC + 8);
        size_t cCount = (cBegin && cEnd > cBegin && ((size_t)(cEnd - cBegin) % game_offsets::CONTAINER_STRIDE) == 0)
                        ? ((size_t)(cEnd - cBegin) / game_offsets::CONTAINER_STRIDE) : 0;

        uintptr_t attBegin = *(const uintptr_t*)(site + game_offsets::SITE_ATTACHMENTS_VEC);
        uintptr_t attEnd   = *(const uintptr_t*)(site + game_offsets::SITE_ATTACHMENTS_VEC + 8);
        size_t attCount = (attBegin && attEnd > attBegin && ((size_t)(attEnd - attBegin) % game_offsets::ATTACH_STRIDE) == 0)
                          ? ((size_t)(attEnd - attBegin) / game_offsets::ATTACH_STRIDE) : 0;

        ml->Log(MOD, "loader_diag: mach=0x%llX mCount=%zu cCount=%zu attVec=%zu contIdx=%d",
                (unsigned long long)loaderMachPtr, mCount, cCount, attCount, contIdx);

        if (contIdx >= 0 && (size_t)contIdx < cCount) {
            const GameContainer* c = (const GameContainer*)(cBegin + (size_t)contIdx * game_offsets::CONTAINER_STRIDE);
            ml->Log(MOD, "  c[%d]: en=%u cols=%dx%d x0=%.3f z0=%.3f dx=%.4f dz=%.4f ceil=%.3f pos=(%.2f,%.2f,%.2f) ay=(%.2f,%.2f,%.2f) vel=(%.2f,%.2f,%.2f)",
                    contIdx, (unsigned)c->enabled, c->cols_x, c->cols_z, c->x0, c->z0, c->dx, c->dz, c->ceil,
                    c->pos[0], c->pos[1], c->pos[2], c->axis_y[0], c->axis_y[1], c->axis_y[2],
                    c->linear_vel[0], c->linear_vel[1], c->linear_vel[2]);
        }

        for (size_t i = 0; i < mCount; ++i) {
            uintptr_t m = *(const uintptr_t*)(mBegin + i * sizeof(uintptr_t));
            if (!m) continue;
            char nm[48] = {};
            CopyGStrBounded((const GStr*)(m + game_offsets::MACHINE_NAME_GSTR), nm, sizeof(nm));
            uintptr_t att = g_findAttachment ? g_findAttachment(site, m) : 0;
            uintptr_t car = att ? *(const uintptr_t*)(att + game_offsets::ATT_CARRIER_MACHINE) : 0;
            int32_t cfm = g_contForMachine ? g_contForMachine(site, (uint32_t)i) : -1;
            if (att || cfm >= 0 || IsBucketName(nm) || m == loaderMachPtr) {
                ml->Log(MOD, "  m[%zu]=0x%llX '%s' att=0x%llX car=0x%llX cfm=%d",
                        i, (unsigned long long)m, nm, (unsigned long long)att, (unsigned long long)car, cfm);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ml->Log(MOD, "loader_diag: SEH fault");
    }
}

// ============================================================================
// Tick callback (main simulation thread)
// ============================================================================

static void OnTick(uintptr_t site) {
    if (!g_settingsLoaded) LoadSettingsFromIni();

    if (ml->KeyPressed(MOD, "toggle menu")) {
        bool nowOpen = !g_menuOpen.load();
        if (nowOpen) {
            LoadSettingsFromIni();
            g_syncSlidersNextFrame.store(true);
        }
        g_menuOpen.store(nowOpen);
    }

    if (!site || !g_buildSupported || g_faulted) {
        g_menuOpen.store(false);
        g_reqUiPouring.store(false);
        g_lastSite = 0;
        g_lastControlled = 0;
        g_cardUntil = 0;
        EnterCriticalSection(&g_lock);
        g_state.inSite = false;
        g_state.mpOnline = false;
        g_state.mpGuest = false;
        g_state.mpSimBlocked = false;
        g_state.mpGuestBucketBlocked = false;
        g_state.mpBlocked = false;
        g_state.pouring = false;
        g_gridBaselineM3 = 0.0;
        g_gridAddedSinceGain = 0.0;
        g_gridTicksSinceGain = 0;
        g_pourStallLocked = false;
        g_pourReleaseLatch = false;
        g_prevPouring = false;
        LeaveCriticalSection(&g_lock);
        return;
    }

    if (site != g_lastSite) {
        g_lastSite = site;
        g_lastControlled = 0;
        g_cardUntil = 0;
        g_reqUiPouring.store(false);
        g_bucketBaselineGrains = 0;
        g_grainsSinceIncrease = 0;
        g_ticksSinceIncrease = 0;
        g_gridBaselineM3 = 0.0;
        g_gridAddedSinceGain = 0.0;
        g_gridTicksSinceGain = 0;
        g_pourStallLocked = false;
        g_pourReleaseLatch = false;
        g_prevPouring = false;
        g_preferredAppliedForSite = false;
        EnterCriticalSection(&g_lock);
        g_state.pouring = false;
        g_state.inFlightM3 = 0.0;
        g_state.sessionGrainsSpawned = 0;
        LeaveCriticalSection(&g_lock);
    }

    // Determine controlled machine & resolve site container (beds & loader buckets)
    char apiMachName[64] = {};
    uintptr_t apiControlled = ml->Controlled(site);
    if (apiControlled) {
        ml->MachineName(apiControlled, apiMachName, sizeof(apiMachName));
    }

    SehSiteRead snap;
    SehReadSiteAndContainer(site, apiControlled, apiMachName, &snap);
    if (!snap.ok) {
        g_faulted = true;
        ml->Log(MOD, "SEH fault reading site state; disabling spawner for safety");
        EnterCriticalSection(&g_lock);
        g_state.faulted = true;
        g_state.pouring = false;
        LeaveCriticalSection(&g_lock);
        return;
    }

    uintptr_t controlled = snap.machinePtr;
    const char* machName = snap.machineName;
    int vehKind = (controlled && !snap.onFoot) ? snap.vehicleKind : VK_NONE;

    bool inVehicle = (!snap.onFoot) && (vehKind != VK_NONE) && snap.hasContainer;
    bool isBucket = inVehicle && snap.isBucket;
    bool hasGrid = inVehicle && snap.hasGrid;
    // Block hauler pouring well before steep dump angle; keep bucket margin for normal curl.
    float minAxisY = isBucket ? 0.55f : 0.82f;
    bool containerTilted = inVehicle && (snap.containerCopy.axis_y[1] < minAxisY);

    bool mpOnline = false;
    bool mpGuest = false;
    bool mpSimBlocked = false;
    int mpPlayer = 0;
    int simMach = 0;
    int simAttach = 0;
    int simCont = 0;
    if (ml->version >= 5 && ml->Session) {
        if (ml->Session(&mpPlayer) != 0) {
            mpOnline = true;
            mpGuest = (mpPlayer != 0);
            if (ml->Simulator) {
                if (controlled) {
                    simMach = ml->Simulator(site, controlled);
                    if (simMach != mpPlayer) mpSimBlocked = true;
                }
                if (snap.attachMachinePtr) {
                    simAttach = ml->Simulator(site, snap.attachMachinePtr);
                    if (simAttach != mpPlayer) mpSimBlocked = true;
                }
            }
            if (snap.debugContIdx >= 0 && snap.contSimPlayer >= 0) {
                simCont = snap.contSimPlayer;
                if (simCont != mpPlayer) mpSimBlocked = true;
            }
        }
    }
    bool mpGuestBucketBlocked = mpGuest && inVehicle && !hasGrid;
    bool mpBlocked = mpSimBlocked || mpGuestBucketBlocked;

    // Log state transitions cleanly for troubleshooting without spamming
    {
        static uintptr_t s_logSite = 0;
        static int32_t s_logSeat = -999;
        static int32_t s_logMode = -999;
        static int32_t s_logCont = -999;
        static bool s_logHas = false;
        static bool s_logMpBlocked = false;
        static int s_logKind = -1;
        static int s_logSimMach = -999;
        static int s_logSimCont = -999;
        static char s_logMach[64] = {};
        if (site != s_logSite || snap.seatIdx != s_logSeat || snap.ctrlMode != s_logMode ||
            snap.debugContIdx != s_logCont || snap.hasContainer != s_logHas || mpBlocked != s_logMpBlocked ||
            vehKind != s_logKind || simMach != s_logSimMach || simCont != s_logSimCont || strcmp(machName, s_logMach) != 0) {
            s_logSite = site;
            s_logSeat = snap.seatIdx;
            s_logMode = snap.ctrlMode;
            s_logCont = snap.debugContIdx;
            s_logHas = snap.hasContainer;
            s_logMpBlocked = mpBlocked;
            s_logKind = vehKind;
            s_logSimMach = simMach;
            s_logSimCont = simCont;
            snprintf(s_logMach, sizeof(s_logMach), "%s", machName);
            ml->Log(MOD, "state site=0x%llX apiCtrl=0x%llX mach='%s' kind=%d seat=%d mode=%d cont=%d en=%u valid=%d att='%s' has=%d grid=%d half=(%.2f,%.2f,%.2f) gCap=%.2f gRem=%.2f mp=%d p=%d sim=%d/%d/%d blk=%d",
                    (unsigned long long)site, (unsigned long long)apiControlled, machName, vehKind,
                    snap.seatIdx, snap.ctrlMode, snap.debugContIdx, (unsigned)snap.debugContEnabled,
                    (int)snap.debugContValid, snap.attachName, (int)snap.hasContainer, (int)snap.hasGrid,
                    snap.containerCopy.half_x, snap.containerCopy.half_y, snap.containerCopy.half_z,
                    snap.gridCapM3, snap.gridRemainM3, (int)mpOnline, mpPlayer, simMach, simAttach, simCont, (int)mpBlocked);
            if (vehKind == VK_LOADER && !snap.hasContainer) {
                SehLogLoaderDiag(site, controlled, snap.debugContIdx);
            }
        }
    }

    double estCapM3 = 0.0;
    if (snap.hasContainer) {
        if (snap.hasGrid) {
            if (snap.gridCapM3 > 0.05) {
                estCapM3 = snap.gridCapM3;
            } else {
                double area = (double)snap.containerCopy.cols_x * (double)snap.containerCopy.dx *
                              (double)snap.containerCopy.cols_z * (double)snap.containerCopy.dz;
                double h = (isfinite(snap.containerCopy.ceil) && snap.containerCopy.ceil > 0.15)
                           ? (double)snap.containerCopy.ceil : 0.8;
                estCapM3 = area * h * (isBucket ? 0.65 : 0.95);
            }
        } else {
            // Measure gridless bucket capacity from its container half-extents (0x80..0x88)
            bool hasExt = (isfinite(snap.containerCopy.half_x) && snap.containerCopy.half_x > 0.05f && snap.containerCopy.half_x < 10.0f &&
                           isfinite(snap.containerCopy.half_y) && snap.containerCopy.half_y > 0.05f && snap.containerCopy.half_y < 10.0f &&
                           isfinite(snap.containerCopy.half_z) && snap.containerCopy.half_z > 0.05f && snap.containerCopy.half_z < 10.0f);
            if (hasExt) {
                double boxVol = 8.0 * (double)snap.containerCopy.half_x *
                                      (double)snap.containerCopy.half_y *
                                      (double)snap.containerCopy.half_z;
                estCapM3 = boxVol * 0.45;
                if (estCapM3 < 0.30) estCapM3 = 0.30;
                if (estCapM3 > 6.00) estCapM3 = 6.00;
            } else {
                estCapM3 = ContainsCaseInsensitive(snap.attachName, "large") ? 2.2 : 1.4;
            }
        }
    }

    // Apply UI slider changes & material selection
    float spawnHeight = ClampFloat(g_pendingSpawnHeight.load(), MIN_SPAWN_HEIGHT, MAX_SPAWN_HEIGHT);
    int grainsPerTick = ClampInt(g_pendingGrainsPerTick.load(), MIN_GRAINS_PER_TICK, MAX_GRAINS_PER_TICK);
    int targetFillPct = ClampInt(g_pendingTargetFillPct.load(), MIN_TARGET_PCT, MAX_TARGET_PCT);
    double targetFillM3 = estCapM3 * ((double)targetFillPct / 100.0);

    if (g_reqSaveSettings.exchange(false)) {
        char tmp[32];
        snprintf(tmp, sizeof(tmp), "%.2f", spawnHeight);
        ml->SetSetting(MOD, "spawn height", tmp);
        snprintf(tmp, sizeof(tmp), "%d", grainsPerTick);
        ml->SetSetting(MOD, "grains per tick", tmp);
        snprintf(tmp, sizeof(tmp), "%d", targetFillPct);
        ml->SetSetting(MOD, "target fill pct", tmp);
    }

    // Process Hold-to-Pour requests and hotkeys
    bool keyPourHeld = ml->KeyHeld(MOD, "hold pour") != 0;
    bool uiPourHeld = g_reqUiPouring.load();
    bool rawPourRequested = keyPourHeld || uiPourHeld;

    EnterCriticalSection(&g_lock);
    bool switchedVehicle = (controlled != g_lastControlled) || (isBucket != g_state.isBucket);
    if (switchedVehicle) {
        bool wasPouringOnSwitch = g_prevPouring;
        g_lastControlled = controlled;
        g_state.pouring = false;
        g_state.inFlightM3 = 0.0;
        g_reqUiPouring.store(false);
        uiPourHeld = false;
        g_bucketBaselineGrains = (snap.bucketNearbyGrains >= 0) ? snap.bucketNearbyGrains : 0;
        g_grainsSinceIncrease = 0;
        g_ticksSinceIncrease = 0;
        g_gridBaselineM3 = snap.containerM3;
        g_gridAddedSinceGain = 0.0;
        g_gridTicksSinceGain = 0;
        g_pourStallLocked = false;
        if (!inVehicle) {
            g_cardUntil = 0;
            g_prevPouring = false;
        }
        // Require a fresh release if pour was still held when exiting/switching vehicles.
        if (rawPourRequested || wasPouringOnSwitch) {
            g_pourReleaseLatch = true;
            if (wasPouringOnSwitch && !inVehicle) {
                ToastDebounced("Stopped pouring (exited vehicle)", 1500);
            }
        }
    }

    double effectiveM3 = snap.containerM3;
    g_state.buildSupported = g_buildSupported;
    g_state.faulted = g_faulted;
    g_state.inSite = true;
    g_state.inVehicle = inVehicle;
    g_state.isBucket = isBucket;
    g_state.hasGrid = hasGrid;
    g_state.containerTilted = containerTilted;
    g_state.mpOnline = mpOnline;
    g_state.mpGuest = mpGuest;
    g_state.mpSimBlocked = mpSimBlocked;
    g_state.mpGuestBucketBlocked = mpGuestBucketBlocked;
    g_state.mpBlocked = mpBlocked;
    g_state.hasContainer = snap.hasContainer;
    snprintf(g_state.machineName, sizeof(g_state.machineName), "%s", machName);
    snprintf(g_state.attachName, sizeof(g_state.attachName), "%s", snap.attachName);
    g_state.currentM3 = effectiveM3;
    g_state.estCapacityM3 = estCapM3;
    g_state.targetFillM3 = targetFillM3;
    g_state.spawnHeight = spawnHeight;
    g_state.grainsPerTick = grainsPerTick;
    g_state.targetFillPct = targetFillPct;

    g_state.materialCount = snap.matCount;
    for (int i = 0; i < snap.matCount; ++i) {
        g_state.materials[i] = snap.mats[i];
    }

    if (g_state.materialCount > 0) {
        if (!g_preferredAppliedForSite) {
            g_preferredAppliedForSite = true;
            int found = 0;
            for (int i = 0; i < g_state.materialCount; ++i) {
                if (StrCaseEq(g_state.materials[i].name, g_preferredMaterial)) {
                    found = i;
                    break;
                }
            }
            g_state.selectedMatIdx = found;
        }
        if (g_state.selectedMatIdx < 0 || g_state.selectedMatIdx >= g_state.materialCount) {
            g_state.selectedMatIdx = 0;
        }
    } else {
        g_state.selectedMatIdx = 0;
    }

    int reqMat = g_reqSetMatIdx.exchange(-1);
    if (reqMat >= 0 && reqMat < g_state.materialCount) {
        g_state.selectedMatIdx = reqMat;
        snprintf(g_preferredMaterial, sizeof(g_preferredMaterial), "%s", g_state.materials[reqMat].name);
        ml->SetSetting(MOD, "default material", g_preferredMaterial);
    }

    if (ml->KeyPressed(MOD, "next material") && g_state.materialCount > 0) {
        g_state.selectedMatIdx = (g_state.selectedMatIdx + 1) % g_state.materialCount;
        snprintf(g_preferredMaterial, sizeof(g_preferredMaterial), "%s", g_state.materials[g_state.selectedMatIdx].name);
        ml->SetSetting(MOD, "default material", g_preferredMaterial);
        if (!mpBlocked) g_cardUntil = GetTickCount64() + 2000;
        char msg[96];
        snprintf(msg, sizeof(msg), "Material: %s", g_preferredMaterial);
        ml->Toast(msg);
    }

    // Track real-time fill progress for gridless buckets and open-tailgate drain on grid beds
    g_state.inFlightM3 = 0.0;
    if (inVehicle && !hasGrid && snap.bucketNearbyGrains >= 0) {
        if (snap.bucketNearbyGrains >= g_bucketBaselineGrains + 6) {
            g_bucketBaselineGrains = snap.bucketNearbyGrains;
            g_grainsSinceIncrease = 0;
            g_ticksSinceIncrease = 0;
        }
    }
    if (inVehicle && hasGrid && rawPourRequested && !g_pourStallLocked && !g_pourReleaseLatch) {
        if (snap.containerM3 >= g_gridBaselineM3 + 0.05) {
            g_gridBaselineM3 = snap.containerM3;
            g_gridAddedSinceGain = 0.0;
            g_gridTicksSinceGain = 0;
        }
    }

    bool wantPour = rawPourRequested;
    const char* partWord = isBucket ? "bucket" : "bed";
    double estTotalBeforeSpawn = effectiveM3;

    if (!rawPourRequested) {
        g_pourStallLocked = false;
        g_pourReleaseLatch = false;
        g_grainsSinceIncrease = 0;
        g_ticksSinceIncrease = 0;
        g_bucketBaselineGrains = (snap.bucketNearbyGrains >= 0) ? snap.bucketNearbyGrains : 0;
        g_gridBaselineM3 = snap.containerM3;
        g_gridAddedSinceGain = 0.0;
        g_gridTicksSinceGain = 0;
    } else if (g_pourReleaseLatch) {
        g_reqUiPouring.store(false);
        wantPour = false;
    } else {
        // Enforce hauler/bucket rule, bed tilt, open-tailgate drain, and anti-overspill target cap
        if (!inVehicle) {
            if (snap.onFoot) ToastDebounced("Get in a hauler or wheel loader with a bucket first!", 2000);
            else if (vehKind == VK_LOADER) {
                if (snap.nonBucketAttached) {
                    char msg[96];
                    snprintf(msg, sizeof(msg), "Attached '%s' is not a bucket!", snap.attachName[0] ? snap.attachName : "tool");
                    ToastDebounced(msg, 2000);
                } else {
                    ToastDebounced("Attach a bucket to this loader first!", 2000);
                }
            } else {
                ToastDebounced("Must be in a hauler or loader with a bucket to pour!", 2000);
            }
            g_reqUiPouring.store(false);
            g_pourReleaseLatch = true;
            wantPour = false;
        } else if (mpBlocked) {
            ToastDebounced(mpSimBlocked
                ? "Waiting for vehicle sync (owned by another player)"
                : "Wheel loader buckets are host only (haulers work!)", 2000);
            g_reqUiPouring.store(false);
            g_pourReleaseLatch = true;
            wantPour = false;
        } else if (containerTilted) {
            ToastDebounced(isBucket ? "Level/curl back the bucket before pouring!" : "Lower the hauler bed before pouring!", 2000);
            g_reqUiPouring.store(false);
            g_pourReleaseLatch = true;
            wantPour = false;
        } else if (g_state.materialCount == 0) {
            ToastDebounced("No materials found on this site", 2000);
            g_reqUiPouring.store(false);
            g_pourReleaseLatch = true;
            wantPour = false;
        } else if (targetFillM3 <= 0.0 || (estTotalBeforeSpawn >= targetFillM3 - 0.001) || (hasGrid && snap.gridRemainM3 <= 0.002)) {
            if (hasGrid && snap.gridRemainM3 <= 0.002 && estTotalBeforeSpawn < targetFillM3 - 0.001) {
                ToastDebounced("Container full - stopped to prevent overspill", 2000);
            } else {
                char msg[96];
                snprintf(msg, sizeof(msg), "%s at %d%% target (%.2f / %.2f m3 - raise Target Fill)",
                         isBucket ? "Bucket" : "Bed", targetFillPct, effectiveM3, targetFillM3);
                ToastDebounced(msg, 2000);
            }
            g_reqUiPouring.store(false);
            g_pourReleaseLatch = true;
            wantPour = false;
        } else if (g_pourStallLocked) {
            ToastDebounced("Container full - stopped to prevent overspill", 2000);
            g_reqUiPouring.store(false);
            g_pourReleaseLatch = true;
            wantPour = false;
        }
    }

    {
        static bool s_lastRawPour = false;
        static bool s_lastAllowed = false;
        if (rawPourRequested != s_lastRawPour || wantPour != s_lastAllowed) {
            s_lastRawPour = rawPourRequested;
            s_lastAllowed = wantPour;
            ml->Log(MOD, "pour req=%d allow=%d key=%d ui=%d latch=%d cur=%.2f target=%.2f cap=%.2f tilt=%.2f grid=%d stall=%d",
                    (int)rawPourRequested, (int)wantPour, (int)keyPourHeld, (int)uiPourHeld, (int)g_pourReleaseLatch,
                    effectiveM3, targetFillM3, estCapM3, snap.containerCopy.axis_y[1], (int)hasGrid, (int)g_pourStallLocked);
        }
    }

    g_state.pouring = wantPour;
    bool shouldSpawn = g_state.pouring && inVehicle && !mpBlocked && !containerTilted && g_state.materialCount > 0;
    uint32_t activeMatId = shouldSpawn ? g_state.materials[g_state.selectedMatIdx].id : 0;
    char activeMatName[48] = {};
    if (shouldSpawn) {
        snprintf(activeMatName, sizeof(activeMatName), "%s", g_state.materials[g_state.selectedMatIdx].name);
    }

    int batchCount = grainsPerTick;
    if (isBucket && batchCount > BUCKET_MAX_GRAINS_PER_TICK) {
        batchCount = BUCKET_MAX_GRAINS_PER_TICK;
    }
    if (shouldSpawn && targetFillM3 > 0.0) {
        double estTotal = estTotalBeforeSpawn;
        if (estTotal >= 0.70 * targetFillM3) {
            int taperCap = isBucket ? 3 : 10;
            if (batchCount > taperCap) batchCount = taperCap;
        }
        double remM3 = targetFillM3 - estTotal;
        int remGrains = (int)ceil(remM3 / game_offsets::GRAIN_VOLUME_M3);
        if (remGrains < 1) remGrains = 1;
        if (batchCount > remGrains) batchCount = remGrains;
    }

    // Status line for UI
    if (!inVehicle) {
        if (snap.onFoot) {
            snprintf(g_state.statusText, sizeof(g_state.statusText), "On foot - enter a Hauler or Wheel Loader");
        } else if (vehKind == VK_HAULER) {
            snprintf(g_state.statusText, sizeof(g_state.statusText), "In %s - bed container missing (c=%d en=%u)",
                     machName, snap.debugContIdx, (unsigned)snap.debugContEnabled);
        } else if (vehKind == VK_LOADER) {
            if (snap.nonBucketAttached) {
                snprintf(g_state.statusText, sizeof(g_state.statusText), "In %s ('%s' is not a bucket)",
                         machName, snap.attachName[0] ? snap.attachName : "tool");
            } else if (snap.debugContIdx >= 0) {
                snprintf(g_state.statusText, sizeof(g_state.statusText), "In %s - bucket '%s' invalid (c=%d en=%u)",
                         machName, snap.attachName[0] ? snap.attachName : "bucket",
                         snap.debugContIdx, (unsigned)snap.debugContEnabled);
            } else {
                snprintf(g_state.statusText, sizeof(g_state.statusText), "In %s - attach a bucket to fill", machName);
            }
        } else {
            snprintf(g_state.statusText, sizeof(g_state.statusText), "In '%s' - need Hauler or Wheel Loader",
                     machName[0] ? machName : "vehicle");
        }
    } else if (mpBlocked) {
        snprintf(g_state.statusText, sizeof(g_state.statusText), "%s",
                 mpSimBlocked ? "Waiting for vehicle/bucket sync (owned by another player)"
                              : "Wheel loader buckets host only (haulers work!)");
    } else if (containerTilted) {
        snprintf(g_state.statusText, sizeof(g_state.statusText), "%s is tilted - level to fill", isBucket ? "Bucket" : "Bed");
    } else if (g_state.pouring) {
        snprintf(g_state.statusText, sizeof(g_state.statusText), "Pouring %s into %s...",
                 g_state.materials[g_state.selectedMatIdx].name, partWord);
    } else if (isBucket) {
        snprintf(g_state.statusText, sizeof(g_state.statusText), "Ready in %s (%s)%s",
                 machName, snap.attachName[0] ? snap.attachName : "bucket",
                 mpOnline ? (mpGuest ? " [MP Guest]" : " [MP Host]") : "");
    } else {
        snprintf(g_state.statusText, sizeof(g_state.statusText), "Ready in %s%s",
                 machName, mpOnline ? (mpGuest ? " [MP Guest]" : " [MP Host]") : "");
    }

    double curM3ForCard = g_state.currentM3;
    double targetForCard = g_state.targetFillM3;
    float fillRatioForSpawn = (estCapM3 > 0.05) ? (float)(effectiveM3 / estCapM3) : 0.0f;
    LeaveCriticalSection(&g_lock);

    // Fill grid-backed haulers directly into ContainerGrid (zero overspill in SP & MP),
    // and spawn gentle local grains for gridless buckets with real-time inside-OBB cap checks.
    if (shouldSpawn) {
        if (hasGrid) {
            if (activeMatId > 31) {
                ToastDebounced("Material ID exceeds ContainerGrid limit");
            } else {
                double remTarget = (targetFillM3 > 0.0) ? (targetFillM3 - snap.containerM3) : ((double)batchCount * game_offsets::GRAIN_VOLUME_M3);
                double budgetM3 = (double)batchCount * game_offsets::GRAIN_VOLUME_M3;
                if (budgetM3 > remTarget) budgetM3 = remTarget;
                double addedM3 = 0.0;
                int steps = SehFillGridBatch(site, snap.debugContIdx, activeMatId, budgetM3, &addedM3);
                if (steps < 0) {
                    g_faulted = true;
                    EnterCriticalSection(&g_lock);
                    g_state.faulted = true;
                    g_state.pouring = false;
                    LeaveCriticalSection(&g_lock);
                    ml->Toast("Hauler Fill encountered an error and stopped");
                } else {
                    bool fullStop = (addedM3 <= 1e-6);
                    bool drainingOut = false;
                    EnterCriticalSection(&g_lock);
                    if (addedM3 > 0.0) {
                        g_state.sessionGrainsSpawned += (uint64_t)(addedM3 / game_offsets::GRAIN_VOLUME_M3 + 0.5);
                        g_state.inFlightM3 = 0.0;
                        g_state.currentM3 = snap.containerM3 + addedM3;
                        g_gridAddedSinceGain += addedM3;
                        g_gridTicksSinceGain++;
                        if ((g_gridTicksSinceGain >= 15U && g_gridAddedSinceGain >= 0.35 &&
                             snap.containerM3 < g_gridBaselineM3 + g_gridAddedSinceGain * 0.35) ||
                            (g_gridTicksSinceGain >= 6U && g_gridAddedSinceGain >= 0.15 &&
                             snap.containerM3 + 0.05 < g_gridBaselineM3)) {
                            drainingOut = true;
                        }
                    }
                    if (fullStop || drainingOut) {
                        g_pourStallLocked = true;
                        g_pourReleaseLatch = true;
                        g_reqUiPouring.store(false);
                        g_state.pouring = false;
                    }
                    LeaveCriticalSection(&g_lock);
                    if (drainingOut) {
                        ToastDebounced("Material spilling out (check tailgate / bed) - stopped!", 2000);
                    } else if (fullStop) {
                        ToastDebounced("Container full - stopped to prevent overspill");
                    }
                }
            }
        } else {
            bool poolFull = false;
            int nSpawned = SehSpawnGrainsBatch(site, &snap.containerCopy, isBucket, fillRatioForSpawn,
                                               activeMatId, spawnHeight, batchCount, &poolFull);
            if (nSpawned < 0) {
                g_faulted = true;
                EnterCriticalSection(&g_lock);
                g_state.faulted = true;
                g_state.pouring = false;
                LeaveCriticalSection(&g_lock);
                ml->Toast("Hauler Fill encountered an error and stopped");
            } else {
                bool stalledOverflow = false;
                EnterCriticalSection(&g_lock);
                g_state.sessionGrainsSpawned += (uint64_t)nSpawned;
                if (nSpawned > 0 && snap.bucketNearbyGrains >= 0) {
                    g_grainsSinceIncrease += (uint64_t)nSpawned;
                    g_ticksSinceIncrease++;
                    if ((g_ticksSinceIncrease >= 14U && g_grainsSinceIncrease >= 24ULL) ||
                        (snap.bucketNearbyGrains + 4 < g_bucketBaselineGrains)) {
                        g_pourStallLocked = true;
                        g_pourReleaseLatch = true;
                        g_reqUiPouring.store(false);
                        g_state.pouring = false;
                        stalledOverflow = true;
                    }
                }
                if (poolFull) {
                    g_state.pouring = false;
                }
                LeaveCriticalSection(&g_lock);
                if (poolFull) {
                    ToastDebounced("Grain pool is full (65,535 active grains)!");
                } else if (stalledOverflow) {
                    ToastDebounced("Bucket full - stopped to prevent overspill");
                }
            }
        }
    }

    bool activeCard = false;
    EnterCriticalSection(&g_lock);
    activeCard = g_state.pouring;
    curM3ForCard = g_state.currentM3;
    g_prevPouring = activeCard;
    LeaveCriticalSection(&g_lock);

    if (activeCard) {
        g_cardUntil = GetTickCount64() + 1200;
    }

    // Show bottom paper card while active
    if (GetTickCount64() < g_cardUntil && inVehicle && !mpBlocked) {
        char kMat[24] = {}, kMenu[24] = {}, kPour[24] = {};
        ml->KeyName(MOD, "next material", kMat, sizeof(kMat));
        ml->KeyName(MOD, "toggle menu", kMenu, sizeof(kMenu));
        ml->KeyName(MOD, "hold pour", kPour, sizeof(kPour));

        char stateLine[112];
        const char* selName = activeMatName[0] ? activeMatName : g_preferredMaterial;
        if (activeCard) {
            snprintf(stateLine, sizeof(stateLine), "Pouring %s into %s (%.2f / %.2f m3)",
                     selName, partWord, curM3ForCard, targetForCard);
        } else {
            snprintf(stateLine, sizeof(stateLine), "Material: %s (%.2f m3 in %s)", selName, curM3ForCard, partWord);
        }

        char hintLine[96];
        snprintf(hintLine, sizeof(hintLine), "Hold %s to pour cleanly into %s", kPour[0] ? kPour : "pour key", partWord);

        MLCard c = {};
        c.title = "Hauler Fill";
        c.state = stateLine;
        c.keys = 2;
        c.key[0] = kMat;  c.what[0] = "Next material";
        c.key[1] = kMenu; c.what[1] = g_menuOpen.load() ? "Close menu" : "Open menu";
        c.hint = hintLine;
        ml->Card(&c);
    }
}

// ============================================================================
// Frame callback (ImGui clipboard UI)
// ============================================================================

static void OnFrame(uintptr_t site) {
    (void)site;
    if (!g_menuOpen.load()) {
        if (g_mouseFreed) {
            ml->FreeMouse(MOD, 0);
            g_mouseFreed = false;
        }
        g_reqUiPouring.store(false);
        return;
    }

    MLImGui g;
    if (!ml->ImGui(&g)) {
        g_reqUiPouring.store(false);
        return;
    }
    if (!g_mouseFreed) {
        ml->FreeMouse(MOD, 1);
        g_mouseFreed = true;
    }

    UiSnapshot s;
    EnterCriticalSection(&g_lock);
    s = g_state;
    LeaveCriticalSection(&g_lock);

    paper::Begin(g);
    const float k = paper::S();
    ImGui::SetNextWindowSize(ImVec2(440.0f * k, 560.0f * k), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(390.0f * k, 440.0f * k), ImVec2(640.0f * k, 780.0f * k));

    if (ImGui::Begin("##hauler_fill", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse)) {
        paper::KeepOnScreen();
        paper::Sheet();
        if (paper::Title("HAULER FILL", "Close")) {
            g_menuOpen.store(false);
            ml->FreeMouse(MOD, 0);
            g_mouseFreed = false;
            g_reqUiPouring.store(false);
        }

        if (!s.buildSupported || s.faulted) {
            paper::Note(s.faulted ? "Spawner stopped due to memory guard fault." : "Unsupported game build (requires 0.2.0 5c25db8fe242).");
            ImGui::End();
            return;
        }

        // Status & Container Gauge
        paper::Sub("Vehicle Check");
        paper::Dim(s.statusText, s.inVehicle && !s.containerTilted && !s.mpBlocked ? paper::kInk : paper::kRed);
        if (s.mpOnline) {
            paper::Note(s.mpGuest
                ? "Multiplayer Guest: haulers fill & sync to host/peers. Wheel loader buckets: host only."
                : "Multiplayer Host: haulers & wheel loader buckets sync to guests. Wheel loader buckets: host only for guests.");
        } else {
            paper::Note("Multiplayer: haulers work for host & guests; wheel loader buckets: host only.");
        }

        if (s.inVehicle && s.hasContainer) {
            double cap = s.estCapacityM3 > 0.2 ? s.estCapacityM3 : 1.0;
            float frac = (float)(s.currentM3 / cap);
            if (frac > 1.0f) frac = 1.0f;
            char val[48];
            snprintf(val, sizeof(val), "%.2f / %.2f m3", s.currentM3, s.targetFillM3);
            paper::Gauge(s.isBucket ? "Bucket" : "Bed", frac, val, s.pouring ? paper::kRed : paper::kInk, 126.0f);
        }

        paper::Rule();
        paper::Sub("Material");

        if (s.materialCount == 0) {
            paper::Note("No site materials loaded yet.");
        } else {
            float availW = ImGui::GetContentRegionAvail().x;
            float listH = 148.0f * k;
            ImGui::BeginChild("##mat_list", ImVec2(availW, listH), false);
            const int cols = 2;
            float colW = (availW - 14.0f * k) / cols;
            for (int i = 0; i < s.materialCount; ++i) {
                if (i % cols != 0) ImGui::SameLine(0, 6.0f * k);
                ImGui::PushID(i);
                bool sel = (i == s.selectedMatIdx);
                if (paper::Button(s.materials[i].name, ImVec2(colW, 26.0f * k), sel, paper::kCaps * 0.85f, 26.0f * k)) {
                    g_reqSetMatIdx.store(i);
                }
                ImGui::PopID();
            }
            ImGui::EndChild();
            paper::Note("Note: 'rock' pours as loose rock grains (looks like gravel).");
        }

        paper::Rule();
        paper::Sub("Spawner Settings");

        static float uiHeight = 0.02f;
        static float uiRate = 30.0f;
        static float uiTargetPct = 85.0f;
        if (g_syncSlidersNextFrame.exchange(false)) {
            uiHeight = s.spawnHeight;
            uiRate = (float)s.grainsPerTick;
            uiTargetPct = (float)s.targetFillPct;
        }

        if (paper::Slider("##sh", "Drop Height", &uiHeight, MIN_SPAWN_HEIGHT, MAX_SPAWN_HEIGHT, "%.2f m")) {
            g_pendingSpawnHeight.store(uiHeight);
            g_reqSaveSettings.store(true);
        }
        if (paper::Slider("##gr", "Grains / Tick", &uiRate, (float)MIN_GRAINS_PER_TICK, (float)MAX_GRAINS_PER_TICK, "%.0f")) {
            g_pendingGrainsPerTick.store((int)(uiRate + 0.5f));
            g_reqSaveSettings.store(true);
        }
        if (paper::Slider("##tp", "Target Fill", &uiTargetPct, (float)MIN_TARGET_PCT, (float)MAX_TARGET_PCT, "%.0f%%")) {
            g_pendingTargetFillPct.store((int)(uiTargetPct + 0.5f));
            g_reqSaveSettings.store(true);
        }
        if (s.isBucket && (int)(uiRate + 0.5f) > BUCKET_MAX_GRAINS_PER_TICK) {
            char capNote[96];
            snprintf(capNote, sizeof(capNote), "Bucket rate auto-capped at %d grains/tick to prevent overspill.", BUCKET_MAX_GRAINS_PER_TICK);
            paper::Note(capNote);
        }

        paper::Rule();
        paper::Sub("Actions");

        bool canAct = s.inVehicle && !s.containerTilted && !s.mpBlocked && s.materialCount > 0;
        float fullW = ImGui::GetContentRegionAvail().x;

        if (!canAct) {
            ImGui::BeginDisabled();
            g_reqUiPouring.store(false);
        }
        paper::Button("Hold to Pour", ImVec2(fullW, 34.0f * k), s.pouring);
        if (canAct) {
            g_reqUiPouring.store(ImGui::IsItemActive());
        } else {
            ImGui::EndDisabled();
        }

        char kMenu[24] = {}, kPour[24] = {}, kNext[24] = {};
        ml->KeyName(MOD, "toggle menu", kMenu, sizeof(kMenu));
        ml->KeyName(MOD, "hold pour", kPour, sizeof(kPour));
        ml->KeyName(MOD, "next material", kNext, sizeof(kNext));

        char hint[160];
        snprintf(hint, sizeof(hint), "Keys: %s menu | %s hold to pour | %s material (edit in mod_configs\\hauler_fill.ini)",
                 kMenu, kPour, kNext);
        paper::Note(hint);
    }
    ImGui::End();
}

// ============================================================================
// DLL Entry
// ============================================================================

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID) {
    if (why == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_lock);
        g_lockInit = true;

        ml = MLBind();
        if (!ml) return TRUE;

        g_buildSupported = (ml->version >= 3 && ml->engine && ml->game_id &&
                            strcmp(ml->game_id, EXPECTED_GAME_ID) == 0 && ml->game != nullptr);

        if (g_buildSupported) {
            g_grainsSpawn    = (GrainsSpawnFn)(ml->game + game_offsets::RVA_GRAINS_SPAWN);
            g_contVolumeM3   = (ContVolumeM3Fn)(ml->game + game_offsets::RVA_CONT_VOLUME_M3);
            g_contForMachine = (ContForMachineFn)(ml->game + game_offsets::RVA_CONT_FOR_MACHINE);
            g_contSimulator  = (ContSimulatorFn)(ml->game + game_offsets::RVA_CONT_SIMULATOR);
            g_findAttachment = (FindAttachmentFn)(ml->game + game_offsets::RVA_FIND_ATTACHMENT);
            g_matMask40      = (MatMaskFn)(ml->game + game_offsets::RVA_MAT_MASK40);
            g_matMask48      = (MatMaskFn)(ml->game + game_offsets::RVA_MAT_MASK48);
            g_matMask50      = (MatMaskFn)(ml->game + game_offsets::RVA_MAT_MASK50);
            g_contGridAdd    = (ContGridAddFn)(ml->game + game_offsets::RVA_CONT_GRID_ADD);
        } else {
            ml->Log(MOD, "build mismatch or loader engine off (game_id='%s', expected '%s')",
                    (ml->version >= 3 && ml->game_id) ? ml->game_id : "", EXPECTED_GAME_ID);
        }

        LoadSettingsFromIni();
        bool okTick  = ml->Subscribe(MOD, ML_TICK, (void*)&OnTick) != 0;
        bool okFrame = ml->Subscribe(MOD, ML_FRAME, (void*)&OnFrame) != 0;
        ml->Log(MOD, "loaded (buildSupported=%d, tick=%d, frame=%d)", (int)g_buildSupported, (int)okTick, (int)okFrame);
    } else if (why == DLL_PROCESS_DETACH) {
        if (g_lockInit) {
            DeleteCriticalSection(&g_lock);
            g_lockInit = false;
        }
    }
    return TRUE;
}
