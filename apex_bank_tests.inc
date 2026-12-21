// Included inside SelfTest; these fixtures never access an installed process.
ReadyFlag flag;
CHECK(flag.Due(false, 0), "initial readiness is always published");
flag.sent = true; flag.value = true; flag.next = 1250;
CHECK(!flag.Due(true, 1249) && flag.Due(true, 1250), "stable readiness rechecks at the deadline");
CHECK(flag.Due(false, 1001), "lost readiness is published immediately");
flag.sent = false;
CHECK(flag.Due(true, 1002), "failed readiness publication is retried immediately");
CHECK(ParseRequest("camo;models/weapons/x/ptpov_x.mdl;651;0;4;models/weapons/x/w_x.mdl;0;4", titanWeapon) && titanWeapon.logicalCamo == 651,
    "last full-catalog logical ID is accepted");
CHECK(PhysicalCamo(263, BankRole::MatchBody) == 263 && PhysicalCamo(264, BankRole::MatchWeapon) == 270 &&
    PhysicalCamo(651, BankRole::PreviewTitanWeapon) == 269, "logical IDs resolve to stable direct or role-specific physical rows");
CHECK(PhysicalCamo(652, BankRole::MatchWeapon) == -1 && PhysicalCamo(651, BankRole(12)) == -1,
    "invalid logical ID or bank role never produces an engine camo index");
std::array<void*, kPhysicalCamoCount> bankEntries{};
void* bankOriginal = &bankEntries;
void* bankSelected = &bankOriginal;
void* bankOther = &bankSelected;
bankEntries.fill(&bankOriginal);
std::array<void*, kBankFirst> publicBefore{};
std::copy_n(bankEntries.begin(), kBankFirst, publicBefore.begin());
void* bankRoots[1]{};
unsigned char bankRootHeader[16]{};
TableToken bankToken{bankEntries.data(), bankRootHeader, bankRoots, kPhysicalCamoCount, 1};
BankSnapshot mapped;
CHECK(MapPrivateBank(bankToken, 270, 651, &bankOriginal, &bankSelected, mapped) && bankEntries[270] == &bankSelected,
    "known private bank accepts an atomic mapping and saves its exact original binding");
CHECK(std::equal(publicBefore.begin(), publicBefore.end(), bankEntries.begin()), "all stock and 64 direct entries remain byte-for-byte unchanged");
CHECK(MapPrivateBank(bankToken, 270, 651, &bankOriginal, &bankSelected, mapped), "same role and selection do not overwrite the saved bank baseline");
CHECK(!MapPrivateBank(bankToken, 270, 650, &bankOriginal, &bankOther, mapped) && mapped.logical == 651,
    "another logical selection cannot take over a bank already owned in this frame");
CHECK(RestorePrivateBank(bankToken, true, mapped) && bankEntries[270] == &bankOriginal && !mapped.applied,
    "render-end restoration returns only the owned private bank to its original binding");
CHECK(!MapPrivateBank(bankToken, 199, 651, &bankOriginal, &bankSelected, mapped) &&
    !MapPrivateBank(bankToken, 263, 651, &bankOriginal, &bankSelected, mapped) &&
    !MapPrivateBank(bankToken, 276, 651, &bankOriginal, &bankSelected, mapped), "private mapping rejects stock, direct, and out-of-range rows");
CHECK(!MapPrivateBank(bankToken, 270, 263, &bankOriginal, &bankSelected, mapped), "direct logical IDs never require bank mutation");
CHECK(!MapPrivateBank(bankToken, 270, 651, &bankOriginal, nullptr, mapped) &&
    !MapPrivateBank(bankToken, 270, 651, &bankOriginal, &bankOriginal, mapped), "missing or placeholder-equal texture is not a selected catalog binding");
bankEntries[270] = &bankOther;
CHECK(!MapPrivateBank(bankToken, 270, 651, &bankOriginal, &bankSelected, mapped) && bankEntries[270] == &bankOther,
    "foreign private-row ownership is never overwritten");
bankEntries[270] = &bankOriginal;
CHECK(MapPrivateBank(bankToken, 270, 651, &bankOriginal, &bankSelected, mapped), "prepare foreign-owner restoration fixture");
bankEntries[270] = &bankOther;
CHECK(!RestorePrivateBank(bankToken, true, mapped) && bankEntries[270] == &bankOther && !mapped.applied,
    "restoration never clobbers a binding installed by another owner");
