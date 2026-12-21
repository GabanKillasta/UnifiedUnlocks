// Full catalog mapping. Only engine-allocated, positively identified private
// rows 264..275 are writable, and only while this renderer owns a frame.
enum class BankRole : int {
    PreviewPrimary, PreviewSecondary, PreviewWeapon3, PreviewPilot, PreviewTitan, PreviewTitanWeapon,
    MatchWeapon, MatchBody, MatchProxy, MatchOwnedTitan, Reserved10, Reserved11
};
constexpr const char* kPreviewVariables[] = {
    "uu_apex_preview_primary", "uu_apex_preview_secondary", "uu_apex_preview_weapon3",
    "uu_apex_preview_pilot", "uu_apex_preview_titan", "uu_apex_preview_titan_weapon"
};
struct TableToken {
    void** entries = nullptr;
    void* root = nullptr;
    void* rootValues = nullptr;
    int count = 0, roots = 0;
};
bool SameTable(const TableToken& a, const TableToken& b) {
    return a.entries && a.entries == b.entries && a.root == b.root && a.rootValues == b.rootValues &&
        a.count == b.count && a.roots == b.roots;
}
bool EqualTable(const TableToken& a, const TableToken& b) {
    return a.entries == b.entries && a.root == b.root && a.rootValues == b.rootValues && a.count == b.count && a.roots == b.roots;
}
struct ResidentAsset {
    uint64_t guid = 0;
    void* value = nullptr;
    void* page = nullptr;
    void* storage = nullptr;
    uint32_t row = 0, slot = 0, tracker = 0, type = 0, stride = 0, capacity = 0, extension = 0;
    int owner = -1, handle = -1;
};
constexpr uint32_t kTextureType = 0x72747874, kRsonType = 0x6E6F7372;
constexpr uint64_t kSkinsGuid = 0x77B1EA9565557A25ULL;
using FindBinding = void* (*)(const char*);
bool PakAccess(unsigned char*& globals, FindBinding& find) {
    g_perf.pakCalls.fetch_add(1, std::memory_order_relaxed);
    if (g_validationBatch && g_validationBatch->pakChecked) {
        globals = static_cast<unsigned char*>(g_validationBatch->pakGlobals);
        find = reinterpret_cast<FindBinding>(g_validationBatch->pakFind);
        return g_validationBatch->pakGood;
    }
    if (g_validationBatch) g_validationBatch->pakChecked = true;
    g_perf.pakChecks.fetch_add(1, std::memory_order_relaxed);
    const auto rtech = GetModuleHandleA("rtech_game.dll");
    if (!g_client || !rtech) return false;
    if (g_verifiedRtech.load() != rtech && HashMatches(rtech, kRtechHash)) g_verifiedRtech = rtech;
    if (g_verifiedRtech.load() != rtech) return false;
    globals = reinterpret_cast<unsigned char*>(rtech) + 0x43270;
    auto location = reinterpret_cast<unsigned char*>(g_client) + kPakApiRva;
    if (!Accessible(globals, 0x395FD8) || !Accessible(location, sizeof(void*))) return false;
    auto api = *reinterpret_cast<void***>(location);
    if (!Accessible(api, (kPakBindingByPathSlot + 1) * sizeof(void*))) return false;
    find = reinterpret_cast<FindBinding>(api[kPakBindingByPathSlot]);
    const bool good = reinterpret_cast<void*>(find) == reinterpret_cast<unsigned char*>(rtech) + kPakBindingByPathRva;
    if (good && g_validationBatch) {
        g_validationBatch->pakGlobals = globals;
        g_validationBatch->pakFind = reinterpret_cast<void*>(find);
        g_validationBatch->pakGood = true;
    }
    return good;
}
bool ResidentOnce(unsigned char* globals, uint64_t guid, uint32_t extension, ResidentAsset& output, int cachedRow = -1) {
    g_perf.residentChecks.fetch_add(1, std::memory_order_relaxed);
    if (guid <= 2) return false;
    uint32_t row = uint32_t(guid) & 0x1FFFF;
    unsigned char* asset = nullptr;
    if (cachedRow >= 0) {
        if (cachedRow >= 0x20000) return false;
        row = uint32_t(cachedRow);
        asset = globals + 0x600 + size_t(row) * 16;
        if (*reinterpret_cast<uint64_t*>(asset) != guid) return false;
    }
    for (uint32_t searched = 0; !asset && searched < 0x20000; ++searched, row = (row + 1) & 0x1FFFF) {
        auto candidate = globals + 0x600 + size_t(row) * 16;
        const uint64_t actual = *reinterpret_cast<uint64_t*>(candidate);
        if (!actual) return false;
        if (actual == guid) { asset = candidate; break; }
    }
    if (!asset) return false;
    ResidentAsset found;
    found.guid = guid; found.row = row; found.extension = extension;
    found.slot = *reinterpret_cast<uint32_t*>(asset + 8);
    found.tracker = *reinterpret_cast<uint32_t*>(asset + 12);
    if (found.tracker >= 0x10000) return false;
    auto tracked = globals + 0x200600 + size_t(found.tracker) * 24;
    found.page = *reinterpret_cast<void**>(tracked);
    found.owner = *reinterpret_cast<int*>(tracked + 12);
    found.type = tracked[16];
    if (!found.page || !Accessible(found.page, 1) || found.owner < 0 || found.owner >= 512 || found.type >= 16) return false;
    auto binding = globals + size_t(found.type) * 0x60;
    if (*reinterpret_cast<uint32_t*>(binding) != extension) return false;
    found.storage = *reinterpret_cast<void**>(binding + 0x28);
    found.stride = *reinterpret_cast<uint32_t*>(binding + 0x34);
    found.capacity = *reinterpret_cast<uint32_t*>(binding + 0x3C);
    if (!found.storage || found.stride < 8 || found.stride > 0x100000 || !found.capacity || found.capacity > 0x20000 || found.slot >= found.capacity) return false;
    const size_t offset = size_t(found.slot) * found.stride;
    if (offset > (std::numeric_limits<uintptr_t>::max)() - reinterpret_cast<uintptr_t>(found.storage)) return false;
    found.value = reinterpret_cast<unsigned char*>(found.storage) + offset;
    if (!Accessible(found.value, found.stride)) return false;
    auto pak = globals + 0x380630 + size_t(found.owner) * 0xA8;
    found.handle = *reinterpret_cast<int*>(pak);
    if (found.handle < 0 || (found.handle & 0x1FF) != found.owner || *reinterpret_cast<int*>(pak + 4) != 7) return false;
    output = found;
    return true;
}
bool SameResident(const ResidentAsset& a, const ResidentAsset& b) {
    return a.guid == b.guid && a.value == b.value && a.page == b.page && a.storage == b.storage && a.row == b.row &&
        a.slot == b.slot && a.tracker == b.tracker && a.type == b.type && a.stride == b.stride && a.capacity == b.capacity &&
        a.extension == b.extension && a.owner == b.owner && a.handle == b.handle;
}
bool FindResident(const char* path, uint64_t guid, uint32_t type, ResidentAsset& output) {
    unsigned char* globals = nullptr; FindBinding find = nullptr;
    if (!PakAccess(globals, find)) return false;
    ResidentAsset a, b;
    if (!ResidentOnce(globals, guid, type, a) || find(path) != a.value ||
        !ResidentOnce(globals, guid, type, b) || !SameResident(a, b)) return false;
    output = b;
    return true;
}
bool StillResident(const ResidentAsset& asset) {
    unsigned char* globals = nullptr; FindBinding find = nullptr;
    ResidentAsset a, b;
    return asset.guid && PakAccess(globals, find) && ResidentOnce(globals, asset.guid, asset.extension, a, int(asset.row)) &&
        SameResident(asset, a) && ResidentOnce(globals, asset.guid, asset.extension, b, int(asset.row)) && SameResident(a, b);
}
bool ReadCamoTable(int& count, void**& entries) {
    if (!g_client) return false;
    auto base = reinterpret_cast<unsigned char*>(g_client);
    if (!Accessible(base + kCamoCountRva, sizeof(int)) || !Accessible(base + kCamoArrayRva, sizeof(void*))) return false;
    count = *reinterpret_cast<int*>(base + kCamoCountRva);
    entries = *reinterpret_cast<void***>(base + kCamoArrayRva);
    return count > 0 && count <= kCamoLimit && !(reinterpret_cast<uintptr_t>(entries) % alignof(void*)) &&
        Accessible(entries, size_t(count) * sizeof(void*));
}
bool ReadTableToken(TableToken& token) {
    TableToken found;
    if (!ReadCamoTable(found.count, found.entries) || found.count != kPhysicalCamoCount) return false;
    auto location = reinterpret_cast<unsigned char*>(g_client) + 0x2E3B0B8;
    if (!Accessible(location, sizeof(void*))) return false;
    found.root = *reinterpret_cast<void**>(location);
    if (!Accessible(found.root, 16)) return false;
    auto root = static_cast<unsigned char*>(found.root);
    if (*reinterpret_cast<uint32_t*>(root) != 0x1008) return false;
    found.roots = *reinterpret_cast<int*>(root + 4);
    found.rootValues = *reinterpret_cast<void**>(root + 8);
    if (found.roots < 1 || found.roots > 128 || !Accessible(found.rootValues, size_t(found.roots) * sizeof(void*))) return false;
    token = found;
    return true;
}
bool VerifyRsonNames(const TableToken& token) {
    g_perf.schemaScans.fetch_add(1, std::memory_order_relaxed);
    int matches = 0;
    auto roots = static_cast<void**>(token.rootValues);
    for (int object = 0; object < token.roots; ++object) {
        auto node = static_cast<unsigned char*>(roots[object]);
        for (int traversed = 0; node && traversed < 128; ++traversed) {
            if (!Accessible(node, 40)) return false;
            char name[192]{};
            if (!CopyString(*reinterpret_cast<const char**>(node), name, sizeof(name))) return false;
            if (!strcmp(name, "camo_skins")) {
                if (++matches != 1 || *reinterpret_cast<uint32_t*>(node + 8) != 0x1002 ||
                    *reinterpret_cast<int*>(node + 12) != kPhysicalCamoCount) return false;
                auto names = *reinterpret_cast<const char***>(node + 16);
                if (!Accessible(names, size_t(kPhysicalCamoCount) * sizeof(void*))) return false;
                for (int i = 0; i < kPhysicalCamoCount; ++i) {
                    const char* expected = i < 200 ? kStockCamoNames[i] :
                        i < kBankFirst ? kApexCamoNames[i - kApexCamoFirst] : kBankCamoNames[i - kBankFirst];
                    char actual[192]{};
                    if (!CopyString(names[i], actual, sizeof(actual)) || strcmp(actual, expected)) return false;
                }
            }
            node = *reinterpret_cast<unsigned char**>(node + 24);
            if (node && traversed == 127) return false;
        }
    }
    return matches == 1;
}
struct BankSnapshot {
    TableToken table;
    void* original = nullptr;
    void* applied = nullptr;
    int physical = -1, logical = -1;
    ResidentAsset originalAsset, selectedAsset;
};
std::array<BankSnapshot, kBankCount> g_bankSnapshots{};
std::array<ResidentAsset, kApexCamoCount> g_catalogBindings{};
std::array<ResidentAsset, kBankCount> g_bankBindings{};
ResidentAsset g_readyRson;
TableToken g_readyTable;
bool g_catalogReady = false;
struct OwnerSnapshot { int index = -1, handle = -1; };
std::array<OwnerSnapshot, 512> g_catalogOwners{};
size_t g_catalogOwnerCount = 0;
TableToken g_schemaTable;
ResidentAsset g_schemaRson;
bool g_schemaVerified = false;
bool VerifySchemaOnce(const TableToken& token, const ResidentAsset& rson) {
    if (g_schemaVerified && SameTable(token, g_schemaTable) && SameResident(rson, g_schemaRson)) return true;
    g_schemaVerified = VerifyRsonNames(token);
    if (g_schemaVerified) { g_schemaTable = token; g_schemaRson = rson; }
    return g_schemaVerified;
}
bool RecordOwner(const ResidentAsset& asset) {
    for (size_t i = 0; i < g_catalogOwnerCount; ++i)
        if (g_catalogOwners[i].index == asset.owner) return g_catalogOwners[i].handle == asset.handle;
    if (asset.owner < 0 || asset.owner >= 512 || g_catalogOwnerCount == g_catalogOwners.size()) return false;
    g_catalogOwners[g_catalogOwnerCount++] = {asset.owner, asset.handle};
    return true;
}
bool RecordCatalogOwners(const ResidentAsset& rson) {
    g_catalogOwnerCount = 0;
    if (!RecordOwner(rson)) return false;
    for (const auto& asset : g_catalogBindings) if (!RecordOwner(asset)) return false;
    for (const auto& asset : g_bankBindings) if (!RecordOwner(asset)) return false;
    return true;
}
bool CatalogOwnersCurrent() {
    unsigned char* globals = nullptr; FindBinding find = nullptr;
    if (!g_catalogOwnerCount || !PakAccess(globals, find)) return false;
    for (size_t i = 0; i < g_catalogOwnerCount; ++i) {
        const auto owner = g_catalogOwners[i];
        auto pak = globals + 0x380630 + size_t(owner.index) * 0xA8;
        if (*reinterpret_cast<int*>(pak) != owner.handle || *reinterpret_cast<int*>(pak + 4) != 7 ||
            *reinterpret_cast<int*>(pak) != owner.handle) return false;
    }
    return true;
}
bool PrivateSlot(int physical) { return physical >= kBankFirst && physical < kBankFirst + kBankCount; }
bool CamoTableMatches(int count, void* const* entries, int selected, const void* expected) {
    return selected >= kApexCamoFirst && selected < kBankFirst && count >= kBankFirst && count <= kCamoLimit &&
        Accessible(entries, size_t(count) * sizeof(void*)) && expected && Accessible(expected, sizeof(void*)) && entries[selected] == expected;
}
bool BankOwnedOrOriginal(const TableToken& table, int bank, void* original) {
    const auto& saved = g_bankSnapshots[bank];
    const auto current = table.entries[kBankFirst + bank];
    return current == original || (saved.applied && SameTable(table, saved.table) && saved.original == original && current == saved.applied &&
        SameResident(saved.originalAsset, g_bankBindings[bank]));
}
bool MapPrivateBank(const TableToken& table, int physical, int logical, void* original, void* selected, BankSnapshot& saved) {
    if (!PrivateSlot(physical) || table.count != kPhysicalCamoCount || logical < kBankFirst || logical >= kApexCamoFirst + kApexCamoCount ||
        !original || !selected || original == selected || (reinterpret_cast<uintptr_t>(table.entries) % alignof(void*)) ||
        !Accessible(original, sizeof(void*)) || !Accessible(selected, sizeof(void*)) ||
        !Accessible(table.entries, size_t(table.count) * sizeof(void*), true)) return false;
    if (saved.applied) return SameTable(table, saved.table) && saved.physical == physical && saved.logical == logical &&
        saved.applied == selected && table.entries[physical] == selected;
    auto slot = reinterpret_cast<void* volatile*>(table.entries + physical);
    if (InterlockedCompareExchangePointer(slot, selected, original) != original) return false;
    saved = {table, original, selected, physical, logical};
    return true;
}
bool RestorePrivateBank(const TableToken& current, bool originalResident, BankSnapshot& saved) {
    bool restored = false;
    if (saved.applied && originalResident && SameTable(current, saved.table) && PrivateSlot(saved.physical) &&
        Accessible(current.entries, size_t(current.count) * sizeof(void*), true)) {
        const auto previous = InterlockedCompareExchangePointer(reinterpret_cast<void* volatile*>(current.entries + saved.physical), saved.original, saved.applied);
        restored = previous == saved.applied || previous == saved.original;
    }
    saved = {};
    return restored;
}
void RestoreBanks() {
    bool active = false;
    for (const auto& saved : g_bankSnapshots) if (saved.applied) { active = true; break; }
    if (!active) return;
    TableToken current;
    ReadTableToken(current);
    for (int i = 0; i < kBankCount; ++i) if (g_bankSnapshots[i].applied) {
        const auto& saved = g_bankSnapshots[i];
        const bool resident = saved.originalAsset.value == saved.original && StillResident(saved.originalAsset);
        if (!RestorePrivateBank(current, resident, g_bankSnapshots[i])) g_catalogReady = false;
    }
}
bool BanksStillOwned() {
    bool active = false;
    for (const auto& saved : g_bankSnapshots) if (saved.applied) { active = true; break; }
    if (!active) return true; // Legacy hidden skins require no Apex config.
    TableToken current;
    if (!ReadTableToken(current)) return false;
    for (const auto& saved : g_bankSnapshots) if (saved.applied) {
        if (!SameTable(current, saved.table) || current.entries[saved.physical] != saved.applied ||
            saved.selectedAsset.value != saved.applied || !StillResident(saved.selectedAsset)) return false;
    }
    return true;
}
bool ReadyTableCurrent(TableToken& current) {
    return g_catalogReady && ReadTableToken(current) && SameTable(current, g_readyTable) && StillResident(g_readyRson);
}
bool CamoConfigured(int logical, TableToken& current) {
    bool okay = logical >= kApexCamoFirst && logical < kApexCamoFirst + kApexCamoCount && ReadyTableCurrent(current);
    if (okay) {
        const auto& binding = g_catalogBindings[logical - kApexCamoFirst];
        okay = StillResident(binding) && (logical >= kBankFirst || CamoTableMatches(current.count, current.entries, logical, binding.value));
    }
    if (!okay && logical >= kApexCamoFirst && logical < kApexCamoFirst + kApexCamoCount) g_catalogReady = false;
    if (!okay) Reason(State::CamoConfiguration, "full Apex catalog config or selected resident texture is not ready");
    return okay;
}
int PhysicalCamo(int logical, BankRole role) {
    if (logical < kApexCamoFirst || logical >= kApexCamoFirst + kApexCamoCount || int(role) < 0 || int(role) >= kBankCount) return -1;
    return logical < kBankFirst ? logical : kBankFirst + int(role);
}
bool BindLogicalCamo(int logical, BankRole role) {
    // One live table and selected-texture check immediately before binding.
    // The post-engine ownership and restoration phases still read fresh data.
    TableToken current;
    if (!CamoConfigured(logical, current)) return false;
    if (logical < kBankFirst) return true;
    const int bank = int(role);
    if (bank < 0 || bank >= kBankCount) return false;
    auto& saved = g_bankSnapshots[bank];
    const auto& selected = g_catalogBindings[logical - kApexCamoFirst];
    const bool existing = saved.applied != nullptr;
    const bool sameAssets = !existing || (SameResident(saved.originalAsset, g_bankBindings[bank]) && SameResident(saved.selectedAsset, selected));
    if (!sameAssets || !StillResident(g_bankBindings[bank]) ||
        !MapPrivateBank(current, kBankFirst + bank, logical, g_bankBindings[bank].value, selected.value, saved)) {
        Reason(State::CamoConfiguration, "private Apex bank ownership changed; no stock or foreign row was replaced");
        g_catalogReady = false;
        return false;
    }
    if (!existing) { saved.originalAsset = g_bankBindings[bank]; saved.selectedAsset = selected; }
    return true;
}
void ApplyPreviewBanks() {
    for (int i = 0; i < 6; ++i) {
        auto var = Variable(kPreviewVariables[i]);
        if (!var) continue;
        char text[32]{};
        int logical = -1;
        if (CopyString(*reinterpret_cast<const char**>(var + 0x48), text, sizeof(text)) && ParseInt(text, logical) && logical >= kBankFirst)
            BindLogicalCamo(logical, BankRole(i));
    }
}
void RefreshApexAvailability(ULONGLONG now) {
    if (!g_assetFlag.sent && !Variable("uu_apex_assets_ready")) return;
    static ULONGLONG lastCheck = 0;
    static bool reported = false, publishedReady = false;
    static TableToken reportedTable;
    TableToken token;
    bool ready = false, changed = false;
    int configuredCount = 0; void** configuredEntries = nullptr;
    {
        RenderGuard lock;
        ValidationBatch validation;
        const bool raw = ReadTableToken(token);
        changed = !EqualTable(token, reportedTable);
        bool current = raw && g_enabled.load() && g_catalogReady && SameTable(token, g_readyTable) && StillResident(g_readyRson) && CatalogOwnersCurrent();
        if (!current) g_catalogReady = false;
        if (!current && raw && g_enabled.load() && (!lastCheck || changed || now - lastCheck >= 1000)) {
            lastCheck = now;
            g_perf.catalogScans.fetch_add(1, std::memory_order_relaxed);
            ResidentAsset rson;
            bool verified = FindResident("scripts/skins.rson", kSkinsGuid, kRsonType, rson) && rson.value == token.root && VerifySchemaOnce(token, rson);
            for (int i = 0; verified && i < kApexCamoCount; ++i)
                verified = FindResident(kApexCamoPaths[i], kApexCamoGuids[i], kTextureType, g_catalogBindings[i]);
            for (int i = 0; verified && i < kDirectCamoCount; ++i)
                verified = token.entries[kApexCamoFirst + i] == g_catalogBindings[i].value;
            for (int i = 0; verified && i < kBankCount; ++i)
                verified = FindResident(kBankCamoPaths[i], kBankCamoGuids[i], kTextureType, g_bankBindings[i]) &&
                    BankOwnedOrOriginal(token, i, g_bankBindings[i].value);
            TableToken after;
            verified = verified && ReadTableToken(after) && SameTable(token, after) && RecordCatalogOwners(rson) && CatalogOwnersCurrent();
            if (verified) { g_readyTable = token; g_readyRson = rson; }
            g_catalogReady = verified;
        }
        ready = g_enabled.load() && g_catalogReady;
        if (raw) configuredCount = token.count;
        else if (!reported || publishedReady != ready || changed) ReadCamoTable(configuredCount, configuredEntries);
    }
    g_assetFlag.Update("uu_apex_assets_ready", ready, now);
    if (!reported || publishedReady != ready || changed) {
        reported = true; publishedReady = ready; reportedTable = token;
        char message[256]{};
        sprintf_s(message, "Full Apex assets %s: configuredCount=%d expectedRows=276 logicalPatterns=452; direct64 and 12 private banks verified only when ready.",
            ready ? "ready" : "unavailable", configuredCount);
        Log(message);
    }
}
