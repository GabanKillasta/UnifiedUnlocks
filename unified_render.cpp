// UnifiedUnlocks render-only skin presentation, rebuilt for package 1.4.0.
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
constexpr size_t kSkin = 0xF80, kCamo = 0xF88, kStudio = 0x1208;
constexpr size_t kRequestCapacity = 512, kPathCapacity = 192;
constexpr size_t kFrameStageSlot = 57;
// Retail MSVC groups overloaded virtuals in reverse declaration order. Public
// Ion header comments describe declaration order, not this retail vtable order.
constexpr size_t kIntSetterSlot = 1, kStringSetterSlot = 3;
constexpr size_t kIntSetterRva = 0x4182C0, kStringSetterRva = 0x4182E0;
constexpr int kRenderStart = 6, kRenderEnd = 7;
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
    ModelMismatch, SnapshotMismatch, Applied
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
HMODULE g_engine = nullptr, g_vars = nullptr;
void* g_cvar = nullptr;
void** g_slot = nullptr;
FrameFn g_original = nullptr;
LocalFn g_local = nullptr, g_viewPlayer = nullptr;
EntityFn g_viewModel = nullptr, g_weapon = nullptr;
std::atomic<bool> g_enabled{false}, g_resetRequested{false};
std::atomic<unsigned> g_active{0};
std::atomic<uint64_t> g_frames{0}, g_requests{0}, g_modelChecks{0}, g_snapshots{0}, g_applied{0};
bool g_disabled = false, g_hashesChecked = false, g_lostHook = false;
ULONGLONG g_lastReport = 0, g_lastAttempt = 0;
char g_published[256]{};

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
    if (!input || !length) return false;
    uintptr_t cursor = reinterpret_cast<uintptr_t>(input);
    if (length > (std::numeric_limits<uintptr_t>::max)() - cursor) return false;
    const uintptr_t end = cursor + length;
    while (cursor < end) {
        MEMORY_BASIC_INFORMATION region{};
        if (!VirtualQuery(reinterpret_cast<void*>(cursor), &region, sizeof(region)) || region.State != MEM_COMMIT ||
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
        if (!VirtualQuery(reinterpret_cast<void*>(cursor), &region, sizeof(region)) || region.State != MEM_COMMIT ||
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
    if (!find || !InModule(reinterpret_cast<void*>(find), g_vars)) return nullptr;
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
bool PublishReady(bool ready) {
    auto var = Variable("uu_native_render_ready");
    if (!var) return false;
    void* iconvar = var + 0x30;
    using Setter = void (*)(void*, int);
    auto set = Virtual<Setter>(iconvar, kIntSetterSlot);
    if (!g_engine || reinterpret_cast<void*>(set) != reinterpret_cast<unsigned char*>(g_engine) + kIntSetterRva) return false;
    if (*reinterpret_cast<int*>(var + 0x5C) != int(ready)) set(iconvar, int(ready));
    char current[16]{};
    const char* wanted = ready ? "1" : "0";
    if (!CopyString(*reinterpret_cast<const char**>(var + 0x48), current, sizeof(current)) || strcmp(current, wanted))
        return SetString("uu_native_render_ready", wanted);
    return true;
}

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
struct Request {
    char viewModel[kPathCapacity]{}, weaponModel[kPathCapacity]{};
    int skin = -1, viewSkin = -1, viewCamo = -2, weaponSkin = -1, weaponCamo = -2;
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
bool ModelPath(const char* path, bool viewmodel) {
    const size_t length = strlen(path);
    return strstr(path, "weapons/") && length >= 4 && !strcmp(path + length - 4, ".mdl") &&
        (!viewmodel || strstr(path, "ptpov_"));
}
bool ParseRequest(const char* input, Request& output) {
    if (!input) { Reason(State::EmptyRequest, "waiting for a selected hidden skin request"); return false; }
    char text[kRequestCapacity]{};
    if (!CopyString(input, text, sizeof(text))) { Reason(State::InvalidRequest, "request is unreadable or exceeds 511 characters"); return false; }
    if (!*text) { Reason(State::EmptyRequest, "waiting for a selected hidden skin request"); return false; }
    char* fields[7] = {text};
    size_t count = 1;
    for (char* p = text; *p; ++p) if (*p == ';') {
        if (count == 7) { Reason(State::InvalidRequest, "request contains more than seven fields"); return false; }
        *p = 0; fields[count++] = p + 1;
    }
    if (count != 7) { Reason(State::InvalidRequest, "request must contain seven fields"); return false; }
    if (strlen(fields[0]) >= kPathCapacity || strlen(fields[4]) >= kPathCapacity) {
        Reason(State::InvalidRequest, "request model path is too long"); return false;
    }
    Request parsed;
    strcpy_s(parsed.viewModel, fields[0]); strcpy_s(parsed.weaponModel, fields[4]);
    Normalize(parsed.viewModel); Normalize(parsed.weaponModel);
    if (!ModelPath(parsed.viewModel, true) || !ModelPath(parsed.weaponModel, false)) {
        Reason(State::InvalidRequest, "request must name weapon MDL assets and a ptpov viewmodel"); return false;
    }
    if (!ParseInt(fields[1], parsed.skin) || !ParseInt(fields[2], parsed.viewSkin) || !ParseInt(fields[3], parsed.viewCamo) ||
        !ParseInt(fields[5], parsed.weaponSkin) || !ParseInt(fields[6], parsed.weaponCamo)) {
        Reason(State::InvalidRequest, "request contains an invalid integer"); return false;
    }
    if (parsed.skin < 2 || parsed.skin > 63 || parsed.viewSkin < 0 || parsed.viewSkin > 63 ||
        parsed.weaponSkin < 0 || parsed.weaponSkin > 63 || parsed.viewCamo < -1 || parsed.viewCamo > 1024 ||
        parsed.weaponCamo < -1 || parsed.weaponCamo > 1024) {
        Reason(State::InvalidRequest, "request skin or camo index is out of bounds"); return false;
    }
    output = parsed;
    return true;
}
bool ReadRequest(Request& output) {
    auto var = Variable("uu_native_render_request");
    if (!var) { Reason(State::WaitingConvars, "request convar is unavailable; check enabled mod scripts"); return false; }
    return ParseRequest(*reinterpret_cast<const char**>(var + 0x48), output);
}

struct Saved { unsigned char* entity = nullptr; void* studio = nullptr; int skin = 0, camo = 0; };
struct Verified { unsigned char* entity = nullptr; void* studio = nullptr; };
Saved g_savedView, g_savedWeapon;
Verified g_verifiedView, g_verifiedWeapon;
int g_renderSkin = -1;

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
    if (families < 2 || families > 64 || skin < 2 || skin >= families) {
        sprintf_s(message, "%s skin rejected: wanted=%d model families=%d", label, skin, families); Reason(State::SkinBounds, message); return false;
    }
    const int offset = *reinterpret_cast<int*>(header + 12);
    if (offset < 0 || offset > 16000000) { Reason(State::ModelName, "model header name offset is invalid"); return false; }
    char actual[kPathCapacity]{};
    if (!CopyString(reinterpret_cast<const char*>(header + (offset ? offset : 16)), actual, sizeof(actual))) {
        Reason(State::ModelName, "model header name is unreadable or too long"); return false;
    }
    Normalize(actual);
    if (strcmp(WeaponPath(actual), WeaponPath(wanted))) {
        sprintf_s(message, "%s model differs: actual=%.92s requested=%.92s", label, actual, wanted);
        Reason(State::ModelMismatch, message); return false;
    }
    ++g_modelChecks;
    return true;
}
bool Snapshot(unsigned char* entity, int skin, int observedSkin, int observedCamo, Verified& verified, const char* label) {
    void* studio = *reinterpret_cast<void**>(entity + kStudio);
    const int currentSkin = *reinterpret_cast<int*>(entity + kSkin), currentCamo = *reinterpret_cast<int*>(entity + kCamo);
    if (currentSkin == observedSkin && currentCamo == observedCamo) { verified = {entity, studio}; return true; }
    // A script tick may see this plugin's temporary render values. Accept that
    // only after this exact entity/studio pair has passed a real layout snapshot.
    if (verified.entity == entity && verified.studio == studio && observedSkin == skin && observedCamo == -1) return true;
    char message[256]{};
    sprintf_s(message, "%s snapshot differs: native=%d/%d script=%d/%d", label, currentSkin, currentCamo, observedSkin, observedCamo);
    Reason(State::SnapshotMismatch, message); return false;
}
void SaveAndApply(unsigned char* entity, int skin, Saved& saved) {
    saved = {entity, *reinterpret_cast<void**>(entity + kStudio), *reinterpret_cast<int*>(entity + kSkin), *reinterpret_cast<int*>(entity + kCamo)};
    *reinterpret_cast<int*>(entity + kSkin) = skin;
    *reinterpret_cast<int*>(entity + kCamo) = -1;
}
bool ApplyPair(unsigned char* view, unsigned char* weapon, const Request& request) {
    if (!ValidateModel(view, request.viewModel, request.skin, "viewmodel") ||
        !ValidateModel(weapon, request.weaponModel, request.skin, "weapon")) return false;
    if (!Snapshot(view, request.skin, request.viewSkin, request.viewCamo, g_verifiedView, "viewmodel") ||
        !Snapshot(weapon, request.skin, request.weaponSkin, request.weaponCamo, g_verifiedWeapon, "weapon")) return false;
    SaveAndApply(view, request.skin, g_savedView); SaveAndApply(weapon, request.skin, g_savedWeapon);
    g_renderSkin = request.skin;
    ++g_snapshots;
    Reason(State::Applied, "applied to local weapon and viewmodel during rendering");
    return true;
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
    if (!g_savedView.entity && !g_savedWeapon.entity) return;
    auto player = g_local ? g_local(0) : nullptr;
    RestoreOne(player && g_viewModel ? g_viewModel(player) : nullptr, g_savedView);
    RestoreOne(player && g_weapon ? g_weapon(player) : nullptr, g_savedWeapon);
}
void Reapply(unsigned char* current, const Saved& saved) {
    if (SameEntity(current, saved)) {
        *reinterpret_cast<int*>(current + kSkin) = g_renderSkin;
        *reinterpret_cast<int*>(current + kCamo) = -1;
    }
}
void Frame(void* object, int stage);
bool OwnHook() { return g_slot && Accessible(g_slot, sizeof(void*)) && *g_slot == reinterpret_cast<void*>(&Frame); }

void Frame(void* object, int stage) {
    ++g_active;
    {
        RenderGuard lock;
        if (stage != kRenderEnd) Restore();
        if (stage == kRenderStart && g_enabled.load()) {
            ++g_frames;
            auto player = g_local(0);
            if (player && player == g_viewPlayer(0)) {
                Request request;
                if (ReadRequest(request)) {
                    ++g_requests;
                    if (ApplyPair(g_viewModel(player), g_weapon(player), request)) ++g_applied;
                }
            } else Reason(State::WaitingPlayer, "waiting for the local first-person player");
        }
    }
    g_original(object, stage);
    {
        RenderGuard lock;
        // Unload may remove our slot while an already-entered callback runs.
        // Restore rather than reapply in that case: no later stage-7 callback
        // is guaranteed to arrive after the slot is removed.
        if (!g_enabled.load()) Restore();
        else if (stage == kRenderStart && g_savedView.entity) {
            auto player = g_local(0);
            if (player) { Reapply(g_viewModel(player), g_savedView); Reapply(g_weapon(player), g_savedWeapon); }
        }
        if (stage == kRenderEnd) Restore();
    }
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
    g_local = reinterpret_cast<LocalFn>(base + 0x14EF40); g_viewPlayer = reinterpret_cast<LocalFn>(base + 0x14EF00);
    g_viewModel = reinterpret_cast<EntityFn>(base + 0x14FFA0); g_weapon = reinterpret_cast<EntityFn>(base + 0xB19C0);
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
    Reason(State::EmptyRequest, "renderer attached; waiting for a selected hidden skin request");
    Log("Render 1.0.0 attached; retail hashes, VClient018 slot 57, and IConVar setters verified.");
    return true;
}

void Tick() {
    const ULONGLONG now = GetTickCount64();
    if (!g_slot && !g_disabled && now - g_lastAttempt >= 500) { g_lastAttempt = now; Attach(); }
    if (g_slot && !OwnHook()) {
        if (!g_lostHook) Log("Frame-stage hook ownership changed; renderer paused. Restart after disabling the conflicting renderer plugin.", 2);
        g_lostHook = true; g_disabled = true; g_enabled = false;
        if (!g_active.load()) { RenderGuard lock; Restore(); }
        Reason(State::HookLost, "frame-stage hook ownership changed; restart after removing the conflicting plugin");
    }
    if (g_resetRequested.exchange(false)) {
        if (g_active.load()) g_resetRequested = true;
        else {
            { RenderGuard lock; Restore(); g_verifiedView = {}; g_verifiedWeapon = {}; }
            SetString("uu_native_render_request", "");
            g_published[0] = 0;
        }
    }
    // Reassert a truthful handshake after convar/VM reloads; setters keep the
    // integer, float, and visible string value consistent.
    PublishReady(g_enabled.load() && OwnHook());
    const Status status = ReadStatus();
    if (strcmp(g_published, status.text)) {
        if (SetString("uu_native_render_status", status.text)) strcpy_s(g_published, status.text);
    }
    if (now - g_lastReport >= 10000) {
        g_lastReport = now;
        char message[640]{};
        sprintf_s(message, "renderFrames=%llu requests=%llu models=%llu snapshots=%llu applied=%llu enabled=%d hookOwned=%d reason=%s",
            g_frames.load(), g_requests.load(), g_modelChecks.load(), g_snapshots.load(), g_applied.load(),
            int(g_enabled.load()), int(OwnHook()), status.text);
        Log(message);
    }
}
bool Stop() {
    // A refused/deferred unload leaves the plugin alive. Never let RunFrame
    // attach a fresh hook while that unload is waiting for an in-flight call.
    g_disabled = true;
    g_enabled = false; PublishReady(false);
    Reason(State::Unloading, "renderer stopped"); SetString("uu_native_render_status", ReadStatus().text);
    if (!g_active.load()) { RenderGuard lock; Restore(); }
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
    { RenderGuard lock; Restore(); }
    SetString("uu_native_render_request", "");
    return true;
}
class Identity final : public Id {
    const char* GetString(PluginString value) override {
        switch (value) {
        case PluginString::Name: return "Unified Unlocks Render 1.0.0";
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
        Log("Render 1.0.0 loaded; waiting for verified retail modules and mod convars.");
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
    alignas(16) unsigned char entity[0x1300]{}, wrapper[16]{}, header[512]{};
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
Request g_fixtureRequest;
void FixtureOriginal(void*, int) {}
void FixtureDisableDuringFrame(void*, int) {
    ApplyPair(g_fixtureView, g_fixtureWeapon, g_fixtureRequest);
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
    g_slot = nullptr; g_original = nullptr; g_verifiedView = {}; g_verifiedWeapon = {}; g_disabled = false;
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
