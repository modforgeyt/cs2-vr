#include "stdafx.h"

#include "MirvVrProps.h"
#include "MirvVrPropsShaders.h"
#include "MirvVrGear.h"
#include "MirvVrModels.h"

#include "../shared/AfxConsole.h"

#include <d3d11_1.h>
#include <math.h>
#include <string.h>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

// Windows has macros of these names.
#undef min
#undef max

// Set while we draw, so that HLAE does not take our calls for the game's.
extern bool g_bInOwnDraw;

namespace MirvVrProps {
namespace {

const float kNear = 0.02f, kFar = 40.0f;
const int kAroundSize = 32, kAroundLevels = 6;
const int kGamePicture = 1024;               // the finest of the game's pictures that is read

typedef MirvVrGear::Vertex Vertex;

template<class T> void Drop(T *& p) { if (p) { p->Release(); p = nullptr; } }

// ---------------------------------------------------------------------------------
// Making things, on a thread of its own so that no frame waits for it
// ---------------------------------------------------------------------------------

struct Made {
    int thing = 0;
    bool game = false;
    MirvVrGear::Mesh mesh;
    float half[3];
    struct Piece { uint32_t start, count; int look, part; };       // look: -1 for our own stuffs; part: MirvVrGear::Part
    MirvVrGear::GunPlaces places;
    std::vector<Piece> pieces;
    struct Look { MirvVrModels::Picture pictures[4]; bool packed = false; std::string name; };      // colour, normal, rough and metal, open; packed: how rough it is stands in the normal
    std::vector<Look> looks;
    int paint = -1;                                          // which of them a skin takes the place of
    std::vector<MirvVrFigure::Skin> skin;                    // of a body
    MirvVrFigure::Build build;
    MirvVrGear::Girth girth;
};

bool IsFigure(int thing) { return MirvVrGear::kFigureT == thing || MirvVrGear::kFigureCt == thing; }

struct Paints { std::vector<uint8_t> colour[MirvVrGear::kStuffCount], surface[MirvVrGear::kStuffCount]; };

struct Shop {
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<int> wanted;
    std::set<int> asked;
    std::deque<std::shared_ptr<Made>> done;
    std::shared_ptr<Paints> paints;
    struct Known { float half[3]; bool game; MirvVrGear::GunPlaces places; };
    std::map<int, Known> known;
    struct Exact { std::string model; uint64_t shown = 0; };
    std::map<int, Exact> exact;                              // of the weapons that were in the hand
    std::string folder, character[2];                        // T, CT
    // What is on the card, for whoever works out how it stands.
    Figure ready[2];
    unsigned builds = 0;
    bool folderChanged = false, started = false, busy = false, paintsAsked = false;
};
// Never destroyed: its thread may outlive everything else when the game closes.
Shop & TheShop() { static Shop * shop = new Shop(); return *shop; }

void HalfOf(Made & m) {
    float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    for (size_t i = 0; i < m.mesh.vertices.size(); i++) for (int k = 0; k < 3; k++) { lo[k] = std::min(lo[k], m.mesh.vertices[i].at[k]); hi[k] = std::max(hi[k], m.mesh.vertices[i].at[k]); }
    for (int k = 0; k < 3; k++) m.half[k] = std::max(fabsf(lo[k]), fabsf(hi[k]));
}

std::shared_ptr<Made> MakeOwn(int thing) {
    std::shared_ptr<Made> m = std::make_shared<Made>();
    m->thing = thing;
    if (IsFigure(thing) ? !MirvVrGear::BuildFigure(thing, m->mesh, m->skin, m->build) : !MirvVrGear::Build(thing, m->mesh, &m->places)) return nullptr;
    uint32_t at = 0;
    for (int k = 0; k < MirvVrGear::kParts; k++) if (const uint32_t n = m->mesh.parts[k]) { const Made::Piece piece = { at, n, -1, k }; m->pieces.push_back(piece); at += n; }
    if (m->pieces.empty()) { const Made::Piece all = { 0, (uint32_t)m->mesh.indices.size(), -1, 0 }; m->pieces.push_back(all); }
    HalfOf(*m);
    return m;
}

struct GameFiles {
    MirvVrModels::Package package;
    bool open = false;
    std::map<int, std::vector<float>> forward;           // of each gun, for its magazine
    int failed = 0;
};

bool ReadGame(GameFiles & files, int thing, const Shop::Exact & exact, MirvVrModels::Model & model, std::string & why) {
    using namespace MirvVrModels;
    const bool magazine = thing >= MirvVrGear::kMagazine;
    const int item = thing - (magazine ? MirvVrGear::kMagazine : MirvVrGear::kWeapon);
    const char * name = magazine ? MagazineModel(item) : WeaponModel(item);
    if (!name) { why = ""; return false; }
    const MirvVrModels::ReadFile read = [&files](const std::string & n, Bytes & out, size_t most) { return files.package.Read(n, out, most); };
    const std::string path = !magazine && !exact.model.empty() ? exact.model : std::string("weapons/models/") + name + ".vmdl";
    // With its bones, which say which part of it moves. It is drawn without them as well.
    if ((magazine || !ReadModel(read, path, 0, model, why, true, exact.shown)) && !ReadModel(read, path, 0, model, why, false, magazine ? 0 : exact.shown)) return false;
    const std::vector<float> * like = nullptr;
    if (magazine) {
        if (files.forward.end() == files.forward.find(item)) {
            Model gun;
            std::string ignored;
            float f[3] = { 1, 0, 0 };
            if (ReadModel(read, std::string("weapons/models/") + WeaponModel(item) + ".vmdl", 0, gun, ignored)) Straighten(gun, MirvVrGear::WeaponLength(item), kAlong, nullptr, f);
            files.forward[item] = std::vector<float>(f, f + 3);
        }
        like = &files.forward[item];
    }
    const Stance standing = magazine || item < 43 || item > 49 ? kAlong : 49 == item ? kFlat : kStanding;
    float f[3];
    if (!Straighten(model, magazine ? MirvVrGear::MagazineLength(item) : MirvVrGear::WeaponLength(item), standing, like ? like->data() : nullptr, f)) { why = "it came out the wrong size"; return false; }
    if (!magazine) files.forward[item] = std::vector<float>(f, f + 3);
    return true;
}

// Which part each triangle of a weapon belongs to, by the names of the bones that carry it.
void PartsByBone(const MirvVrModels::Model & model, std::vector<uint8_t> & part) {
    using namespace MirvVrGear;
    part.assign(model.indices.size() / 3, kPartBody);
    if (model.weights.size() != model.vertices.size() || model.bones.empty()) return;
    std::vector<uint8_t> of(model.bones.size(), kPartBody);
    for (size_t i = 0; i < of.size(); i++) {
        std::string name = model.bones[i].name;
        for (size_t k = 0; k < name.size(); k++) if (name[k] >= 'A' && name[k] <= 'Z') name[k] += 32;
        const auto has = [&name](const char * w) { return std::string::npos != name.find(w); };
        if (has("release") || has("catch") || has("button")) continue;
        if (has("mag") || has("clip")) of[i] = kPartMagazine;
        else if (has("slide") || has("bolt") || has("charg") || has("pump") || has("cock")) of[i] = kPartSlide;
        // What hangs from one of those goes with it.
        else if (model.bones[i].parent >= 0) of[i] = of[(size_t)model.bones[i].parent];
    }
    size_t count[kParts] = {};
    for (size_t i = 0; i < part.size(); i++) {
        const MirvVrModels::Weight & w = model.weights[model.indices[3 * i]];
        int most = 0;
        for (int k = 1; k < 4; k++) if (w.share[k] > w.share[most]) most = k;
        const size_t bone = (size_t)w.bone[most];
        part[i] = bone < of.size() ? of[bone] : (uint8_t)kPartBody;
        count[part[i]]++;
    }
    // Most of a gun is neither.
    for (int k = 1; k < kParts; k++) if (count[k] > part.size() * 7 / 10) for (size_t i = 0; i < part.size(); i++) if (part[i] == k) part[i] = kPartBody;
}

std::shared_ptr<Made> MakeFromGame(GameFiles & files, int thing, const std::string & character, const Shop::Exact & exact, std::string & why) {
    using namespace MirvVrModels;
    Model model;
    std::shared_ptr<Made> m = std::make_shared<Made>();
    if (IsFigure(thing)) {
        const MirvVrModels::ReadFile read = [&files](const std::string & n, Bytes & out, size_t most) { return files.package.Read(n, out, most); };
        if (!ReadModel(read, character, 0, model, why, true) || !Embody(model, m->build, m->skin, why)) return nullptr;
    } else if (!ReadGame(files, thing, exact, model, why)) return nullptr;
    m->thing = thing;
    m->game = true;
    m->mesh.vertices.resize(model.vertices.size());
    for (size_t i = 0; i < model.vertices.size(); i++) {
        const MirvVrModels::Vertex & v = model.vertices[i];
        Vertex & o = m->mesh.vertices[i];
        memcpy(o.at, v.at, sizeof(o.at));
        memcpy(o.out, v.out, sizeof(o.out));
        memcpy(o.along, v.along, sizeof(o.along));
        memcpy(o.uv, v.uv, sizeof(o.uv));
        o.tint = 0xffffffffu;
        o.kind = 0;
    }
    const bool weapon = thing >= MirvVrGear::kWeapon && thing < MirvVrGear::kMagazine;
    std::vector<uint8_t> part;
    if (weapon) PartsByBone(model, part);
    m->mesh.indices.swap(model.indices);
    if (weapon) {
        const int item = thing - MirvVrGear::kWeapon;
        MirvVrGear::Mesh own;
        MirvVrGear::GunPlaces places;
        const bool by = part.end() != std::find(part.begin(), part.end(), (uint8_t)MirvVrGear::kPartMagazine);
        if (!MirvVrGear::Build(thing, own, &places) || !MirvVrGear::FitPlaces(item, own, places, m->mesh, part, m->places)) { why = "no hand fits on it, so the mod's own is held"; return nullptr; }
        advancedfx::Message("AFXVR: weapon %i is CS2's own model: grip found %.0f%%, %.1f cm behind its middle and %.1f under it, magazine %s, slide %s.\n", item, 100.0f * m->places.fits,
            100.0f * m->places.grip[2], -100.0f * m->places.grip[1], !m->places.hasMagazine ? "not found" : by ? "by its bone" : "by its shape", m->places.hasSlide ? "by its bone" : "not found");
    }
    const auto picture = [&files](const std::string & name, Picture & out) {
        if (name.empty()) return false;
        Bytes start, file;
        if (!files.package.Read(name + "_c", start, 65536)) return false;
        const size_t needs = PictureNeeds(start, kGamePicture);
        return needs && files.package.Read(name + "_c", file, needs) && ReadPicture(file, kGamePicture, out);
    };
    std::vector<int> looks(model.materials.size(), -2);
    for (size_t i = 0; i < model.pieces.size(); i++) {
        const int which = model.pieces[i].material;
        if (-2 == looks[(size_t)which]) {
            looks[(size_t)which] = -1;
            const Material & material = model.materials[(size_t)which];
            Made::Look look;
            // Lenses, flames and liquids are drawn in ways of their own and are left out.
            const bool plain = std::string::npos == material.name.find("lens") && std::string::npos == material.name.find("flame") && std::string::npos == material.name.find("liquid")
                && std::string::npos == material.name.find("glass") && std::string::npos == material.name.find("eye");
            if (plain && picture(material.colour, look.pictures[0])) {
                picture(material.normal, look.pictures[1]);
                picture(material.rough, look.pictures[2]);
                picture(material.occlusion, look.pictures[3]);
                look.packed = !look.pictures[1].mips.empty() && std::string::npos == material.shader.find("weapon") && IsFigure(thing);
                look.name = material.colour;
                looks[(size_t)which] = (int)m->looks.size();
                m->looks.push_back(std::move(look));
            }
        }
        if (looks[(size_t)which] < 0) continue;
        const Made::Piece piece = { model.pieces[i].start, model.pieces[i].count, looks[(size_t)which], 0 };
        if (!weapon) m->pieces.push_back(piece);
        else {
            // Its triangles in the order of the parts they belong to.
            std::vector<uint32_t> sorted;
            uint32_t at = piece.start;
            for (int k = 0; k < MirvVrGear::kParts; k++) {
                const size_t had = sorted.size();
                for (uint32_t t = piece.start; t + 2 < piece.start + piece.count; t += 3) if (part[t / 3] == k) sorted.insert(sorted.end(), m->mesh.indices.begin() + t, m->mesh.indices.begin() + t + 3);
                const uint32_t n = (uint32_t)(sorted.size() - had);
                if (n) { const Made::Piece some = { at, n, piece.look, k }; m->pieces.push_back(some); }
                at += n;
            }
            std::copy(sorted.begin(), sorted.end(), m->mesh.indices.begin() + piece.start);
        }
        if (m->looks[(size_t)piece.look].packed) for (uint32_t k = piece.start; k < piece.start + piece.count; k++) m->mesh.vertices[m->mesh.indices[k]].kind = 1;
    }
    if (m->pieces.empty()) { why = "its pictures could not be read"; return nullptr; }
    // CS2 paints a skin on the body of a weapon, which is most of it.
    std::vector<uint32_t> much(m->looks.size(), 0);
    for (const Made::Piece & p : m->pieces) if (p.look >= 0) much[(size_t)p.look] += p.count;
    if (!much.empty()) m->paint = (int)(std::max_element(much.begin(), much.end()) - much.begin());
    HalfOf(*m);
    return m;
}

void Work() {
    Shop & shop = TheShop();
    GameFiles files;
    for (;;) {
        int thing = 0;
        bool paint = false, open = false;
        std::string folder, character;
        Shop::Exact exact;
        {
            std::unique_lock<std::mutex> lock(shop.mutex);
            shop.busy = false;
            shop.wake.wait(lock, [&shop] { return shop.folderChanged || shop.paintsAsked || !shop.wanted.empty(); });
            shop.busy = true;
            if (shop.folderChanged) { shop.folderChanged = false; open = true; folder = shop.folder; }
            else if (shop.paintsAsked) { shop.paintsAsked = false; paint = true; }
            else { thing = shop.wanted.front(); shop.wanted.pop_front(); if (IsFigure(thing)) character = shop.character[MirvVrGear::kFigureCt == thing]; else if (thing >= MirvVrGear::kWeapon && thing < MirvVrGear::kMagazine) { const auto e = shop.exact.find(thing - MirvVrGear::kWeapon); if (e != shop.exact.end()) exact = e->second; } }
        }
        try {
            if (open) {
                files = GameFiles();
                if (!folder.empty()) {
                    files.open = files.package.Open(folder + "/pak01_dir.vpk", { "weapons/models/", "characters/", "agents/" }) && files.package.Count() > 0;
                    if (files.open) advancedfx::Message("AFXVR: the belt and the body use CS2's own models, read from the installed game (%i files).\n", (int)files.package.Count());
                    else advancedfx::Message("AFXVR: CS2's models could not be opened, so the belt and the body are the mod's own.\n");
                }
                continue;
            }
            if (paint) {
                std::shared_ptr<Paints> p = std::make_shared<Paints>();
                for (int i = 0; i < MirvVrGear::kStuffCount; i++) MirvVrGear::PaintStuff(i, p->colour[i], p->surface[i]);
                std::lock_guard<std::mutex> lock(shop.mutex);
                shop.paints = p;
                continue;
            }
            const auto finish = [&shop](const std::shared_ptr<Made> & m) {
                if (!m->skin.empty()) m->girth = MirvVrGear::GirthOf(m->mesh, m->skin, m->build);
                std::lock_guard<std::mutex> lock(shop.mutex);
                shop.done.push_back(m);
                Shop::Known k;
                memcpy(k.half, m->half, sizeof(k.half));
                k.game = m->game;
                k.places = m->places;
                shop.known[m->thing] = k;
            };
            // Ours first, which takes no time, and the game's in its place when that is read.
            // Not over the game's own, when that is only made again for another of its bodies.
            bool had;
            { std::lock_guard<std::mutex> lock(shop.mutex); const auto k = shop.known.find(thing); had = shop.known.end() != k && k->second.game && !IsFigure(thing); }
            if (!had) if (const std::shared_ptr<Made> own = MakeOwn(thing)) finish(own);
            if (files.open && files.failed < 12 && (IsFigure(thing) ? !character.empty() : thing >= MirvVrGear::kWeapon)) {
                std::string why;
                const std::shared_ptr<Made> game = MakeFromGame(files, thing, character, exact, why);
                if (game) finish(game);
                if (IsFigure(thing)) {
                    if (game) advancedfx::Message("AFXVR: your body is CS2's own: %s, %i points.\n", character.c_str(), (int)game->mesh.vertices.size());
                    else advancedfx::Message("AFXVR: your body is the mod's own, for CS2's %s cannot be used: %s.\n", character.c_str(), why.c_str());
                } else if (!game && !why.empty()) {
                    files.failed++;
                    advancedfx::Message("AFXVR: CS2's model for %s %i is not used: %s.\n", thing >= MirvVrGear::kMagazine ? "the magazine of weapon" : "weapon", thing % 1000 - (thing >= MirvVrGear::kMagazine ? 0 : MirvVrGear::kWeapon), why.c_str());
                }
            }
        } catch (const std::exception &) {
            // Out of memory, at worst. What there is goes on being drawn.
        }
    }
}

void Start(Shop & shop) {                    // with the mutex held
    if (shop.started) return;
    shop.started = true;
    std::thread(Work).detach();
}

void Ask(int thing) {
    Shop & shop = TheShop();
    std::lock_guard<std::mutex> lock(shop.mutex);
    if (!shop.asked.insert(thing).second) return;
    shop.wanted.push_back(thing);
    Start(shop);
    shop.wake.notify_one();
}

// ---------------------------------------------------------------------------------
// On the card
// ---------------------------------------------------------------------------------

struct FrameConstants {
    float screen[16], eye[4], sun[4], sunColour[4], fromSun[16], fromSky[16], body[4], picture[4], ahead[4];
};
struct ItemConstants { float world[16], tint[4], glow[4], own[4], more[4]; };
struct BoneConstants { float bone[MirvVrFigure::kBones][12]; };
static_assert(168 * 16 == sizeof(BoneConstants), "the bones and their shader");
struct AroundConstants { float rows[12], window[4], how[4]; };

typedef HRESULT (WINAPI * Compile_t)(LPCVOID, SIZE_T, LPCSTR, const void *, void *, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob **, ID3DBlob **);

struct OnCard {
    ID3D11Buffer * vertices = nullptr, * indices = nullptr, * skin = nullptr;
    unsigned which = 0;                      // the number of a body's build
    std::vector<Made::Piece> pieces;
    struct Look { ID3D11ShaderResourceView * views[4] = {}; std::string name; };
    std::vector<Look> looks;
    int paint = -1;
    float half[3] = {};
    void Free() { Drop(vertices); Drop(indices); Drop(skin); for (size_t i = 0; i < looks.size(); i++) for (int k = 0; k < 4; k++) Drop(looks[i].views[k]); looks.clear(); pieces.clear(); }
};

struct Canvas {
    ID3D11Texture2D * texture = nullptr;
    ID3D11RenderTargetView * target = nullptr;
    ID3D11DepthStencilView * depth = nullptr;
    ID3D11ShaderResourceView * view = nullptr;
    void Free() { Drop(view); Drop(target); Drop(depth); Drop(texture); }
};

struct Things {
    ID3D11Device * device = nullptr;
    ID3D11VertexShader * vs = nullptr, * vsShadow = nullptr, * vsPicture = nullptr, * vsBody = nullptr, * vsBodyShadow = nullptr;
    ID3D11PixelShader * psWorld = nullptr, * psWorldMany = nullptr;
    ID3D11PixelShader * psOwn = nullptr, * psGame = nullptr, * psGameLinear = nullptr, * psJoin = nullptr, * psAround = nullptr;
    ID3D11InputLayout * layout = nullptr, * layoutBody = nullptr;
    ID3D11Buffer * bones = nullptr, * frame = nullptr, * item = nullptr, * aroundConstants = nullptr;
    ID3D11BlendState * blend = nullptr;
    ID3D11DepthStencilState * depth = nullptr, * noDepth = nullptr;
    ID3D11RasterizerState * rasterCut = nullptr;             // inside a rectangle only
    ID3D11Texture2D * kept = nullptr;                        // the last eye's picture, for the monitor
    ID3D11ShaderResourceView * keptView[2] = {};             // its numbers as they are, and as colours
    UINT keptWidth = 0, keptHeight = 0;
    DXGI_FORMAT keptFormat = DXGI_FORMAT_UNKNOWN;
    ID3D11RasterizerState * raster = nullptr, * rasterShadow = nullptr;
    ID3D11SamplerState * again = nullptr, * edge = nullptr;
    ID3DDeviceContextState * state = nullptr;
    ID3D11ShaderResourceView * stuffs[2] = {}, * plain[4] = {};
    Canvas many, manyDepth, one, picture, around[2], shadow[2];
    int aroundNow = 0, manyCount = 0, shadowSize = 0;
    bool aroundFresh = true;
    UINT width = 0, height = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    unsigned stamp = 0, looked = 0;
    float fromSun[16], fromSky[16], sun[3], shadowHalf = 0.62f;
    // What the game drew: its own depth, copied to where a shader can read it, and that in metres.
    ID3D11Texture2D * depthCopy = nullptr;
    ID3D11ShaderResourceView * depthView = nullptr;
    D3D11_TEXTURE2D_DESC depthDesc = {};
    Canvas world;
    // Points of it on their way back, to be held against the floor.
    ID3D11Texture2D * back = nullptr;
    bool backBusy = false;
    float backDown[4] = {};                  // how far below the eye each looks, for every metre ahead
    float backFloor = 0;                     // and how far below it the floor was
    unsigned backCount = 0;
    int right = 0, wrong = 0;
    // The same for the barrel's line: where its points were asked for, for each eye.
    struct Asked { ID3D11Texture2D * back = nullptr; bool busy = false; AfxVrBarrel::Seen points[AfxVrBarrel::kPoints]; } asked[2][3];
    std::map<int, OnCard> made;
    struct Skin { ID3D11ShaderResourceView * view = nullptr; ID3D11Resource * of = nullptr; bool linear = false; };
    std::map<int, Skin> skins;               // by weapon
    ULONGLONG nextSkin = 0;
    ID3D11Texture2D * score = nullptr;       // the picture on the range's wall
    ID3D11ShaderResourceView * scoreView = nullptr;
    int scoreWide = 0, scoreHigh = 0;
    bool aroundIndoors = false;              // the light all round is that of our own room
    int skinOf = 0;
    std::shared_ptr<Made> uploading;         // a big thing, a picture of it at a time
    OnCard upload;
    size_t uploadStep = 0;
    bool failed = false;
} g;

std::mutex g_ScoreMutex;
std::vector<uint8_t> g_ScorePicture;         // see ShowScore
int g_ScoreWide = 0, g_ScoreHigh = 0;
bool g_ScoreFresh = false;
std::atomic<int> g_Proved(0);                // see DepthProved
std::mutex g_LineMutex;
AfxVrBarrel::Found g_Line[2];                // see LineSeen
unsigned g_LineCount = 0;

bool Fail(const char * what, HRESULT hr) {
    if (!g.failed) advancedfx::Warning("AFXVR: the belt and the magazines cannot be drawn: %s (0x%08x). They still work.\n", what, (unsigned)hr);
    g.failed = true;
    return false;
}

enum Shader { kVs, kVsShadow, kPsOwn, kPsGame, kVsPicture, kPsJoin, kPsAround, kVsBody, kVsBodyShadow, kPsWorld, kPsWorldMany, kPsGameLinear, kShaderCount };

struct Codes {
    std::mutex mutex;
    bool done = false;
    HRESULT hr = S_OK;
    const char * what = "the shaders";
    ID3DBlob * code[kShaderCount] = {};
};
// Never destroyed, like the shop.
Codes & TheCodes() { static Codes * codes = new Codes(); return *codes; }

void CompileAll(Codes & codes) {             // with the mutex held
    if (codes.done) return;
    codes.done = true;
    // From Windows itself and nowhere else.
    HMODULE compiler = LoadLibraryExW(L"d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    Compile_t compile = compiler ? (Compile_t)GetProcAddress(compiler, "D3DCompile") : nullptr;
    if (!compile) { codes.hr = HRESULT_FROM_WIN32(GetLastError()); if (SUCCEEDED(codes.hr)) codes.hr = E_FAIL; codes.what = "no d3dcompiler_47.dll"; return; }
    static const struct { const char * text, * entry, * kind; bool many; } all[kShaderCount] = {
        { kModelShader, "vs", "vs_5_0" }, { kModelShader, "vsShadow", "vs_5_0" }, { kModelShader, "psOwn", "ps_5_0" },
        { kModelShader, "psGame", "ps_5_0" }, { kPictureShader, "vs", "vs_5_0" }, { kPictureShader, "psJoin", "ps_5_0" },
        { kPictureShader, "psAround", "ps_5_0" }, { kModelShader, "vsBody", "vs_5_0" }, { kModelShader, "vsBodyShadow", "vs_5_0" },
        { kPictureShader, "psWorld", "ps_5_0" }, { kPictureShader, "psWorld", "ps_5_0", true }, { kModelShader, "psGame", "ps_5_0", true },
    };
    static const D3D_SHADER_MACRO many[2] = { { "MANY", "1" }, { nullptr, nullptr } };
    for (int i = 0; i < kShaderCount && SUCCEEDED(codes.hr); i++) {
        ID3DBlob * errors = nullptr;
        codes.hr = compile(all[i].text, strlen(all[i].text), "props", all[i].many ? many : nullptr, nullptr, all[i].entry, all[i].kind, 0, 0, &codes.code[i], &errors);
        if (FAILED(codes.hr) && errors) advancedfx::Warning("AFXVR: %s\n", (const char *)errors->GetBufferPointer());
        Drop(errors);
    }
}

// False without g.failed while the shaders are still being compiled.
bool Make(ID3D11Device * device) {
    if (g.device == device && g.state) return true;
    if (g.failed) return false;
    Codes & codes = TheCodes();
    std::unique_lock<std::mutex> ready(codes.mutex, std::try_to_lock);
    if (!ready.owns_lock()) return false;
    CompileAll(codes);
    Release();
    g.device = device;
    device->AddRef();
    if (FAILED(codes.hr)) return Fail(codes.what, codes.hr);

    HRESULT hr = S_OK;
    const auto vertex = [&](Shader i, ID3D11VertexShader ** out) { if (SUCCEEDED(hr)) hr = device->CreateVertexShader(codes.code[i]->GetBufferPointer(), codes.code[i]->GetBufferSize(), nullptr, out); };
    const auto pixel = [&](Shader i, ID3D11PixelShader ** out) { if (SUCCEEDED(hr)) hr = device->CreatePixelShader(codes.code[i]->GetBufferPointer(), codes.code[i]->GetBufferSize(), nullptr, out); };
    vertex(kVs, &g.vs);
    vertex(kVsShadow, &g.vsShadow);
    vertex(kVsPicture, &g.vsPicture);
    pixel(kPsOwn, &g.psOwn);
    pixel(kPsGame, &g.psGame);
    pixel(kPsJoin, &g.psJoin);
    pixel(kPsAround, &g.psAround);
    vertex(kVsBody, &g.vsBody);
    vertex(kVsBodyShadow, &g.vsBodyShadow);
    pixel(kPsWorld, &g.psWorld);
    pixel(kPsWorldMany, &g.psWorldMany);
    pixel(kPsGameLinear, &g.psGameLinear);
    if (SUCCEEDED(hr)) {
        const D3D11_INPUT_ELEMENT_DESC elements[8] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TANGENT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 40, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 48, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "COLOR", 1, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 52, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "BLENDINDICES", 0, DXGI_FORMAT_R8G8B8A8_UINT, 1, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "BLENDWEIGHT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 4, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        };
        static_assert(20 == sizeof(MirvVrFigure::Skin), "the skin and its layout");
        static_assert(56 == sizeof(Vertex), "the vertex and its layout");
        hr = device->CreateInputLayout(elements, 6, codes.code[kVs]->GetBufferPointer(), codes.code[kVs]->GetBufferSize(), &g.layout);
        if (SUCCEEDED(hr)) hr = device->CreateInputLayout(elements, 8, codes.code[kVsBody]->GetBufferPointer(), codes.code[kVsBody]->GetBufferSize(), &g.layoutBody);
    }
    if (FAILED(hr)) return Fail("the shaders", hr);

    D3D11_BUFFER_DESC buffer = {};
    buffer.Usage = D3D11_USAGE_DYNAMIC;
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    buffer.ByteWidth = sizeof(FrameConstants);
    hr = device->CreateBuffer(&buffer, nullptr, &g.frame);
    buffer.ByteWidth = sizeof(ItemConstants);
    if (SUCCEEDED(hr)) hr = device->CreateBuffer(&buffer, nullptr, &g.item);
    buffer.ByteWidth = sizeof(BoneConstants);
    if (SUCCEEDED(hr)) hr = device->CreateBuffer(&buffer, nullptr, &g.bones);
    buffer.ByteWidth = sizeof(AroundConstants);
    if (SUCCEEDED(hr)) hr = device->CreateBuffer(&buffer, nullptr, &g.aroundConstants);

    D3D11_BLEND_DESC blend = {};
    blend.RenderTarget[0].BlendEnable = TRUE;
    blend.RenderTarget[0].SrcBlend = blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blend.RenderTarget[0].DestBlend = blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    blend.RenderTarget[0].BlendOp = blend.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (SUCCEEDED(hr)) hr = device->CreateBlendState(&blend, &g.blend);

    D3D11_DEPTH_STENCIL_DESC depth = {};
    if (SUCCEEDED(hr)) hr = device->CreateDepthStencilState(&depth, &g.noDepth);
    depth.DepthEnable = TRUE;
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    depth.DepthFunc = D3D11_COMPARISON_LESS;
    if (SUCCEEDED(hr)) hr = device->CreateDepthStencilState(&depth, &g.depth);

    D3D11_RASTERIZER_DESC raster = {};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    raster.MultisampleEnable = TRUE;
    if (SUCCEEDED(hr)) hr = device->CreateRasterizerState(&raster, &g.raster);
    raster.MultisampleEnable = FALSE;
    raster.ScissorEnable = TRUE;
    if (SUCCEEDED(hr)) hr = device->CreateRasterizerState(&raster, &g.rasterCut);
    raster.ScissorEnable = FALSE;
    raster.SlopeScaledDepthBias = 1.5f;
    if (SUCCEEDED(hr)) hr = device->CreateRasterizerState(&raster, &g.rasterShadow);

    D3D11_SAMPLER_DESC sampler = {};
    sampler.Filter = D3D11_FILTER_ANISOTROPIC;
    sampler.MaxAnisotropy = 8;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    if (SUCCEEDED(hr)) hr = device->CreateSamplerState(&sampler, &g.again);
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    if (SUCCEEDED(hr)) hr = device->CreateSamplerState(&sampler, &g.edge);

    // What stands in for a picture that a model does not have: white, flat, half rough, open.
    static const uint8_t points[4][4] = { { 255, 255, 255, 255 }, { 128, 128, 255, 255 }, { 128, 0, 0, 255 }, { 255, 255, 255, 255 } };
    for (int i = 0; i < 4 && SUCCEEDED(hr); i++) {
        D3D11_TEXTURE2D_DESC desc = {};
        desc.Width = desc.Height = desc.MipLevels = desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        const D3D11_SUBRESOURCE_DATA data = { points[i], 4, 0 };
        ID3D11Texture2D * texture = nullptr;
        hr = device->CreateTexture2D(&desc, &data, &texture);
        if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(texture, nullptr, &g.plain[i]);
        Drop(texture);
    }
    if (FAILED(hr)) return Fail("the buffers", hr);

    // A whole drawing state of our own. Swapping it in and out is what guarantees the game
    // finds everything as it left it.
    ID3D11Device1 * device1 = nullptr;
    hr = device->QueryInterface(__uuidof(ID3D11Device1), (void**)&device1);
    if (SUCCEEDED(hr)) {
        const D3D_FEATURE_LEVEL level = device->GetFeatureLevel();
        const UINT flags = (device->GetCreationFlags() & D3D11_CREATE_DEVICE_SINGLETHREADED) ? D3D11_1_CREATE_DEVICE_CONTEXT_STATE_SINGLETHREADED : 0;
        hr = device1->CreateDeviceContextState(flags, &level, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device), nullptr, &g.state);
        device1->Release();
    }
    if (FAILED(hr)) return Fail("no state to draw with", hr);

    Shop & shop = TheShop();
    std::lock_guard<std::mutex> lock(shop.mutex);
    shop.asked.clear();
    shop.wanted.clear();
    shop.done.clear();
    shop.paintsAsked = true;
    Start(shop);
    shop.wake.notify_one();
    return true;
}

bool MakeCanvas(ID3D11Device * device, Canvas & c, UINT width, UINT height, DXGI_FORMAT format, UINT samples, UINT levels, bool target, bool view) {
    c.Free();
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = levels;
    desc.ArraySize = 1;
    desc.Format = format;
    desc.SampleDesc.Count = samples;
    desc.BindFlags = (target ? D3D11_BIND_RENDER_TARGET : 0) | (view ? D3D11_BIND_SHADER_RESOURCE : 0);
    if (1 != levels && target && view) desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    HRESULT hr = device->CreateTexture2D(&desc, nullptr, &c.texture);
    if (SUCCEEDED(hr) && target) {
        D3D11_RENDER_TARGET_VIEW_DESC rtv = {};
        rtv.Format = format;
        rtv.ViewDimension = samples > 1 ? D3D11_RTV_DIMENSION_TEXTURE2DMS : D3D11_RTV_DIMENSION_TEXTURE2D;
        hr = device->CreateRenderTargetView(c.texture, &rtv, &c.target);
    }
    if (SUCCEEDED(hr) && view) hr = device->CreateShaderResourceView(c.texture, nullptr, &c.view);
    return SUCCEEDED(hr) || Fail("the pictures it draws on", hr);
}

bool MakeDepth(ID3D11Device * device, Canvas & c, UINT width, UINT height, UINT samples, bool view) {
    c.Free();
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = desc.ArraySize = 1;
    desc.Format = view ? DXGI_FORMAT_R32_TYPELESS : DXGI_FORMAT_D32_FLOAT;
    desc.SampleDesc.Count = samples;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL | (view ? D3D11_BIND_SHADER_RESOURCE : 0);
    HRESULT hr = device->CreateTexture2D(&desc, nullptr, &c.texture);
    D3D11_DEPTH_STENCIL_VIEW_DESC dsv = {};
    dsv.Format = DXGI_FORMAT_D32_FLOAT;
    dsv.ViewDimension = samples > 1 ? D3D11_DSV_DIMENSION_TEXTURE2DMS : D3D11_DSV_DIMENSION_TEXTURE2D;
    if (SUCCEEDED(hr)) hr = device->CreateDepthStencilView(c.texture, &dsv, &c.depth);
    if (SUCCEEDED(hr) && view) {
        D3D11_SHADER_RESOURCE_VIEW_DESC srv = {};
        srv.Format = DXGI_FORMAT_R32_FLOAT;
        srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        srv.Texture2D.MipLevels = 1;
        hr = device->CreateShaderResourceView(c.texture, &srv, &c.view);
    }
    return SUCCEEDED(hr) || Fail("the depth", hr);
}

DXGI_FORMAT WithType(DXGI_FORMAT f) {
    switch (f) {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS: return DXGI_FORMAT_R8G8B8A8_UNORM;
    case DXGI_FORMAT_B8G8R8A8_TYPELESS: return DXGI_FORMAT_B8G8R8A8_UNORM;
    default: return f;
    }
}

bool MakeCanvases(ID3D11Device * device, UINT width, UINT height, DXGI_FORMAT format, int detail) {
    int samples = 1;
    if (detail > 0) for (samples = 4; samples > 1; samples /= 2) { UINT levels = 0; if (SUCCEEDED(device->CheckMultisampleQualityLevels(format, (UINT)samples, &levels)) && levels && SUCCEEDED(device->CheckMultisampleQualityLevels(DXGI_FORMAT_D32_FLOAT, (UINT)samples, &levels)) && levels) break; }
    if (g.width != width || g.height != height || g.format != format || g.manyCount != samples || !g.manyDepth.depth) {
        g.many.Free();
        g.one.Free();
        if (samples > 1 && (!MakeCanvas(device, g.many, width, height, format, (UINT)samples, 1, true, false) || !MakeCanvas(device, g.one, width, height, format, 1, 1, false, true))) return false;
        if (!MakeDepth(device, g.manyDepth, width, height, (UINT)samples, false)) return false;
        if (!MakeCanvas(device, g.picture, width, height, format, 1, 0, true, true)) return false;
        g.width = width;
        g.height = height;
        g.format = format;
        g.manyCount = samples;
    }
    const int shadow = detail > 1 ? 2048 : detail > 0 ? 1024 : 0;
    if (shadow != g.shadowSize) {
        for (int i = 0; i < 2; i++) { g.shadow[i].Free(); if (shadow && !MakeDepth(device, g.shadow[i], (UINT)shadow, (UINT)shadow, 1, true)) return false; }
        g.shadowSize = shadow;
        g.stamp = 0;
    }
    if (!g.around[0].texture) {
        for (int i = 0; i < 2; i++) if (!MakeCanvas(device, g.around[i], kAroundSize, kAroundSize, DXGI_FORMAT_R16G16B16A16_FLOAT, 1, kAroundLevels, true, true)) return false;
        g.aroundFresh = true;
    }
    return true;
}

// Each stuff's picture, and ever smaller ones of it, in one stack.
bool UploadPaints(ID3D11Device * device, const Paints & paints) {
    using namespace MirvVrGear;
    for (int which = 0; which < 2; which++) {
        std::vector<std::vector<uint8_t>> levels;
        std::vector<D3D11_SUBRESOURCE_DATA> data;
        int count = 0;
        for (int stuff = 0; stuff < kStuffCount; stuff++) {
            levels.push_back((which ? paints.surface : paints.colour)[stuff]);
            for (int n = kPaintSize / 2; n >= 1; n /= 2) {
                const std::vector<uint8_t> & from = levels.back();
                std::vector<uint8_t> to((size_t)n * n * 4);
                for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) for (int c = 0; c < 4; c++) {
                    const size_t a = (size_t)(y * 2 * n * 2 + x * 2) * 4 + (size_t)c, row = (size_t)n * 2 * 4;
                    to[(size_t)(y * n + x) * 4 + (size_t)c] = (uint8_t)((from[a] + from[a + 4] + from[a + row] + from[a + row + 4] + 2) / 4);
                }
                levels.push_back(to);
            }
            if (0 == stuff) count = (int)levels.size();
        }
        for (size_t i = 0; i < levels.size(); i++) { const D3D11_SUBRESOURCE_DATA d = { levels[i].data(), (UINT)(kPaintSize >> (i % (size_t)count)) * 4, 0 }; data.push_back(d); }
        D3D11_TEXTURE2D_DESC desc = {};
        desc.Width = desc.Height = kPaintSize;
        desc.MipLevels = (UINT)count;
        desc.ArraySize = kStuffCount;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        ID3D11Texture2D * texture = nullptr;
        HRESULT hr = device->CreateTexture2D(&desc, data.data(), &texture);
        if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(texture, nullptr, &g.stuffs[which]);
        Drop(texture);
        if (FAILED(hr)) return Fail("the leather and the cloth", hr);
    }
    return true;
}

ID3D11ShaderResourceView * UploadPicture(ID3D11Device * device, const MirvVrModels::Picture & p) {
    static const DXGI_FORMAT formats[] = { DXGI_FORMAT_UNKNOWN, DXGI_FORMAT_BC1_UNORM, DXGI_FORMAT_BC3_UNORM, DXGI_FORMAT_BC4_UNORM, DXGI_FORMAT_BC5_UNORM, DXGI_FORMAT_BC7_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_R8_UNORM };
    if (MirvVrModels::kNoPicture == p.format || p.mips.empty()) return nullptr;
    std::vector<D3D11_SUBRESOURCE_DATA> data;
    for (size_t i = 0; i < p.mips.size(); i++) { const D3D11_SUBRESOURCE_DATA d = { p.mips[i].data(), (UINT)MirvVrModels::RowBytes(p.format, std::max(1, p.width >> i)), 0 }; data.push_back(d); }
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = (UINT)p.width;
    desc.Height = (UINT)p.height;
    desc.MipLevels = (UINT)p.mips.size();
    desc.ArraySize = 1;
    desc.Format = formats[p.format];
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    ID3D11Texture2D * texture = nullptr;
    ID3D11ShaderResourceView * view = nullptr;
    if (SUCCEEDED(device->CreateTexture2D(&desc, data.data(), &texture))) device->CreateShaderResourceView(texture, nullptr, &view);
    Drop(texture);
    return view;
}

// One step of what is waiting: a mesh, or one of its pictures. How many bytes it was.
size_t UploadStep(ID3D11Device * device) {
    Shop & shop = TheShop();
    std::shared_ptr<Paints> paints;
    {
        std::lock_guard<std::mutex> lock(shop.mutex);
        paints.swap(shop.paints);
        if (!g.uploading && !shop.done.empty()) { g.uploading = shop.done.front(); shop.done.pop_front(); g.uploadStep = 0; g.upload = OnCard(); }
    }
    if (paints) { UploadPaints(device, *paints); return 1 << 24; }
    if (!g.uploading) return 0;
    Made & m = *g.uploading;
    bool bad = false;
    size_t bytes = 0;
    if (0 == g.uploadStep) {
        bytes = m.mesh.vertices.size() * sizeof(Vertex) + m.mesh.indices.size() * 4;
        D3D11_BUFFER_DESC buffer = {};
        buffer.Usage = D3D11_USAGE_IMMUTABLE;
        buffer.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        buffer.ByteWidth = (UINT)(m.mesh.vertices.size() * sizeof(Vertex));
        D3D11_SUBRESOURCE_DATA data = { m.mesh.vertices.data(), 0, 0 };
        bad = FAILED(device->CreateBuffer(&buffer, &data, &g.upload.vertices));
        buffer.BindFlags = D3D11_BIND_INDEX_BUFFER;
        buffer.ByteWidth = (UINT)(m.mesh.indices.size() * 4);
        data.pSysMem = m.mesh.indices.data();
        bad = bad || FAILED(device->CreateBuffer(&buffer, &data, &g.upload.indices));
        if (!bad && !m.skin.empty()) {
            buffer.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            buffer.ByteWidth = (UINT)(m.skin.size() * sizeof(m.skin[0]));
            data.pSysMem = m.skin.data();
            bad = m.skin.size() != m.mesh.vertices.size() || FAILED(device->CreateBuffer(&buffer, &data, &g.upload.skin));
        }
        g.upload.pieces = m.pieces;
        g.upload.looks.resize(m.looks.size());
        for (size_t i = 0; i < m.looks.size(); i++) g.upload.looks[i].name = m.looks[i].name;
        g.upload.paint = m.paint;
        memcpy(g.upload.half, m.half, sizeof(m.half));
    } else {
        const size_t n = g.uploadStep - 1;
        ID3D11ShaderResourceView * view = UploadPicture(device, m.looks[n / 4].pictures[n % 4]);
        g.upload.looks[n / 4].views[n % 4] = view;
        for (size_t i = 0; i < m.looks[n / 4].pictures[n % 4].mips.size(); i++) bytes += m.looks[n / 4].pictures[n % 4].mips[i].size();
        bad = 0 == n % 4 && !view;           // without its colours it would be a white ghost
    }
    g.uploadStep++;
    if (bad || g.uploadStep > m.looks.size() * 4) {
        if (!bad) {
            if (IsFigure(m.thing)) {
                std::lock_guard<std::mutex> lock(shop.mutex);
                Figure & ready = shop.ready[MirvVrGear::kFigureCt == m.thing];
                ready.build = m.build;
                ready.girth = m.girth;
                ready.game = m.game;
                ready.which = g.upload.which = ++shop.builds;
            }
            g.made[m.thing].Free();
            g.made[m.thing] = g.upload;
            g.stamp = 0;
        }
        else g.upload.Free();
        g.upload = OnCard();
        g.uploading.reset();
    }
    return bytes + 1;
}

// A little of it each frame, so that none takes noticeably longer.
// The newest score, onto the card, with smaller ones of it for further away.
void UploadScore(ID3D11Device * device, ID3D11DeviceContext * context) {
    std::lock_guard<std::mutex> lock(g_ScoreMutex);
    if (!g_ScoreFresh) return;
    g_ScoreFresh = false;
    if (!g.scoreView || g.scoreWide != g_ScoreWide || g.scoreHigh != g_ScoreHigh) {
        Drop(g.scoreView);
        Drop(g.score);
        g.scoreWide = g_ScoreWide; g.scoreHigh = g_ScoreHigh;
        D3D11_TEXTURE2D_DESC desc = {};
        desc.Width = (UINT)g_ScoreWide; desc.Height = (UINT)g_ScoreHigh;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
        if (FAILED(device->CreateTexture2D(&desc, nullptr, &g.score)) || FAILED(device->CreateShaderResourceView(g.score, nullptr, &g.scoreView))) { Drop(g.scoreView); Drop(g.score); return; }
    }
    context->UpdateSubresource(g.score, 0, nullptr, g_ScorePicture.data(), (UINT)g_ScoreWide * 4, 0);
    context->GenerateMips(g.scoreView);
}

void Upload(ID3D11Device * device) {
    for (size_t bytes = 0; bytes < (4 << 20); ) { const size_t n = UploadStep(device); if (!n) return; bytes += n; }
}

// The columns of a rotation.
void Matrix(const float q[4], float m[9]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    m[0] = 1 - 2 * (y * y + z * z); m[1] = 2 * (x * y - z * w);     m[2] = 2 * (x * z + y * w);
    m[3] = 2 * (x * y + z * w);     m[4] = 1 - 2 * (x * x + z * z); m[5] = 2 * (y * z - x * w);
    m[6] = 2 * (x * z - y * w);     m[7] = 2 * (y * z + x * w);     m[8] = 1 - 2 * (x * x + y * y);
}

bool IsSrgb(DXGI_FORMAT format) {
    return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB == format || DXGI_FORMAT_B8G8R8A8_UNORM_SRGB == format || DXGI_FORMAT_B8G8R8X8_UNORM_SRGB == format;
}

void ToScreen(const Eye & eye, float out[16]) {
    float e[9];
    Matrix(eye.turn, e);
    // Into the eye: its rotation backwards.
    float view[3][4];
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) view[r][c] = e[c * 3 + r];
        view[r][3] = -(e[r] * eye.at[0] + e[3 + r] * eye.at[1] + e[6 + r] * eye.at[2]);
    }
    // And through its window. It looks along -z, and Direct3D's depth runs 0 to 1.
    const float width = eye.right - eye.left, height = eye.up - eye.down;
    const float a = kFar / (kNear - kFar), b = kNear * kFar / (kNear - kFar);
    for (int c = 0; c < 4; c++) {
        out[0 + c]  = 2.0f / width * view[0][c] + (eye.right + eye.left) / width * view[2][c];
        out[4 + c]  = 2.0f / height * view[1][c] + (eye.up + eye.down) / height * view[2][c];
        out[8 + c]  = a * view[2][c] + (3 == c ? b : 0.0f);
        out[12 + c] = -view[2][c];
    }
}