bankEntries[270] = &bankOriginal;
CHECK(MapPrivateBank(bankToken, 270, 651, &bankOriginal, &bankSelected, mapped), "prepare table replacement fixture");
std::array<void*, kPhysicalCamoCount> replacementEntries{}; replacementEntries.fill(&bankOriginal);
TableToken replacedToken = bankToken; replacedToken.entries = replacementEntries.data();
CHECK(!RestorePrivateBank(replacedToken, true, mapped) && replacementEntries[270] == &bankOriginal && bankEntries[270] == &bankSelected,
    "a replaced engine array receives no restoration from the previous allocation");
bankEntries[270] = &bankOriginal;
CHECK(MapPrivateBank(bankToken, 270, 651, &bankOriginal, &bankSelected, mapped), "prepare same-address reinitialization fixture");
bankEntries[270] = &bankOriginal;
CHECK(RestorePrivateBank(bankToken, true, mapped) && bankEntries[270] == &bankOriginal,
    "same-address reinitialization is safe because compare-exchange requires the old temporary pointer");
CHECK(MapPrivateBank(bankToken, 270, 651, &bankOriginal, &bankSelected, mapped), "prepare unloaded baseline fixture");
CHECK(!RestorePrivateBank(bankToken, false, mapped) && bankEntries[270] == &bankSelected,
    "an unloaded original binding is never written back into an engine array");
bankEntries[270] = &bankOriginal;
BankSnapshot previewBank, matchBank;
CHECK(MapPrivateBank(bankToken, 264, 264, &bankOriginal, &bankSelected, previewBank) &&
    MapPrivateBank(bankToken, 270, 651, &bankOriginal, &bankOther, matchBank), "lobby and match patterns own separate physical banks concurrently");
CHECK(bankEntries[264] == &bankSelected && bankEntries[270] == &bankOther &&
    RestorePrivateBank(bankToken, true, previewBank) && RestorePrivateBank(bankToken, true, matchBank),
    "different role banks restore independently without cross-contamination");
struct RsonFixtureNode {
    const char* name; uint32_t type; int count; const char** values; void* next; void* previous;
};
std::array<const char*, kPhysicalCamoCount> rsonNames{};
for (int i = 0; i < kPhysicalCamoCount; ++i) rsonNames[i] = i < 200 ? kStockCamoNames[i] :
    i < kBankFirst ? kApexCamoNames[i - kApexCamoFirst] : kBankCamoNames[i - kBankFirst];
