#include "stdafx.h"

#include "MirvVrGame.h"
#include "MirvVrBody.h"
#include "MirvVrBomb.h"
#include "MirvVrOwnServer.h"
#include "MirvVr.h"

#include "ClientEntitySystem.h"
#include "SchemaSystem.h"

#include "addresses.h"
#include "../shared/AfxConsole.h"
#include "../deps/release/prop/cs2/sdk_src/public/icvar.h"

#include <stddef.h>
#include <string.h>
#include <string>
#include <unordered_map>

// Defined in SchemaSystem.cpp.
bool getOffset(ptrdiff_t * offset, std::string moduleName, std::string className, std::string fieldName);

namespace {

// Where the fields are in this build of the game, asked of the game itself. Unlike HLAE's
// own list, a missing one here is not an error box: it is one convenience less.
struct Offsets {
    ptrdiff_t scoped = 0, defusing = 0, shotsFired = 0, clip = 0;
    ptrdiff_t shown = 0;
    bool haveShown = false;
    ptrdiff_t armour = 0, moneyServices = 0, money = 0, lives = 0, connected = 0;
    bool haveArmour = false, haveMoney = false, haveLives = false, haveConnected = false;
    bool haveScoped = false, haveDefusing = false, haveShots = false, haveClip = false;
    ptrdiff_t reserve = 0, reloading = 0, item = 0, services = 0, carried = 0;
    ptrdiff_t bombSite = 0, owner = 0, clan = 0;
    ptrdiff_t node = 0, nodeAngles = 0;
    ptrdiff_t flags = 0, arms = 0, model = 0;
    ptrdiff_t steam = 0, whose = 0, ordinal = 0, rules = 0, comingOn = 0;
    bool haveWhose = false, haveOrdinal = false, haveComingOn = false;
    bool haveFlags = false, haveArms = false, haveModel = false;
    bool haveNode = false;
    bool haveBombSite = false, haveOwner = false, haveClan = false;
    bool haveReserve = false, haveReloading = false, haveItem = false, haveCarried = false;
} g_Offsets;

CEntityInstance * EntityOf(SOURCESDK::CS2::CBaseHandle handle) {
    if (!handle.IsValid() || !g_pEntityList || !*g_pEntityList || !g_GetEntityFromIndex) return nullptr;
    CEntityInstance * entity = (CEntityInstance*)g_GetEntityFromIndex(*g_pEntityList, handle.GetEntryIndex());
    // A place in the list is used again once its gun is gone, for something that may be no
    // gun at all. The handle says which of the two was meant.
    // Believed only once it has been seen to agree, so that a build of the game which keeps
    // its handles in another way costs this check and not everything read here.
    static bool agrees = false;
    if (!entity) return nullptr;
    if (entity->GetHandle() == handle) { agrees = true; return entity; }
    return agrees ? nullptr : entity;
}

// By way of the system rather than a pointer, so that a layout that is not what it is
// thought to be is an answer of "no" and not a crash.
bool ReadSafely(const void * from, void * to, size_t size) {
    SIZE_T got = 0;
    return from && ReadProcessMemory(GetCurrentProcess(), from, to, size, &got) && got == size;
}

int ItemOf(CEntityInstance * weapon) {
    unsigned short index = 0;
    if (!weapon || !g_Offsets.haveItem || !ReadSafely((const unsigned char *)weapon + g_Offsets.item, &index, sizeof(index))) return 0;
    return index;
}

// The bomb on the ground, for a terrorist who is standing over it. Looked for a few times a
// second and read every frame while it is there. Nothing is said about one further off.
const float kBombNear = 100.0f;

void FindLyingBomb(AfxVrGameFacts & facts) {
    static SOURCESDK::CS2::CBaseHandle bomb;
    static ULONGLONG nextLook = 0;
    if (!facts.alive || 2 != facts.team || !g_Offsets.haveOwner) return;

    const ULONGLONG now = GetTickCount64();
    if (now >= nextLook) {
        nextLook = now + 200;
        bomb = SOURCESDK::CS2::CEntityHandle();
        const int highest = GetHighestEntityIndex();
        for (int i = 1; i <= highest && i < 0x7fff && g_pEntityList && *g_pEntityList && g_GetEntityFromIndex; i++) {
            CEntityInstance * entity = (CEntityInstance*)g_GetEntityFromIndex(*g_pEntityList, i);
            const char * name = entity ? entity->GetClassName() : nullptr;
            if (name && 0 == strcmp(name, "weapon_c4")) { bomb = entity->GetHandle(); break; }
        }
    }
    CEntityInstance * entity = EntityOf(bomb);
    unsigned owner = 0;
    if (!entity || !ReadSafely((const unsigned char *)entity + g_Offsets.owner, &owner, sizeof(owner)) || 0xffffffffu != owner) return;

    float eye[3], at[3];
    AfxVr_GetBaseOrigin(eye);
    entity->GetOrigin(at[0], at[1], at[2]);
    float away = 0.0f;
    for (int k = 0; k < 3; k++) away += (at[k] - eye[k]) * (at[k] - eye[k]);
    if (!(away < kBombNear * kBombNear)) return;
    facts.bombLying = true;
    facts.bombId = (unsigned)bomb.ToInt();
    for (int k = 0; k < 3; k++) facts.bombAt[k] = at[k];
}

// The model of the player's own character, as CS2 names it. It changes with the team and the
// agent they have chosen, so it is looked at now and then.
void ReadCharacter(CEntityInstance * pawn, char (&out)[160]) {
    static char now[160] = "";
    static ULONGLONG nextLook = 0;
    static unsigned whose = 0;
    const unsigned id = (unsigned)pawn->GetHandle().ToInt();
    const ULONGLONG time = GetTickCount64();
    if (time >= nextLook || id != whose) {
        nextLook = time + 500;
        whose = id;
        now[0] = 0;
        const unsigned char * node = nullptr;
        const char * text = nullptr;
        if (g_Offsets.haveModel && ReadSafely((const unsigned char *)pawn + g_Offsets.node, &node, sizeof(node)) && ReadSafely(node + g_Offsets.model, &text, sizeof(text)) && text) {
            size_t i = 0;
            for (; i + 1 < sizeof(now); i++) { if (!ReadSafely(text + i, &now[i], 1)) { i = 0; break; } if (!now[i]) break; if (now[i] < 32 || now[i] > 126) { i = 0; break; } }
            now[i] = 0;
            // Only a model of a character, by its folder.
            if (i < 6 || 0 != strcmp(now + i - 5, ".vmdl") || (0 != strncmp(now, "characters/", 11) && 0 != strncmp(now, "agents/", 7)) || strstr(now, "..")) now[0] = 0;
        }
    }
    memcpy(out, now, sizeof(now));
}

// Which model the weapon in the player's own hand has, and which of its bodies CS2 draws.
void ReadWeaponModel(CEntityInstance * weapon, AfxVrGameFacts & facts) {
    const unsigned char * node = nullptr;
    const char * text = nullptr;
    if (!g_Offsets.haveModel || !ReadSafely((const unsigned char *)weapon + g_Offsets.node, &node, sizeof(node)) || !node) return;
    static unsigned whose = 0;
    static ULONGLONG nextLook = 0;
    static std::string name;
    const ULONGLONG now = GetTickCount64();
    if (whose != facts.weaponId || now >= nextLook) {
        whose = facts.weaponId;
        nextLook = now + 500;
        name.clear();
        if (ReadSafely(node + g_Offsets.model, &text, sizeof(text)) && text) {
            for (int i = 0; i < 160; i++) {
                char c = 0;
                if (!ReadSafely((const unsigned char *)text + i, &c, 1) || (c && (c < 33 || c > 126)) || (!c && i < 20) || (c && 159 == i)) { name.clear(); break; }
                if (!c) break;
                name += c;
            }
            if (0 != name.compare(0, 15, "weapons/models/") || name.size() < 21 || 0 != name.compare(name.size() - 5, 5, ".vmdl") || std::string::npos != name.find("..")) name.clear();
        }
    }
    facts.weaponModel = name;
    unsigned long long shown = 0;
    if (g_Offsets.haveShown && ReadSafely(node + g_Offsets.shown, &shown, sizeof(shown))) facts.weaponShown = shown;
}

// The short tag beside the player's name. Letter by letter, since only its start is known.
AfxVrBarrel::Tag TagOf(CEntityInstance * controller) {
    static AfxVrBarrel::Tag has = AfxVrBarrel::kNoTag;
    static ULONGLONG nextLook = 0;
    const ULONGLONG now = GetTickCount64();
    if (now < nextLook) return has;
    nextLook = now + 250;
    has = AfxVrBarrel::kNoTag;
    const char * text = nullptr;
    if (!g_Offsets.haveClan || !ReadSafely((const unsigned char *)controller + g_Offsets.clan, &text, sizeof(text)) || !text) return has;
    char tag[8] = "";
    for (int i = 0; i < 7; i++) {
        if (!ReadSafely(text + i, &tag[i], 1)) return has;
        if (!tag[i]) break;
    }
    return has = AfxVrBarrel::ReadTag(tag);
}

// --- the player's own server ------------------------------------------------------------

AfxVrOwnServer::Lists g_Lists;
AfxVrOwnServer::Fields g_ServerFields;

// MirvVrOwnServer.h goes by the same picture of that list as HLAE does.
static_assert(0x190 == offsetof(SDK::CSchemaSystem, m_nScopeSize) && 0x198 == offsetof(SDK::CSchemaSystem, m_pScopeArray)
    && 8 == offsetof(SDK::CSchemaSystemTypeScope, m_szName) && 0x470 == offsetof(SDK::CSchemaSystemTypeScope, m_nNumDeclaredClasses) && 0x478 == offsetof(SDK::CSchemaSystemTypeScope, m_pDeclaredClasses)
    && 24 == sizeof(SDK::CSchemaDeclaredClassEntry) && 0x20 == offsetof(SDK::CSchemaDeclaredClass, m_Class) && 8 == offsetof(SDK::CSchemaClass, m_szName)
    && 0x24 == offsetof(SDK::CSchemaClass, m_nNumFields) && 0x30 == offsetof(SDK::CSchemaClass, m_pFields) && 32 == sizeof(SDK::CSchemaField) && 0x10 == offsetof(SDK::CSchemaField, m_nOffset), "SchemaSystem.h has changed");

// The service of the engine's that holds a side's list, by the name of the side.
AfxVrOwnServer::Place ServiceOf(const char * name) {
    typedef void * (*CreateInterface_t)(const char * name, int * result);
    HMODULE engine = GetModuleHandleW(L"engine2.dll");
    CreateInterface_t create = engine ? (CreateInterface_t)GetProcAddress(engine, "CreateInterface") : nullptr;
    return create ? (AfxVrOwnServer::Place)create(name, nullptr) : nullptr;
}

// Both sides' services are of one kind. Where the player's side keeps its list, which HLAE has
// found in another way, is where the server keeps its own.
AfxVrOwnServer::Place ServersList() {
    static AfxVrOwnServer::Place server = nullptr;
    static ptrdiff_t at = -1;
    if (-1 == at) {
        at = -2;
        server = ServiceOf("GameResourceServiceServerV001");
        const AfxVrOwnServer::Place client = ServiceOf("GameResourceServiceClientV001");
        for (ptrdiff_t k = 0x20; client && server && k <= 0x100 && at < 0; k += 8) {
            const void * list = nullptr;
            if (ReadSafely(client + k, &list, sizeof(list)) && list && list == *g_pEntityList) at = k;
        }
        if (at < 0) advancedfx::Message("AFXVR: CS2's own number of rounds stays as it is: its lists are not where they were.\n");
    }
    AfxVrOwnServer::Place list = nullptr;
    return at >= 0 && ReadSafely(server + at, &list, sizeof(list)) ? list : nullptr;
}

// Asked of CS2 once its server part is there. A few tries, and then never again.
bool KnowServerFields() {
    static int tries = 0;
    static ULONGLONG next = 0;
    const ULONGLONG now = GetTickCount64();
    if (g_ServerFields.known || tries >= 5 || now < next) return g_ServerFields.known;
    next = now + 3000;
    tries++;
    AfxVrOwnServer::Wanted wanted[] = {
        { "CEntityInstance", "m_pEntity", 0, false }, { "CBasePlayerWeapon", "m_iClip1", 0, false }, { "CBaseEntity", "m_hOwnerEntity", 0, false },
        { "CEconEntity", "m_AttributeManager", 0, false }, { "CAttributeContainer", "m_Item", 0, false }, { "CEconItemView", "m_iItemDefinitionIndex", 0, false },
    };
    if (!AfxVrOwnServer::FindFields(ReadSafely, (AfxVrOwnServer::Place)AFXADDR_GET(cs2_schemasystem_g_SchemaSystem), "server.dll", wanted, 6)) {
        if (5 == tries) advancedfx::Message("AFXVR: CS2's own number of rounds stays as it is: its server part is not as it was.\n");
        return false;
    }
    g_ServerFields.entry = wanted[0].at;
    g_ServerFields.clip = wanted[1].at;
    g_ServerFields.owner = wanted[2].at;
    g_ServerFields.item = wanted[3].at + wanted[4].at + wanted[5].at;
    g_ServerFields.name = (ptrdiff_t)AFXADDR_GET(cs2_client_CEntityIdentity_m_designerName_offset);
    return g_ServerFields.known = true;
}

AfxVrOwnServer::Place EntryOf(CEntityInstance * entity) {
    AfxVrOwnServer::Place entry = nullptr;
    return entity && ReadSafely((const unsigned char *)entity + g_clientDllOffsets.CEntityInstance.m_pEntity, &entry, sizeof(entry)) ? entry : nullptr;
}

bool FindOwnGun(const AfxVrGameFacts & facts, AfxVrOwnServer::Found & found) {
    if (!g_pEntityList || !*g_pEntityList || 0 == facts.item || 0 == facts.weaponId || 0 == facts.pawnId) return false;
    const AfxVrOwnServer::Place mine = (AfxVrOwnServer::Place)*g_pEntityList, server = ServersList();
    if (!server || !KnowServerFields()) return false;
    AfxVrOwnServer::Held held;
    held.pawn = facts.pawnId;
    held.gun = facts.weaponId;
    held.item = facts.item;
    return AfxVrOwnServer::FindGun(ReadSafely, g_Lists, g_ServerFields, server, mine, held, found);
}

// The first thing it does may not be what it is thought to be, after an update of CS2 say.
bool TellChanged(void * entity, void * function, const AfxVrOwnServer::Changed * changed) {
    typedef void (__fastcall * StateChanged_t)(void * entity, const AfxVrOwnServer::Changed * changed);
    __try {
        ((StateChanged_t)function)(entity, changed);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool InServer(const void * function) {
    HMODULE module = nullptr;
    MEMORY_BASIC_INFORMATION is = {};
    return function && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)function, &module)
        && module && module == GetModuleHandleW(L"server.dll")
        && 0 != VirtualQuery(function, &is, sizeof(is)) && 0 != (is.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}

void * StateChangedOf(AfxVrOwnServer::Place entity) {
    AfxVrOwnServer::Place table = nullptr;
    void * function = nullptr;
    return ReadSafely(entity, &table, sizeof(table)) && table && ReadSafely(table + 8 * AfxVrOwnServer::kStateChangedPlace, &function, sizeof(function)) ? function : nullptr;
}

} // namespace

bool AfxVr_ThrowRounds(const AfxVrGameFacts & facts, int rounds) {
    AfxVrOwnServer::Found found;
    if (rounds <= 0 || !facts.valid || !facts.alive || !FindOwnGun(facts, found) || found.clip < rounds) return false;
    const int left = found.clip - rounds;
    SIZE_T put = 0;
    if (!WriteProcessMemory(GetCurrentProcess(), (void *)(found.gun + g_ServerFields.clip), &left, sizeof(left), &put) || sizeof(left) != put) return false;

    // And that it is to be sent, or the number on the screen would only follow at the next shot.
    static bool tell = true, said = false;
    bool told = false;
    void * function = tell ? StateChangedOf(found.gun) : nullptr;
    if (InServer(function) && function == StateChangedOf(found.pawn)) {
        const uint32_t field = (uint32_t)g_ServerFields.clip;
        AfxVrOwnServer::Changed changed = {};
        changed.one = 1;
        changed.count = changed.room = 1;
        changed.fields = &field;
        changed.line = changed.element = changed.path = -1;
        told = tell = TellChanged((void *)found.gun, function, &changed);
    }
    if (!said) {
        said = true;
        advancedfx::Message("AFXVR: this match runs here, so CS2's own number of rounds goes down with a pulled slide%s.\n", told ? "" : "; the number on the screen follows at the next shot");
    }
    return true;
}

// Where a value is in CS2's own classes, by its name. What is not there any more after an update
// of CS2 is remembered, for one line in the log.
static std::string g_NotThere;
static bool Look(ptrdiff_t * out, const char * type, const char * name) {
    if (getOffset(out, "client.dll", type, name)) return true;
    if (!g_NotThere.empty()) g_NotThere += ", ";
    g_NotThere += std::string(type) + "." + name;
    return false;
}

void AfxVr_ReadGameOffsets() {
    ptrdiff_t node = 0;
    g_Offsets.haveNode = Look(&node, "C_BaseEntity", "m_pGameSceneNode")
        && Look(&g_Offsets.nodeAngles, "CGameSceneNode", "m_angAbsRotation");
    g_Offsets.node = node;
    ptrdiff_t state = 0, modelName = 0;
    g_Offsets.haveModel = 0 != node && Look(&state, "CSkeletonInstance", "m_modelState") && Look(&modelName, "CModelState", "m_ModelName");
    g_Offsets.model = state + modelName;
    ptrdiff_t mask = 0;
    g_Offsets.haveShown = g_Offsets.haveModel && Look(&mask, "CModelState", "m_MeshGroupMask");
    g_Offsets.shown = state + mask;
    g_Offsets.haveArmour = Look(&g_Offsets.armour, "C_CSPlayerPawn", "m_ArmorValue");
    g_Offsets.haveMoney = Look(&g_Offsets.moneyServices, "CCSPlayerController", "m_pInGameMoneyServices")
        && Look(&g_Offsets.money, "CCSPlayerController_InGameMoneyServices", "m_iAccount");
    g_Offsets.haveLives = Look(&g_Offsets.lives, "CCSPlayerController", "m_bPawnIsAlive");
    g_Offsets.haveConnected = Look(&g_Offsets.connected, "CBasePlayerController", "m_iConnected");
    g_Offsets.haveFlags = Look(&g_Offsets.flags, "C_BaseEntity", "m_fFlags");
    g_Offsets.haveArms = Look(&g_Offsets.arms, "C_CSPlayerPawn", "m_hHudModelArms");
    g_Offsets.haveBombSite = Look(&g_Offsets.bombSite,   "C_CSPlayerPawn", "m_bInBombZone");
    g_Offsets.haveOwner    = Look(&g_Offsets.owner,      "C_BaseEntity", "m_hOwnerEntity");
    g_Offsets.haveClan     = Look(&g_Offsets.clan,       "CCSPlayerController", "m_szClan");
    g_Offsets.haveScoped   = Look(&g_Offsets.scoped,     "C_CSPlayerPawn", "m_bIsScoped");
    g_Offsets.haveDefusing = Look(&g_Offsets.defusing,   "C_CSPlayerPawn", "m_bIsDefusing");
    g_Offsets.haveShots    = Look(&g_Offsets.shotsFired, "C_CSPlayerPawn", "m_iShotsFired");
    g_Offsets.haveClip     = Look(&g_Offsets.clip,       "C_BasePlayerWeapon", "m_iClip1");
    g_Offsets.haveReserve  = Look(&g_Offsets.reserve,    "C_BasePlayerWeapon", "m_pReserveAmmo");
    g_Offsets.haveReloading = Look(&g_Offsets.reloading, "C_CSWeaponBase", "m_bInReload");

    ptrdiff_t manager = 0, item = 0, index = 0;
    g_Offsets.haveItem = Look(&manager, "C_EconEntity", "m_AttributeManager")
        && Look(&item, "C_AttributeContainer", "m_Item")
        && Look(&index, "C_EconItemView", "m_iItemDefinitionIndex");
    g_Offsets.item = manager + item + index;

    g_Offsets.haveWhose = Look(&g_Offsets.steam, "CBasePlayerController", "m_steamID")
        && Look(&g_Offsets.whose, "C_CSGO_TeamPreviewCharacterPosition", "m_xuid");
    g_Offsets.haveOrdinal = Look(&g_Offsets.ordinal, "C_CSGO_TeamPreviewCharacterPosition", "m_nOrdinal");
    g_Offsets.haveComingOn = Look(&g_Offsets.rules, "C_CSGameRulesProxy", "m_pGameRules")
        && Look(&g_Offsets.comingOn, "C_CSGameRules", "m_bTeamIntroPeriod");

    g_Offsets.haveCarried = Look(&g_Offsets.services, "C_BasePlayerPawn", "m_pWeaponServices")
        && Look(&g_Offsets.carried, "CPlayer_WeaponServices", "m_hMyWeapons");
}

void AfxVr_SayWhatIsMissing() {
    if (g_NotThere.empty()) advancedfx::Message("AFXVR: this CS2 has everything the mod looks for.\n");
    else advancedfx::Warning("AFXVR: this CS2 has no %s. What needs that is left out until the mod's next version.\n", g_NotThere.c_str());
}

void AfxVr_ReadGameFacts(AfxVrGameFacts & facts) {
    facts = AfxVrGameFacts();
    if (!g_ClientDll_GetSplitScreenPlayer) return;

    CEntityInstance * player = g_ClientDll_GetSplitScreenPlayer(0);
    if (!player) return;
    CEntityInstance * pawn = player->IsPlayerController() ? EntityOf(player->GetPlayerPawnHandle()) : player;
    if (!pawn || !pawn->IsPlayerPawn()) return;

    facts.health = (int)pawn->GetHealth();
    facts.team = pawn->GetTeam();
    // A dead player's pawn becomes an observer: no health, or watching somebody.
    facts.alive = facts.health > 0 && 0 == pawn->GetObserverMode() && (2 == facts.team || 3 == facts.team);

    // The class these fields belong to is the living player's. An observer has fewer.
    if (facts.alive) {
        const unsigned char * p = (const unsigned char *)pawn;
        float x, y;
        pawn->GetOrigin(x, y, facts.feetZ);
        facts.feetKnown = facts.feetZ > -1e5f && facts.feetZ < 1e5f;
        facts.pawnId = (unsigned)pawn->GetHandle().ToInt();
        // Whether the player stands still, for what is learned from a shot.
        static float stood[3] = {};
        static ULONGLONG movedAt = 0;
        if (!(fabsf(x - stood[0]) + fabsf(y - stood[1]) + fabsf(facts.feetZ - stood[2]) < 0.2f)) movedAt = GetTickCount64();
        stood[0] = x; stood[1] = y; stood[2] = facts.feetZ;
        facts.stillFor = (int)(GetTickCount64() - movedAt < 60000 ? GetTickCount64() - movedAt : 60000);
        unsigned number = 0;
        if (g_Offsets.haveFlags && ReadSafely(p + g_Offsets.flags, &number, sizeof(number))) facts.onGround = 0 != (number & 1u);
        number = 0;
        if (g_Offsets.haveArms && ReadSafely(p + g_Offsets.arms, &number, sizeof(number)) && 0xffffffffu != number) facts.armsId = number;
        ReadCharacter(pawn, facts.character);
        int worn = 0;
        if (g_Offsets.haveArmour && ReadSafely(p + g_Offsets.armour, &worn, sizeof(worn)) && worn >= 0 && worn <= 200) facts.armour = worn;
        if (g_Offsets.haveScoped)   facts.scoped = 0 != *(p + g_Offsets.scoped);
        if (g_Offsets.haveBombSite) { facts.inBombSite = 0 != *(p + g_Offsets.bombSite); facts.bombSiteKnown = true; }
        if (g_Offsets.haveDefusing) facts.defusing = 0 != *(p + g_Offsets.defusing);
        if (g_Offsets.haveShots)    facts.shotsFired = *(const int *)(p + g_Offsets.shotsFired);

        if (CEntityInstance * weapon = EntityOf(pawn->GetActiveWeaponHandle())) {
            const char * name = weapon->GetClassName();
            if (name && 0 == strncmp(name, "weapon_", 7)) {
                strncpy_s(facts.weapon, name, _TRUNCATE);
                const unsigned char * w = (const unsigned char *)weapon;
                if (g_Offsets.haveClip) facts.clip = *(const int *)(w + g_Offsets.clip);
                facts.item = AfxVrBody::Identify(ItemOf(weapon), name);
                facts.weaponId = (unsigned)pawn->GetActiveWeaponHandle().ToInt();
                ReadWeaponModel(weapon, facts);

                // Only a gun has these two; a knife is a shorter thing.
                const AfxVrBody::Gun * gun = AfxVrBody::GunByIndex(facts.item);
                if (gun && AfxVrBody::kFeedNone != gun->feed) {
                    int reserve = -1;
                    if (g_Offsets.haveReserve && ReadSafely(w + g_Offsets.reserve, &reserve, sizeof(reserve)) && reserve >= 0 && reserve < 10000) facts.reserve = reserve;
                    unsigned char reloading = 0;
                    if (g_Offsets.haveReloading && ReadSafely(w + g_Offsets.reloading, &reloading, 1) && reloading <= 1) {
                        facts.reloading = 0 != reloading;
                        facts.reloadingKnown = true;
                    }
                    if (!g_Lists.Known() && g_pEntityList && *g_pEntityList) {
                        const AfxVrOwnServer::Place list = (AfxVrOwnServer::Place)*g_pEntityList;
                        g_Lists.Learn(ReadSafely, list, EntryOf(pawn), facts.pawnId);
                        g_Lists.Learn(ReadSafely, list, EntryOf(weapon), facts.weaponId);
                        g_Lists.Learn(ReadSafely, list, EntryOf(player), (uint32_t)player->GetHandle().ToInt());
                    }
                    AfxVrOwnServer::Found found;
                    if (FindOwnGun(facts, found)) facts.ownClip = found.clip;
                }
            }
        }
    }

    // What hangs on the belt: a list of handles, its length first and then where it is.
    if (facts.alive && g_Offsets.haveCarried) {
        const unsigned char * services = nullptr;
        struct { int count; int unused; const unsigned * handles; } list = {};
        unsigned handles[AfxVrGameFacts::kMostCarried] = {};
        if (ReadSafely((const unsigned char *)pawn + g_Offsets.services, &services, sizeof(services))
            && ReadSafely(services + g_Offsets.carried, &list, sizeof(list))
            && list.count > 0 && list.count <= AfxVrGameFacts::kMostCarried
            && ReadSafely(list.handles, handles, sizeof(unsigned) * (size_t)list.count)) {
            for (int i = 0; i < list.count; i++) {
                CEntityInstance * weapon = EntityOf(SOURCESDK::CS2::CEntityHandle(handles[i]));
                if (!weapon) continue;
                const int item = AfxVrBody::Identify(ItemOf(weapon), weapon->GetClassName());
                if (0 != item) facts.carried[facts.carriedCount++] = item;
            }
        }
    }

    FindLyingBomb(facts);

    if (player->IsPlayerController()) {
        const AfxVrBarrel::Tag tag = TagOf(player);
        facts.vrTag = AfxVrBarrel::kNoTag != tag;
        facts.shotsFromGun = AfxVrBarrel::kVrFromTheGun == tag;
        const unsigned char * services = nullptr;
        int money = -1;
        if (g_Offsets.haveMoney && ReadSafely((const unsigned char *)player + g_Offsets.moneyServices, &services, sizeof(services)) && services
            && ReadSafely(services + g_Offsets.money, &money, sizeof(money)) && money >= 0 && money <= 1000000) facts.money = money;
        if (const char * name = player->GetPlayerName()) strncpy_s(facts.name, name, _TRUNCATE);
    }
    facts.valid = true;
}

// Who is playing and who of them is alive, a few times a second. Without the field that says
// so there is no list at all.
void AfxVr_ReadPlayers(std::vector<AfxVrHud::Player> & players) {
    static std::vector<AfxVrHud::Player> now;
    static ULONGLONG nextLook = 0;
    const ULONGLONG time = GetTickCount64();
    if (time >= nextLook && g_Offsets.haveLives && g_pEntityList && *g_pEntityList && g_GetEntityFromIndex) {
        nextLook = time + 200;
        now.clear();
        CEntityInstance * me = g_ClientDll_GetSplitScreenPlayer ? g_ClientDll_GetSplitScreenPlayer(0) : nullptr;
        for (int i = 1; i <= AfxVrHud::kMostPlayers; i++) {
            CEntityInstance * entity = (CEntityInstance*)g_GetEntityFromIndex(*g_pEntityList, i);
            if (!entity || !entity->IsPlayerController()) continue;
            AfxVrHud::Player p;
            p.team = entity->GetTeam();
            if (2 != p.team && 3 != p.team) continue;
            unsigned char alive = 0;
            unsigned connected = 0;
            if (!ReadSafely((const unsigned char *)entity + g_Offsets.lives, &alive, 1)) continue;
            // 3 and up: gone, or going.
            if (g_Offsets.haveConnected && ReadSafely((const unsigned char *)entity + g_Offsets.connected, &connected, sizeof(connected)) && 3 <= (int)connected) continue;
            p.alive = 1 == alive;
            p.me = entity == me;
            if (const char * name = entity->GetPlayerName()) {
                size_t n = 0;
                for (; name[n] && n + 1 < sizeof(p.name); n++) p.name[n] = (unsigned char)name[n] < 32 ? ' ' : name[n];
                // Not half a letter at the end.
                while (n > 0 && name[n] && 0x80 == ((unsigned char)name[n] & 0xc0)) n--;
                p.name[n] = 0;
            }
            now.push_back(p);
        }
    }
    players = now;
}

// A word in the game's memory, or nothing. Never more than `most` letters of it.
static std::string ReadWord(const char * text, size_t most) {
    std::string out;
    for (size_t i = 0; text && i < most; i++) {
        char c = 0;
        if (!ReadSafely((const unsigned char *)text + i, &c, 1)) return std::string();
        if (!c) return out;
        out += c;
    }
    return std::string();
}

std::string AfxVr_MenuRoom() {
    // CS2 keeps the player's choice under a name with their release's mark behind it.
    static const char * const names[] = { "ui_mainmenu_bkgnd_movie_C2AEBB5E", "ui_mainmenu_bkgnd_movie" };
    if (SOURCESDK::CS2::g_pCVar) for (const char * name : names) {
        SOURCESDK::CS2::ConVarHandle handle = SOURCESDK::CS2::g_pCVar->FindConVar(name, false);
        if (!handle.IsValid()) continue;
        SOURCESDK::CS2::Cvar_s * cvar = SOURCESDK::CS2::g_pCVar->GetCvar(handle.Get());
        if (!cvar || !cvar->m_pszName || 0 != _stricmp(cvar->m_pszName, name)
            || SOURCESDK::CS2::EConVarType_String != cvar->m_eVarType) continue;
        const char * text = nullptr;
        if (ReadSafely((const unsigned char *)&cvar->m_Value, &text, sizeof(text))) {
            const std::string word = ReadWord(text, 64);
            if (!word.empty()) return AfxVrScene::MapFor(word);
        }
    }
    return AfxVrScene::MapFor("");
}

namespace {
// cs2.exe is in game\\bin\\win64, and everything else in game\\csgo.
std::wstring CsgoFolder() {
    wchar_t path[MAX_PATH];
    const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (0 == n || n >= MAX_PATH) return std::wstring();
    std::wstring file(path, n);
    for (int up = 0; up < 3; up++) {
        const size_t at = file.find_last_of(L"\\/");
        if (std::wstring::npos == at) return std::wstring();
        file.resize(at);
    }
    return file + L"\\csgo";
}
} // namespace

std::string AfxVr_ModelFolder() {
    const std::wstring w = CsgoFolder();
    std::string out(w.size() * 4, '\0');
    const int n = w.empty() ? 0 : WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &out[0], (int)out.size(), nullptr, nullptr);
    out.resize(n > 0 ? (size_t)n : 0);
    return out;
}