// Looking along `d` at a box round `at`, `half` metres each way: for shadows.
void FromLight(const float d[3], const float at[3], float half, float out[16]) {
    const float up[3] = { fabsf(d[1]) > 0.95f ? 0.0f : 0.0f, fabsf(d[1]) > 0.95f ? 0.0f : 1.0f, fabsf(d[1]) > 0.95f ? 1.0f : 0.0f };
    float r[3] = { up[1] * d[2] - up[2] * d[1], up[2] * d[0] - up[0] * d[2], up[0] * d[1] - up[1] * d[0] };
    const float n = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    for (int k = 0; k < 3; k++) r[k] /= n;
    const float u[3] = { d[1] * r[2] - d[2] * r[1], d[2] * r[0] - d[0] * r[2], d[0] * r[1] - d[1] * r[0] };
    const float rows[3][3] = { { r[0] / half, r[1] / half, r[2] / half }, { u[0] / half, u[1] / half, u[2] / half }, { -d[0] * 0.5f, -d[1] * 0.5f, -d[2] * 0.5f } };
    memset(out, 0, 16 * sizeof(float));
    for (int k = 0; k < 3; k++) {
        for (int c = 0; c < 3; c++) out[k * 4 + c] = rows[k][c];
        out[k * 4 + 3] = -(rows[k][0] * at[0] + rows[k][1] * at[1] + rows[k][2] * at[2]) + (2 == k ? 0.5f : 0.0f);
    }
    out[15] = 1.0f;
}

