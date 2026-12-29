#pragma once

#include <string>
#include "MirvVrScene.h"
#include "MirvVrStage.h"
#include "MirvVrHud.h"

// What the game says about the player, read once a frame on the engine thread: enough to
// know when a shot kicked, which way a grenade should go and when to buzz a controller.
//
// Only the local player's own entity is read. Of anyone else only what CS2 shows everybody along
// the top of its own display: their name, their side, and whether they are alive. Never where
// they are. The two other things are a bomb lying at a terrorist's own feet, and the characters
// CS2 puts on show for everybody while a side is picked or the teams come on. This must never
// become a thing that knows more than the person wearing the headset can see.

struct AfxVrGameFacts {
    bool valid = false;       // the rest means something
    bool alive = false;
    int health = 0;
    int armour = 0;
    int money = -1;           // -1: not known
    int team = 0;             // 2 T, 3 CT
    bool scoped = false;
    bool defusing = false;
    int shotsFired = 0;
    int clip = -1;            // -1: no magazine, or not known
    char weapon[40] = "";     // "weapon_ak47"
    int item = 0;             // CS2's item definition index, which tells the M4s apart
    unsigned weaponId = 0;    // this very gun
    std::string weaponModel;  // the file of its model, as CS2 has it: a knife is the player's own
    unsigned long long weaponShown = 0;      // and which of its bodies are drawn; 0: not known
    int reserve = -1;         // rounds not in it; -1: not known
    bool reloading = false, reloadingKnown = false;
    // The rounds in the same gun as the server has them, when the match runs in the player's
    // own CS2; -1 on a server anywhere else.
    int ownClip = -1;

    // Everything carried, by item definition index.
    static const int kMostCarried = 16;
    int carried[kMostCarried] = {};
    int carriedCount = 0;
    char name[64] = "";       // the player's own
    bool vrTag = false;       // the scoreboard's tag beside it is VR
    bool shotsFromGun = false;       // and it is the one that says this player's shots start at the gun
    int stillFor = 0;         // milliseconds since the player last moved in the map

    // The body: where its feet are in the map, whether they are on the ground, and which of
    // CS2's characters it is.
    bool feetKnown = false;
    float feetZ = 0;
    bool onGround = true;
    char character[160] = "";
    unsigned pawnId = 0, armsId = 0;      // what CS2 draws of it itself

    bool inBombSite = false, bombSiteKnown = false;
    bool bombLying = false;   // within arm's reach or so, and nobody has it
    unsigned bombId = 0;
    float bombAt[3] = {};     // in the map
};

// Called once by SchemaSystem.cpp while the game's own list of field positions is there.
void AfxVr_ReadGameOffsets();
// And which of it was not there, once the console can be written to.
void AfxVr_SayWhatIsMissing();

void AfxVr_ReadGameFacts(AfxVrGameFacts & facts);
void AfxVr_ReadPlayers(std::vector<AfxVrHud::Player> & players);

// Takes `rounds` out of the gun in the player's own hand, on the player's own server: the ones
// that pulling its slide has thrown away. False anywhere else, and when it cannot be done for
// certain. Never puts any in.
bool AfxVr_ThrowRounds(const AfxVrGameFacts & facts, int rounds);

// A number setting of the game's, or `fallback` if there is none by that name or its value
// is outside what makes sense.
// The room behind CS2's menu: which one the player has chosen, whether its file is in their
// install, and what is in it once it is loaded.
std::string AfxVr_MenuRoom();
// The installed game's csgo folder, in UTF-8; empty if it is not where it should be.
std::string AfxVr_ModelFolder();
bool AfxVr_HaveMap(const std::string & map);
void AfxVr_FindMarks(AfxVrScene::Marks & marks);

// The characters CS2 has put on show in the map while a side is picked or the teams come on, and
// which of them is the player's own. They are nobody's players: nothing in the match is where
// they are.
void AfxVr_FindStage(AfxVrStage::Seen & seen);
// Whether CS2 says the teams are coming on. False when it does not say.
bool AfxVr_TeamsComingOn(bool & known);
float AfxVr_ReadNumber(const char * name, float lowest, float highest, float fallback);
