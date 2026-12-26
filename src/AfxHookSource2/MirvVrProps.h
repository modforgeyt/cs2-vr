#pragma once

// The things in the player's hands and on their belt that CS2 does not draw, drawn over the
// finished picture of each eye: the belts and pouches made in MirvVrGear, and on them CS2's
// own weapon models where MirvVrModels can read them out of the installed game, or ours.
//
// The game's depth is not known here, so they are always in front of the world. That is right
// for what is within reach and is why nothing else is drawn this way.

#include <d3d11.h>
#include <string>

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
};

const int kMostItems = 160;

struct Scene {
    int count = 0;
    Item items[kMostItems];
    unsigned stamp = 0;  // another one for every frame, so that shadows are drawn once for both eyes
    float middle[3];     // of the belt
    float yaw = 0;       // of the body, in degrees
    int detail = 2;      // 0 plain, 1 smooth edges and shadows, 2 finer still
};

// One eye: where it is, which way it looks, and the tangents of its picture's edges.
struct Eye {
    float at[3];
    float turn[4];
    float left, right, up, down;
};

// Where the installed game keeps its models: the folder with pak01_dir.vpk in it, in UTF-8.
// Empty for our own models only.
void UseGame(const std::string & folder);

// Has Windows compile the shaders on a thread of its own. That takes a third of a second, which
// the first frame with a belt would otherwise stand still for.
void Prepare();

// On the render thread, over what is already in `target`. Leaves the game's own drawing state
// exactly as it was. False if it could not; it says why once and does not try again.
bool Draw(ID3D11DeviceContext * context, ID3D11Texture2D * target, DXGI_FORMAT format, const Eye & eye, const Scene & scene);

// Half the size of a thing, once it has been made; from any thread. False until then.
bool HalfSize(int thing, float out[3]);
// Whether what is drawn for it is the game's own model.
bool FromGame(int thing);
// Nothing is waiting to be made any more. For the tests and the pictures.
bool Settled();

void Release();

} // namespace MirvVrProps