template<class T> bool Write(ID3D11DeviceContext * context, ID3D11Buffer * buffer, const T & what) {
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (FAILED(context->Map(buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return false;
    memcpy(mapped.pData, &what, sizeof(what));
    context->Unmap(buffer, 0);
    return true;
}

// Whether any of it can be in the picture: a ball round it against the four sides.
bool InSight(const Eye & eye, const float e[9], const float at[3], float r) {
    const float d[3] = { at[0] - eye.at[0], at[1] - eye.at[1], at[2] - eye.at[2] };
    const float x = e[0] * d[0] + e[3] * d[1] + e[6] * d[2], y = e[1] * d[0] + e[4] * d[1] + e[7] * d[2], z = -(e[2] * d[0] + e[5] * d[1] + e[8] * d[2]);
    if (z < -r) return false;
    return x - z * eye.right < r * sqrtf(1 + eye.right * eye.right) && z * eye.left - x < r * sqrtf(1 + eye.left * eye.left)
        && y - z * eye.up < r * sqrtf(1 + eye.up * eye.up) && z * eye.down - y < r * sqrtf(1 + eye.down * eye.down);
}

// `looks` is which shader is set: 0 the game's, 1 the same for colours that the card has made
// linear, -1 ours, -2 none. `part` is the
// only part of a weapon that is drawn, or -1 for all of it.
void DrawPieces(ID3D11DeviceContext * context, const OnCard & it, bool shadow, int & looks, int part = -1, const Things::Skin * skin = nullptr, const std::string * painted = nullptr) {
    for (size_t p = 0; p < it.pieces.size(); p++) {
        const Made::Piece & piece = it.pieces[p];
        if (part >= 0 && piece.part != part) continue;
        if (!shadow) {
            if (piece.look >= 0) {
                ID3D11ShaderResourceView * views[4];
                for (int k = 0; k < 4; k++) { views[k] = it.looks[(size_t)piece.look].views[k]; if (!views[k]) views[k] = g.plain[k]; }
                const bool wears = skin && (painted ? it.looks[(size_t)piece.look].name == *painted : piece.look == it.paint);
                if (wears) views[0] = skin->view;
                context->PSSetShaderResources(5, 4, views);
                const int now = wears && skin->linear ? 1 : 0;
                if (now != looks) context->PSSetShader(now ? g.psGameLinear : g.psGame, nullptr, 0);
                looks = now;
            } else if (-1 != looks) {
                context->PSSetShader(g.psOwn, nullptr, 0);
                looks = -1;
            }
        }
        context->DrawIndexed(piece.count, piece.start, 0);
    }
}

const OnCard * BodyOf(const Scene & scene) {
    if (!scene.body.thing || !scene.body.pose.valid) return nullptr;
    const auto found = g.made.find(scene.body.thing);
    return g.made.end() == found || !found->second.skin || found->second.which != scene.body.build ? nullptr : &found->second;
}

void DrawBody(ID3D11DeviceContext * context, const Scene & scene, bool shadow) {
    const OnCard * it = BodyOf(scene);
    if (!it) return;
    BoneConstants b;
    static_assert(sizeof(b.bone) == sizeof(scene.body.pose.bone), "the bones and the pose");
    memcpy(b.bone, scene.body.pose.bone, sizeof(b.bone));
    ItemConstants c = {};
    for (int k = 0; k < 4; k++) { c.world[k * 5] = 1.0f; c.tint[k] = 1.0f; }
    c.more[0] = scene.behind ? 1.0f : 0.0f;
    c.more[1] = shadow ? 0.0f : 0.075f;
    if (!Write(context, g.bones, b) || !Write(context, g.item, c)) return;
    context->IASetInputLayout(g.layoutBody);
    context->VSSetShader(shadow ? g.vsBodyShadow : g.vsBody, nullptr, 0);
    context->VSSetConstantBuffers(2, 1, &g.bones);
    ID3D11Buffer * const buffers[2] = { it->vertices, it->skin };
    const UINT strides[2] = { sizeof(Vertex), sizeof(MirvVrFigure::Skin) }, offsets[2] = { 0, 0 };
    context->IASetVertexBuffers(0, 2, buffers, strides, offsets);
    context->IASetIndexBuffer(it->indices, DXGI_FORMAT_R32_UINT, 0);
    int looks = -2;
    DrawPieces(context, *it, shadow, looks);
    context->IASetInputLayout(g.layout);
    context->VSSetShader(shadow ? g.vsShadow : g.vs, nullptr, 0);
}

void DrawItems(ID3D11DeviceContext * context, const Scene & scene, const Eye * eye, bool shadow) {
    float e[9] = {};
    if (eye) Matrix(eye->turn, e);
    int looks = -2;
    // The nearest first, so that the card never colours in what ends up covered. What can be
    // seen through comes last, in its own order.
    int order[kMostItems];
    float far2[kMostItems];
    const int count = std::min(scene.count, kMostItems);
    for (int i = 0; i < count; i++) {
        const Item & item = scene.items[i];
        order[i] = i;
        const float d[3] = { item.at[0] - (eye ? eye->at[0] : 0), item.at[1] - (eye ? eye->at[1] : 0), item.at[2] - (eye ? eye->at[2] : 0) };
        const bool through = item.solid < 0.999f || MirvVrGear::kFlame == item.thing || MirvVrGear::kRigT == item.thing || MirvVrGear::kRigCt == item.thing;
        far2[i] = MirvVrGear::kRangeRoom == item.thing ? 9e4f : through ? 1e6f + (float)i : MirvVrGear::kBeltT == item.thing || MirvVrGear::kBeltCt == item.thing ? 1e5f : d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    }
    if (eye) std::sort(order, order + count, [&far2](int a, int b) { return far2[a] < far2[b]; });
    for (int o = 0; o < count; o++) {
        const Item & item = scene.items[order[o]];
        const auto found = g.made.find(item.thing);
        if (g.made.end() == found || !found->second.vertices) continue;
        const OnCard & it = found->second;
        if (shadow && MirvVrGear::kRangeRoom == item.thing) continue;
        if (shadow && (item.solid < 0.5f || item.self > 0.5f || kBlock == item.thing)) continue;
        if (eye) { const float s = std::max(item.size[0], std::max(item.size[1], item.size[2])); if (!InSight(*eye, e, item.at, s * sqrtf(it.half[0] * it.half[0] + it.half[1] * it.half[1] + it.half[2] * it.half[2]))) continue; }
        ItemConstants c = {};
        float m[9];
        Matrix(item.turn, m);
        for (int r = 0; r < 3; r++) { for (int k = 0; k < 3; k++) c.world[r * 4 + k] = m[r * 3 + k] * item.size[k]; c.world[r * 4 + 3] = item.at[r]; }
        c.world[15] = 1.0f;
        memcpy(c.tint, item.tint, sizeof(item.tint));
        c.tint[3] = item.solid;
        c.glow[0] = 0.10f; c.glow[1] = 0.58f; c.glow[2] = 1.0f; c.glow[3] = item.lit;
        c.own[0] = item.self; c.own[1] = item.worn ? 1.0f : 0.0f; c.own[2] = MirvVrGear::kRigT == item.thing || MirvVrGear::kRigCt == item.thing ? (MirvVrGear::kChest + 0.036f) * item.size[1] : 0.0f; c.own[3] = MirvVrGear::kFlame == item.thing ? 1.0f : 0.0f;
        c.more[0] = scene.behind && item.lit < 0.5f && item.self < 0.5f && item.solid > 0.95f ? 1.0f : 0.0f;
        if (!Write(context, g.item, c)) return;
        // The skin that CS2 has painted on this weapon, and on the magazine that belongs to it.
        const Things::Skin * skin = nullptr;
        const std::string * painted = nullptr;
        if (item.thing >= MirvVrGear::kWeapon && item.thing < MirvVrGear::kBlock) {
            const bool magazine = item.thing >= MirvVrGear::kMagazine;
            const int weapon = item.thing - (magazine ? MirvVrGear::kMagazine : MirvVrGear::kWeapon);
            const auto s = g.skins.find(weapon);
            if (g.skins.end() != s && s->second.view) {
                skin = &s->second;
                if (magazine) {
                    const auto gun = g.made.find(MirvVrGear::kWeapon + weapon);
                    if (g.made.end() == gun || gun->second.paint < 0) skin = nullptr; else painted = &gun->second.looks[(size_t)gun->second.paint].name;
                }
            }
        }
        const UINT stride = sizeof(Vertex), offset = 0;
        context->IASetVertexBuffers(0, 1, &it.vertices, &stride, &offset);
        context->IASetIndexBuffer(it.indices, DXGI_FORMAT_R32_UINT, 0);
        if (MirvVrGear::kRangeScore == item.thing) {
            if (shadow || !g.scoreView) continue;
            ID3D11ShaderResourceView * views[4] = { g.scoreView, g.plain[1], g.plain[2], g.plain[3] };
            context->PSSetShaderResources(5, 4, views);
            context->PSSetShader(g.psGame, nullptr, 0);
            looks = 0;
            for (const Made::Piece & piece : it.pieces) context->DrawIndexed(piece.count, piece.start, 0);
            continue;
        }
        if (!item.noMagazine && 0.0f == item.slide) { DrawPieces(context, it, shadow, looks, -1, skin, painted); continue; }
        DrawPieces(context, it, shadow, looks, MirvVrGear::kPartBody, skin);
        if (!item.noMagazine) DrawPieces(context, it, shadow, looks, MirvVrGear::kPartMagazine, skin);
        for (int r = 0; r < 3; r++) c.world[r * 4 + 3] += c.world[r * 4 + 2] * item.slide;
        if (!Write(context, g.item, c)) return;
        DrawPieces(context, it, shadow, looks, MirvVrGear::kPartSlide, skin);
    }
}

void SetUpModels(ID3D11DeviceContext * context, ID3D11VertexShader * vs) {
    context->IASetInputLayout(g.layout);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vs, nullptr, 0);
    ID3D11Buffer * const buffers[2] = { g.frame, g.item };
    context->VSSetConstantBuffers(0, 2, buffers);
    context->PSSetConstantBuffers(0, 2, buffers);
}

void Shadows(ID3D11DeviceContext * context, const Scene & scene) {
    // From above and a little ahead of the body and to its right, whatever way that faces, so
    // that nobody looks at the dark side of their own belt.
    const float a = (scene.indoors ? scene.lightYaw : scene.yaw) * 3.14159265f / 180.0f, c = cosf(a), s = sinf(a);
    const float right = scene.indoors ? 0.22f : 0.42f, up = 0.80f, ahead = scene.indoors ? -0.34f : 0.43f;
    g.sun[0] = right * c - ahead * s; g.sun[1] = up; g.sun[2] = -right * s - ahead * c;
    const float n = sqrtf(g.sun[0] * g.sun[0] + g.sun[1] * g.sun[1] + g.sun[2] * g.sun[2]);
    for (int k = 0; k < 3; k++) g.sun[k] /= n;
    const bool whole = nullptr != BodyOf(scene);
    g.shadowHalf = whole ? 1.05f : 0.62f;    // with the feet, and with the arms stretched out
    const float middle[3] = { scene.middle[0], scene.middle[1] + (whole ? -0.12f : 0.05f), scene.middle[2] }, sky[3] = { 0.02f, 0.9998f, 0.0f };
    FromLight(g.sun, middle, g.shadowHalf, g.fromSun);
    FromLight(sky, middle, g.shadowHalf, g.fromSky);
    if (!g.shadowSize) return;
    SetUpModels(context, g.vsShadow);
    context->PSSetShader(nullptr, nullptr, 0);
    context->OMSetDepthStencilState(g.depth, 0);
    context->RSSetState(g.rasterShadow);
    const D3D11_VIEWPORT port = { 0.0f, 0.0f, (float)g.shadowSize, (float)g.shadowSize, 0.0f, 1.0f };
    context->RSSetViewports(1, &port);
    for (int i = 0; i < 2; i++) {
        FrameConstants f = {};
        memcpy(f.screen, i ? g.fromSky : g.fromSun, sizeof(f.screen));
        if (!Write(context, g.frame, f)) return;
        context->ClearDepthStencilView(g.shadow[i].depth, D3D11_CLEAR_DEPTH, 1.0f, 0);
        context->OMSetRenderTargets(0, nullptr, g.shadow[i].depth);
        DrawBody(context, scene, true);
        DrawItems(context, scene, nullptr, true);
    }
    context->OMSetRenderTargets(0, nullptr, nullptr);
}

// Keeps up what is known of the light in the place: a small picture of all directions, filled
// in from what the eyes are shown as the player looks about.
void LookAround(ID3D11DeviceContext * context, ID3D11Texture2D * target, const Eye & eye, bool indoors) {
    // What the eyes are shown is still the map, so our own room says what light there is in it.
    if (indoors && g.aroundIndoors && !g.aroundFresh) return;
    if (indoors != g.aroundIndoors) { g.aroundIndoors = indoors; g.aroundFresh = true; }
    context->CopySubresourceRegion(g.picture.texture, 0, 0, 0, 0, target, 0, nullptr);
    context->GenerateMips(g.picture.view);
    AroundConstants c = {};
    float e[9];
    Matrix(eye.turn, e);
    for (int r = 0; r < 3; r++) for (int k = 0; k < 3; k++) c.rows[r * 4 + k] = e[k * 3 + r];
    c.window[0] = eye.left; c.window[1] = eye.right; c.window[2] = eye.up; c.window[3] = eye.down;
    c.how[0] = g.aroundFresh ? 1.0f : 0.12f;
    c.how[1] = (float)g.width;
    c.how[2] = IsSrgb(g.format) ? 0.0f : 1.0f;
    c.how[3] = g.aroundFresh ? 1.0f : 0.0f;
    if (indoors) { c.how[2] = 2.0f; c.window[0] = c.window[2] = 1000.0f; c.window[1] = c.window[3] = 1001.0f; }
    if (!Write(context, g.aroundConstants, c)) return;
    Canvas & from = g.around[g.aroundNow], & to = g.around[1 - g.aroundNow];
    const D3D11_VIEWPORT port = { 0.0f, 0.0f, (float)kAroundSize, (float)kAroundSize, 0.0f, 1.0f };
    context->RSSetViewports(1, &port);
    context->RSSetState(g.raster);
    context->OMSetRenderTargets(1, &to.target, nullptr);
    context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    context->OMSetDepthStencilState(g.noDepth, 0);
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(g.vsPicture, nullptr, 0);
    context->PSSetShader(g.psAround, nullptr, 0);
    context->PSSetConstantBuffers(0, 1, &g.aroundConstants);
    ID3D11ShaderResourceView * views[2] = { g.picture.view, from.view };
    context->PSSetShaderResources(0, 2, views);
    ID3D11SamplerState * const samplers[2] = { g.again, g.edge };
    context->PSSetSamplers(0, 2, samplers);
    context->Draw(3, 0);
    ID3D11ShaderResourceView * none[2] = {};
    context->PSSetShaderResources(0, 2, none);
    context->OMSetRenderTargets(0, nullptr, nullptr);
    context->GenerateMips(to.view);
    g.aroundNow = 1 - g.aroundNow;
    g.aroundFresh = false;
}

// Asks what the game drew where the barrel's line passes, and takes up what was asked before. The
// card answers when it gets there: nothing waits for it.
void FollowLine(ID3D11Device * device, ID3D11DeviceContext * context, const Eye & eye, const Scene & scene, UINT width, UINT height) {
    using namespace AfxVrBarrel;
    Things::Asked (&ring)[3] = g.asked[eye.which ? 1 : 0];
    Things::Asked * empty = nullptr;
    for (Things::Asked & a : ring) {
        if (a.busy) {
            D3D11_MAPPED_SUBRESOURCE mapped;
            const HRESULT hr = context->Map(a.back, 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &mapped);
            if (DXGI_ERROR_WAS_STILL_DRAWING == hr) continue;
            a.busy = false;
            if (SUCCEEDED(hr)) {
                for (int i = 0; i < kPoints; i++) a.points[i].scene = ((const float *)mapped.pData)[i];
                context->Unmap(a.back, 0);
                const Found found = Follow(a.points, kPoints);
                std::lock_guard<std::mutex> lock(g_LineMutex);
                g_Line[eye.which ? 1 : 0] = found;
                g_LineCount = g_LineCount + 1 ? g_LineCount + 1 : 1;
            }
        }
        if (!empty) empty = &a;
    }
    if (!empty) return;
    if (!empty->back) {
        D3D11_TEXTURE2D_DESC b = {};
        b.Width = kPoints;
        b.Height = b.MipLevels = b.ArraySize = 1;
        b.Format = DXGI_FORMAT_R32_FLOAT;
        b.SampleDesc.Count = 1;
        b.Usage = D3D11_USAGE_STAGING;
        b.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(device->CreateTexture2D(&b, nullptr, &empty->back))) { empty->back = nullptr; return; }
    }
    float e[9];
    Matrix(eye.turn, e);
    for (int i = 0; i < kPoints; i++) {
        Seen & p = empty->points[i];
        p = Seen();
        float d[3], v[3];
        for (int k = 0; k < 3; k++) d[k] = scene.lineAt[k] + scene.lineWay[k] * PointAt(i) - eye.at[k];
        for (int k = 0; k < 3; k++) v[k] = e[k] * d[0] + e[k + 3] * d[1] + e[k + 6] * d[2];
        p.line = -v[2];
        if (!(p.line > 0.02f)) continue;
        const float x = (v[0] / p.line - eye.left) / (eye.right - eye.left) * (float)width, y = (v[1] / p.line - eye.up) / (eye.down - eye.up) * (float)height;
        if (!(x >= 0.0f && y >= 0.0f && x < (float)width && y < (float)height)) continue;
        p.inView = true;
        const D3D11_BOX box = { (UINT)x, (UINT)y, 0, (UINT)x + 1, (UINT)y + 1, 1 };
        context->CopySubresourceRegion(empty->back, 0, (UINT)i, 0, 0, g.world.texture, 0, &box);
    }
    empty->busy = true;
}

// Copies what the game drew into metres. False while it cannot be read or is not to be believed.
//
// The numbers in it have no meaning of their own, and an update may change what they stand for.
// So before it hides anything it is held against something that is known: looking down, the
// nearest thing on some lines of sight has to be the floor the player stands on. Obstacles are
// nearer than that and holes are further, so only some of them have to fit.
bool ReadWorld(ID3D11Device * device, ID3D11DeviceContext * context, const Depth & d, const Eye & eye, const Scene & scene) {
    if (!d.texture || g_Proved < 0 || !(d.to > d.from) || !(d.nearest > 0) || !(d.furthest > d.nearest) || !(d.at[2] >= 16) || !(d.at[3] >= 16)) return false;
    D3D11_TEXTURE2D_DESC desc = {};
    d.texture->GetDesc(&desc);
    if (d.at[0] < 0 || d.at[1] < 0 || d.at[0] + d.at[2] > (float)desc.Width + 0.5f || d.at[1] + d.at[3] > (float)desc.Height + 0.5f) return false;
    if (!g.depthView || desc.Width != g.depthDesc.Width || desc.Height != g.depthDesc.Height || desc.Format != g.depthDesc.Format || desc.SampleDesc.Count != g.depthDesc.SampleDesc.Count || desc.SampleDesc.Quality != g.depthDesc.SampleDesc.Quality || desc.MipLevels != g.depthDesc.MipLevels || desc.ArraySize != g.depthDesc.ArraySize) {
        Drop(g.depthCopy);
        Drop(g.depthView);
        g.depthDesc = desc;
        DXGI_FORMAT read = DXGI_FORMAT_UNKNOWN, keep = desc.Format;
        switch (desc.Format) {
        case DXGI_FORMAT_R24G8_TYPELESS: case DXGI_FORMAT_D24_UNORM_S8_UINT: keep = DXGI_FORMAT_R24G8_TYPELESS; read = DXGI_FORMAT_R24_UNORM_X8_TYPELESS; break;
        case DXGI_FORMAT_R32_TYPELESS: case DXGI_FORMAT_D32_FLOAT: keep = DXGI_FORMAT_R32_TYPELESS; read = DXGI_FORMAT_R32_FLOAT; break;
        case DXGI_FORMAT_R32G8X24_TYPELESS: case DXGI_FORMAT_D32_FLOAT_S8X24_UINT: keep = DXGI_FORMAT_R32G8X24_TYPELESS; read = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; break;
        case DXGI_FORMAT_R16_TYPELESS: case DXGI_FORMAT_D16_UNORM: keep = DXGI_FORMAT_R16_TYPELESS; read = DXGI_FORMAT_R16_UNORM; break;
        default: break;
        }
        if (DXGI_FORMAT_UNKNOWN == read || 1 != desc.ArraySize) return false;
        desc.Format = keep;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        desc.CPUAccessFlags = desc.MiscFlags = 0;
        D3D11_SHADER_RESOURCE_VIEW_DESC view = {};
        view.Format = read;
        view.ViewDimension = desc.SampleDesc.Count > 1 ? D3D11_SRV_DIMENSION_TEXTURE2DMS : D3D11_SRV_DIMENSION_TEXTURE2D;
        view.Texture2D.MipLevels = 1;
        if (FAILED(device->CreateTexture2D(&desc, nullptr, &g.depthCopy)) || FAILED(device->CreateShaderResourceView(g.depthCopy, &view, &g.depthView))) { Drop(g.depthCopy); Drop(g.depthView); return false; }
    }
    const UINT width = (UINT)d.at[2], height = (UINT)d.at[3];
    D3D11_TEXTURE2D_DESC have = {};
    if (g.world.texture) g.world.texture->GetDesc(&have);
    if (have.Width != width || have.Height != height) {
        // Not Fail: without it everything is drawn as it was before.
        g.world.Free();
        const bool before = g.failed;
        if (!MakeCanvas(device, g.world, width, height, DXGI_FORMAT_R32_FLOAT, 1, 1, true, true)) { g.world.Free(); g.failed = before; return false; }
    }
    context->CopyResource(g.depthCopy, d.texture);
    AroundConstants c = {};
    memcpy(c.rows, d.at, sizeof(d.at));
    c.rows[4] = (float)g.depthDesc.SampleDesc.Count;
    c.window[0] = d.from; c.window[1] = d.to; c.window[2] = d.nearest; c.window[3] = d.furthest;
    c.how[0] = d.handNearest; c.how[1] = d.handFurthest;
    if (!Write(context, g.aroundConstants, c)) return false;
    const D3D11_VIEWPORT port = { 0.0f, 0.0f, (float)width, (float)height, 0.0f, 1.0f };
    context->RSSetViewports(1, &port);
    context->RSSetState(g.raster);
    context->OMSetRenderTargets(1, &g.world.target, nullptr);
    context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    context->OMSetDepthStencilState(g.noDepth, 0);
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(g.vsPicture, nullptr, 0);
    context->PSSetShader(g.depthDesc.SampleDesc.Count > 1 ? g.psWorldMany : g.psWorld, nullptr, 0);
    context->PSSetConstantBuffers(0, 1, &g.aroundConstants);
    context->PSSetShaderResources(2, 1, &g.depthView);
    context->Draw(3, 0);
    ID3D11ShaderResourceView * none = nullptr;
    context->PSSetShaderResources(2, 1, &none);
    context->OMSetRenderTargets(0, nullptr, nullptr);

    if (scene.line && g_Proved > 0) FollowLine(device, context, eye, scene, width, height);
    if (0 != g_Proved) return true;
    if (g.backBusy) {
        D3D11_MAPPED_SUBRESOURCE mapped;
        const HRESULT hr = context->Map(g.back, 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &mapped);
        if (SUCCEEDED(hr)) {
            const float * far4 = (const float *)mapped.pData;
            int fits = 0;
            for (int i = 0; i < 4; i++) if (fabsf(far4[i] * g.backDown[i] - g.backFloor) < 0.07f) fits++;
            context->Unmap(g.back, 0);
            g.backBusy = false;
            if (fits >= 2) g.right++; else g.wrong++;
            if (g.right >= 6) g_Proved = 1;
            else if (g.wrong >= 60) g_Proved = -1;
            if (0 != g_Proved) advancedfx::Message("AFXVR: CS2's depth %s, so your body and belt are %s (%i of %i looks at the floor).\n", g_Proved > 0 ? "is where the floor is" : "does not fit the floor",
                g_Proved > 0 ? "hidden by what is in front of them" : "always drawn in front", g.right, g.right + g.wrong);
        } else if (DXGI_ERROR_WAS_STILL_DRAWING != hr) g.backBusy = false;
    } else if (scene.floorKnown && 0 == ++g.backCount % 5) {
        // Four points on the left and the right of where the feet are, for one of them may be
        // over the edge of something.
        float e[9];
        Matrix(eye.turn, e);
        const float below = eye.at[1] - scene.floor;
        const bool looksDown = -e[5] < -0.5f && below > 0.5f && below < 2.5f;
        if (looksDown && !g.back) {
            D3D11_TEXTURE2D_DESC b = {};
            b.Width = 4;
            b.Height = b.MipLevels = b.ArraySize = 1;
            b.Format = DXGI_FORMAT_R32_FLOAT;
            b.SampleDesc.Count = 1;
            b.Usage = D3D11_USAGE_STAGING;
            b.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            if (FAILED(device->CreateTexture2D(&b, nullptr, &g.back))) g.back = nullptr;
        }
        if (looksDown && g.back) {
            static const float across[4] = { 0.12f, 0.88f, 0.25f, 0.75f }, down[4] = { 0.30f, 0.30f, 0.62f, 0.62f };
            for (int i = 0; i < 4; i++) {
                const UINT x = (UINT)(across[i] * (float)width), y = (UINT)(down[i] * (float)height);
                const float tx = eye.left + (eye.right - eye.left) * ((float)x + 0.5f) / (float)width, ty = eye.up + (eye.down - eye.up) * ((float)y + 0.5f) / (float)height;
                g.backDown[i] = -(e[3] * tx + e[4] * ty - e[5]);
                const D3D11_BOX box = { x, y, 0, x + 1, y + 1, 1 };
                context->CopySubresourceRegion(g.back, 0, (UINT)i, 0, 0, g.world.texture, 0, &box);
            }
            g.backFloor = below;
            g.backBusy = true;
        }
    }
    return false;
}

} // namespace

