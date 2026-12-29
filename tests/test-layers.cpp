// Tests for MirvVrLayers.h: on Linux a quad goes in front of the world, and nothing is lost.
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <vector>
#include "check.h"

// The few types of openxr.h that the header needs, laid out as OpenXR 1.0 lays them out.
typedef int XrStructureType;
const XrStructureType XR_TYPE_COMPOSITION_LAYER_PROJECTION = 35, XR_TYPE_COMPOSITION_LAYER_QUAD = 36;
struct XrCompositionLayerBaseHeader { XrStructureType type; const void * next; uint64_t layerFlags; uint64_t space; };
struct XrCompositionLayerProjection { XrStructureType type; const void * next; uint64_t layerFlags; uint64_t space; uint32_t viewCount; const void * views; };
struct XrCompositionLayerQuad {
    XrStructureType type; const void * next; uint64_t layerFlags; uint64_t space; int eyeVisibility;
    struct { uint64_t swapchain; int rect[4]; uint32_t arrayIndex; } subImage;
    float pose[7];
    struct { float width, height; } size;
};
#include "../src/AfxHookSource2/MirvVrLayers.h"

typedef std::vector<const XrCompositionLayerBaseHeader *> List;

struct Frame {
    XrCompositionLayerProjection world;
    XrCompositionLayerQuad quads[8], tiny;
    const XrCompositionLayerBaseHeader * layers[10];
    int count;
    Frame(bool withWorld, int n) : count(0) {
        memset(&world, 0, sizeof(world)); memset(quads, 0, sizeof(quads)); memset(&tiny, 0, sizeof(tiny)); memset(layers, 0, sizeof(layers));
        world.type = XR_TYPE_COMPOSITION_LAYER_PROJECTION;
        if (withWorld) layers[count++] = (const XrCompositionLayerBaseHeader *)&world;
        for (int i = 0; i < n; i++) {
            quads[i].type = XR_TYPE_COMPOSITION_LAYER_QUAD;
            quads[i].space = 7; quads[i].subImage.swapchain = 100u + (unsigned)i; quads[i].pose[3] = 1.0f;
            quads[i].size.width = 0.5f; quads[i].size.height = 0.25f;
            layers[count++] = (const XrCompositionLayerBaseHeader *)&quads[i];
        }
    }
    List Now() const { return List(layers, layers + count); }
};

// What Proton 11.0 does: every copy gets the room of the first layer's kind.
static bool ProtonHasRoom(const List & layers) {
    const auto size = [](const XrCompositionLayerBaseHeader * l) { return XR_TYPE_COMPOSITION_LAYER_QUAD == l->type ? sizeof(XrCompositionLayerQuad) : sizeof(XrCompositionLayerProjection); };
    for (size_t i = 0; i < layers.size(); i++) if (size(layers[i]) > size(layers[0])) return false;
    return true;
}

static void RunTests() {
    check::Case("a quad goes in front of the world and the rest keeps its order");
    for (int n = 1; n <= 8; n++) {
        Frame f(true, n);
        const List before = f.Now();
        CHECK(!ProtonHasRoom(before));
        f.count = AfxVrLayers::QuadBeforeWorld(f.layers, f.count, 10, f.tiny);
        const List after = f.Now();
        CHECK(after.size() == before.size() + 1);
        CHECK(ProtonHasRoom(after));
        CHECK(after[0] == (const XrCompositionLayerBaseHeader *)&f.tiny);
        CHECK(List(after.begin() + 1, after.end()) == before);
        CHECK(f.tiny.subImage.swapchain == 100 && f.tiny.pose[3] == 1.0f && f.tiny.space == 7);
        CHECK(f.tiny.size.width > 0 && f.tiny.size.width <= 0.001f && f.tiny.size.height == f.tiny.size.width);
        CHECK(f.quads[0].size.width == 0.5f);
    }

    check::Case("lists that need nothing are left alone");
    {
        Frame alone(true, 0), menu(false, 3), none(false, 0);
        Frame * all[3] = { &alone, &menu, &none };
        for (int i = 0; i < 3; i++) {
            const List before = all[i]->Now();
            CHECK(ProtonHasRoom(before));
            all[i]->count = AfxVrLayers::QuadBeforeWorld(all[i]->layers, all[i]->count, 10, all[i]->tiny);
            CHECK(all[i]->Now() == before);
        }
    }

    check::Case("a full list is not written past its end");
    {
        Frame f(true, 4);
        const List before = f.Now();
        CHECK(5 == AfxVrLayers::QuadBeforeWorld(f.layers, 5, 5, f.tiny));
        CHECK(f.Now() == before && !f.layers[5]);
    }

    check::Case("no more layers than the headset takes: the display gives way, one panel after the other");
    CHECK(6 == AfxVrLayers::PanelsThatFit(6, 12, 0) && 6 == AfxVrLayers::PanelsThatFit(6, 12, 16) && 6 == AfxVrLayers::PanelsThatFit(6, 16, 16));
    CHECK(5 == AfxVrLayers::PanelsThatFit(6, 17, 16) && 0 == AfxVrLayers::PanelsThatFit(6, 30, 16) && 0 == AfxVrLayers::PanelsThatFit(0, 20, 16));
}
CHECK_MAIN()
