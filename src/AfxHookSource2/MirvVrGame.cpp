#include "stdafx.h"

#include "MirvVrGame.h"
#include "MirvVrBody.h"

#include "ClientEntitySystem.h"
#include "SchemaSystem.h"

#include "../shared/AfxConsole.h"
#include "../deps/release/prop/cs2/sdk_src/public/icvar.h"

#include <stddef.h>
#include <string.h>
#include <string>

// Defined in SchemaSystem.cpp.
bool getOffset(ptrdiff_t * offset, std::string moduleName, std::string className, std::string fieldName);

namespace {

// Where the fields are in this build of the game, asked of the game itself. Unlike HLAE's
// own list, a missing one here is not an error box: it is one convenience less.
struct Offsets {
    ptrdiff_t scoped = 0, defusing = 0, shotsFired = 0, clip = 0;
    bool haveScoped = false, haveDefusing = false, haveShots = false, haveClip = false;
    ptrdiff_t reserve = 0, reloading = 0, item = 0, services = 0, carried = 0;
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

} // namespace

void AfxVr_ReadGameOffsets() {
    g_Offsets.haveScoped   = getOffset(&g_Offsets.scoped,     "client.dll", "C_CSPlayerPawn", "m_bIsScoped");
    g_Offsets.haveDefusing = getOffset(&g_Offsets.defusing,   "client.dll", "C_CSPlayerPawn", "m_bIsDefusing");
    g_Offsets.haveShots    = getOffset(&g_Offsets.shotsFired, "client.dll", "C_CSPlayerPawn", "m_iShotsFired");
    g_Offsets.haveClip     = getOffset(&g_Offsets.clip,       "client.dll", "C_BasePlayerWeapon", "m_iClip1");
    g_Offsets.haveReserve  = getOffset(&g_Offsets.reserve,    "client.dll", "C_BasePlayerWeapon", "m_pReserveAmmo");
    g_Offsets.haveReloading = getOffset(&g_Offsets.reloading, "client.dll", "C_CSWeaponBase", "m_bInReload");

    ptrdiff_t manager = 0, item = 0, index = 0;
    g_Offsets.haveItem = getOffset(&manager, "client.dll", "C_EconEntity", "m_AttributeManager")
        && getOffset(&item, "client.dll", "C_AttributeContainer", "m_Item")
        && getOffset(&index, "client.dll", "C_EconItemView", "m_iItemDefinitionIndex");
    g_Offsets.item = manager + item + index;

    g_Offsets.haveCarried = getOffset(&g_Offsets.services, "client.dll", "C_BasePlayerPawn", "m_pWeaponServices")
        && getOffset(&g_Offsets.carried, "client.dll", "CPlayer_WeaponServices", "m_hMyWeapons");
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
        if (g_Offsets.haveScoped)   facts.scoped = 0 != *(p + g_Offsets.scoped);
        if (g_Offsets.haveDefusing) facts.defusing = 0 != *(p + g_Offsets.defusing);
        if (g_Offsets.haveShots)    facts.shotsFired = *(const int *)(p + g_Offsets.shotsFired);

        if (CEntityInstance * weapon = EntityOf(pawn->GetActiveWeaponHandle())) {
            const char * name = weapon->GetClassName();
            if (name && 0 == strncmp(name, "weapon_", 7)) {
                strncpy_s(facts.weapon, name, _TRUNCATE);
                const unsigned char * w = (const unsigned char *)weapon;
                if (g_Offsets.haveClip) facts.clip = *(const int *)(w + g_Offsets.clip);
                facts.item = ItemOf(weapon);
                facts.weaponId = (unsigned)pawn->GetActiveWeaponHandle().ToInt();
                if (AfxVrBody::IndexByClass(name) && 0 == facts.item) facts.item = AfxVrBody::IndexByClass(name);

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
                int item = ItemOf(weapon);
                const char * name = weapon->GetClassName();
                if (0 == item && name) item = AfxVrBody::IndexByClass(name);
                if (0 != item) facts.carried[facts.carriedCount++] = item;
            }
        }
    }

    if (player->IsPlayerController()) {
        if (const char * name = player->GetPlayerName()) strncpy_s(facts.name, name, _TRUNCATE);
    }
    facts.valid = true;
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