void UseGame(const std::string & folder) {
    Shop & shop = TheShop();
    std::lock_guard<std::mutex> lock(shop.mutex);
    if (shop.folder == folder) return;
    shop.folder = folder;
    shop.folderChanged = true;
    shop.asked.clear();                      // everything again, from where it comes from now
    Start(shop);
    shop.wake.notify_one();
}

void UseCharacter(int thing, const std::string & model) {
    if (!IsFigure(thing)) return;
    Shop & shop = TheShop();
    std::lock_guard<std::mutex> lock(shop.mutex);
    std::string & now = shop.character[MirvVrGear::kFigureCt == thing];
    if (now == model) return;
    now = model;
    shop.asked.erase(thing);
}

void UseWeapon(int item, const std::string & model, uint64_t shown) {
    const int thing = MirvVrGear::kWeapon + item;
    if (item <= 0 || thing >= MirvVrGear::kMagazine) return;
    Shop & shop = TheShop();
    std::lock_guard<std::mutex> lock(shop.mutex);
    Shop::Exact & now = shop.exact[item];
    if (now.model == model && now.shown == shown) return;
    now.model = model;
    now.shown = shown;
    shop.asked.erase(thing);
}

bool HasSkin(int item) { return g.skins.end() != g.skins.find(item); }

