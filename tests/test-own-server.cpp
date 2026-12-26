// Tests for MirvVrOwnServer.h: finding the server's copy of the gun in the player's hand, in a
// made-up CS2 whose memory is laid out as the real one's is.
#include <stdlib.h>
#include <map>
#include <vector>
#include <string>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrOwnServer.h"

using namespace AfxVrOwnServer;

// Only what was made here can be read, like the real thing: anything else is a "no".
static std::map<const unsigned char *, size_t> g_Blocks;
static int g_Reads = 0;
static bool Read(const void * from, void * to, size_t size) {
    g_Reads++;
    const unsigned char * p = (const unsigned char *)from;
    std::map<const unsigned char *, size_t>::const_iterator it = g_Blocks.upper_bound(p);
    if (it == g_Blocks.begin()) return false;
    --it;
    if (p + size > it->first + it->second) return false;
    memcpy(to, from, size);
    return true;
}
static unsigned char * Make(size_t size) {
    unsigned char * p = (unsigned char *)calloc(1, size);
    g_Blocks[p] = size;
    return p;
}
static unsigned char * Word(const char * text) { unsigned char * p = Make(strlen(text) + 1); memcpy(p, text, strlen(text) + 1); return p; }
template<class T> static void Put(unsigned char * at, ptrdiff_t offset, T value) { memcpy(at + offset, &value, sizeof(value)); }

struct Side {
    unsigned char * list, * chunk[64];
    int spacing, entry;
    Side(int each, int entryAt) : list(Make(0x400)), spacing(each), entry(entryAt) { memset(chunk, 0, sizeof(chunk)); }
    unsigned char * EntryOf(uint32_t handle) {
        const int c = (int)((handle & kPlaceBits) >> 9);
        if (!chunk[c]) { chunk[c] = Make((size_t)(spacing * 512)); Put(list, 0x10 + 8 * c, chunk[c]); }
        return chunk[c] + spacing * (int)(handle & 511u);
    }
    unsigned char * Add(uint32_t handle, const char * name, size_t size = 0x1200) {
        unsigned char * entity = Make(size), * e = EntryOf(handle);
        Put(e, 0, entity); Put(e, 0x10, handle); Put(e, 0x20, Word(name));
        Put(entity, entry, e);
        return entity;
    }
};

static uint32_t Handle(uint32_t place, uint32_t used) { return place | (used << 15); }

static unsigned char * Schema(const std::vector<std::vector<std::string> > & modules) {
    unsigned char * schema = Make(0x200), * list = Make(8 * modules.size() + 8);
    Put(schema, 0x190, (uint64_t)modules.size()); Put(schema, 0x198, list);
    for (size_t m = 0; m < modules.size(); m++) {
        if (modules[m].empty()) continue;                                       // a hole in the list
        unsigned char * scope = Make(0x480);
        Put(list, (ptrdiff_t)(8 * m), scope);
        memcpy(scope + 8, modules[m][0].c_str(), modules[m][0].size());
        const int types = (int)modules[m].size() - 1;
        unsigned char * entries = Make((size_t)(24 * types + 24));
        Put(scope, 0x470, (uint16_t)types); Put(scope, 0x478, entries);
        for (int t = 0; t < types; t++) {
            // "Type field:offset field:offset"
            std::vector<std::string> words;
            const std::string & line = modules[m][(size_t)t + 1];
            for (size_t p = 0; p < line.size();) { size_t e = line.find(' ', p); if (std::string::npos == e) e = line.size(); words.push_back(line.substr(p, e - p)); p = e + 1; }
            unsigned char * declared = Make(0x28), * type = Make(0x38), * fields = Make(32 * words.size());
            Put(entries, 24 * t + 16, declared); Put(declared, 0x20, type);
            Put(type, 8, Word(words[0].c_str())); Put(type, 0x24, (uint16_t)(words.size() - 1)); Put(type, 0x30, fields);
            for (size_t f = 1; f < words.size(); f++) {
                const size_t colon = words[f].find(':');
                Put(fields, (ptrdiff_t)(32 * (f - 1)), Word(words[f].substr(0, colon).c_str()));
                Put(fields, (ptrdiff_t)(32 * (f - 1) + 0x10), (uint32_t)atoi(words[f].c_str() + colon + 1));
            }
        }
    }
    return schema;
}

static void TestFields() {
    check::Case("the fields of the server's part, and not of the player's");
    std::vector<std::vector<std::string> > modules = {
        { "client.dll", "CEntityInstance m_pEntity:99", "CBaseEntity m_hOwnerEntity:98" }, {},
        { "server.dll", "CEntityComponent", "CEntityInstance m_iszPrivateVScripts:8 m_pEntity:16", "CBaseEntity m_iHealth:800 m_hOwnerEntity:1000 m_hOwnerEntityX:3",
          "CBasePlayerWeapon m_nNextPrimaryAttackTick:2000 m_iClip1:2500 m_iClip2:2504", "CBasePlayerWeaponVData m_iClip1:7" },
    };
    Wanted w[] = { { "CEntityInstance", "m_pEntity", 0, false }, { "CBasePlayerWeapon", "m_iClip1", 0, false }, { "CBaseEntity", "m_hOwnerEntity", 0, false } };
    const unsigned char * schema = Schema(modules);
    CHECK(FindFields(Read, schema, "server.dll", w, 3));
    CHECK(16 == w[0].at && 2500 == w[1].at && 1000 == w[2].at);
    Wanted gone[] = { { "CBasePlayerWeapon", "m_iClip1", 0, false }, { "CEconEntity", "m_AttributeManager", 0, false } };
    CHECK(!FindFields(Read, schema, "server.dll", gone, 2));
    CHECK(!FindFields(Read, schema, "engine2.dll", w, 3));
    CHECK(!FindFields(Read, nullptr, "server.dll", w, 3) && !FindFields(Read, Make(16), "server.dll", w, 3));
    // Rubbish in every place where a pointer or a count is looked for.
    for (int at = 0x190; at < 0x1a0; at++) { unsigned char * bad = Schema(modules); bad[at] = 0xee; FindFields(Read, bad, "server.dll", w, 3); }
}

