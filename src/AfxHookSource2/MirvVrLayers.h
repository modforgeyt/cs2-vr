#pragma once

// The order of the layers in a frame, on Linux.
//
// There CS2 runs in Proton, and Proton 11.0 copies the list of layers before it hands it to
// the headset. It takes the size of every layer from the kind of the FIRST one. The world is
// the smallest kind there is, so behind it every quad is written past the end of its own
// room, and SteamVR refuses the frame (https://github.com/ValveSoftware/Proton/issues/10280).
// A quad in front makes every copy big enough. It is half a millimetre wide and is painted
// under the world, so nobody sees it.
//
// Needs openxr.h before it. Nothing here touches the game or the headset.

namespace AfxVrLayers {

const float kTinyMetres = 0.0005f;

// `layers` has room for `room` pointers and holds `count`. `tiny` must live until the frame
// has been ended. Returns how many layers there are now.
inline int QuadBeforeWorld(const XrCompositionLayerBaseHeader ** layers, int count, int room, XrCompositionLayerQuad & tiny) {
    if (count < 2 || count >= room || XR_TYPE_COMPOSITION_LAYER_PROJECTION != layers[0]->type) return count;
    int quad = 1;
    while (quad < count && XR_TYPE_COMPOSITION_LAYER_QUAD != layers[quad]->type) quad++;
    if (quad == count) return count;
    tiny = *(const XrCompositionLayerQuad *)layers[quad];
    tiny.size.width = tiny.size.height = kTinyMetres;
    for (int i = count; i > 0; i--) layers[i] = layers[i - 1];
    layers[0] = (const XrCompositionLayerBaseHeader *)&tiny;
    return count + 1;
}

// How many of the display's panels fit when a headset takes `most` layers and there are `all` with
// `panels` of them. The world, the menu and the pointer stay; 0 is a headset that did not say.
inline int PanelsThatFit(int panels, int all, int most) {
    if (most <= 0 || all <= most) return panels;
    const int left = panels - (all - most);
    return left > 0 ? left : 0;
}

} // namespace AfxVrLayers