void SeeSkin(ID3D11DeviceContext * context, int item) {
    if (g.failed || !g.device || !context || item <= 0) return;
    const ULONGLONG now = GetTickCount64();
    // Now and then: CS2 paints a skin a while after the weapon is there, and finer pictures come
    // later still. All that is drawn of it within one look belongs together.
    if (now >= g.nextSkin + 40 || item != g.skinOf) {
        if (now < g.nextSkin && item == g.skinOf) return;
        g.nextSkin = now + 700;
        g.skinOf = item;
    } else if (now >= g.nextSkin) return;
    ID3D11ShaderResourceView * views[16] = {};
    context->PSGetShaderResources(0, 16, views);
    ID3D11Texture2D * best = nullptr;
    DXGI_FORMAT bestFormat = DXGI_FORMAT_UNKNOWN;
    UINT most = 0;
    std::string seen;
    for (int i = 0; i < 16; i++) {
        if (!views[i]) continue;
        D3D11_SHADER_RESOURCE_VIEW_DESC desc;
        views[i]->GetDesc(&desc);
        ID3D11Resource * resource = nullptr;
        ID3D11Texture2D * texture = nullptr;
        if (D3D11_SRV_DIMENSION_TEXTURE2D == desc.ViewDimension) views[i]->GetResource(&resource);
        if (resource) resource->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&texture);
        Drop(resource);
        if (texture) {
            D3D11_TEXTURE2D_DESC is;
            texture->GetDesc(&is);
            char line[48];
            sprintf_s(line, " %d:%d %ux%u", i, (int)desc.Format, is.Width, is.Height);
            seen += line;
            // Colours are the only pictures on a weapon that are kept as they are seen.
            const bool colours = DXGI_FORMAT_BC7_UNORM_SRGB == desc.Format || DXGI_FORMAT_BC1_UNORM_SRGB == desc.Format || DXGI_FORMAT_BC3_UNORM_SRGB == desc.Format
                || DXGI_FORMAT_R8G8B8A8_UNORM_SRGB == desc.Format || DXGI_FORMAT_B8G8R8A8_UNORM_SRGB == desc.Format;
            if (colours && is.Width >= 256 && is.Height >= 256 && is.Width * is.Height > most) { most = is.Width * is.Height; Drop(best); best = texture; best->AddRef(); bestFormat = desc.Format; }
        }
        Drop(texture);
        Drop(views[i]);
    }
    static std::set<std::string> told;
    if (told.size() < 40 && told.insert(std::to_string(item) + seen).second) advancedfx::Message("AFXVR: what CS2 paints weapon %i with:%s%s\n", item, seen.empty() ? " nothing" : seen.c_str(), best ? "" : ", and no colours among it");
    if (!best) return;
    Things::Skin & skin = g.skins[item];
    if (skin.of != best) {
        ID3D11ShaderResourceView * view = nullptr;
        D3D11_SHADER_RESOURCE_VIEW_DESC desc = {};
        desc.Format = bestFormat;
        desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        desc.Texture2D.MipLevels = (UINT)-1;
        if (SUCCEEDED(g.device->CreateShaderResourceView(best, &desc, &view)) && view) {
            Drop(skin.view);
            Drop(skin.of);
            skin.view = view;
            skin.of = best;
            skin.of->AddRef();
            skin.linear = true;
        }
    }
    Drop(best);
}

