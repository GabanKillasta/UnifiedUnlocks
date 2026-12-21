// UnifiedUnlocks shared render-only skin and Apex camo presentation prototype.
// Retail engine offsets are pinned by SHA-256 and remain unchanged from 0.3.0.
// Interface declarations checked against Ion ae960ecc405b81e2eae307e9c0e318388daa39ea.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <wincrypt.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>

namespace uu {
constexpr char kClientHash[] = "002B36487FEC7C98882929FBCCDB506D0146BBF3270CBB964A4D21C5EDF7EEBC";
constexpr char kVstdlibHash[] = "B22952A07850D836BABDD726B27BBA87FD39228658AD44A170FD5E3B51B66CAF";
constexpr char kEngineHash[] = "58EB1A1B44B30275BDD21368DE264D856BC310D37D93A0F76F111F0026913487";
constexpr char kRtechHash[] = "D7D7230DEA3ED959422C3503F9E7C477DC356FF6CD9C3199D75A64F2BBC161DF";
constexpr size_t kSkin = 0xF80, kCamo = 0xF88, kStudio = 0x1208;
constexpr size_t kRequestCapacity = 512, kPathCapacity = 192;
constexpr size_t kFrameStageSlot = 57;
// Retail MSVC groups overloaded virtuals in reverse declaration order. Public
// Ion header comments describe declaration order, not this retail vtable order.
constexpr size_t kIntSetterSlot = 1, kStringSetterSlot = 3;
constexpr size_t kIntSetterRva = 0x4182C0, kStringSetterRva = 0x4182E0;
constexpr int kRenderStart = 6, kRenderEnd = 7;
// Logical catalog IDs are never passed directly to the engine beyond 263.
// Only the twelve verified private rows can be remapped during rendering.
constexpr int kApexCamoFirst = 200, kApexCamoCount = 452, kCamoLimit = 513;
constexpr int kDirectCamoCount = 64, kBankFirst = 264, kBankCount = 12, kPhysicalCamoCount = 276;
constexpr size_t kCamoCountRva = 0x2E3B0A8, kCamoArrayRva = 0x2E3B0B0, kPakApiRva = 0x893800;
constexpr size_t kPakBindingByPathSlot = 0x68 / sizeof(void*);
constexpr size_t kPakBindingByPathRva = 0x97D0, kFirstPersonProxyRva = 0x2CC490;
constexpr size_t kEntityTableRva = 0xB0F030, kPlayerTitanSoul = 0x15D0, kSoulTitan = 0xB38, kTitanBoss = 0x104;
#include "apex_camo_paths.inc"
static_assert(sizeof(kApexCamoPaths) / sizeof(*kApexCamoPaths) == kApexCamoCount);
static_assert(sizeof(kApexCamoNames) / sizeof(*kApexCamoNames) == kApexCamoCount);
static_assert(sizeof(kApexCamoGuids) / sizeof(*kApexCamoGuids) == kApexCamoCount);
static_assert(sizeof(kStockCamoNames) / sizeof(*kStockCamoNames) == 200);
static_assert(sizeof(kBankCamoNames) / sizeof(*kBankCamoNames) == kBankCount);
static_assert(sizeof(kBankCamoPaths) / sizeof(*kBankCamoPaths) == kBankCount);
static_assert(sizeof(kBankCamoGuids) / sizeof(*kBankCamoGuids) == kBankCount);
struct CSquirrelVM;
enum class PluginString : int { Name, LogName, Dependency };
enum class PluginField : int { Context, Color };
struct PluginData { HMODULE handle; uint64_t size; };
class Id { public: virtual const char* GetString(PluginString) = 0; virtual int64_t GetField(PluginField) = 0; };
class Callbacks { public:
    virtual void Init(HMODULE, const PluginData*, bool) = 0;
    virtual void Finalize() = 0;
    virtual bool Unload() = 0;
    virtual void OnSqvmCreated(CSquirrelVM*) = 0;
    virtual void OnSqvmDestroying(CSquirrelVM*) = 0;
    virtual void OnLibraryLoaded(HMODULE, const char*) = 0;
    virtual void RunFrame() = 0;
};
class Sys { public: virtual void Log(int64_t, int, char*) = 0; virtual void Unload(int64_t) = 0; virtual void Reload(int64_t) = 0; };
using Factory = void* (*)(const char*, int*);
using FrameFn = void (*)(void*, int);
using LocalFn = unsigned char* (*)(int);
using EntityFn = unsigned char* (*)(void*);

enum class State {
    WaitingModules, WaitingConvars, WaitingPlayer, EmptyRequest, InvalidRequest,
    UnsupportedBuild, InterfaceMismatch, HookConflict, HookLost, Unloading,
    EntityUnavailable, StudioUnavailable, StudioFormat, SkinBounds, ModelName,
    ModelMismatch, SnapshotMismatch, CamoConfiguration, Applied
};
struct Status { State state = State::WaitingModules; char text[256] = "waiting for engine modules"; };
SRWLOCK g_statusLock = SRWLOCK_INIT;
SRWLOCK g_renderLock = SRWLOCK_INIT;
struct RenderGuard {
    RenderGuard() { AcquireSRWLockExclusive(&g_renderLock); }
    ~RenderGuard() { ReleaseSRWLockExclusive(&g_renderLock); }
    RenderGuard(const RenderGuard&) = delete;
    RenderGuard& operator=(const RenderGuard&) = delete;
};
Status g_status;
Sys* g_sys = nullptr;
HMODULE g_engine = nullptr, g_vars = nullptr, g_client = nullptr;
std::atomic<HMODULE> g_verifiedRtech{nullptr};
void* g_cvar = nullptr;
void** g_slot = nullptr;
FrameFn g_original = nullptr;
LocalFn g_local = nullptr, g_viewPlayer = nullptr;
EntityFn g_viewModel = nullptr, g_weapon = nullptr, g_firstPersonProxy = nullptr;
std::atomic<bool> g_enabled{false}, g_resetRequested{false};
std::atomic<unsigned> g_active{0};
std::atomic<uint64_t> g_frames{0}, g_requests{0}, g_modelChecks{0}, g_snapshots{0}, g_applied{0};
bool g_disabled = false, g_hashesChecked = false, g_lostHook = false;
ULONGLONG g_lastReport = 0, g_lastAttempt = 0;
char g_published[256]{};

struct PerfCounters {
    std::atomic<uint64_t> queries{0}, queryHits{0}, accessChecks{0}, pakCalls{0}, pakChecks{0}, residentChecks{0}, catalogScans{0}, schemaScans{0};
};
PerfCounters g_perf;
// Time the plugin only. The original engine callback is outside both samples.
struct TimeSamples {
    std::atomic<uint64_t> ticks{0}, peak{0};
    void Add(uint64_t elapsed) {
        ticks.fetch_add(elapsed, std::memory_order_relaxed);
        auto previous = peak.load(std::memory_order_relaxed);
        while (previous < elapsed && !peak.compare_exchange_weak(previous, elapsed, std::memory_order_relaxed)) {}
    }
};
TimeSamples g_renderTime, g_tickTime;
uint64_t ClockTicks() {
    LARGE_INTEGER value{};
    QueryPerformanceCounter(&value);
    return value.QuadPart;
}
struct ValidationBatch;
thread_local ValidationBatch* g_validationBatch = nullptr;
struct ValidationBatch {
    ValidationBatch* previous = g_validationBatch;
    // Only indices below regionCount are read. Avoid clearing 2 KB per stage.
    std::array<MEMORY_BASIC_INFORMATION, 48> regions;
    size_t regionCount = 0;
    void* checkedFind = nullptr;
    bool pakChecked = false, pakGood = false;
    void* pakGlobals = nullptr;
    void* pakFind = nullptr;
    ValidationBatch() { g_validationBatch = this; }
    ~ValidationBatch() { g_validationBatch = previous; }
    ValidationBatch(const ValidationBatch&) = delete;
    ValidationBatch& operator=(const ValidationBatch&) = delete;
};
bool QueryMemory(uintptr_t cursor, MEMORY_BASIC_INFORMATION& output) {
    if (g_validationBatch) {
        for (size_t i = 0; i < g_validationBatch->regionCount; ++i) {
            const auto& region = g_validationBatch->regions[i];
            const uintptr_t begin = reinterpret_cast<uintptr_t>(region.BaseAddress);
            if (cursor >= begin && cursor - begin < region.RegionSize) {
                output = region;
                g_perf.queryHits.fetch_add(1, std::memory_order_relaxed);
                return true;
            }
        }
    }
    g_perf.queries.fetch_add(1, std::memory_order_relaxed);
    if (!VirtualQuery(reinterpret_cast<void*>(cursor), &output, sizeof(output))) return false;
    if (g_validationBatch && g_validationBatch->regionCount < g_validationBatch->regions.size())
        g_validationBatch->regions[g_validationBatch->regionCount++] = output;
    return true;
}

void Reason(State state, const char* text) {
    AcquireSRWLockExclusive(&g_statusLock);
    g_status.state = state;
    strcpy_s(g_status.text, text);
    ReleaseSRWLockExclusive(&g_statusLock);
}
Status ReadStatus() {
    AcquireSRWLockShared(&g_statusLock);
    Status result = g_status;
    ReleaseSRWLockShared(&g_statusLock);
    return result;
}
void Log(const char* message, int level = 0) {
    if (g_sys) g_sys->Log(0, level, const_cast<char*>(message));
    OutputDebugStringA(message);
    OutputDebugStringA("\n");
}
bool Accessible(const void* input, size_t length, bool writable = false) {
    g_perf.accessChecks.fetch_add(1, std::memory_order_relaxed);
    if (!input || !length) return false;
    uintptr_t cursor = reinterpret_cast<uintptr_t>(input);
    if (length > (std::numeric_limits<uintptr_t>::max)() - cursor) return false;
    const uintptr_t end = cursor + length;
    while (cursor < end) {
        MEMORY_BASIC_INFORMATION region{};
        if (!QueryMemory(cursor, region) || region.State != MEM_COMMIT ||
            (region.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
        const DWORD protection = region.Protect & 0xFF;
        if (writable && protection != PAGE_READWRITE && protection != PAGE_WRITECOPY &&
            protection != PAGE_EXECUTE_READWRITE && protection != PAGE_EXECUTE_WRITECOPY) return false;
        const uintptr_t next = reinterpret_cast<uintptr_t>(region.BaseAddress) + region.RegionSize;
        if (next <= cursor) return false;
        cursor = next;
    }
    return true;
}
// Stop at NUL before asking about the next memory region. A short valid engine
// string near a guard page must not fail because the *output capacity* is larger.
bool CopyString(const char* input, char* output, size_t capacity) {
    if (!input || !output || capacity < 1) return false;
    size_t copied = 0;
    while (copied < capacity) {
        const uintptr_t cursor = reinterpret_cast<uintptr_t>(input) + copied;
        MEMORY_BASIC_INFORMATION region{};
        if (!QueryMemory(cursor, region) || region.State != MEM_COMMIT ||
            (region.Protect & (PAGE_NOACCESS | PAGE_GUARD))) break;
        const uintptr_t end = reinterpret_cast<uintptr_t>(region.BaseAddress) + region.RegionSize;
        if (end <= cursor) break;
        const size_t available = (std::min)(capacity - copied, static_cast<size_t>(end - cursor));
        for (size_t i = 0; i < available; ++i) {
            const char value = input[copied];
            output[copied++] = value;
            if (!value) return true;
        }
    }
    output[capacity - 1] = 0;
    return false;
}
template<class T> T Virtual(void* object, size_t index) {
    if (!Accessible(object, sizeof(void*))) return nullptr;
    auto table = *reinterpret_cast<void***>(object);
    if (!Accessible(table + index, sizeof(void*))) return nullptr;
    return reinterpret_cast<T>(table[index]);
}
bool InModule(void* function, HMODULE expected) {
    HMODULE owner = nullptr;
    return function && expected && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCSTR>(function), &owner) && owner == expected;
}
bool HashMatches(HMODULE module, const char* expected) {
    wchar_t path[32768]{};
    if (!GetModuleFileNameW(module, path, 32768)) return false;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    HCRYPTPROV provider = 0;
    HCRYPTHASH hash = 0;
    bool result = false;
    if (CryptAcquireContextW(&provider, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT) &&
        CryptCreateHash(provider, CALG_SHA_256, 0, 0, &hash)) {
        BYTE buffer[65536]{};
        DWORD count = 0;
        bool good = true;
        for (;;) {
            if (!ReadFile(file, buffer, sizeof(buffer), &count, nullptr)) { good = false; break; }
            if (!count) break;
            if (!CryptHashData(hash, buffer, count, 0)) { good = false; break; }
        }
        BYTE digest[32]{};
        DWORD length = sizeof(digest);
        if (good && CryptGetHashParam(hash, HP_HASHVAL, digest, &length, 0)) {
            char hex[65]{};
            for (size_t i = 0; i < sizeof(digest); ++i) sprintf_s(hex + i * 2, 3, "%02X", digest[i]);
            result = !strcmp(hex, expected);
        }
    }
    if (hash) CryptDestroyHash(hash);
    if (provider) CryptReleaseContext(provider, 0);
    CloseHandle(file);
    return result;
}
unsigned char* Variable(const char* name) {
    using Find = void* (*)(void*, const char*);
    const auto find = Virtual<Find>(g_cvar, 15);
    if (!find) return nullptr;
    // Re-read the vtable and look up each name. Only reuse the module check
    // for the very same function during this one validation phase.
    auto address = reinterpret_cast<void*>(find);
    if (!g_validationBatch || g_validationBatch->checkedFind != address) {
        if (!InModule(address, g_vars)) return nullptr;
        if (g_validationBatch) g_validationBatch->checkedFind = address;
    }
    auto var = static_cast<unsigned char*>(find(g_cvar, name));
    if (!Accessible(var, 0x60)) return nullptr;
    char actual[128]{};
    if (!CopyString(*reinterpret_cast<const char**>(var + 0x18), actual, sizeof(actual)) || strcmp(actual, name)) return nullptr;
    auto parent = *reinterpret_cast<unsigned char**>(var + 0x38);
    return Accessible(parent, 0x60) ? parent : nullptr;
}
bool SetString(const char* name, const char* value) {
    auto var = Variable(name);
    if (!var) return false;
    // IConVar is the secondary polymorphic base at +0x30. The virtual thunk
    // receives that subobject pointer, not the complete ConVar pointer.
    void* iconvar = var + 0x30;
    using Setter = void (*)(void*, const char*);
    auto set = Virtual<Setter>(iconvar, kStringSetterSlot);
    if (!g_engine || reinterpret_cast<void*>(set) != reinterpret_cast<unsigned char*>(g_engine) + kStringSetterRva) return false;
    set(iconvar, value);
    return true;
}
bool PublishBoolean(const char* name, bool ready) {
    auto var = Variable(name);
    if (!var) return false;
    void* iconvar = var + 0x30;
    using Setter = void (*)(void*, int);
    auto set = Virtual<Setter>(iconvar, kIntSetterSlot);
    if (!g_engine || reinterpret_cast<void*>(set) != reinterpret_cast<unsigned char*>(g_engine) + kIntSetterRva) return false;
    if (*reinterpret_cast<int*>(var + 0x5C) != int(ready)) set(iconvar, int(ready));
    char current[16]{};
    const char* wanted = ready ? "1" : "0";
    if (!CopyString(*reinterpret_cast<const char**>(var + 0x48), current, sizeof(current)) || strcmp(current, wanted))
        return SetString(name, wanted);
    return true;
}
bool PublishReady(bool ready) { return PublishBoolean("uu_native_render_ready", ready); }
// Publish changes immediately. Recheck stable values periodically to repair
// external cvar resets. Never cache a pointer or a failed publication.
struct ReadyFlag {
    bool sent = false, value = false;
    ULONGLONG next = 0;
    bool Due(bool desired, ULONGLONG now) const { return !sent || value != desired || now >= next; }
    void Update(const char* name, bool desired, ULONGLONG now) {
        if (!Due(desired, now)) return;
        sent = PublishBoolean(name, desired);
        value = desired;
        next = now + 250;
    }
};
ReadyFlag g_renderFlag, g_assetFlag;

void Normalize(char* path) {
    const size_t length = strlen(path);
    if (length >= 3 && path[0] == '$' && path[1] == '"' && path[length - 1] == '"') {
        memmove(path, path + 2, length - 3);
        path[length - 3] = 0;
    }
    for (char* p = path; *p; ++p) {
        if (*p == '\\') *p = '/';
        if (*p >= 'A' && *p <= 'Z') *p += 'a' - 'A';
    }
}
const char* WeaponPath(const char* path) {
    const char* start = strstr(path, "weapons/");
    return start ? start : path;
}
const char* AssetPath(const char* path) { return !strncmp(path, "models/", 7) ? path + 7 : path; }
enum class Presentation { Skin, Camo };
struct Request {
    Presentation presentation = Presentation::Skin;
    char viewModel[kPathCapacity]{}, weaponModel[kPathCapacity]{};
    int skin = -1, camo = -1, logicalCamo = -1, viewSkin = -1, viewCamo = -2, weaponSkin = -1, weaponCamo = -2;
};
bool ParseInt(const char* text, int& value) {
    if (!text || !*text) return false;
    const bool negative = *text == '-';
    if (negative) ++text;
    if (!*text) return false;
    int n = 0;
    for (; *text; ++text) {
        if (*text < '0' || *text > '9' || n > (std::numeric_limits<int>::max)() / 10) return false;
        const int digit = *text - '0';
        if (n == (std::numeric_limits<int>::max)() / 10 && digit > (std::numeric_limits<int>::max)() % 10) return false;
        n = n * 10 + digit;
    }
    value = negative ? -n : n;
    return true;
}
bool ModelPath(const char* path, bool viewmodel, bool allowTitanView = false) {
    const size_t length = strlen(path);
    return strstr(path, "weapons/") && length >= 4 && !strcmp(path + length - 4, ".mdl") &&
        (!viewmodel || strstr(path, "ptpov_") || (allowTitanView && strstr(path, "atpov_")));
}
bool ParseRequest(const char* input, Request& output) {
    if (!input) { Reason(State::EmptyRequest, "waiting for a selected skin or camo request"); return false; }
    char text[kRequestCapacity]{};
    if (!CopyString(input, text, sizeof(text))) { Reason(State::InvalidRequest, "request is unreadable or exceeds 511 characters"); return false; }
    if (!*text) { Reason(State::EmptyRequest, "waiting for a selected skin or camo request"); return false; }
    char* fields[8] = {text};
    size_t count = 1;
    for (char* p = text; *p; ++p) if (*p == ';') {
        if (count == 8) { Reason(State::InvalidRequest, "request contains more than eight fields"); return false; }
        *p = 0; fields[count++] = p + 1;
    }
    const bool camoRequest = count == 8 && !strcmp(fields[0], "camo");
    if (count != 7 && !camoRequest) { Reason(State::InvalidRequest, "expected seven skin fields or eight fields prefixed by camo"); return false; }
    const size_t first = camoRequest ? 1 : 0;
    if (strlen(fields[first]) >= kPathCapacity || strlen(fields[first + 4]) >= kPathCapacity) {
        Reason(State::InvalidRequest, "request model path is too long"); return false;
    }
    Request parsed;
    parsed.presentation = camoRequest ? Presentation::Camo : Presentation::Skin;
    strcpy_s(parsed.viewModel, fields[first]); strcpy_s(parsed.weaponModel, fields[first + 4]);
    Normalize(parsed.viewModel); Normalize(parsed.weaponModel);
    if (!ModelPath(parsed.viewModel, true, camoRequest) || !ModelPath(parsed.weaponModel, false)) {
        Reason(State::InvalidRequest, "request must name weapon MDL assets and a ptpov viewmodel"); return false;
    }
    int selected = -1;
    if (!ParseInt(fields[first + 1], selected) || !ParseInt(fields[first + 2], parsed.viewSkin) || !ParseInt(fields[first + 3], parsed.viewCamo) ||
        !ParseInt(fields[first + 5], parsed.weaponSkin) || !ParseInt(fields[first + 6], parsed.weaponCamo)) {
        Reason(State::InvalidRequest, "request contains an invalid integer"); return false;
    }
    if ((camoRequest ? selected < kApexCamoFirst || selected >= kApexCamoFirst + kApexCamoCount : selected < 2 || selected > 63) ||
        parsed.viewSkin < 0 || parsed.viewSkin > 63 ||
        parsed.weaponSkin < 0 || parsed.weaponSkin > 63 || parsed.viewCamo < -1 || parsed.viewCamo > 1024 ||
        parsed.weaponCamo < -1 || parsed.weaponCamo > 1024) {
        Reason(State::InvalidRequest, "request skin or camo index is out of bounds"); return false;
    }
    parsed.skin = camoRequest ? 1 : selected;
    parsed.camo = camoRequest ? selected : -1;
    parsed.logicalCamo = parsed.camo;
    output = parsed;
    return true;
}
bool ReadRequest(Request& output) {
    auto var = Variable("uu_native_render_request");
    if (!var) { Reason(State::WaitingConvars, "request convar is unavailable; check enabled mod scripts"); return false; }
    return ParseRequest(*reinterpret_cast<const char**>(var + 0x48), output);
}

enum class BodyKind { Pilot, Titan };
struct BodyRequest {
    BodyKind kind = BodyKind::Pilot;
    char model[kPathCapacity]{};
    int camo = -1, renderCamo = -1, observedSkin = -1, observedCamo = -2;
    int Skin() const { return kind == BodyKind::Titan ? 2 : 1; }
    int Camo() const { return renderCamo >= 0 ? renderCamo : camo; }
};
bool AvatarPath(const char* path, BodyKind kind, bool proxy) {
    const char* asset = AssetPath(path);
    const size_t length = strlen(asset);
    if (length < 4 || strcmp(asset + length - 4, ".mdl") || strstr(asset, "..") || strchr(asset, ':')) return false;
    // A first-person proxy may use an arms asset instead of the full avatar.
    // Its identity is proven by the authoritative local CPlayer proxy getter.
    if (proxy) return strchr(asset, '/') != nullptr;
    return kind == BodyKind::Titan ? !strncmp(asset, "titans/", 7) : !strncmp(asset, "humans/pilots/", 14);
}
bool ParseBodyRequest(const char* input, BodyRequest& output, bool proxy = false) {
    if (!input) return false;
    char text[kRequestCapacity]{};
    if (!CopyString(input, text, sizeof(text))) { Reason(State::InvalidRequest, "body request is unreadable or too long"); return false; }
    if (!*text) return false;
    char* fields[6] = {text};
    size_t count = 1;
    for (char* p = text; *p; ++p) if (*p == ';') {
        if (count == 6) { Reason(State::InvalidRequest, "body request contains more than six fields"); return false; }
        *p = 0; fields[count++] = p + 1;
    }
    if (count != 6 || strcmp(fields[0], "body") || (strcmp(fields[1], "pilot") && strcmp(fields[1], "titan"))) {
        Reason(State::InvalidRequest, "body request must contain six fields and a pilot or titan kind"); return false;
    }
    BodyRequest parsed;
    parsed.kind = !strcmp(fields[1], "titan") ? BodyKind::Titan : BodyKind::Pilot;
    if (strlen(fields[2]) >= kPathCapacity) { Reason(State::InvalidRequest, "body model path is too long"); return false; }
    strcpy_s(parsed.model, fields[2]); Normalize(parsed.model);
    if (!AvatarPath(parsed.model, parsed.kind, proxy)) { Reason(State::InvalidRequest, "body model path does not match its avatar kind"); return false; }
    if (!ParseInt(fields[3], parsed.camo) || !ParseInt(fields[4], parsed.observedSkin) || !ParseInt(fields[5], parsed.observedCamo) ||
        parsed.camo < kApexCamoFirst || parsed.camo >= kApexCamoFirst + kApexCamoCount ||
        parsed.observedSkin < 0 || parsed.observedSkin > 63 || parsed.observedCamo < -1 || parsed.observedCamo > 1024) {
        Reason(State::InvalidRequest, "body request skin or camo snapshot is out of bounds"); return false;
    }
    output = parsed;
    return true;
}
bool ReadBodyRequest(const char* name, BodyRequest& output, bool proxy) {
    auto var = Variable(name);
    return var && ParseBodyRequest(*reinterpret_cast<const char**>(var + 0x48), output, proxy);
}

#include "apex_camo_bank.inc"

struct Saved {
    unsigned char* entity = nullptr; void* studio = nullptr;
    int skin = 0, camo = 0, renderSkin = -1, renderCamo = -1;
};
struct Verified { unsigned char* entity = nullptr; void* studio = nullptr; int skin = -1, camo = -1, logical = -1; };
Saved g_savedView, g_savedWeapon, g_savedBody, g_savedProxy, g_savedTitan;
Verified g_verifiedView, g_verifiedWeapon, g_verifiedBody, g_verifiedProxy, g_verifiedTitan;

bool ValidateModel(unsigned char* entity, const char* wanted, int skin, const char* label) {
    char message[256]{};
    if (!Accessible(entity, kStudio + sizeof(void*), true)) {
        sprintf_s(message, "%s entity is unavailable or not writable", label); Reason(State::EntityUnavailable, message); return false;
    }
    auto wrapper = *reinterpret_cast<unsigned char**>(entity + kStudio);
    if (!Accessible(wrapper, 16)) {
        sprintf_s(message, "%s studio wrapper is unavailable", label); Reason(State::StudioUnavailable, message); return false;
    }
    auto header = *reinterpret_cast<unsigned char**>(wrapper + 8);
    if (!Accessible(header, 240) || *reinterpret_cast<uint32_t*>(header) != 0x54534449 || *reinterpret_cast<int*>(header + 4) != 53) {
        sprintf_s(message, "%s studio header is not retail IDST version 53", label); Reason(State::StudioFormat, message); return false;
    }
    const int families = *reinterpret_cast<int*>(header + 228);
    if (families < 2 || families > 64 || skin < 1 || skin >= families) {
        sprintf_s(message, "%s skin rejected: wanted=%d model families=%d", label, skin, families); Reason(State::SkinBounds, message); return false;
    }
    const int offset = *reinterpret_cast<int*>(header + 12);
    if (offset < 0 || offset > 16000000) { Reason(State::ModelName, "model header name offset is invalid"); return false; }
    char actual[kPathCapacity]{};
    if (!CopyString(reinterpret_cast<const char*>(header + (offset ? offset : 16)), actual, sizeof(actual))) {
        Reason(State::ModelName, "model header name is unreadable or too long"); return false;
    }
    Normalize(actual);
    if (strcmp(AssetPath(actual), AssetPath(wanted))) {
        sprintf_s(message, "%s model differs: actual=%.92s requested=%.92s", label, actual, wanted);
        Reason(State::ModelMismatch, message); return false;
    }
    ++g_modelChecks;
    return true;
}
bool Snapshot(unsigned char* entity, int skin, int camo, int observedSkin, int observedCamo, Verified& verified, const char* label, int logical = -1) {
    void* studio = *reinterpret_cast<void**>(entity + kStudio);
    const int currentSkin = *reinterpret_cast<int*>(entity + kSkin), currentCamo = *reinterpret_cast<int*>(entity + kCamo);
    if (currentSkin == observedSkin && currentCamo == observedCamo) { verified = {entity, studio, skin, camo, logical}; return true; }
    // A script tick may see this plugin's temporary render values. Accept that
    // only after this exact entity/studio pair has passed a real layout snapshot.
    if (verified.entity == entity && verified.studio == studio && verified.skin == skin && verified.camo == camo && verified.logical == logical &&
        observedSkin == skin && observedCamo == camo) return true;
    char message[256]{};
    sprintf_s(message, "%s snapshot differs: native=%d/%d script=%d/%d", label, currentSkin, currentCamo, observedSkin, observedCamo);
    Reason(State::SnapshotMismatch, message); return false;
}
void SaveAndApply(unsigned char* entity, int skin, int camo, Saved& saved) {
    saved = {entity, *reinterpret_cast<void**>(entity + kStudio), *reinterpret_cast<int*>(entity + kSkin),
        *reinterpret_cast<int*>(entity + kCamo), skin, camo};
    *reinterpret_cast<int*>(entity + kSkin) = skin;
    *reinterpret_cast<int*>(entity + kCamo) = camo;
}
bool HasRenderOwner(unsigned char* entity) {
    return entity && (entity == g_savedView.entity || entity == g_savedWeapon.entity ||
        entity == g_savedBody.entity || entity == g_savedProxy.entity || entity == g_savedTitan.entity);
}
bool ValidatePair(unsigned char* view, unsigned char* weapon, const Request& request) {
    if (request.presentation == Presentation::Camo && (request.camo != PhysicalCamo(request.logicalCamo, BankRole::MatchWeapon) ||
        request.camo < kApexCamoFirst || request.camo >= kPhysicalCamoCount)) {
        Reason(State::InvalidRequest, "logical camo was not translated to its weapon physical row"); return false;
    }
    if ((view && view == weapon) || HasRenderOwner(view) || HasRenderOwner(weapon)) {
        Reason(State::EntityUnavailable, "weapon render entities alias another saved target"); return false;
    }
    if (!ValidateModel(view, request.viewModel, request.skin, "viewmodel") ||
        !ValidateModel(weapon, request.weaponModel, request.skin, "weapon")) return false;
    return Snapshot(view, request.skin, request.camo, request.viewSkin, request.viewCamo, g_verifiedView, "viewmodel", request.logicalCamo) &&
        Snapshot(weapon, request.skin, request.camo, request.weaponSkin, request.weaponCamo, g_verifiedWeapon, "weapon", request.logicalCamo);
}
bool CommitPair(unsigned char* view, unsigned char* weapon, const Request& request) {
    SaveAndApply(view, request.skin, request.camo, g_savedView); SaveAndApply(weapon, request.skin, request.camo, g_savedWeapon);
    ++g_snapshots;
    Reason(State::Applied, "applied to local weapon and viewmodel during rendering");
    return true;
}
bool ApplyVerifiedPair(unsigned char* view, unsigned char* weapon, const Request& request) {
    return ValidatePair(view, weapon, request) && CommitPair(view, weapon, request);
}
bool ApplyPair(unsigned char* view, unsigned char* weapon, const Request& request) {
    if (request.presentation == Presentation::Skin) return ApplyVerifiedPair(view, weapon, request);
    if (!g_catalogReady) { Reason(State::CamoConfiguration, "Apex catalog is not ready"); return false; }
    Request resolved = request;
    resolved.camo = PhysicalCamo(request.logicalCamo, BankRole::MatchWeapon);
    if (!ValidatePair(view, weapon, resolved) || !BindLogicalCamo(request.logicalCamo, BankRole::MatchWeapon)) return false;
    return CommitPair(view, weapon, resolved);
}
BankRole BodyRole(const Saved& saved) {
    return &saved == &g_savedBody ? BankRole::MatchBody : &saved == &g_savedProxy ? BankRole::MatchProxy : BankRole::MatchOwnedTitan;
}
bool ValidateBody(unsigned char* entity, const BodyRequest& request, const Saved& saved, Verified& verified, const char* label) {
    if (request.Camo() != PhysicalCamo(request.camo, BodyRole(saved)) || request.Camo() < kApexCamoFirst || request.Camo() >= kPhysicalCamoCount) {
        Reason(State::InvalidRequest, "logical body camo was not translated to an engine row"); return false;
    }
    // Mounted Titan/body and occasional proxy aliases are normal. The first
    // verified target owns the snapshot; never create a second restoration.
    if (HasRenderOwner(entity)) return false;
    return ValidateModel(entity, request.model, request.Skin(), label) &&
        Snapshot(entity, request.Skin(), request.Camo(), request.observedSkin, request.observedCamo, verified, label, request.camo);
}
bool CommitBody(unsigned char* entity, const BodyRequest& request, Saved& saved) {
    SaveAndApply(entity, request.Skin(), request.Camo(), saved);
    ++g_snapshots;
    Reason(State::Applied, "applied selected camo to a verified local avatar during rendering");
    return true;
}
bool ApplyVerifiedBody(unsigned char* entity, const BodyRequest& request, Saved& saved, Verified& verified, const char* label) {
    return ValidateBody(entity, request, saved, verified, label) && CommitBody(entity, request, saved);
}
bool ApplyBody(unsigned char* entity, const BodyRequest& request, Saved& saved, Verified& verified, const char* label) {
    if (!g_catalogReady) { Reason(State::CamoConfiguration, "Apex catalog is not ready"); return false; }
    const BankRole role = BodyRole(saved);
    BodyRequest resolved = request;
    resolved.renderCamo = PhysicalCamo(request.camo, role);
    return ValidateBody(entity, resolved, saved, verified, label) && BindLogicalCamo(request.camo, role) && CommitBody(entity, resolved, saved);
}
unsigned char* FirstPersonProxy(unsigned char* player) {
    return player && g_firstPersonProxy && Accessible(player, 0x2BF0) ? g_firstPersonProxy(player) : nullptr;
}
unsigned char* ResolveEntityHandle(unsigned char* table, uint32_t handle) {
    const uint32_t index = handle & 0xFFFF, serial = handle >> 16;
    if (!table || handle == 0xFFFFFFFF || index >= 0x4000 || !Accessible(table + size_t(index) * 32, 32)) return nullptr;
    auto entry = table + size_t(index) * 32;
    if (*reinterpret_cast<uint32_t*>(entry + 0x10) != serial) return nullptr;
    auto entity = *reinterpret_cast<unsigned char**>(entry + 8);
    return Accessible(entity, 12) && *reinterpret_cast<uint32_t*>(entity + 8) == handle ? entity : nullptr;
}
unsigned char* OwnedTitanFromTable(unsigned char* player, unsigned char* table) {
    if (!Accessible(player, kPlayerTitanSoul + sizeof(uint32_t))) return nullptr;
    const uint32_t playerHandle = *reinterpret_cast<uint32_t*>(player + 8);
    if (ResolveEntityHandle(table, playerHandle) != player) return nullptr;
    auto soul = ResolveEntityHandle(table, *reinterpret_cast<uint32_t*>(player + kPlayerTitanSoul));
    if (!Accessible(soul, kSoulTitan + sizeof(uint32_t))) return nullptr;
    auto titan = ResolveEntityHandle(table, *reinterpret_cast<uint32_t*>(soul + kSoulTitan));
    if (!Accessible(titan, kTitanBoss + sizeof(uint32_t))) return nullptr;
    return ResolveEntityHandle(table, *reinterpret_cast<uint32_t*>(titan + kTitanBoss)) == player ? titan : nullptr;
}
unsigned char* OwnedTitan(unsigned char* player) {
    if (!g_client) return nullptr;
    auto global = reinterpret_cast<unsigned char*>(g_client) + kEntityTableRva;
    return Accessible(global, sizeof(void*)) ? OwnedTitanFromTable(player, *reinterpret_cast<unsigned char**>(global)) : nullptr;
}
bool SameEntity(unsigned char* current, const Saved& saved) {
    return current && current == saved.entity && Accessible(current, kStudio + sizeof(void*), true) &&
        *reinterpret_cast<void**>(current + kStudio) == saved.studio;
}
void RestoreOne(unsigned char* current, Saved& saved) {
    if (SameEntity(current, saved)) {
        *reinterpret_cast<int*>(current + kSkin) = saved.skin;
        *reinterpret_cast<int*>(current + kCamo) = saved.camo;
    }
    saved = {};
}
void Restore() {
    if (!g_savedView.entity && !g_savedWeapon.entity && !g_savedBody.entity && !g_savedProxy.entity && !g_savedTitan.entity) return;
    auto player = g_local ? g_local(0) : nullptr;
    RestoreOne(g_savedTitan.entity ? OwnedTitan(player) : nullptr, g_savedTitan);
    RestoreOne(g_savedProxy.entity ? FirstPersonProxy(player) : nullptr, g_savedProxy);
    RestoreOne(player, g_savedBody);
    if (g_savedView.entity) RestoreOne(player && g_viewModel ? g_viewModel(player) : nullptr, g_savedView);
    if (g_savedWeapon.entity) RestoreOne(player && g_weapon ? g_weapon(player) : nullptr, g_savedWeapon);
}
void Reapply(unsigned char* current, const Saved& saved) {
    if (SameEntity(current, saved)) {
        *reinterpret_cast<int*>(current + kSkin) = saved.renderSkin;
        *reinterpret_cast<int*>(current + kCamo) = saved.renderCamo;
    }
}
void Frame(void* object, int stage);
bool OwnHook() { return g_slot && Accessible(g_slot, sizeof(void*)) && *g_slot == reinterpret_cast<void*>(&Frame); }

void Frame(void* object, int stage) {
    ++g_active;
    const auto begin = ClockTicks();
    {
        RenderGuard lock;
        ValidationBatch validation;
        if (stage != kRenderEnd) { Restore(); RestoreBanks(); }
        if (stage == kRenderStart && g_enabled.load()) {
            ++g_frames;
            ApplyPreviewBanks(); // Lobby model props exist even without a local player.
            auto player = g_local(0);
            if (player && player == g_viewPlayer(0)) {
                Request request;
                if (ReadRequest(request)) {
                    ++g_requests;
                    if (ApplyPair(g_viewModel(player), g_weapon(player), request)) ++g_applied;
                }
                BodyRequest body;
                if (ReadBodyRequest("uu_native_render_body_request", body, false)) {
                    ++g_requests;
                    if (ApplyBody(player, body, g_savedBody, g_verifiedBody, "local body")) ++g_applied;
                }
                if (ReadBodyRequest("uu_native_render_proxy_request", body, true)) {
                    ++g_requests;
                    if (ApplyBody(FirstPersonProxy(player), body, g_savedProxy, g_verifiedProxy, "local first-person proxy")) ++g_applied;
                }
                if (ReadBodyRequest("uu_native_render_titan_request", body, false) && body.kind == BodyKind::Titan) {
                    ++g_requests;
                    if (ApplyBody(OwnedTitan(player), body, g_savedTitan, g_verifiedTitan, "owned Titan body")) ++g_applied;
                }
            } else Reason(State::WaitingPlayer, "waiting for the local first-person player");
        }
    }
    const auto beforeEngine = ClockTicks();
    g_original(object, stage);
    const auto afterEngine = ClockTicks();
    {
        RenderGuard lock;
        ValidationBatch validation;
        // Unload may remove our slot while an already-entered callback runs.
        // Restore rather than reapply in that case: no later stage-7 callback
        // is guaranteed to arrive after the slot is removed.
        if (!g_enabled.load()) { Restore(); RestoreBanks(); }
        else if (stage == kRenderStart) {
            if (!BanksStillOwned()) { Restore(); RestoreBanks(); g_catalogReady = false; }
            const bool saved = g_savedView.entity || g_savedWeapon.entity || g_savedBody.entity || g_savedProxy.entity || g_savedTitan.entity;
            auto player = saved ? g_local(0) : nullptr;
            if (player) {
                if (g_savedView.entity) Reapply(g_viewModel(player), g_savedView);
                if (g_savedWeapon.entity) Reapply(g_weapon(player), g_savedWeapon);
                Reapply(player, g_savedBody);
                if (g_savedProxy.entity) Reapply(FirstPersonProxy(player), g_savedProxy);
                if (g_savedTitan.entity) Reapply(OwnedTitan(player), g_savedTitan);
            }
        }
        if (stage == kRenderEnd) { Restore(); RestoreBanks(); }
    }
    g_renderTime.Add((beforeEngine - begin) + (ClockTicks() - afterEngine));
    --g_active;
}

bool Attach() {
    HMODULE client = GetModuleHandleA("client.dll");
    g_vars = GetModuleHandleA("vstdlib.dll"); g_engine = GetModuleHandleA("engine.dll");
    if (!client || !g_vars || !g_engine) return false;
    if (!g_hashesChecked) {
        if (!HashMatches(client, kClientHash) || !HashMatches(g_vars, kVstdlibHash) || !HashMatches(g_engine, kEngineHash)) {
            Reason(State::UnsupportedBuild, "unsupported retail client, engine, or vstdlib build; no hook installed");
            g_disabled = true; Log(ReadStatus().text, 2); return false;
        }
        g_hashesChecked = true;
    }
    auto clientFactory = reinterpret_cast<Factory>(GetProcAddress(client, "CreateInterface"));
    auto varsFactory = reinterpret_cast<Factory>(GetProcAddress(g_vars, "CreateInterface"));
    auto object = clientFactory ? clientFactory("VClient018", nullptr) : nullptr;
    g_cvar = varsFactory ? varsFactory("VEngineCvar007", nullptr) : nullptr;
    auto original = Virtual<FrameFn>(object, kFrameStageSlot);
    if (!object || !g_cvar || reinterpret_cast<void*>(original) != reinterpret_cast<unsigned char*>(client) + 0x1900A0 ||
        !InModule(reinterpret_cast<void*>(Virtual<void*>(g_cvar, 15)), g_vars)) {
        Reason(State::InterfaceMismatch, "retail frame-stage/cvar interface differs or another hook owns VClient018 slot 57");
        g_disabled = true; Log(ReadStatus().text, 2); return false;
    }
    if (!Variable("uu_native_render_request") || !Variable("uu_native_render_ready")) {
        Reason(State::WaitingConvars, "waiting for UnifiedUnlocks mod convars"); return false;
    }
    // Verify documented setter thunks before installing any hook.
    auto ready = Variable("uu_native_render_ready");
    if (Virtual<void*>(ready + 0x30, kIntSetterSlot) != reinterpret_cast<unsigned char*>(g_engine) + kIntSetterRva ||
        Virtual<void*>(ready + 0x30, kStringSetterSlot) != reinterpret_cast<unsigned char*>(g_engine) + kStringSetterRva) {
        Reason(State::InterfaceMismatch, "IConVar setter interface differs; no hook installed");
        g_disabled = true; Log(ReadStatus().text, 2); return false;
    }
    auto base = reinterpret_cast<unsigned char*>(client);
    g_client = client;
    g_local = reinterpret_cast<LocalFn>(base + 0x14EF40); g_viewPlayer = reinterpret_cast<LocalFn>(base + 0x14EF00);
    g_viewModel = reinterpret_cast<EntityFn>(base + 0x14FFA0); g_weapon = reinterpret_cast<EntityFn>(base + 0xB19C0);
    g_firstPersonProxy = reinterpret_cast<EntityFn>(base + kFirstPersonProxyRva);
    auto slot = *reinterpret_cast<void***>(object) + kFrameStageSlot;
    DWORD protection = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &protection)) {
        Reason(State::HookConflict, "cannot make frame-stage slot writable; no hook installed"); g_disabled = true; return false;
    }
    g_original = original;
    const auto previous = InterlockedCompareExchangePointer(reinterpret_cast<void* volatile*>(slot), reinterpret_cast<void*>(&Frame), reinterpret_cast<void*>(original));
    DWORD ignored = 0; VirtualProtect(slot, sizeof(void*), protection, &ignored);
    if (previous != reinterpret_cast<void*>(original)) {
        Reason(State::HookConflict, "frame-stage slot changed during attachment; no hook replaced"); g_disabled = true; return false;
    }
    g_slot = slot; g_enabled = true; PublishReady(true);
    Reason(State::EmptyRequest, "renderer attached; waiting for a selected skin or camo request");
    Log("Render 1.2.2 full Apex performance build attached; scoped validation cache, 452 logical patterns, private banks, and retail ABI.");
    return true;
}