bool AfxVr_HaveMap(const std::string & map) {
    std::wstring file = CsgoFolder();
    if (file.empty()) return false;
    file += L"\\maps\\" + std::wstring(map.begin(), map.end()) + L".vpk";
    return INVALID_FILE_ATTRIBUTES != GetFileAttributesW(file.c_str());
}

void AfxVr_FindMarks(AfxVrScene::Marks & marks) {
    marks = AfxVrScene::Marks();
    const int highest = GetHighestEntityIndex();
    for (int i = 1; i <= highest && i < 0x7fff && g_pEntityList && *g_pEntityList && g_GetEntityFromIndex; i++) {
        CEntityInstance * entity = (CEntityInstance*)g_GetEntityFromIndex(*g_pEntityList, i);
        if (!entity) continue;
        const char * name = entity->GetDebugName(), * kind = entity->GetClassName();
        const bool character = name && 0 == strcmp(name, "vanity_character");
        const bool named = name && 0 == strcmp(name, "cam_default");
        const bool camera = named || (!marks.camera && kind && 0 == strcmp(kind, "point_camera"));
        if (!character && !camera) continue;

        float at[3], angles[3] = {};
        entity->GetOrigin(at[0], at[1], at[2]);
        const unsigned char * node = nullptr;
        if (g_Offsets.haveNode && ReadSafely((const unsigned char *)entity + g_Offsets.node, &node, sizeof(node)) && node
            && !ReadSafely(node + g_Offsets.nodeAngles, angles, sizeof(angles))) continue;
        if (character) {
            marks.character = true;
            for (int k = 0; k < 3; k++) marks.characterAt[k] = at[k];
            marks.characterYaw = angles[1];
        } else {
            marks.camera = true;
            for (int k = 0; k < 3; k++) marks.cameraAt[k] = at[k];
            marks.cameraPitch = angles[0];
            marks.cameraYaw = angles[1];
        }
    }
}