bool FigureBuild(int thing, Figure & out) {
    if (!IsFigure(thing)) return false;
    Shop & shop = TheShop();
    std::lock_guard<std::mutex> lock(shop.mutex);
    const Figure & ready = shop.ready[MirvVrGear::kFigureCt == thing];
    if (!ready.which) return false;
    out = ready;
    return true;
}

int DepthProved() { return g_Proved.load(); }

unsigned LineSeen(AfxVrBarrel::Found out[2]) {
    std::lock_guard<std::mutex> lock(g_LineMutex);
    out[0] = g_Line[0];
    out[1] = g_Line[1];
    return g_LineCount;
}

bool PlacesOf(int item, MirvVrGear::GunPlaces & out) {
    const int thing = MirvVrGear::kWeapon + item;
    Shop & shop = TheShop();
    {
        std::lock_guard<std::mutex> lock(shop.mutex);
        const auto found = shop.known.find(thing);
        if (shop.known.end() != found) { out = found->second.places; return out.known; }
    }
    Ask(thing);
    return false;
}

bool HalfSize(int thing, float out[3]) {
    Shop & shop = TheShop();
    std::lock_guard<std::mutex> lock(shop.mutex);
    const auto i = shop.known.find(thing);
    if (shop.known.end() == i) return false;
    memcpy(out, i->second.half, sizeof(i->second.half));
    return true;
}

