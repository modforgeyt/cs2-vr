#pragma once

// Reads CS2's own models out of the player's installed game: weapons for the belt, and the
// character for a body to look down at. Nothing of
// Valve's is in this project or its downloads: the files are opened where Steam put them, only
// read, and what comes out lives in memory for as long as the game runs.
//
// The formats are Valve's: a VPK package, a "resource" file of blocks, KeyValues3 inside them,
// vertex and index buffers packed with meshoptimizer and zstd, and textures the graphics card
// takes as they are. Learnt from ValveResourceFormat (MIT), whose authors worked them out;
// the code is ours. See THIRD-PARTY.md.
//
// A CS2 update can change any of it. So everything that is read is checked against its own
// size, nothing is trusted, and a model that does not come out whole is not used at all. No
// Windows and no Direct3D, so that it can be tested.

#include <stddef.h>
#include <stdint.h>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "MirvVrFigure.h"

namespace MirvVrModels {

typedef std::vector<uint8_t> Bytes;

// ---------------------------------------------------------------------------------
// KeyValues3, as a tree
// ---------------------------------------------------------------------------------

struct Kv {
    enum Type { kNull, kBool, kInt, kReal, kText, kList, kObject };
    Type type = kNull;
    int64_t number = 0;
    double real = 0.0;
    std::string text;
    std::vector<Kv> items;               // of a list or an object
    std::vector<std::string> names;      // of an object's items

    const Kv * Find(const char * name) const;
    const Kv & At(const char * name) const;          // an empty one if it is not there
    int64_t Int(int64_t otherwise = 0) const;
    double Real(double otherwise = 0.0) const;
};

bool ReadKv3(const uint8_t * data, size_t size, Kv & out);

// ---------------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------------

// A package: ..._dir.vpk and the numbered files beside it.
class Package {
public:
    // Only the names that begin with one of `folders` are remembered.
    bool Open(const std::string & dirFile, const std::vector<std::string> & folders);
    bool Has(const std::string & name) const;
    size_t SizeOf(const std::string & name) const;
    // The whole file, checked against its checksum, or its first `most` bytes.
    bool Read(const std::string & name, Bytes & out, size_t most = 0) const;
    size_t Count() const { return m_Files.size(); }
    std::vector<std::string> Names() const;
private:
    struct File { uint32_t crc, offset, length; uint16_t archive; Bytes preload; };
    std::map<std::string, File> m_Files;
    std::string m_Stem;                  // the path without "_dir.vpk"
    uint32_t m_DataAt = 0;               // in the _dir file
};

// Where the data lie in a "resource" file, for the kinds that are not read here.
bool ReadData(const Bytes & file, size_t & at, size_t & size);

// How a model asks for the files it names. `most` as above.
typedef std::function<bool(const std::string & name, Bytes & out, size_t most)> ReadFile;

// ---------------------------------------------------------------------------------
// What comes out
// ---------------------------------------------------------------------------------

// Formats that go to the card as they are.
enum PictureFormat { kNoPicture = 0, kBc1, kBc3, kBc4, kBc5, kBc7, kRgba8, kBgra8, kR8 };

struct Picture {
    PictureFormat format = kNoPicture;
    int width = 0, height = 0;
    std::vector<Bytes> mips;             // the largest first
};

int RowBytes(PictureFormat format, int width);
int RowCount(PictureFormat format, int height);

// The largest version that is no wider or higher than `most`, and all the smaller ones.
bool ReadPicture(const Bytes & file, int most, Picture & out);
// How much of the start of the file that needs. 0 if the start given does not say.
size_t PictureNeeds(const Bytes & start, int most);

struct Vertex {
    float at[3];         // inches, as in the game: x and y level, z up
    float out[3];
    float along[4];      // the tangent, and which way round the other one is
    float uv[2];
};

struct Material {
    std::string name, shader;
    std::string colour, normal, rough, occlusion;     // the files its pictures are in
};

struct Piece { int material; uint32_t start, count; };

// Of a character: where a bone begins while it stands with its arms out, in the model's inches.
struct Bone { std::string name; int parent; float at[3]; };
struct Weight { int bone[4]; float share[4]; };

struct Model {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Piece> pieces;
    std::vector<Material> materials;
    std::vector<Bone> bones;             // only if they were asked for,
    std::vector<Weight> weights;         // and then one for each of the vertices
    float lo[3], hi[3];
    bool hasMuzzle = false;
    float muzzle[3];                     // where the flash is
};

// `path` as in "weapons/models/ak47/weapon_rif_ak47.vmdl". The level of detail is 0 for the
// finest. `shown` says which of its bodies are drawn, one bit each, as CS2 keeps it for a thing
// that it draws itself: a weapon has an older one that older skins were painted for. 0 for the
// usual. False, with the reason, if any part of it is not as expected.
bool ReadModel(const ReadFile & read, const std::string & path, int detail, Model & out, std::string & why, bool bones = false, uint64_t shown = 0);
bool ReadMaterial(const Bytes & file, Material & out);

// Which way it lies. Turns and scales it to metres so that the front is along -z, up is y and
// its middle is at nought, which is how our own are made. False if it is not about `length`
// metres long, which means that something was misread.
enum Stance { kAlong, kStanding, kFlat };    // like a gun; like a grenade; like the bomb, its broad face to the front
bool Straighten(Model & model, float length, Stance stance, const float * likeForward, float usedForward[3]);

// A character as a figure that can be moved: its joints and its skin in metres, standing on the
// ground, looking along -z and as tall as CS2's camera is high. False if its bones are not the
// ones CS2's characters have.
bool Embody(Model & model, MirvVrFigure::Build & build, std::vector<MirvVrFigure::Skin> & skin, std::string & why);

// The model of each weapon, by CS2's own item number, and of its magazine. Null if it has none.
const char * WeaponModel(int item);
const char * MagazineModel(int item);

} // namespace MirvVrModels