namespace {

// What one of the game's things is, by its class. Its class is the same for as long as the game
// runs, so each is looked up once.
AfxVrStage::Kind KindOfEntity(CEntityInstance * entity) {
    static std::unordered_map<const void *, AfxVrStage::Kind> known;
    const void * functions = nullptr;
    if (!ReadSafely(entity, &functions, sizeof(functions)) || !functions) return AfxVrStage::kOther;
    const auto at = known.find(functions);
    if (at != known.end()) return at->second;
    char name[96];
    AfxVrStage::Kind kind = AfxVrStage::kOther;
    // Read and never called: a place in the list that is something else must not matter.
    if (AfxVrStage::ClassName(ReadSafely, functions, name)) kind = AfxVrStage::KindOf(name);
    known[functions] = kind;
    return kind;
}

// Which side a character is on, by the name of its model: 2 T, 3 CT, 0 neither.
int SideOfModel(CEntityInstance * character) {
    const unsigned char * node = nullptr;
    const char * text = nullptr;
    if (!g_Offsets.haveModel || !ReadSafely((const unsigned char *)character + g_Offsets.node, &node, sizeof(node)) || !node
        || !ReadSafely(node + g_Offsets.model, &text, sizeof(text)) || !text) return 0;
    char name[160] = "";
    for (int i = 0; i + 1 < (int)sizeof(name); i++) { if (!ReadSafely(text + i, &name[i], 1)) return 0; if (!name[i]) break; }
    if (strstr(name, "/ctm_")) return 3;
    return strstr(name, "/tm_") ? 2 : 0;
}

// Where the animation has the eyes of a character on show. CS2 hangs things on its characters by
// names, and these are the ones on the head; which of them a model has is up to the model.
bool EyesOnShow(CEntityInstance * character, const float at[3], float out[3]) {
    if (!AFXADDR_GET(cs2_client_LookupAttachment) || !AFXADDR_GET(cs2_client_GetAttachment)) return false;
    static const char * const names[] = { "eyes", "facemask", "eyeholster", "axis_of_intent" };
    for (const char * name : names) {
        const uint8_t index = character->LookupAttachment(name);
        SOURCESDK::Vector place;
        SOURCESDK::Quaternion turn;
        if (0 == index || !character->GetAttachment(index, place, turn)) continue;
        const float eyes[3] = { place.x, place.y, place.z };
        if (!AfxVrStage::SaneEyes(at, eyes)) continue;
        for (int k = 0; k < 3; k++) out[k] = eyes[k];
        return true;
    }
    return false;
}

float YawOf(CEntityInstance * entity) {
    const unsigned char * node = nullptr;
    float angles[3] = {};
    if (!g_Offsets.haveNode || !ReadSafely((const unsigned char *)entity + g_Offsets.node, &node, sizeof(node)) || !node
        || !ReadSafely(node + g_Offsets.nodeAngles, angles, sizeof(angles)) || !(angles[1] >= -720.0f && angles[1] <= 720.0f)) return 0.0f;
    return angles[1];
}

} // namespace

