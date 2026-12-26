#pragma once

// A match against bots runs its server inside the player's own CS2. When the slide of a loaded
// gun is pulled again the round in it is gone, and that server has to know: this finds its copy
// of the gun in the player's own hand, so that its number of rounds can be lowered.
//
// It is only for the player's own gun and only on the player's own server. It lowers that one
// number and never raises it, and it reads nothing about anyone else. On a server anywhere else
// there is nothing here to find, and the number is that server's to change.
//
// Everything that is found has to agree with what the player's own game says about the same
// gun: its place in the list, its kind and whose it is. Anything that does not is an
// answer of "no", since after an update of CS2 all of this may lie somewhere else.
//
// Free of Windows and of CS2, so that it can be tried against a made-up one.

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace AfxVrOwnServer {

// Reads memory that may not be there. False, and nothing is known.
typedef bool (*Reader)(const void * from, void * to, size_t size);

typedef const unsigned char * Place;

template<class T> inline bool Get(Reader read, Place from, ptrdiff_t at, T & out) { return from && read(from + at, &out, sizeof(T)); }

// Whether a word of the game's is this one.
inline bool IsWord(Reader read, Place text, const char * word) {
    char got[64];
    const size_t size = strlen(word) + 1;
    return text && size <= sizeof(got) && read(text, got, size) && 0 == memcmp(got, word, size);
}

// ---------------------------------------------------------------------------------
// Where the fields are, asked of the game's own list of them (see HLAE's SchemaSystem.h)
// ---------------------------------------------------------------------------------

struct Wanted { const char * type, * field; ptrdiff_t at; bool found; };

// Looks each one up in the list that belongs to `module`. True if all of them were found.
inline bool FindFields(Reader read, Place schema, const char * module, Wanted * wanted, int count) {
    uint64_t scopes = 0;
    Place list = nullptr;
    if (!Get(read, schema, 0x190, scopes) || !Get(read, schema, 0x198, list) || 0 == scopes || scopes > 256) return false;
    for (int i = 0; i < count; i++) wanted[i].found = false;
    for (uint64_t s = 0; s < scopes; s++) {
        Place scope = nullptr, types = nullptr;
        uint16_t typeCount = 0;
        if (!Get(read, list, (ptrdiff_t)(8 * s), scope) || !scope || !IsWord(read, scope + 8, module)) continue;
        if (!Get(read, scope, 0x470, typeCount) || !Get(read, scope, 0x478, types)) continue;
        for (int t = 0; t < (int)typeCount; t++) {
            Place declared = nullptr, type = nullptr, name = nullptr, fields = nullptr;
            uint16_t fieldCount = 0;
            char is[40] = {};
            if (!Get(read, types, 24 * t + 16, declared) || !Get(read, declared, 0x20, type) || !Get(read, type, 8, name) || !name) continue;
            // By its first letters, before each of the wanted is looked at.
            if (!read(name, is, 4)) continue;
            bool may = false;
            for (int i = 0; i < count; i++) may = may || (!wanted[i].found && 0 == memcmp(is, wanted[i].type, 4));
            if (!may) continue;
            for (int i = 0; i < count; i++) {
                if (wanted[i].found || !IsWord(read, name, wanted[i].type)) continue;
                if (!Get(read, type, 0x24, fieldCount) || !Get(read, type, 0x30, fields)) continue;
                for (int f = 0; f < (int)fieldCount && !wanted[i].found; f++) {
                    Place fieldName = nullptr;
                    uint32_t at = 0;
                    if (!Get(read, fields, 32 * f, fieldName) || !IsWord(read, fieldName, wanted[i].field) || !Get(read, fields, 32 * f + 0x10, at) || at > 0x10000) continue;
                    wanted[i].at = (ptrdiff_t)at;
                    wanted[i].found = true;
                }
            }
        }
    }
    for (int i = 0; i < count; i++) if (!wanted[i].found) return false;
    return true;
}

// ---------------------------------------------------------------------------------
// The list of what is in a map. The player's side and the server have one each, alike.
// ---------------------------------------------------------------------------------

// A handle is a place in the list and a count of how often that place was used. A part of that
// count is all that every kind of it carries over the network.
const uint32_t kPlaceBits = 0x7fff, kSameBits = 0x1ffffff;
inline bool Same(uint32_t a, uint32_t b) { return 0xffffffffu != a && 0xffffffffu != b && 0 == ((a ^ b) & kSameBits); }

const int kChunks = 0x10;               // where the list of chunks begins
const int kEntityAt = 0, kHandleAt = 0x10;       // in an entry

struct Lists {
    int spacing = 0;                    // from one entry to the next
    int agreed = 0;

    // An entity on the player's side, whose entry is known: how far apart the entries are.
    void Learn(Reader read, Place list, Place entry, uint32_t handle) {
        const int n = (int)(handle & 511u);
        Place chunk = nullptr;
        uint32_t there = 0;
        if (0 == n || !entry || !Get(read, list, kChunks + 8 * (ptrdiff_t)((handle & kPlaceBits) >> 9), chunk) || !chunk || entry <= chunk) return;
        if (!Get(read, entry, kHandleAt, there) || !Same(there, handle)) return;
        const ptrdiff_t gap = entry - chunk;
        if (0 != gap % n) return;
        const ptrdiff_t each = gap / n;
        if (each < 0x40 || each > 0x100 || 0 != each % 8) return;
        if (each != spacing) { spacing = (int)each; agreed = 0; }
        if (agreed < 100) agreed++;
    }
    bool Known() const { return agreed >= 2; }

    // The entity in `list` with this handle, if it is that one and its entry says so too.
    Place Find(Reader read, Place list, uint32_t handle, ptrdiff_t entryAt, Place & entry) const {
        Place chunk = nullptr, entity = nullptr, back = nullptr;
        uint32_t there = 0;
        entry = nullptr;
        if (!Known() || !list || 0xffffffffu == handle) return nullptr;
        if (!Get(read, list, kChunks + 8 * (ptrdiff_t)((handle & kPlaceBits) >> 9), chunk) || !chunk) return nullptr;
        entry = chunk + (ptrdiff_t)spacing * (ptrdiff_t)(handle & 511u);
        if (!Get(read, entry, kHandleAt, there) || !Same(there, handle)) return nullptr;
        if (!Get(read, entry, kEntityAt, entity) || !entity || !Get(read, entity, entryAt, back) || back != entry) return nullptr;
        return entity;
    }
};

// Where things are in the server's copy of an entity, and where an entry keeps its kind's name.
struct Fields { ptrdiff_t entry = 0, clip = 0, owner = 0, item = 0, name = 0; bool known = false; };

// The gun in the player's own hand, as their own game has it.
struct Held { uint32_t pawn = 0xffffffffu, gun = 0xffffffffu; int item = 0; };

struct Found { Place gun = nullptr, pawn = nullptr; int clip = -1; };

// The server's copy of it. Every part of the answer is checked.
inline bool FindGun(Reader read, const Lists & lists, const Fields & fields, Place server, Place player, const Held & held, Found & out) {
    out = Found();
    if (!fields.known || !server || server == player || held.item <= 0) return false;
    Place entry = nullptr, pawnEntry = nullptr, name = nullptr;
    Place gun = lists.Find(read, server, held.gun, fields.entry, entry);
    Place pawn = lists.Find(read, server, held.pawn, fields.entry, pawnEntry);
    uint32_t owner = 0xffffffffu;
    uint16_t item = 0;
    int32_t clip = -1;
    if (!gun || !pawn || gun == pawn) return false;
    char kind[7];
    if (!Get(read, entry, fields.name, name) || !name || !read(name, kind, 7) || 0 != memcmp(kind, "weapon_", 7)) return false;
    if (!Get(read, gun, fields.owner, owner) || !Same(owner, held.pawn)) return false;
    if (!Get(read, gun, fields.item, item) || (int)item != held.item) return false;
    if (!Get(read, gun, fields.clip, clip) || clip < 0 || clip > 250) return false;
    out.gun = gun;
    out.pawn = pawn;
    out.clip = clip;
    return true;
}

// What an entity is told when one of its numbers has changed and is to be sent: CS2's own
// NetworkStateChangedData.
struct Changed {
    uint32_t one;
    uint32_t unused;
    int32_t count;
    uint32_t unused2;
    const uint32_t * fields;
    int32_t room, grow;
    const char * name, * file;
    int32_t line, element, path;
    int16_t none;
};
static_assert(0x40 == sizeof(Changed) && 0x10 == offsetof(Changed, fields) && 0x20 == offsetof(Changed, name) && 0x30 == offsetof(Changed, line) && 0x3c == offsetof(Changed, none), "as CS2 has it");

const int kStateChangedPlace = 28;      // in the entity's list of functions, on Windows

} // namespace AfxVrOwnServer