bool FromGame(int thing) {
    Shop & shop = TheShop();
    std::lock_guard<std::mutex> lock(shop.mutex);
    const auto i = shop.known.find(thing);
    return shop.known.end() != i && i->second.game;
}

bool Settled() {
    Shop & shop = TheShop();
    std::lock_guard<std::mutex> lock(shop.mutex);
    return !shop.busy && shop.wanted.empty() && shop.done.empty() && !shop.paintsAsked && !shop.folderChanged && !shop.paints && !g.uploading;
}

void Prepare() {
    static bool once = false;
    if (once) return;
    once = true;
    std::thread([] {
        Codes & codes = TheCodes();
        std::lock_guard<std::mutex> lock(codes.mutex);
        CompileAll(codes);
    }).detach();
}

bool Draw(ID3D11DeviceContext * context, ID3D11Texture2D * target, DXGI_FORMAT format, const Eye & eye, const Scene & scene, const Depth * depth) {
    if ((0 >= scene.count && !scene.body.thing) || g.failed || !context || !target) return false;
    if (D3D11_DEVICE_CONTEXT_IMMEDIATE != context->GetType()) return false;

    ID3D11Device * device = nullptr;
    target->GetDevice(&device);
    if (!device) return false;
    D3D11_TEXTURE2D_DESC desc = {};
    target->GetDesc(&desc);
    format = WithType(format);
    ID3D11DeviceContext1 * context1 = nullptr;
    ID3D11RenderTargetView * view = nullptr;
    const bool before = g_bInOwnDraw;
    g_bInOwnDraw = true;
    bool ok = Make(device) && MakeCanvases(device, desc.Width, desc.Height, format, scene.detail)
        && (SUCCEEDED(context->QueryInterface(__uuidof(ID3D11DeviceContext1), (void**)&context1)) || Fail("Direct3D 11.1", 0));
    if (ok) {
        D3D11_RENDER_TARGET_VIEW_DESC rtv = {};
        rtv.Format = format;
        rtv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
        HRESULT hr = device->CreateRenderTargetView(target, &rtv, &view);
        ok = SUCCEEDED(hr) || Fail("the picture", hr);
    }
    if (ok) {
        for (int i = 0; i < scene.count && i < kMostItems; i++) Ask(scene.items[i].thing);
        if (scene.body.thing) Ask(scene.body.thing);
        Upload(device);
        if (scene.indoors) UploadScore(device, context);
        ok = !g.failed;
    }
    if (ok && g.stuffs[0] && g.stuffs[1]) {
        ID3DDeviceContextState * theirs = nullptr;
        context1->SwapDeviceContextState(g.state, &theirs);

        if (g.stamp != scene.stamp || 0 == g.stamp) {
            // Once a frame, for both eyes.
            if (g.aroundFresh || 0 == g.looked++ % 3) LookAround(context, target, eye, scene.indoors);
            Shadows(context, scene);
            g.stamp = scene.stamp;
        }
        const bool behind = depth && (scene.behind || scene.line) && ReadWorld(device, context, *depth, eye, scene) && scene.behind;

        FrameConstants f = {};
        ToScreen(eye, f.screen);
        memcpy(f.eye, eye.at, sizeof(eye.at));
        f.eye[3] = !g.shadowSize ? 0.0f : scene.detail > 1 ? 2.0f : 1.0f;
        memcpy(f.sun, g.sun, sizeof(g.sun));
        f.sun[3] = 1.0f;
        f.sunColour[0] = 1.00f; f.sunColour[1] = 0.96f; f.sunColour[2] = 0.90f; f.sunColour[3] = 2.2f;
        memcpy(f.fromSun, g.fromSun, sizeof(f.fromSun));
        memcpy(f.fromSky, g.fromSky, sizeof(f.fromSky));
        memcpy(f.body, scene.middle, sizeof(scene.middle));
        f.body[3] = 1.0f;
        f.picture[0] = IsSrgb(format) ? 0.0f : 1.0f;
        f.picture[1] = 0.62f / g.shadowHalf;
        f.picture[2] = (float)desc.Width; f.picture[3] = (float)desc.Height;
        { float e[9]; Matrix(eye.turn, e); f.ahead[0] = -e[2]; f.ahead[1] = -e[5]; f.ahead[2] = -e[8]; f.ahead[3] = behind ? 1.0f : 0.0f; }
        const D3D11_VIEWPORT port = { 0.0f, 0.0f, (float)desc.Width, (float)desc.Height, 0.0f, 1.0f };
        ID3D11RenderTargetView * const onto = g.manyCount > 1 ? g.many.target : view;
        if (Write(context, g.frame, f)) {
            if (g.manyCount > 1) { const float clear[4] = {}; context->ClearRenderTargetView(g.many.target, clear); }
            context->ClearDepthStencilView(g.manyDepth.depth, D3D11_CLEAR_DEPTH, 1.0f, 0);
            context->OMSetRenderTargets(1, &onto, g.manyDepth.depth);
            context->OMSetBlendState(g.blend, nullptr, 0xffffffff);
            context->OMSetDepthStencilState(g.depth, 0);
            context->RSSetState(g.raster);
            context->RSSetViewports(1, &port);
            SetUpModels(context, g.vs);
            ID3D11ShaderResourceView * views[5] = { g.stuffs[0], g.stuffs[1], g.around[g.aroundNow].view, g.shadow[0].view, g.shadow[1].view };
            context->PSSetShaderResources(0, 5, views);
            if (behind) context->PSSetShaderResources(9, 1, &g.world.view);
            ID3D11SamplerState * const samplers[2] = { g.again, g.edge };
            context->PSSetSamplers(0, 2, samplers);
            DrawBody(context, scene, false);
            DrawItems(context, scene, &eye, false);

            if (g.manyCount > 1) {
                context->OMSetRenderTargets(0, nullptr, nullptr);
                context->ResolveSubresource(g.one.texture, 0, g.many.texture, 0, format);
                context->OMSetRenderTargets(1, &view, nullptr);
                context->OMSetDepthStencilState(g.noDepth, 0);
                context->IASetInputLayout(nullptr);
                context->VSSetShader(g.vsPicture, nullptr, 0);
                context->PSSetShader(g.psJoin, nullptr, 0);
                context->PSSetShaderResources(0, 1, &g.one.view);
                context->Draw(3, 0);
            }
        }
        // Nothing of the target stays bound in our state.
        ID3D11ShaderResourceView * none[10] = {};
        context->PSSetShaderResources(0, 10, none);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        ID3DDeviceContextState * ours = nullptr;
        context1->SwapDeviceContextState(theirs, &ours);
        Drop(theirs);
        Drop(ours);
    }
    g_bInOwnDraw = before;
    Drop(view);
    Drop(context1);
    device->Release();
    return ok;
}