void AfxVr_FindStage(AfxVrStage::Seen & seen) {
    using namespace AfxVrStage;
    seen = Seen();
    seen.intro = AfxVr_TeamsComingOn(seen.rulesKnown);

    // Whoever is at this PC, by the number Steam knows them by.
    unsigned long long me = 0;
    CEntityInstance * player = g_ClientDll_GetSplitScreenPlayer ? g_ClientDll_GetSplitScreenPlayer(0) : nullptr;
    if (!player || !g_Offsets.haveWhose || !player->IsPlayerController()
        || !ReadSafely((const unsigned char *)player + g_Offsets.steam, &me, sizeof(me))) me = 0;

    for (int i = 1; i < 0x7fff && g_pEntityList && *g_pEntityList && g_GetEntityFromIndex; i++) {
        CEntityInstance * entity = (CEntityInstance*)g_GetEntityFromIndex(*g_pEntityList, i);
        const Kind kind = entity ? KindOfEntity(entity) : kOther;
        if (kOther == kind || kRules == kind) continue;
        const unsigned char * node = nullptr;
        if (!g_Offsets.haveNode || !ReadSafely((const unsigned char *)entity + g_Offsets.node, &node, sizeof(node)) || !node) continue;
        float at[3];
        entity->GetOrigin(at[0], at[1], at[2]);
        if (!Sane(at)) continue;
        if (kCharacter == kind) {
            if (seen.characters.size() >= 32) continue;
            Character c;
            for (int k = 0; k < 3; k++) c.at[k] = at[k];
            c.yaw = YawOf(entity);
            c.team = SideOfModel(entity);
            c.eyesKnown = EyesOnShow(entity, at, c.eyes);
            seen.characters.push_back(c);
        } else {
            if (seen.marks.size() >= 256) continue;
            Mark m;
            m.kind = kind;
            for (int k = 0; k < 3; k++) m.at[k] = at[k];
            m.yaw = YawOf(entity);
            if (g_Offsets.haveOrdinal && !ReadSafely((const unsigned char *)entity + g_Offsets.ordinal, &m.ordinal, sizeof(m.ordinal))) m.ordinal = 0;
            unsigned long long whose = 0;
            m.mine = 0 != me && ReadSafely((const unsigned char *)entity + g_Offsets.whose, &whose, sizeof(whose)) && whose == me;
            seen.marks.push_back(m);
        }
    }
}