static void TestGun() {
    check::Case("the gun in the hand, on a server in the same CS2");
    for (int spacing = 0x70; spacing <= 0x80; spacing += 8) {
        Side player(spacing, 0x10), server(spacing, 0x10);
        const uint32_t pawn = Handle(311, 77), gun = Handle(1201, 1500), controller = Handle(1, 3), bots = Handle(1202, 9), botGun = Handle(1300, 4);
        Fields f;
        f.entry = 0x10; f.clip = 0x900; f.owner = 0x400; f.item = 0x700; f.name = 0x20; f.known = true;
        unsigned char * mine = player.Add(pawn, "player"), * mineGun = player.Add(gun, "weapon_ak47"), * me = player.Add(controller, "cs_player_controller");
        (void)mine; (void)mineGun; (void)me;
        server.Add(controller, "cs_player_controller"); server.Add(pawn, "player"); server.Add(bots, "player");
        unsigned char * theirs = server.Add(gun, "weapon_ak47"), * bot = server.Add(botGun, "weapon_ak47");
        Put(theirs, f.clip, (int32_t)27); Put(theirs, f.owner, pawn); Put(theirs, f.item, (uint16_t)7);
        Put(bot, f.clip, (int32_t)30); Put(bot, f.owner, bots); Put(bot, f.item, (uint16_t)7);

        Lists lists;
        Held held; held.pawn = pawn; held.gun = gun; held.item = 7;
        Found found;
        CHECK(!FindGun(Read, lists, f, server.list, player.list, held, found));            // nothing learnt yet
        lists.Learn(Read, player.list, player.EntryOf(pawn), pawn);
        CHECK(!lists.Known());
        lists.Learn(Read, player.list, player.EntryOf(gun), gun);
        lists.Learn(Read, player.list, player.EntryOf(controller), controller);
        CHECK(lists.Known() && spacing == lists.spacing);
        CHECK(FindGun(Read, lists, f, server.list, player.list, held, found) && theirs == found.gun && 27 == found.clip);
        // A handle that has come over the network has lost the top of its count.
        held.gun = gun & 0x1ffffff; held.pawn = pawn & 0x1ffffff;
        CHECK(FindGun(Read, lists, f, server.list, player.list, held, found) && theirs == found.gun);

        // Everything that can differ, one at a time: no.
        Held other = held;
        other.gun = botGun; CHECK(!FindGun(Read, lists, f, server.list, player.list, other, found) && !found.gun);      // a bot's
        other = held; other.item = 16; CHECK(!FindGun(Read, lists, f, server.list, player.list, other, found));
        other = held; other.gun = Handle(1201, 1501); CHECK(!FindGun(Read, lists, f, server.list, player.list, other, found));
        other = held; other.gun = 0xffffffffu; CHECK(!FindGun(Read, lists, f, server.list, player.list, other, found));
        other = held; other.pawn = bots; CHECK(!FindGun(Read, lists, f, server.list, player.list, other, found));
        CHECK(!FindGun(Read, lists, f, player.list, player.list, held, found));             // its own list
        CHECK(!FindGun(Read, lists, f, nullptr, player.list, held, found));                 // a server somewhere else
        CHECK(!FindGun(Read, lists, f, Make(0x400), player.list, held, found));
        Fields moved = f; moved.clip += 4; Put(theirs, moved.clip, (int32_t)-1); CHECK(!FindGun(Read, lists, moved, server.list, player.list, held, found));
        moved = f; moved.entry += 8; CHECK(!FindGun(Read, lists, moved, server.list, player.list, held, found));
        moved = f; moved.known = false; CHECK(!FindGun(Read, lists, moved, server.list, player.list, held, found));
        Put(server.EntryOf(gun), 0x20, Word("prop_physics")); CHECK(!FindGun(Read, lists, f, server.list, player.list, held, found));
        Put(server.EntryOf(gun), 0x20, Word("weapon_ak47"));
        Put(theirs, f.clip, (int32_t)100000); CHECK(!FindGun(Read, lists, f, server.list, player.list, held, found));
        Put(theirs, f.clip, (int32_t)12);
        // The gun is gone and its memory with it.
        g_Blocks.erase(theirs);
        CHECK(!FindGun(Read, lists, f, server.list, player.list, held, found));
    }

    check::Case("entries that are not evenly spaced teach nothing");
    {
        Side s(0x78, 0x10);
        s.Add(Handle(311, 1), "player");
        Lists lists;
        lists.Learn(Read, s.list, s.EntryOf(Handle(311, 1)) + 8, Handle(311, 1));
        lists.Learn(Read, s.list, s.EntryOf(Handle(310, 1)), Handle(311, 1));
        lists.Learn(Read, s.list, nullptr, Handle(311, 1));
        lists.Learn(Read, nullptr, s.EntryOf(Handle(311, 1)), Handle(311, 1));
        lists.Learn(Read, s.list, s.EntryOf(Handle(512, 1)), Handle(512, 1));
        CHECK(!lists.Known());
    }
}

int main() {
    TestFields();
    TestGun();
    printf("\n%d checks, %d failures\n", check::Checks(), check::Failures());
    return check::Failures() ? 1 : 0;
}
