#include "stdafx.h"

#include "MirvVrGame.h"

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
} g_Offsets;

CEntityInstance * EntityOf(SOURCESDK::CS2::CBaseHandle handle) {
    if (!handle.IsValid() || !g_pEntityList || !*g_pEntityList || !g_GetEntityFromIndex) return nullptr;
    return (CEntityInstance*)g_GetEntityFromIndex(*g_pEntityList, handle.GetEntryIndex());
}

} // namespace

void AfxVr_ReadGameOffsets() {
    g_Offsets.haveScoped   = getOffset(&g_Offsets.scoped,     "client.dll", "C_CSPlayerPawn", "m_bIsScoped");
    g_Offsets.haveDefusing = getOffset(&g_Offsets.defusing,   "client.dll", "C_CSPlayerPawn", "m_bIsDefusing");
    g_Offsets.haveShots    = getOffset(&g_Offsets.shotsFired, "client.dll", "C_CSPlayerPawn", "m_iShotsFired");
    g_Offsets.haveClip     = getOffset(&g_Offsets.clip,       "client.dll", "C_BasePlayerWeapon", "m_iClip1");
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
                if (g_Offsets.haveClip) facts.clip = *(const int *)((const unsigned char *)weapon + g_Offsets.clip);
            }
        }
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