bool AfxVr_TeamsComingOn(bool & known) {
    static SOURCESDK::CS2::CBaseHandle proxy;
    static ULONGLONG nextLook = 0;
    known = false;
    if (!g_Offsets.haveComingOn) return false;
    CEntityInstance * entity = EntityOf(proxy);
    if (!entity || AfxVrStage::kRules != KindOfEntity(entity)) {
        const ULONGLONG now = GetTickCount64();
        if (now < nextLook) return false;
        nextLook = now + 1000;
        entity = nullptr;
        for (int i = 1; i < 0x7fff && !entity && g_pEntityList && *g_pEntityList && g_GetEntityFromIndex; i++) {
            CEntityInstance * e = (CEntityInstance*)g_GetEntityFromIndex(*g_pEntityList, i);
            if (e && AfxVrStage::kRules == KindOfEntity(e)) entity = e;
        }
        if (!entity) return false;
        proxy = entity->GetHandle();
    }
    const unsigned char * rules = nullptr;
    unsigned char on = 0;
    if (!ReadSafely((const unsigned char *)entity + g_Offsets.rules, &rules, sizeof(rules)) || !rules
        || !ReadSafely(rules + g_Offsets.comingOn, &on, 1) || on > 1) return false;
    known = true;
    return 1 == on;
}

float AfxVr_ReadNumber(const char * name, float lowest, float highest, float fallback) {
    if (!SOURCESDK::CS2::g_pCVar) return fallback;
    SOURCESDK::CS2::ConVarHandle handle = SOURCESDK::CS2::g_pCVar->FindConVar(name, false);
    if (!handle.IsValid()) return fallback;
    SOURCESDK::CS2::Cvar_s * cvar = SOURCESDK::CS2::g_pCVar->GetCvar(handle.Get());
    if (!cvar || !cvar->m_pszName || 0 != _stricmp(cvar->m_pszName, name)) return fallback;

    float value = fallback;
    if (SOURCESDK::CS2::EConVarType_Float32 == cvar->m_eVarType) value = cvar->m_Value.m_flValue;
    else if (SOURCESDK::CS2::EConVarType_Int32 == cvar->m_eVarType) value = (float)cvar->m_Value.m_i32Value;
    else return fallback;
    return (value >= lowest && value <= highest) ? value : fallback;
}