void Tick() {
    const auto begin = ClockTicks();
    const ULONGLONG now = GetTickCount64();
    if (!g_slot && !g_disabled && now - g_lastAttempt >= 500) { g_lastAttempt = now; Attach(); }
    if (g_slot && !OwnHook()) {
        if (!g_lostHook) Log("Frame-stage hook ownership changed; renderer paused. Restart after disabling the conflicting renderer plugin.", 2);
        g_lostHook = true; g_disabled = true; g_enabled = false;
        if (!g_active.load()) { RenderGuard lock; ValidationBatch validation; Restore(); RestoreBanks(); }
        Reason(State::HookLost, "frame-stage hook ownership changed; restart after removing the conflicting plugin");
    }
    if (g_resetRequested.exchange(false)) {
        if (g_active.load()) g_resetRequested = true;
        else {
            { RenderGuard lock; ValidationBatch validation; Restore(); RestoreBanks(); g_catalogReady = false; g_verifiedView = {}; g_verifiedWeapon = {}; g_verifiedBody = {}; g_verifiedProxy = {}; g_verifiedTitan = {}; }
            SetString("uu_native_render_request", "");
            SetString("uu_native_render_body_request", "");
            SetString("uu_native_render_proxy_request", "");
            SetString("uu_native_render_titan_request", "");
            for (const char* name : kPreviewVariables) SetString(name, "-1");
            g_published[0] = 0;
            g_renderFlag = {}; g_assetFlag = {};
        }
    }
    // Reassert a truthful handshake after convar/VM reloads; setters keep the
    // integer, float, and visible string value consistent.
    g_renderFlag.Update("uu_native_render_ready", g_enabled.load() && !g_lostHook && g_slot, now);
    RefreshApexAvailability(now);
    const Status status = ReadStatus();
    if (strcmp(g_published, status.text)) {
        if (SetString("uu_native_render_status", status.text)) strcpy_s(g_published, status.text);
    }
    g_tickTime.Add(ClockTicks() - begin);
    if (now - g_lastReport >= 10000) {
        g_lastReport = now;
        char message[640]{};
        sprintf_s(message, "renderFrames=%llu requests=%llu models=%llu snapshots=%llu applied=%llu enabled=%d hookOwned=%d reason=%s",
            g_frames.load(), g_requests.load(), g_modelChecks.load(), g_snapshots.load(), g_applied.load(),
            int(g_enabled.load()), int(OwnHook()), status.text);
        Log(message);
        char perf[512]{};
        sprintf_s(perf, "perf queries=%llu regionCacheHits=%llu pakCalls=%llu pakChecks=%llu residentReads=%llu catalogScans=%llu schemaScans=%llu",
            g_perf.queries.load(), g_perf.queryHits.load(), g_perf.pakCalls.load(), g_perf.pakChecks.load(),
            g_perf.residentChecks.load(), g_perf.catalogScans.load(), g_perf.schemaScans.load());
        Log(perf);
        static uint64_t previousFrames = 0;
        const auto frames = g_frames.load();
        const auto delta = frames - previousFrames;
        previousFrames = frames;
        LARGE_INTEGER freq{};
        QueryPerformanceFrequency(&freq);
        const double us = 1000000.0 / double(freq.QuadPart);
        const auto render = g_renderTime.ticks.exchange(0), tick = g_tickTime.ticks.exchange(0);
        const auto peakRender = g_renderTime.peak.exchange(0), peakTick = g_tickTime.peak.exchange(0);
        if (delta) {
            sprintf_s(perf, "native CPU elapsed us: frames=%llu renderPerFrame=%.2f tickPerFrame=%.2f peakStage=%.2f peakTick=%.2f",
                delta, us * double(render) / double(delta), us * double(tick) / double(delta), us * double(peakRender), us * double(peakTick));
            Log(perf);
        }
    }
}
bool Stop() {
    // A refused/deferred unload leaves the plugin alive. Never let RunFrame
    // attach a fresh hook while that unload is waiting for an in-flight call.
    g_disabled = true;
    g_enabled = false; PublishReady(false);
    PublishBoolean("uu_apex_assets_ready", false);
    Reason(State::Unloading, "renderer stopped"); SetString("uu_native_render_status", ReadStatus().text);
    if (!g_active.load()) { RenderGuard lock; ValidationBatch validation; Restore(); RestoreBanks(); }
    if (g_slot) {
        if (!OwnHook()) {
            // A later hook might retain our callback as its original. Freeing
            // this library would leave that chain pointing into unmapped code.
            Log("Unload refused because another hook may still reference this DLL; restart the game.", 1);
            return false;
        }
        DWORD protection = 0;
        if (!VirtualProtect(g_slot, sizeof(void*), PAGE_READWRITE, &protection)) return false;
        const auto previous = InterlockedCompareExchangePointer(reinterpret_cast<void* volatile*>(g_slot), reinterpret_cast<void*>(g_original), reinterpret_cast<void*>(&Frame));
        DWORD ignored = 0; VirtualProtect(g_slot, sizeof(void*), protection, &ignored);
        if (previous != reinterpret_cast<void*>(&Frame)) return false;
        g_slot = nullptr;
    }
    if (g_active.load()) return false;
    { RenderGuard lock; ValidationBatch validation; Restore(); RestoreBanks(); g_catalogReady = false; }
    SetString("uu_native_render_request", "");
    SetString("uu_native_render_body_request", "");
    SetString("uu_native_render_proxy_request", "");
    SetString("uu_native_render_titan_request", "");
    for (const char* name : kPreviewVariables) SetString(name, "-1");
    return true;
}
class Identity final : public Id {
    const char* GetString(PluginString value) override {
        switch (value) {
        case PluginString::Name: return "Unified Unlocks Render 1.2.2 full Apex performance build";
        case PluginString::LogName: return "UU_RENDER";
        case PluginString::Dependency: return "UU_RENDER";
        } return "";
    }
    int64_t GetField(PluginField value) override { return value == PluginField::Context ? 2 : 0x00B4FF; }
};
class Lifecycle final : public Callbacks {
    void Init(HMODULE module, const PluginData*, bool) override {
        auto factory = reinterpret_cast<Factory>(GetProcAddress(module, "CreateInterface"));
        g_sys = factory ? static_cast<Sys*>(factory("NSSys001", nullptr)) : nullptr;
        Log("Render 1.2.2 full Apex performance build loaded; waiting for verified retail modules and mod convars.");
    }
    void Finalize() override {}
    bool Unload() override { return Stop(); }
    void OnSqvmCreated(CSquirrelVM*) override { g_resetRequested = true; }
    void OnSqvmDestroying(CSquirrelVM*) override { g_resetRequested = true; }
    void OnLibraryLoaded(HMODULE, const char*) override {}
    void RunFrame() override { Tick(); }
};
Identity g_identity;
Lifecycle g_lifecycle;

