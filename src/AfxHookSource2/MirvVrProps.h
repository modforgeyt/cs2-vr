#pragma once

// The things in the player's hands and on their belt that CS2 does not draw, drawn over the
// finished picture of each eye: the belts and pouches made in MirvVrGear, and on them CS2's
// own weapon models where MirvVrModels can read them out of the installed game, or ours.
//
// And the player's own body, bent by MirvVrFigure: CS2's own character where it can be read, or
// ours.
//
// What the game drew nearer hides them, once its depth has proved to mean what it is taken to
// mean: the floor has to be where the game says the player stands. Until then, and where it
// never does, they are in front of everything.

#include "MirvVrFigure.h"
#include "MirvVrGear.h"
#include "MirvVrBarrel.h"

#include <d3d11.h>
#include <string>
#include <vector>

namespace MirvVrProps {

// Besides MirvVrGear's things: a plain block, for the bars of a number.
const int kBlock = 1999;

struct Item {
    int thing;           // MirvVrGear::Thing
    float at[3];         // metres, in the room
    float turn[4];       // x, y, z, w
    float size[3];       // 1 for as it is
    float tint[3];       // 1 for as it is
    float solid;         // how solid, 0 to 1
    float lit;           // a hand is at it, 0 to 1
    float self;          // glows by itself
    bool worn;           // on the body, which keeps light from it
    // Of a weapon in the hand: whether its magazine is out, and how far back its slide is.
    bool noMagazine = false;
    float slide = 0.0f;
};

const int kMostItems = 288;

// Whose body it is and how it stands. The pose is made for one build of the figure, whose
// number goes with it: see Figure.
struct Body {
    int thing = 0;       // MirvVrGear::kFigureT or kFigureCt, or 0 for none
    unsigned build = 0;
    MirvVrFigure::Pose pose;
};

struct Scene {
    int count = 0;
    Item items[kMostItems];
    unsigned stamp = 0;  // another one for every frame, so that shadows are drawn once for both eyes
    float middle[3];     // of the belt
    float yaw = 0;       // of the body, in degrees
    int detail = 2;      // 0 plain, 1 smooth edges and shadows, 2 finer still
    Body body;
    bool behind = true;  // may be hidden by what the game drew nearer
    bool floorKnown = false;
    float floor = 0;     // how high the game's floor is under the player, in the room
    // The barrel's line, to be followed through what the game drew: see LineSeen.
    bool line = false;
    float lineAt[3] = {}, lineWay[3] = {};
    // In the practice range's own room, which has its own light, from over the player's shoulder.
    bool indoors = false;
    float lightYaw = 0;  // the way its lanes run, in degrees
};

// How far away the game drew everything in one eye, as it keeps it on the card.
struct Depth {
    ID3D11Texture2D * texture = nullptr;
    float at[4] = {};    // the part of it with the picture: left, top, width, height
    float from = 0, to = 1;       // the numbers for the nearest and for the furthest
    float nearest = 0, furthest = 0;      // in metres
    float handNearest = 0, handFurthest = 0;      // of what the game draws nearer than all that: the gun
};

// One eye: where it is, which way it looks, and the tangents of its picture's edges.
struct Eye {
    float at[3];
    float turn[4];
    float left, right, up, down;
    int which = 0;       // 0 left, 1 right
};

// Where the installed game keeps its models: the folder with pak01_dir.vpk in it, in UTF-8.
// Empty for our own models only.
void UseGame(const std::string & folder);

// Which of the installed game's characters a team's body is: "characters/models/.../x.vmdl".
// Empty for our own.
void UseCharacter(int thing, const std::string & model);

// Where the joints of a figure are and how far round it is, once it is ready to be drawn; from
// any thread. A Pose for it is drawn only while `which` is still the one that is on the card.
struct Figure {
    MirvVrFigure::Build build;
    MirvVrGear::Girth girth;
    unsigned which = 0;
    bool game = false;                       // it is CS2's own
};
bool FigureBuild(int thing, Figure & out);

// What came of checking the game's depth against the floor: 0 not known yet, 1 right, -1 wrong.
int DepthProved();

// What each eye sees of the scene's line, by what the game drew at those places a frame or a few
// ago; from any thread. The number changes with every answer, and stays 0 while there is none.
unsigned LineSeen(AfxVrBarrel::Found out[2]);

// Has Windows compile the shaders on a thread of its own. That takes a third of a second, which
// the first frame with a belt would otherwise stand still for.
void Prepare();

// On the render thread, over what is already in `target`. Leaves the game's own drawing state
// exactly as it was. False if it could not; it says why once and does not try again.
bool Draw(ID3D11DeviceContext * context, ID3D11Texture2D * target, DXGI_FORMAT format, const Eye & eye, const Scene & scene, const Depth * depth = nullptr);

// What the player sees, for the people in front of the monitor. The first keeps a finished eye's
// picture, the second fills a part of the window with the middle of it. On the render thread.
bool KeepForMonitor(ID3D11DeviceContext * context, ID3D11Texture2D * eye);
bool DrawOnMonitor(ID3D11DeviceContext * context, ID3D11Texture2D * window, const RECT & part);

// Half the size of a thing, once it has been made; from any thread. False until then.
bool HalfSize(int thing, float out[3]);
// Whether what is drawn for it is the game's own model.
bool FromGame(int thing);
// Where the hands go on a weapon, on the model that is drawn for it; from any thread. False
// until it has been made, which this asks for.
bool PlacesOf(int item, MirvVrGear::GunPlaces & out);
// Which file the weapon in the player's hand is, and which of its bodies are drawn, as CS2 has
// it: a knife is the one that they own, and an older skin goes with an older body. From the
// engine thread; empty and 0 for the usual one.
void UseWeapon(int item, const std::string & model, uint64_t shown);
// The skin on it, by way of the picture that CS2 itself has just painted it with. On the render
// thread, while CS2 draws that weapon (which the player does not see, as the mod draws it):
// looks at what is set up to be drawn with and keeps the picture of its colours. Only ever what
// CS2 put on the player's own weapon; there is no choosing here.
void SeeSkin(ID3D11DeviceContext * context, int item);
bool HasSkin(int item);              // on the render thread as well

// The picture on MirvVrGear::kRangeScore, four bytes a point with the top row first; from any thread.
void ShowScore(const std::vector<uint8_t> & rgba, int width, int height);

// Nothing is waiting to be made any more. For the tests and the pictures.
bool Settled();

void Release();

} // namespace MirvVrProps
