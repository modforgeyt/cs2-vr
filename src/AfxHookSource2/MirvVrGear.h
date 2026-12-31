#pragma once

// What the player wears and what hangs on it, made here from numbers: the two belts, their
// holsters and pouches, and a stand-in for every weapon and magazine whose own model could not
// be read out of the game (MirvVrModels.h). Leather, webbing, steel and the rest are painted
// here too. Nothing in it comes from a file, so nothing in it is anybody else's.
//
// Metres. The front of a thing is along -z, up is y, right is x. No Windows and no Direct3D.

#include <stdint.h>
#include <vector>
#include "MirvVrFigure.h"

namespace MirvVrGear {

enum Stuff {
    kSteel,          // blued, worn bright at the edges
    kPolymer,        // moulded black plastic
    kWebbing,        // woven nylon strap
    kCordura,        // the cloth of a pouch
    kLeather,
    kCanvas,
    kBrass,
    kWood,
    kPlastic,        // smooth, for shells and lighters
    kRubber,         // grips
    kPaint,          // on steel, chipped
    kBare,           // clean steel
    kPaper,
    kGlass,
    kDenim,
    kCloth,          // cotton twill, pale, for a tint to colour
    kSkin,
    kStuffCount
};

const int kPaintSize = 512;                  // of each picture of a stuff, square, and it repeats

// Two pictures for each stuff, four bytes a point: colour and roughness; the slope across and
// up, how metallic, and the height.
void PaintStuff(int stuff, std::vector<uint8_t> & colour, std::vector<uint8_t> & surface);

struct Vertex {
    float at[3];
    float out[3];
    float along[4];
    float uv[2];
    uint32_t tint;       // red lowest; the top byte is how open to the sky it is
    uint32_t kind;       // stuff, wear, glow
};

// The parts of a gun that move: what is left of it, its magazine, and what it is cocked with.
enum Part { kPartBody = 0, kPartMagazine, kPartSlide, kParts };

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    uint32_t parts[kParts] = {};         // of a weapon: how many indices each has, one after another
};

// Where the hands go on a weapon, from the middle of its model as that is made: x right, y up,
// z back. All of it is on the model that is drawn, whoever's that is.
struct GunPlaces {
    bool known = false;
    float grip[3] = {};                  // the middle of a hand round its grip, or its handle
    float gripHalf = 0.0145f;            // and half how thick that is
    float trigger[3] = {};
    float magazine[3] = {};              // the middle of the one that is in it
    float slide[3] = {};                 // what it is cocked with
    float front[3] = {}, frontHalf[3] = {};      // what the other hand holds, and half its size
    float muzzle[3] = {};
    float sights = 0.0f;                 // how high the line of the sights is
    bool hasMagazine = false, hasSlide = false;  // the model has them as parts of their own
    float fits = 1.0f;                   // how sure the grip is, for one that was found: 0 to 1
};

enum Team { kT = 0, kCt = 1 };

// The things there are to draw, by one number each.
enum Thing {
    kNothing = 0,
    kBeltT, kBeltCt,                 // with every empty holster on it
    kRigT, kRigCt,                   // the strap across the chest, with a cup for each grenade
    kPouchT, kPouchCt,               // for a long magazine
    kSmallPouchT, kSmallPouchCt,     // for a pistol's
    kBoxPouchT, kBoxPouchCt,         // for a machine gun's box
    kShellCardT, kShellCardCt,       // loops for shells
    kBombStrapsT, kBombStrapsCt,
    kSlingT, kSlingCt,
    kPin, kLighter, kFlame, kLoader, kShell, kPistolRound, kRifleRound, kBox, kGlowBall,
    kBodyRigT, kBodyRigCt,           // the strap across the chest again, cut to lie on a body
    kFigureT, kFigureCt,             // a body to wear them, bent by its bones: see BuildFigure
    kRadio,                          // the walkie-talkie, its front to -z and its antenna up
    kRadioLight,                     // what is coloured on it, white to be tinted: lamp, display, button, band
    kRadioClipT, kRadioClipCt,       // what it hangs in
    kWatch,                          // the map's case: its face to y, the hand to x, nought where it lies on the arm
    kWatchStrapT, kWatchStrapCt,     // round an arm that is kArm thick each way, for its size to fit to the one there is
    // For practice.
    kTargetStand, kTargetPlate,      // a steel plate that swings, hung at nought, and what it hangs on
    kTargetMan,                      // a board with rings on it, as high as a player, standing on nought
    kTargetStart,                    // the blue plate that starts a round
    kTargetLamp,                     // over each of them, white to be tinted
    kTargetHole,                     // what a shot leaves, lying on z with its face to the back
    kRangeRoom,                      // the room of MirvVrRange.h, nought on its floor
    kRangeScore,                     // the picture on its wall, 1 wide and 1 high, facing back
    kRangeDoor,                      // the door behind the player, nought at its hinge on the floor
    kBirdBody, kBirdHead,            // who lives behind it: standing on nought and looking to -z; the head from the foot of its neck
    kBirdFan, kBirdLeg,              // its tail from where that grows, spread; a leg from the hip down
    kWeapon = 100,                   // and CS2's item number
    kMagazine = 1000,                // the same
    kBlock = 1999,                   // from -1 to 1 each way
    kThingCount = 2000
};