void ShowScore(const std::vector<uint8_t> & rgba, int width, int height) {
    if (width <= 0 || height <= 0 || rgba.size() < (size_t)width * height * 4) return;
    std::lock_guard<std::mutex> lock(g_ScoreMutex);
    g_ScorePicture = rgba;
    g_ScoreWide = width; g_ScoreHigh = height;
    g_ScoreFresh = true;
}

bool KeepForMonitor(ID3D11DeviceContext * context, ID3D11Texture2D * eye) {
    if (g.failed || !context || !eye || D3D11_DEVICE_CONTEXT_IMMEDIATE != context->GetType()) return false;
    ID3D11Device * device = nullptr;
    eye->GetDevice(&device);
    if (!device) return false;
    D3D11_TEXTURE2D_DESC desc = {};
    eye->GetDesc(&desc);
    bool ok = Make(device) && 1 == desc.SampleDesc.Count;
    if (ok && (!g.keptView[0] || g.keptWidth != desc.Width || g.keptHeight != desc.Height || g.keptFormat != desc.Format)) {
        Drop(g.keptView[0]);
        Drop(g.keptView[1]);
        Drop(g.kept);
        g.keptWidth = desc.Width; g.keptHeight = desc.Height; g.keptFormat = desc.Format;
        desc.MipLevels = desc.ArraySize = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        desc.CPUAccessFlags = desc.MiscFlags = 0;
        D3D11_SHADER_RESOURCE_VIEW_DESC view = {};
        view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        view.Texture2D.MipLevels = 1;
        DXGI_FORMAT plain = WithType(desc.Format), colours = plain;
        switch (desc.Format) {
        case DXGI_FORMAT_R8G8B8A8_TYPELESS: case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
            desc.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS; plain = DXGI_FORMAT_R8G8B8A8_UNORM; colours = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB; break;
        case DXGI_FORMAT_B8G8R8A8_TYPELESS: case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
            desc.Format = DXGI_FORMAT_B8G8R8A8_TYPELESS; plain = DXGI_FORMAT_B8G8R8A8_UNORM; colours = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB; break;
        default: break;
        }
        ok = SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &g.kept));
        for (int i = 0; ok && i < 2; i++) { view.Format = i ? colours : plain; ok = SUCCEEDED(device->CreateShaderResourceView(g.kept, &view, &g.keptView[i])); }
        if (!ok) { Drop(g.keptView[0]); Drop(g.keptView[1]); Drop(g.kept); }
    }
    if (ok) context->CopySubresourceRegion(g.kept, 0, 0, 0, 0, eye, 0, nullptr);
    device->Release();
    return ok;
}

bool DrawOnMonitor(ID3D11DeviceContext * context, ID3D11Texture2D * window, const RECT & part) {
    const float wide = (float)(part.right - part.left), tall = (float)(part.bottom - part.top);
    if (g.failed || !g.state || !g.keptView[0] || !context || !window || !(wide >= 16.0f) || !(tall >= 16.0f)) return false;
    ID3D11Device * device = nullptr;
    window->GetDevice(&device);
    if (!device) return false;
    const bool same = device == g.device;
    D3D11_TEXTURE2D_DESC desc = {};
    window->GetDesc(&desc);
    D3D11_RENDER_TARGET_VIEW_DESC rtv = {};
    // Its numbers go across as they are, for both pictures are kept the way they are seen; a window
    // that turns light into colours by itself is given light.
    rtv.Format = WithType(desc.Format);
    rtv.ViewDimension = desc.SampleDesc.Count > 1 ? D3D11_RTV_DIMENSION_TEXTURE2DMS : D3D11_RTV_DIMENSION_TEXTURE2D;
    ID3D11RenderTargetView * view = nullptr;
    ID3D11DeviceContext1 * context1 = nullptr;
    const bool ok = same && SUCCEEDED(device->CreateRenderTargetView(window, &rtv, &view)) && SUCCEEDED(context->QueryInterface(__uuidof(ID3D11DeviceContext1), (void**)&context1));
    if (ok) {
        const bool before = g_bInOwnDraw;
        g_bInOwnDraw = true;
        ID3DDeviceContextState * theirs = nullptr, * ours = nullptr;
        context1->SwapDeviceContextState(g.state, &theirs);
        // As large as fills the part both ways; what stands over is cut off.
        const float scale = wide / (float)g.keptWidth > tall / (float)g.keptHeight ? wide / (float)g.keptWidth : tall / (float)g.keptHeight;
        const float w = scale * (float)g.keptWidth, h = scale * (float)g.keptHeight;
        const D3D11_VIEWPORT port = { (float)part.left + 0.5f * (wide - w), (float)part.top + 0.5f * (tall - h), w, h, 0.0f, 1.0f };
        context->OMSetRenderTargets(1, &view, nullptr);
        context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
        context->OMSetDepthStencilState(g.noDepth, 0);
        context->RSSetState(g.rasterCut);
        context->RSSetViewports(1, &port);
        context->RSSetScissorRects(1, &part);
        context->IASetInputLayout(nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(g.vsPicture, nullptr, 0);
        context->PSSetShader(g.psJoin, nullptr, 0);
        context->PSSetShaderResources(0, 1, &g.keptView[IsSrgb(rtv.Format) ? 1 : 0]);
        ID3D11SamplerState * const samplers[2] = { g.again, g.edge };
        context->PSSetSamplers(0, 2, samplers);
        context->Draw(3, 0);
        ID3D11ShaderResourceView * none = nullptr;
        context->PSSetShaderResources(0, 1, &none);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context1->SwapDeviceContextState(theirs, &ours);
        Drop(theirs);
        Drop(ours);
        g_bInOwnDraw = before;
    }
    Drop(view);
    Drop(context1);
    device->Release();
    return ok;
}

void Release() {
    Drop(g.scoreView);
    Drop(g.score);
    { std::lock_guard<std::mutex> lock(g_ScoreMutex); g_ScoreFresh = !g_ScorePicture.empty(); }
    Drop(g.rasterCut);
    Drop(g.keptView[0]);
    Drop(g.keptView[1]);
    Drop(g.kept);
    g.keptFormat = DXGI_FORMAT_UNKNOWN;
    for (auto & s : g.skins) { Drop(s.second.view); Drop(s.second.of); }
    g.skins.clear();
    g.nextSkin = 0;
    Drop(g.psGameLinear);
    for (auto & i : g.made) i.second.Free();
    g.made.clear();
    g.upload.Free();
    g.upload = OnCard();
    g.uploading.reset();
    Drop(g.vsBody); Drop(g.vsBodyShadow); Drop(g.psWorld); Drop(g.psWorldMany); Drop(g.layoutBody); Drop(g.bones);
    Drop(g.depthCopy); Drop(g.depthView); Drop(g.back); g.world.Free();
    for (auto & eye : g.asked) for (auto & a : eye) { Drop(a.back); a.busy = false; }
    g.depthDesc = D3D11_TEXTURE2D_DESC();
    g.backBusy = false;
    g.right = g.wrong = 0;
    g_Proved = 0;
    { Shop & shop = TheShop(); std::lock_guard<std::mutex> lock(shop.mutex); shop.ready[0].which = shop.ready[1].which = 0; }
    Drop(g.vs); Drop(g.vsShadow); Drop(g.vsPicture); Drop(g.psOwn); Drop(g.psGame); Drop(g.psJoin); Drop(g.psAround);
    Drop(g.layout); Drop(g.frame); Drop(g.item); Drop(g.aroundConstants);
    Drop(g.blend); Drop(g.depth); Drop(g.noDepth); Drop(g.raster); Drop(g.rasterShadow); Drop(g.again); Drop(g.edge); Drop(g.state);
    for (int i = 0; i < 2; i++) { Drop(g.stuffs[i]); g.around[i].Free(); g.shadow[i].Free(); }
    for (int i = 0; i < 4; i++) Drop(g.plain[i]);
    g.many.Free(); g.manyDepth.Free(); g.one.Free(); g.picture.Free();
    Drop(g.device);
    g.width = g.height = 0;
    g.manyCount = g.shadowSize = 0;
    g.stamp = 0;
    g.aroundFresh = true;
}

} // namespace MirvVrProps