RsonFixtureNode rsonNode{"camo_skins", 0x1002, kPhysicalCamoCount, rsonNames.data(), nullptr, nullptr};
bankRoots[0] = &rsonNode;
CHECK(VerifyRsonNames(bankToken), "full RSON proves all stock, direct, and private row identities in order");
rsonNames[100] = "wrong_stock_entry";
CHECK(!VerifyRsonNames(bankToken), "a changed stock RSON identity invalidates private-bank ownership");
rsonNames[100] = kStockCamoNames[100]; rsonNames[264] = "foreign_bank";
CHECK(!VerifyRsonNames(bankToken), "a private row with another name cannot be treated as this mod's bank");
rsonNames[264] = kBankCamoNames[0]; rsonNode.count = 277;
CHECK(!VerifyRsonNames(bankToken), "unexpected RSON count is rejected instead of expanding engine limits");
rsonNode.count = kPhysicalCamoCount;
auto pakFixture = static_cast<unsigned char*>(VirtualAlloc(nullptr, 0x395FD8, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
CHECK(pakFixture != nullptr, "resident-asset metadata fixture allocation");
constexpr uint64_t fixtureGuid = 0x123456789ABCDEFAULL;
const uint32_t fixtureRow = uint32_t(fixtureGuid & 0x1FFFF);
auto registryRow = pakFixture + 0x600 + size_t(fixtureRow) * 16;
auto registryTracker = pakFixture + 0x200600 + 5 * 24;
auto registryType = pakFixture + 2 * 0x60;
auto registryOwner = pakFixture + 0x380630 + 7 * 0xA8;
alignas(16) unsigned char residentStorage[64]{};
*reinterpret_cast<uint64_t*>(registryRow) = fixtureGuid;
*reinterpret_cast<uint32_t*>(registryRow + 8) = 2; *reinterpret_cast<uint32_t*>(registryRow + 12) = 5;
*reinterpret_cast<void**>(registryTracker) = residentStorage;
*reinterpret_cast<int*>(registryTracker + 12) = 7; registryTracker[16] = 2;
*reinterpret_cast<uint32_t*>(registryType) = kTextureType;
*reinterpret_cast<void**>(registryType + 0x28) = residentStorage;
*reinterpret_cast<uint32_t*>(registryType + 0x34) = 16; *reinterpret_cast<uint32_t*>(registryType + 0x3C) = 4;
*reinterpret_cast<int*>(registryOwner) = 1031; *reinterpret_cast<int*>(registryOwner + 4) = 7;
ResidentAsset residentA, residentB;
CHECK(ResidentOnce(pakFixture, fixtureGuid, kTextureType, residentA) && residentA.value == residentStorage + 32 &&
    residentA.handle == 1031, "resident proof uses typed storage slot and full owner handle");
*reinterpret_cast<int*>(registryOwner + 4) = 8;
CHECK(!ResidentOnce(pakFixture, fixtureGuid, kTextureType, residentB), "non-null GUID binding is rejected while owner is unload-pending");
*reinterpret_cast<int*>(registryOwner + 4) = 7; *reinterpret_cast<int*>(registryOwner) = 1543;
CHECK(ResidentOnce(pakFixture, fixtureGuid, kTextureType, residentB) && !SameResident(residentA, residentB),
    "owner slot reuse with a different full handle invalidates a cached texture");
*reinterpret_cast<int*>(registryOwner) = 1031; *reinterpret_cast<uint32_t*>(registryRow + 8) = 4;
CHECK(!ResidentOnce(pakFixture, fixtureGuid, kTextureType, residentB), "exclusive typed storage capacity bound is enforced");
*reinterpret_cast<uint32_t*>(registryRow + 8) = 2; *reinterpret_cast<uint32_t*>(registryRow + 12) = 0x10000;
CHECK(!ResidentOnce(pakFixture, fixtureGuid, kTextureType, residentB), "unbounded asset tracker index is rejected");
*reinterpret_cast<uint32_t*>(registryRow + 12) = 5; *reinterpret_cast<uint32_t*>(registryType) = kRsonType;
CHECK(!ResidentOnce(pakFixture, fixtureGuid, kTextureType, residentB), "a non-texture asset cannot become a camo binding");
*reinterpret_cast<uint32_t*>(registryType) = kTextureType; *reinterpret_cast<uint64_t*>(registryRow) = 2;
CHECK(!ResidentOnce(pakFixture, fixtureGuid, kTextureType, residentB), "unpublished GUID sentinel is never considered resident");
*reinterpret_cast<uint64_t*>(registryRow) = fixtureGuid;
CHECK(ResidentOnce(pakFixture, fixtureGuid, kTextureType, residentB, int(fixtureRow)) && SameResident(residentA, residentB),
    "cached GUID row retains the complete typed slot and owner proof");
CHECK(!ResidentOnce(pakFixture, fixtureGuid, kTextureType, residentB, int((fixtureRow + 1) & 0x1FFFF)),
    "a changed cached row invalidates rather than searching and accepting a different epoch");
{
    ValidationBatch validation;
    CHECK(ResidentOnce(pakFixture, fixtureGuid, kTextureType, residentB, int(fixtureRow)), "resident owner valid at batch entry");
    *reinterpret_cast<int*>(registryOwner + 4) = 8;
    CHECK(!ResidentOnce(pakFixture, fixtureGuid, kTextureType, residentB, int(fixtureRow)),
        "owner status is re-read even when memory permissions are cached within a batch");
}
*reinterpret_cast<int*>(registryOwner + 4) = 7;
const auto queriesBeforeBatch = g_perf.queries.load();
{
    ValidationBatch validation;
    bool repeatedValid = true;
    for (int i = 0; i < 32; ++i) repeatedValid = Accessible(pakFixture, 0x395FD8) && repeatedValid;
    CHECK(repeatedValid, "batch repeated memory validation remains valid");
}
CHECK(g_perf.queries.load() - queriesBeforeBatch == 1, "one batch reuses a single actual memory-region query");
auto permissionPage = static_cast<unsigned char*>(VirtualAlloc(nullptr, info.dwPageSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
CHECK(permissionPage != nullptr, "permission-boundary fixture allocation");
{
    ValidationBatch validation;
    CHECK(Accessible(permissionPage, 1, true), "first batch observes writable memory");
}
DWORD previousPermission = 0;
CHECK(VirtualProtect(permissionPage, info.dwPageSize, PAGE_NOACCESS, &previousPermission) != FALSE,
    "change fixture protection between engine phases");
{
    ValidationBatch validation;
    CHECK(!Accessible(permissionPage, 1), "next batch re-queries changed protection instead of using the previous phase's cache");
}
VirtualFree(permissionPage, 0, MEM_RELEASE);
ResidentAsset schemaIdentity = residentA; schemaIdentity.guid = kSkinsGuid; schemaIdentity.extension = kRsonType;
schemaIdentity.value = bankToken.root;
g_schemaVerified = false;
const auto schemaScansBefore = g_perf.schemaScans.load();
CHECK(VerifySchemaOnce(bankToken, schemaIdentity) && VerifySchemaOnce(bankToken, schemaIdentity) &&
    g_perf.schemaScans.load() - schemaScansBefore == 1, "immutable RSON names scan once for the same table and owner epoch");
schemaIdentity.handle += 512;
CHECK(VerifySchemaOnce(bankToken, schemaIdentity) && g_perf.schemaScans.load() - schemaScansBefore == 2,
    "changed full RSON owner generation forces schema validation again");
g_schemaVerified = false; g_schemaTable = {}; g_schemaRson = {};
g_catalogOwnerCount = 0;
CHECK(RecordOwner(residentA) && RecordOwner(residentA) && g_catalogOwnerCount == 1,
    "catalog owner roster collapses shared texture pack owners");
ResidentAsset changedOwner = residentA; changedOwner.handle += 512;
CHECK(!RecordOwner(changedOwner) && g_catalogOwnerCount == 1,
    "owner roster refuses mixed full handle generations from the same slot");
g_catalogOwnerCount = 0;
VirtualFree(pakFixture, 0, MEM_RELEASE);
g_verifiedView = {}; g_verifiedWeapon = {}; g_verifiedBody = {};
Request virtualWeapon = camoRequest;
virtualWeapon.logicalCamo = 651; virtualWeapon.camo = PhysicalCamo(651, BankRole::MatchWeapon);
CHECK(ApplyVerifiedPair(view.entity, weapon.entity, virtualWeapon) && view.Camo() == 270 && weapon.Camo() == 270,
    "virtual weapon presentation writes only its bounded physical bank to both entities");
RestoreOne(view.entity, g_savedView); RestoreOne(weapon.entity, g_savedWeapon);
Request staleVirtual = virtualWeapon; staleVirtual.logicalCamo = 650;
staleVirtual.viewSkin = staleVirtual.weaponSkin = 1; staleVirtual.viewCamo = staleVirtual.weaponCamo = 270;
CHECK(!ApplyVerifiedPair(view.entity, weapon.entity, staleVirtual), "same physical bank does not authorize a stale snapshot from another logical selection");
BodyRequest virtualBody = pilotBody; virtualBody.camo = 651; virtualBody.renderCamo = 271;
CHECK(ApplyVerifiedBody(pilot.entity, virtualBody, g_savedBody, g_verifiedBody, "virtual body") && pilot.Camo() == 271,
    "virtual avatar presentation writes the body bank rather than an out-of-range logical ID");
RestoreOne(pilot.entity, g_savedBody);
BodyRequest staleBody = virtualBody; staleBody.camo = 650; staleBody.observedSkin = 1; staleBody.observedCamo = 271;
CHECK(!ApplyVerifiedBody(pilot.entity, staleBody, g_savedBody, g_verifiedBody, "stale body"),
    "avatar snapshot proof includes logical selection independently of shared physical row");
BodyRequest rawVirtual = pilotBody; rawVirtual.camo = 651;
CHECK(!ApplyVerifiedBody(pilot.entity, rawVirtual, g_savedBody, g_verifiedBody, "raw logical") && pilot.Camo() == 4,
    "untranslated logical IDs cannot reach an entity camo field");
