#pragma once

// The things in the player's hands and on their belt that CS2 does not draw: plain shapes
// of our own, boxes and cylinders, drawn over the finished picture of each eye. Nothing of
// Valve's is in them.
//
// They are drawn without the game's depth, so they are always in front of the world. That is
// right for what is within reach and is why nothing else is drawn this way.

#include <d3d11.h>

namespace MirvVrProps {

enum Shape { kBox = 0, kCylinder = 1 };      // a cylinder lies along its own z

struct Part {
    int shape;
    float at[3];         // metres, in the room
    float turn[4];       // x, y, z, w
    float half[3];       // half its size along its own axes
    float colour[4];     // as seen, and how solid
};

const int kMostParts = 128;

struct Scene {
    int count = 0;
    Part parts[kMostParts];
};

// One eye: where it is, which way it looks, and the tangents of its picture's edges.
struct Eye {
    float at[3];
    float turn[4];
    float left, right, up, down;
};

// On the render thread, over what is already in `target`. Leaves the game's own drawing state
// exactly as it was. False if it could not; it says why once and does not try again.
bool Draw(ID3D11DeviceContext * context, ID3D11Texture2D * target, DXGI_FORMAT format, const Eye & eye, const Scene & scene);

void Release();

// The 4x4 that takes a shape's own unit coordinates to the screen, row by row.
void ToScreen(const Eye & eye, const Part & part, float out[16]);

} // namespace MirvVrProps