// False for a number that nothing has.
bool Build(int thing, Mesh & out, GunPlaces * places = nullptr);

// Finds the same places on somebody else's model of the same gun, which lies the same way: by
// where it looks from the side as our own does round its grip. False if nothing does.
// `part` says which part each triangle of it is; where that is not known of the magazine, it is
// looked for as well.
bool FitPlaces(int item, const Mesh & own, const GunPlaces & ownPlaces, const Mesh & other, std::vector<uint8_t> & part, GunPlaces & out);

// A body of our own and the bones that move each of its points, standing the way `build` says.
typedef MirvVrFigure::Skin Skin;
bool BuildFigure(int thing, Mesh & out, std::vector<Skin> & skin, MirvVrFigure::Build & build);

// How long the real thing is about, which tells whether a model read from the game is sound.
float WeaponLength(int item);
float MagazineLength(int item);
// Half the size of a magazine where a hand holds it, and how far a curved one's middle is behind
// that of its ends. The sizes are those of the real ones, so they serve for CS2's models as well.
bool MagazineShape(int item, float half[3], float & bow);

// Where on the body it is, in metres from the middle of the belt: the way the belts are made,
// for what is hung on them. `degrees` go to the right from straight ahead.
struct Frame { float at[3], right[3], up[3], back[3]; };
Frame OnRing(float degrees, float radius, float y);
Frame OnStrap(bool body);                    // the middle of the walkie-talkie, on the strap over the left shoulder
const float kRing = 0.188f;                  // the belt's own radius
const float kBehind = 0.06f;                 // its middle is this far behind the eyes
const float kArm = 0.034f;                   // half of a forearm where the watch is worn
const float kWatchFace = 0.0145f;            // how far its face is from the arm
const float kChest = 0.279f;                 // the middle of the chest strap is this far over it

// What somebody has on them. The slots are AfxVrBody's, in its order: the long gun, the pistol,
// the knife, the Zeus, the bomb, then the five grenades.
const int kSlots = 10;
enum Feed { kNoFeed = 0, kShortMagazines, kLongMagazines, kShells, kBoxes, kLoaders };
// How far a body goes to its sides, ahead and behind where the belt is, from the belt's middle,
// and ahead at the chest strap. And its left forearm where the watch is worn, from the line
// between elbow and wrist: to the back of the hand, to the palm and to either side.
struct Girth { float half = 0.180f, ahead = 0.150f, behind = 0.140f, chest = 0.146f, armOut = kArm, armIn = kArm, armSide = kArm; };
const float kWatchUp = 0.058f;               // that far from the wrist
Girth GirthOf(const Mesh & figure, const std::vector<Skin> & skin, const MirvVrFigure::Build & build);
struct Worn {
    int team = kCt;
    float height = 1.0f;             // of the chest strap over the belt, for somebody tall or short
    int item[kSlots] = {};           // CS2's number, 0 for nothing
    int feed = kNoFeed;              // of the gun in hand
    int gun = 0;                     // which that is
    int places = 0, left = 0;        // how many magazines it takes with it, and how many are there
    bool lighter = false;
    bool radioClip = false, radio = false;     // the place for the walkie-talkie, and it in it
    bool body = false;               // somebody is in it, and this is how far round they go
    Girth girth;
};
// One thing on them, from the middle of the belt: at, and turned by x, y, z, w.
struct Placed {
    int thing;
    int slot;                        // which slot it is in; kAtPouch for ammunition, kAtRadio, -1 for the belt itself
    float at[3], turn[4], size[3];
};
const int kAtPouch = 100, kAtRadio = 101;
const int kMostPlaced = 64;
// `half` gives half the size of a thing in metres, if it is known. How many there are.
int Dress(const Worn & worn, bool (*half)(int thing, float out[3]), Placed * out);

} // namespace MirvVrGear