const char* g_testName = "not run";
int g_testCount = 0;
struct Fixture {
    alignas(16) unsigned char entity[0x2C00]{}, wrapper[16]{}, header[512]{};
    Fixture(const char* model) {
        *reinterpret_cast<void**>(entity + kStudio) = wrapper;
        *reinterpret_cast<void**>(wrapper + 8) = header;
        *reinterpret_cast<uint32_t*>(header) = 0x54534449;
        *reinterpret_cast<int*>(header + 4) = 53; *reinterpret_cast<int*>(header + 12) = 256;
        *reinterpret_cast<int*>(header + 228) = 8;
        strcpy_s(reinterpret_cast<char*>(header + 256), 256, model);
        Skin() = 0; Camo() = 4;
    }
    int& Skin() { return *reinterpret_cast<int*>(entity + kSkin); }
    int& Camo() { return *reinterpret_cast<int*>(entity + kCamo); }
};
struct CvarFixture {
    void** vtable = nullptr;
    CvarFixture* parent = nullptr;
    int number = 0;
    char text[64] = "0";
};
void FixtureSetInt(void* object, int value) {
    auto fixture = static_cast<CvarFixture*>(object);
    fixture->parent->number = value;
    sprintf_s(fixture->parent->text, "%d", value);
}
void FixtureSetString(void* object, const char* value) {
    auto fixture = static_cast<CvarFixture*>(object);
    strcpy_s(fixture->parent->text, value);
}
unsigned char* g_fixtureView = nullptr;
unsigned char* g_fixtureWeapon = nullptr;
unsigned char* g_fixtureLocal = nullptr;
unsigned char* g_fixtureProxy = nullptr;
Request g_fixtureRequest;
BodyRequest g_fixtureBodyRequest;
void FixtureOriginal(void*, int) {}
void FixtureDisableDuringFrame(void*, int) {
    ApplyPair(g_fixtureView, g_fixtureWeapon, g_fixtureRequest);
    g_enabled = false;
}
void FixtureDisableBodyDuringFrame(void*, int) {
    ApplyVerifiedBody(g_fixtureLocal, g_fixtureBodyRequest, g_savedBody, g_verifiedBody, "fixture body");
    g_enabled = false;
}
int SelfTest() {
    if (g_slot || g_cvar) return -1; // Never run fixtures in an initialized game plugin.
    g_testCount = 0;
    auto check = [](bool condition, const char* name) {
        g_testName = name; ++g_testCount; return condition;
    };
    const char* text = "models/weapons/alternator_smg/ptpov_alternator_smg.mdl;3;0;4;models/weapons/alternator_smg/w_alternator_smg.mdl;0;4";
    Request request;
#define CHECK(expression, name) if (!check((expression), (name))) return g_testCount
    void* setters[8]{};
    // These literal fixture slots reproduce the binary-verified retail order.
    setters[1] = reinterpret_cast<void*>(&FixtureSetInt);
    setters[3] = reinterpret_cast<void*>(&FixtureSetString);
    CvarFixture cvar;
    cvar.vtable = setters; cvar.parent = &cvar;
    Virtual<void (*)(void*, int)>(&cvar, kIntSetterSlot)(&cvar, 1);
    CHECK(cvar.number == 1 && !strcmp(cvar.text, "1"), "retail IConVar integer slot updates number and string");
    Virtual<void (*)(void*, const char*)>(&cvar, kStringSetterSlot)(&cvar, "renderer ready");
    CHECK(!strcmp(cvar.text, "renderer ready"), "retail IConVar string slot uses string signature");
    CHECK(ParseRequest(text, request), "valid seven-field request");
    CHECK(!ParseRequest(nullptr, request) && ReadStatus().state == State::EmptyRequest, "missing request");
    CHECK(!ParseRequest("", request), "empty request");
    CHECK(!ParseRequest("models/weapons/x/ptpov_x.mdl;3;0", request), "truncated request");
    CHECK(!ParseRequest("models/weapons/x/ptpov_x.mdl;3;0;0;models/weapons/x/w_x.mdl;0;0;extra", request), "extra field");
    CHECK(!ParseRequest("models/weapons/x/ptpov_x.mdl;3;bad;0;models/weapons/x/w_x.mdl;0;0", request), "malformed integer");
    CHECK(!ParseRequest("models/weapons/x/ptpov_x.mdl;2147483648;0;0;models/weapons/x/w_x.mdl;0;0", request), "integer overflow");
    CHECK(!ParseRequest("models/weapons/x/ptpov_x.mdl;-1;0;0;models/weapons/x/w_x.mdl;0;0", request), "negative requested skin");
    CHECK(!ParseRequest("models/weapons/x/ptpov_x.mdl;3;0;0;models/weapons/x/w_x.mdl;64;0", request), "world snapshot skin bound");
    CHECK(!ParseRequest("models/weapons/x/ptpov_x.mdl;3;0;0;models/weapons/x/w_x.mdl;0;1025", request), "world snapshot camo bound");
    CHECK(!ParseRequest("models/weapons/x/w_x.mdl;3;0;0;models/weapons/x/w_x.mdl;0;0", request), "missing first-person model");
    CHECK(ParseRequest("$\"MODELS\\WEAPONS\\x\\PTPOV_x.MDL\";3;0;-1;$\"models/weapons/x/w_x.mdl\";0;0", request), "asset wrapper normalization");
    CHECK(!strcmp(request.viewModel, "models/weapons/x/ptpov_x.mdl"), "normalized path contents");
    CHECK(request.presentation == Presentation::Skin && request.skin == 3 && request.camo == -1,
        "legacy request retains skin-only presentation");
    const char* camoText = "camo;models/weapons/alternator_smg/ptpov_alternator_smg.mdl;200;0;4;models/weapons/alternator_smg/w_alternator_smg.mdl;0;4";
    Request camoRequest;
    CHECK(ParseRequest(camoText, camoRequest) && camoRequest.presentation == Presentation::Camo &&
        camoRequest.skin == 1 && camoRequest.camo == 200, "first Apex camo uses the model camo family");
    CHECK(ParseRequest("camo;models/weapons/x/ptpov_x.mdl;263;1;263;models/weapons/x/w_x.mdl;1;263", request) && request.camo == 263,
        "last packaged Apex camo is accepted");
    CHECK(!ParseRequest("camo;models/weapons/x/ptpov_x.mdl;199;0;0;models/weapons/x/w_x.mdl;0;0", request), "Apex mode cannot overwrite stock camo slots");
    CHECK(!ParseRequest("camo;models/weapons/x/ptpov_x.mdl;652;0;0;models/weapons/x/w_x.mdl;0;0", request), "Apex mode cannot select unpackaged logical camo IDs");
    CHECK(!ParseRequest("texture;models/weapons/x/ptpov_x.mdl;200;0;0;models/weapons/x/w_x.mdl;0;0", request), "unknown presentation prefix rejected");
    CHECK(!ParseRequest("camo;models/weapons/x/ptpov_x.mdl;200;0;0;models/weapons/x/w_x.mdl;0;0;extra", request), "Apex extra fields rejected");
    CHECK(!ParseRequest("camo;models/weapons/x/ptpov_x.mdl;200;0;0;models/weapons/x/w_x.mdl;0", request), "Apex truncated request rejected");
    CHECK(!ParseRequest("models/weapons/x/ptpov_x.mdl;1;0;0;models/weapons/x/w_x.mdl;0;0", request), "legacy skin mode still rejects camo-family skin 1");
    std::array<void*, kCamoLimit> camoEntries{};
    void* fixtureBinding = &camoEntries;
    camoEntries[kApexCamoFirst] = &fixtureBinding;
    CHECK(CamoTableMatches(264, camoEntries.data(), 200, &fixtureBinding), "configured appended camo row matches its exact binding");
    CHECK(!CamoTableMatches(200, camoEntries.data(), 200, &fixtureBinding), "stock-only config cannot satisfy an Apex request");
    CHECK(!CamoTableMatches(514, camoEntries.data(), 200, &fixtureBinding), "implausible config count rejected");
    CHECK(!CamoTableMatches(264, nullptr, 200, &fixtureBinding), "missing camo lookup array rejected");
    CHECK(!CamoTableMatches(264, camoEntries.data(), 199, &fixtureBinding), "stock row is never treated as an Apex row");
    CHECK(!CamoTableMatches(264, camoEntries.data(), 200, nullptr), "missing RPak binding rejected");
    CHECK(!CamoTableMatches(264, camoEntries.data(), 201, &fixtureBinding), "a different binding row cannot satisfy the selection");
    Request titanWeapon;
    CHECK(ParseRequest("camo;models/weapons/titan_predator/atpov_titan_predator.mdl;200;0;4;models/weapons/titan_predator/w_titan_predator.mdl;0;4", titanWeapon),
        "Titan camo request accepts the actual atpov weapon model convention");
    CHECK(!ParseRequest("models/weapons/titan_predator/atpov_titan_predator.mdl;3;0;4;models/weapons/titan_predator/w_titan_predator.mdl;0;4", titanWeapon),
        "legacy hidden skin protocol retains its ptpov viewmodel guard");
    BodyRequest pilotBody, titanBody, pilotProxy, bodyScratch;
    CHECK(ParseBodyRequest("body;pilot;models/humans/pilots/pilot_medium_stim.mdl;200;0;4", pilotBody) && pilotBody.Skin() == 1,
        "pilot body uses the retail camo skin family 1");
    CHECK(ParseBodyRequest("body;titan;models/titans/medium/titan_atlas.mdl;263;0;6", titanBody) && titanBody.Skin() == 2,
        "Titan body uses the retail camo skin family 2");
    CHECK(ParseBodyRequest("body;pilot;models/weapons/arms/arms_assault.mdl;201;0;7", pilotProxy, true),
        "verified first-person proxy may use an arms model");
    CHECK(!ParseBodyRequest("body;pilot;models/weapons/arms/arms_assault.mdl;201;0;7", bodyScratch),
        "an arms model cannot be submitted as the actual player body");
    CHECK(!ParseBodyRequest("body;pilot;models/titans/medium/titan_atlas.mdl;200;0;4", bodyScratch), "pilot body cannot use a Titan model path");
    CHECK(!ParseBodyRequest("body;npc;models/humans/pilots/pilot_medium_stim.mdl;200;0;4", bodyScratch), "unknown avatar kind rejected");
    CHECK(!ParseBodyRequest("body;pilot;models/humans/pilots/pilot_medium_stim.mdl;199;0;4", bodyScratch), "body cannot request a stock camo slot");
    CHECK(!ParseBodyRequest("body;pilot;models/humans/pilots/pilot_medium_stim.mdl;652;0;4", bodyScratch), "body cannot request an unpackaged logical camo ID");
    CHECK(!ParseBodyRequest("body;pilot;models/humans/pilots/pilot_medium_stim.mdl;200;64;4", bodyScratch), "body snapshot skin bound enforced");
    CHECK(!ParseBodyRequest("body;pilot;models/humans/pilots/pilot_medium_stim.mdl;200;0;-2", bodyScratch), "body snapshot camo bound enforced");
    CHECK(!ParseBodyRequest("body;pilot;models/humans/pilots/pilot_medium_stim.mdl;200;0;4;extra", bodyScratch), "body extra field rejected");
    CHECK(!ParseBodyRequest("body;pilot;models/humans/pilots/pilot_medium_stim.mdl;200;0", bodyScratch), "body truncated snapshot rejected");
    CHECK(!ParseBodyRequest("", bodyScratch), "empty body request leaves weapon presentation independent");
    SYSTEM_INFO info{}; GetSystemInfo(&info);
    auto pages = static_cast<char*>(VirtualAlloc(nullptr, size_t(info.dwPageSize) * 2, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    CHECK(pages != nullptr, "guard-page fixture allocation");
    DWORD old = 0;
    const bool guarded = VirtualProtect(pages + info.dwPageSize, info.dwPageSize, PAGE_NOACCESS, &old) != FALSE;
    strcpy_s(pages + info.dwPageSize - 4, 4, "abc");
    char copied[512]{};
    const bool copyShort = guarded && CopyString(pages + info.dwPageSize - 4, copied, sizeof(copied)) && !strcmp(copied, "abc");
    memset(pages + info.dwPageSize - 4, 'x', 4);
    const bool rejectUnterminated = guarded && !CopyString(pages + info.dwPageSize - 4, copied, sizeof(copied));
    VirtualFree(pages, 0, MEM_RELEASE);
    CHECK(copyShort, "short string beside guard page");
    CHECK(rejectUnterminated, "unterminated string beside guard page");
    CHECK(ParseRequest(text, request), "restore standard request");
    Fixture view("weapons/alternator_smg/ptpov_alternator_smg.mdl"), weapon("weapons/alternator_smg/w_alternator_smg.mdl");
    CHECK(!ValidateModel(nullptr, request.viewModel, request.skin, "test"), "null entity guard");
    CHECK(ValidateModel(view.entity, request.viewModel, 3, "test"), "retail model validation");
    CHECK(!ValidateModel(view.entity, request.viewModel, 8, "test"), "exclusive skin-family upper bound");
    *reinterpret_cast<int*>(view.header + 228) = 65;
    CHECK(!ValidateModel(view.entity, request.viewModel, 3, "test"), "implausible family count");
    *reinterpret_cast<int*>(view.header + 228) = 8;
    CHECK(!ValidateModel(view.entity, request.weaponModel, 3, "test"), "model identity guard");
    *reinterpret_cast<int*>(view.header + 4) = 54;
    CHECK(!ValidateModel(view.entity, request.viewModel, 3, "test"), "studio version guard");
    *reinterpret_cast<int*>(view.header + 4) = 53;
    Request stale = request; stale.weaponCamo = 5;
    CHECK(!ApplyPair(view.entity, weapon.entity, stale) && view.Skin() == 0 && weapon.Skin() == 0, "paired snapshot failure makes no writes");
    g_verifiedView = {}; g_verifiedWeapon = {};
    CHECK(ApplyPair(view.entity, weapon.entity, request), "apply both entities");
    CHECK(view.Skin() == 3 && view.Camo() == -1 && weapon.Skin() == 3 && weapon.Camo() == -1, "render skin and camo values");
    view.Skin() = 1; Reapply(view.entity, g_savedView);
    CHECK(view.Skin() == 3, "reapply after engine frame-stage work");
    RestoreOne(view.entity, g_savedView); RestoreOne(weapon.entity, g_savedWeapon);
    CHECK(view.Skin() == 0 && view.Camo() == 4 && weapon.Skin() == 0 && weapon.Camo() == 4, "restore server-owned values");
    Request rendered = request; rendered.viewSkin = rendered.weaponSkin = 3; rendered.viewCamo = rendered.weaponCamo = -1;
    CHECK(ApplyPair(view.entity, weapon.entity, rendered), "allow previously verified render-visible snapshot");
    RestoreOne(view.entity, g_savedView); RestoreOne(weapon.entity, g_savedWeapon);
    g_verifiedView = {}; g_verifiedWeapon = {};
    CHECK(!ApplyPair(view.entity, weapon.entity, rendered), "unverified rendered-looking snapshot is rejected");
    CHECK(!ApplyPair(view.entity, weapon.entity, camoRequest) && ReadStatus().state == State::CamoConfiguration &&
        view.Skin() == 0 && weapon.Skin() == 0, "Apex request fails closed without the real loaded configuration");
    CHECK(ApplyPair(view.entity, weapon.entity, request), "prepare skin-to-camo mode transition guard");
    RestoreOne(view.entity, g_savedView); RestoreOne(weapon.entity, g_savedWeapon);
    Request camoRendered = camoRequest;
    camoRendered.viewSkin = camoRendered.weaponSkin = 1; camoRendered.viewCamo = camoRendered.weaponCamo = 200;
    CHECK(!ApplyVerifiedPair(view.entity, weapon.entity, camoRendered), "old skin-mode proof does not authorize a new camo-mode snapshot");
    *reinterpret_cast<int*>(view.header + 228) = 2; *reinterpret_cast<int*>(weapon.header + 228) = 2;
    CHECK(ApplyVerifiedPair(view.entity, weapon.entity, camoRequest), "normal camo works on a model with only stock and camo families");
    CHECK(view.Skin() == 1 && view.Camo() == 200 && weapon.Skin() == 1 && weapon.Camo() == 200,
        "Apex presentation applies requested camo to both local entities");
    view.Skin() = 0; view.Camo() = 4; weapon.Skin() = 0; weapon.Camo() = 4;
    Reapply(view.entity, g_savedView); Reapply(weapon.entity, g_savedWeapon);
    CHECK(view.Skin() == 1 && view.Camo() == 200 && weapon.Skin() == 1 && weapon.Camo() == 200,
        "Apex values survive engine frame-stage replacement");
    RestoreOne(view.entity, g_savedView); RestoreOne(weapon.entity, g_savedWeapon);
    CHECK(view.Skin() == 0 && view.Camo() == 4 && weapon.Skin() == 0 && weapon.Camo() == 4,
        "Apex presentation restores both server-owned skin and camo values");
    CHECK(ApplyVerifiedPair(view.entity, weapon.entity, camoRendered), "verified script snapshot may observe the temporary Apex values");
    RestoreOne(view.entity, g_savedView); RestoreOne(weapon.entity, g_savedWeapon);
    Request anotherCamo = camoRendered; anotherCamo.camo = anotherCamo.viewCamo = anotherCamo.weaponCamo = 201;
    CHECK(!ApplyVerifiedPair(view.entity, weapon.entity, anotherCamo), "different Apex selection requires a fresh real snapshot");
    *reinterpret_cast<int*>(weapon.header + 228) = 1;
    CHECK(!ApplyVerifiedPair(view.entity, weapon.entity, camoRequest) && view.Skin() == 0 && view.Camo() == 4,
        "missing world-model camo family cannot partially apply viewmodel");
    *reinterpret_cast<int*>(view.header + 228) = 8; *reinterpret_cast<int*>(weapon.header + 228) = 8;
    *reinterpret_cast<int*>(weapon.header + 228) = 3;
    CHECK(!ApplyPair(view.entity, weapon.entity, request) && view.Skin() == 0, "world-model bounds cannot partially apply viewmodel");
    *reinterpret_cast<int*>(weapon.header + 228) = 8;
    CHECK(ApplyPair(view.entity, weapon.entity, request), "prepare replacement-model restoration test");
    *reinterpret_cast<void**>(view.entity + kStudio) = weapon.wrapper;
    RestoreOne(view.entity, g_savedView); RestoreOne(weapon.entity, g_savedWeapon);
    CHECK(view.Skin() == 3 && !g_savedView.entity, "never restore through a changed studio identity");
    *reinterpret_cast<void**>(view.entity + kStudio) = view.wrapper; view.Skin() = 0; view.Camo() = 4;
    g_fixtureView = view.entity; g_fixtureWeapon = weapon.entity; g_fixtureRequest = request;
    g_local = +[](int) -> unsigned char* { return g_fixtureView; };
    g_viewModel = +[](void*) -> unsigned char* { return g_fixtureView; };
    g_weapon = +[](void*) -> unsigned char* { return g_fixtureWeapon; };
    g_original = &FixtureDisableDuringFrame; g_enabled = false;
    Frame(nullptr, kRenderStart);
    CHECK(view.Skin() == 0 && weapon.Skin() == 0 && !g_savedView.entity && !g_savedWeapon.entity && !g_active.load(), "in-flight callback restores when rendering is disabled before return");
    g_local = nullptr; g_viewModel = nullptr; g_weapon = nullptr;
    g_fixtureView = nullptr; g_fixtureWeapon = nullptr;
    void* slot = reinterpret_cast<void*>(&Frame); g_slot = &slot;
    CHECK(OwnHook(), "owned frame hook");
    slot = nullptr;
    CHECK(!OwnHook(), "lost frame hook");
    CHECK(!Stop() && g_disabled && g_slot == &slot && slot == nullptr, "refuse unload through a foreign hook chain without reattachment");
    slot = reinterpret_cast<void*>(&Frame); g_original = &FixtureOriginal;
    CHECK(Stop() && g_disabled && !g_slot && slot == reinterpret_cast<void*>(&FixtureOriginal), "owned hook unload restores the original callback without reattachment");
    g_verifiedView = {}; g_verifiedWeapon = {}; g_verifiedBody = {}; g_verifiedProxy = {}; g_verifiedTitan = {};
    Fixture pilot("humans/pilots/pilot_medium_stim.mdl"), proxy("weapons/arms/arms_assault.mdl"), titan("titans/medium/titan_atlas.mdl");
    proxy.Camo() = 7; titan.Camo() = 6;
    CHECK(!ApplyBody(pilot.entity, pilotBody, g_savedBody, g_verifiedBody, "test body") && pilot.Skin() == 0,
        "body camo cannot bypass missing actual asset configuration");
    CHECK(!ApplyVerifiedPair(view.entity, view.entity, request) && !g_savedView.entity && view.Skin() == 0,
        "weapon/viewmodel alias cannot create two saved snapshots");
    CHECK(ApplyVerifiedPair(view.entity, weapon.entity, request), "prepare simultaneous legacy weapon presentation");
    CHECK(ApplyVerifiedBody(pilot.entity, pilotBody, g_savedBody, g_verifiedBody, "test body"), "apply local pilot body independently of weapon request");
    CHECK(ApplyVerifiedBody(proxy.entity, pilotProxy, g_savedProxy, g_verifiedProxy, "test proxy"), "apply a separately verified first-person proxy");
    CHECK(ApplyVerifiedBody(titan.entity, titanBody, g_savedTitan, g_verifiedTitan, "test Titan"), "apply owned Titan body with family 2");
    CHECK(view.Skin() == 3 && view.Camo() == -1 && pilot.Skin() == 1 && pilot.Camo() == 200 &&
        proxy.Skin() == 1 && proxy.Camo() == 201 && titan.Skin() == 2 && titan.Camo() == 263,
        "weapon, pilot, proxy, and Titan retain independent render targets");
    CHECK(!ApplyVerifiedBody(pilot.entity, pilotBody, g_savedProxy, g_verifiedProxy, "alias") && g_savedProxy.entity == proxy.entity,
        "body/proxy alias skips duplicate snapshot ownership");
    CHECK(!ApplyVerifiedBody(titan.entity, titanBody, g_savedBody, g_verifiedBody, "alias") && g_savedBody.entity == pilot.entity,
        "mounted-body/owned-Titan alias skips duplicate snapshot ownership");
    view.Skin() = weapon.Skin() = pilot.Skin() = proxy.Skin() = titan.Skin() = 0;
    view.Camo() = weapon.Camo() = pilot.Camo() = proxy.Camo() = titan.Camo() = 0;
    Reapply(view.entity, g_savedView); Reapply(weapon.entity, g_savedWeapon); Reapply(pilot.entity, g_savedBody);
    Reapply(proxy.entity, g_savedProxy); Reapply(titan.entity, g_savedTitan);
    CHECK(view.Skin() == 3 && view.Camo() == -1 && weapon.Skin() == 3 && weapon.Camo() == -1 &&
        pilot.Skin() == 1 && pilot.Camo() == 200 && proxy.Skin() == 1 && proxy.Camo() == 201 && titan.Skin() == 2 && titan.Camo() == 263,
        "per-entity saved targets reapply without cross-contaminating concurrent cosmetic modes");
    RestoreOne(view.entity, g_savedView); RestoreOne(weapon.entity, g_savedWeapon); RestoreOne(pilot.entity, g_savedBody);
    RestoreOne(proxy.entity, g_savedProxy); RestoreOne(titan.entity, g_savedTitan);
    CHECK(view.Skin() == 0 && view.Camo() == 4 && weapon.Skin() == 0 && weapon.Camo() == 4 &&
        pilot.Skin() == 0 && pilot.Camo() == 4 && proxy.Skin() == 0 && proxy.Camo() == 7 && titan.Skin() == 0 && titan.Camo() == 6,
        "all concurrent targets restore their own original server-owned values");
    g_fixtureLocal = pilot.entity; g_fixtureProxy = proxy.entity;
    g_local = +[](int) -> unsigned char* { return g_fixtureLocal; };
    g_firstPersonProxy = +[](void*) -> unsigned char* { return g_fixtureProxy; };
    CHECK(FirstPersonProxy(pilot.entity) == proxy.entity && !FirstPersonProxy(nullptr), "proxy access requires the current local player and a valid getter");
    CHECK(ApplyVerifiedBody(pilot.entity, pilotBody, g_savedBody, g_verifiedBody, "body only"), "prepare body-only restoration without a weapon snapshot");
    Restore();
    CHECK(pilot.Skin() == 0 && pilot.Camo() == 4 && !g_savedBody.entity, "body restores when weapon request is absent");
    CHECK(ApplyVerifiedBody(proxy.entity, pilotProxy, g_savedProxy, g_verifiedProxy, "proxy only"), "prepare proxy-only restoration without a weapon snapshot");
    Restore();
    CHECK(proxy.Skin() == 0 && proxy.Camo() == 7 && !g_savedProxy.entity, "proxy restores when weapon request is absent");
    CHECK(ApplyVerifiedBody(proxy.entity, pilotProxy, g_savedProxy, g_verifiedProxy, "proxy disappears"), "prepare missing-proxy ownership guard");
    g_fixtureProxy = nullptr;
    Restore();
    CHECK(!g_savedProxy.entity && proxy.Skin() == 1 && proxy.Camo() == 201, "missing current proxy clears snapshot without writing an unowned entity");
    proxy.Skin() = 0; proxy.Camo() = 7; g_fixtureProxy = proxy.entity;
    CHECK(ApplyVerifiedBody(pilot.entity, pilotBody, g_savedBody, g_verifiedBody, "respawn"), "prepare replaced-player restoration guard");
    Fixture replacement("humans/pilots/pilot_medium_stim.mdl");
    g_fixtureLocal = replacement.entity; Restore();
    CHECK(replacement.Skin() == 0 && replacement.Camo() == 4 && !g_savedBody.entity, "respawn never restores an old snapshot through a different player entity");
    pilot.Skin() = 0; pilot.Camo() = 4; g_fixtureLocal = pilot.entity;
    g_fixtureBodyRequest = pilotBody; g_original = &FixtureDisableBodyDuringFrame; g_enabled = false;
    Frame(nullptr, kRenderStart);
    CHECK(pilot.Skin() == 0 && pilot.Camo() == 4 && !g_savedBody.entity && !g_active.load(),
        "in-flight body-only callback restores when renderer stops before return");
    std::array<unsigned char, 16 * 32> entityTable{};
    Fixture soul("titans/medium/titan_atlas.mdl"), otherPlayer("humans/pilots/pilot_medium_stim.mdl");
    auto registerEntity = [&entityTable](Fixture& fixture, uint32_t index, uint32_t serial) {
        const uint32_t handle = index | (serial << 16);
        *reinterpret_cast<uint32_t*>(fixture.entity + 8) = handle;
        auto entry = entityTable.data() + size_t(index) * 32;
        *reinterpret_cast<unsigned char**>(entry + 8) = fixture.entity;
        *reinterpret_cast<uint32_t*>(entry + 0x10) = serial;
        return handle;
    };
    const uint32_t localHandle = registerEntity(pilot, 1, 7), soulHandle = registerEntity(soul, 2, 9);
    const uint32_t titanHandle = registerEntity(titan, 3, 11), otherHandle = registerEntity(otherPlayer, 4, 13);
    *reinterpret_cast<uint32_t*>(pilot.entity + kPlayerTitanSoul) = soulHandle;
    *reinterpret_cast<uint32_t*>(soul.entity + kSoulTitan) = titanHandle;
    *reinterpret_cast<uint32_t*>(titan.entity + kTitanBoss) = localHandle;
    CHECK(OwnedTitanFromTable(pilot.entity, entityTable.data()) == titan.entity, "owned Titan resolves only through the local player's serial-checked soul and boss chain");
    CHECK(!ResolveEntityHandle(entityTable.data(), 0xFFFFFFFF) && !ResolveEntityHandle(entityTable.data(), 0x4000), "invalid and out-of-range entity handles rejected");
    *reinterpret_cast<uint32_t*>(titan.entity + kTitanBoss) = otherHandle;
    CHECK(!OwnedTitanFromTable(pilot.entity, entityTable.data()), "another player's Titan is never a valid local presentation target");
    *reinterpret_cast<uint32_t*>(titan.entity + kTitanBoss) = localHandle;
    *reinterpret_cast<uint32_t*>(entityTable.data() + 3 * 32 + 0x10) = 12;
    CHECK(!OwnedTitanFromTable(pilot.entity, entityTable.data()), "reused Titan entity slot with a new serial is rejected");
    *reinterpret_cast<uint32_t*>(entityTable.data() + 3 * 32 + 0x10) = 11;
    *reinterpret_cast<uint32_t*>(titan.entity + 8) = titanHandle + 1;
    CHECK(!OwnedTitanFromTable(pilot.entity, entityTable.data()), "resolved Titan must also retain its exact reference handle");
    *reinterpret_cast<uint32_t*>(titan.entity + 8) = titanHandle;
    *reinterpret_cast<uint32_t*>(pilot.entity + kPlayerTitanSoul) = 0xFFFFFFFF;
    CHECK(!OwnedTitanFromTable(pilot.entity, entityTable.data()), "missing Titan soul cannot fall back to an index scan");
    *reinterpret_cast<uint32_t*>(pilot.entity + kPlayerTitanSoul) = soulHandle;
    CHECK(ApplyVerifiedBody(titan.entity, titanBody, g_savedTitan, g_verifiedTitan, "owner changes"), "prepare Titan ownership-change restoration guard");
    *reinterpret_cast<uint32_t*>(titan.entity + kTitanBoss) = otherHandle;
    RestoreOne(OwnedTitanFromTable(pilot.entity, entityTable.data()), g_savedTitan);
    CHECK(!g_savedTitan.entity && titan.Skin() == 2 && titan.Camo() == 263, "lost Titan ownership clears snapshot without writing another player's entity");
#include "apex_bank_tests.inc"
    g_local = nullptr; g_firstPersonProxy = nullptr; g_fixtureLocal = nullptr; g_fixtureProxy = nullptr;
    g_slot = nullptr; g_original = nullptr; g_verifiedView = {}; g_verifiedWeapon = {}; g_disabled = false;
    g_verifiedBody = {}; g_verifiedProxy = {}; g_verifiedTitan = {};
    g_frames = 0; g_requests = 0; g_modelChecks = 0; g_snapshots = 0; g_applied = 0;
    Reason(State::WaitingModules, "waiting for engine modules");
    g_testName = "all checks passed";
    return 0;
#undef CHECK
}
} // namespace uu

extern "C" __declspec(dllexport) void* CreateInterface(const char* name, int* status) {
    void* result = nullptr;
    if (name && !strcmp(name, "PluginId001")) result = &uu::g_identity;
    if (name && !strcmp(name, "PluginCallbacks001")) result = &uu::g_lifecycle;
    if (status) *status = result ? 0 : 1;
    return result;
}
extern "C" __declspec(dllexport) int EliteNativeSelfTest() { return uu::SelfTest(); }
extern "C" __declspec(dllexport) int UU_RenderSelfTestCount() { return uu::g_testCount; }
extern "C" __declspec(dllexport) const char* UU_RenderLastSelfTest() { return uu::g_testName; }
BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) { return TRUE; }
