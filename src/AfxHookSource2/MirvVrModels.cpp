#include "MirvVrModels.h"

#include "meshoptimizer.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <fstream>

// The one function used of zstddeclib.c.
extern "C" size_t ZSTD_decompress(void * dst, size_t dstCapacity, const void * src, size_t compressedSize);
extern "C" unsigned ZSTD_isError(size_t code);

namespace MirvVrModels {
namespace {

const size_t kMostBytes = 64u << 20;         // no single part of a weapon is near this

// Reading with a check on every step. Once it runs out it stays out and gives noughts.
struct Reader {
    const uint8_t * p = nullptr;
    size_t left = 0;
    bool ok = true;
    Reader() {}
    Reader(const uint8_t * data, size_t size) : p(data), left(size) {}
    const uint8_t * Take(size_t n) {
        if (!ok || n > left) { ok = false; return nullptr; }
        const uint8_t * at = p;
        p += n;
        left -= n;
        return at;
    }
    template<class T> T Get() {
        T v = T();
        const uint8_t * at = Take(sizeof(T));
        if (at) memcpy(&v, at, sizeof(T));
        return v;
    }
    Reader Part(size_t n) { const uint8_t * at = Take(n); return at ? Reader(at, n) : Reader(); }
    void Align(size_t to, const uint8_t * from) { const size_t over = (size_t)(p - from) % to; if (over) Take(to - over); }
};

bool Lz4(const uint8_t * in, size_t inSize, Bytes & out, size_t outSize) {
    out.assign(outSize, 0);
    Reader r(in, inSize);
    size_t at = 0;
    while (r.left && r.ok) {
        const uint8_t token = r.Get<uint8_t>();
        size_t n = token >> 4;
        if (15 == n) for (uint8_t b = 255; 255 == b && r.ok;) { b = r.Get<uint8_t>(); n += b; }
        const uint8_t * plain = r.Take(n);
        if (!plain || n > outSize - at) return false;
        if (n) memcpy(&out[at], plain, n);
        at += n;
        if (!r.left) break;                    // the last run is only plain bytes
        const size_t back = r.Get<uint16_t>();
        size_t m = token & 15;
        if (15 == m) for (uint8_t b = 255; 255 == b && r.ok;) { b = r.Get<uint8_t>(); m += b; }
        m += 4;
        if (!r.ok || 0 == back || back > at || m > outSize - at) return false;
        for (size_t i = 0; i < m; i++, at++) out[at] = out[at - back];
    }
    return r.ok && at == outSize;
}

bool Zstd(const uint8_t * in, size_t inSize, Bytes & out, size_t outSize, size_t * wrote = nullptr) {
    out.assign(outSize, 0);
    const size_t n = ZSTD_decompress(out.data(), outSize, in, inSize);
    if (ZSTD_isError(n) || n > outSize) return false;
    if (wrote) { *wrote = n; return true; }
    return n == outSize;
}

uint32_t Crc(uint32_t crc, const uint8_t * p, size_t n) {
    static uint32_t table[256];
    static const bool made = [] {
        for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1; table[i] = c; }
        return true;
    }();
    (void)made;
    crc = ~crc;
    for (size_t i = 0; i < n; i++) crc = table[(crc ^ p[i]) & 255] ^ (crc >> 8);
    return ~crc;
}

// ---------------------------------------------------------------------------------
// KeyValues3
// ---------------------------------------------------------------------------------

struct Lanes { Reader one, two, four, eight; };

struct Kv3 {
    int version = 0;
    Reader types, lengths;
    std::vector<std::string> strings;
    Lanes own, first;
    Lanes * lane = nullptr, * aside = nullptr;
    size_t made = 0;                          // values so far, against a file that never ends

    int Type() {
        uint8_t b = types.Get<uint8_t>();
        if (version >= 3) {
            if (b & 0x80) types.Get<uint8_t>();
            if (b & 0x40) types.Get<uint8_t>();
            return b & 0x3f;
        }
        if (b & 0x80) types.Get<uint8_t>();
        return b & 0x7f;
    }
    std::string String(int id) const { return id >= 0 && (size_t)id < strings.size() ? strings[id] : std::string(); }
    static void Whole(Kv & v, int64_t n) { v.type = Kv::kInt; v.number = n; v.real = (double)n; }
    static void Broken(Kv & v, double d) { v.type = Kv::kReal; v.real = d; v.number = d > -9e18 && d < 9e18 ? (int64_t)d : 0; }
    static void Yes(Kv & v, bool b) { v.type = Kv::kBool; v.number = b; v.real = b; }

    bool Value(int type, Lanes & from, Kv & v, int depth) {
        if (++made > 4000000 || depth > 60) return false;
        switch (type) {
        case 1: v.type = Kv::kNull; return true;
        case 2: Yes(v, 0 != from.one.Get<uint8_t>()); return from.one.ok;
        case 3: Whole(v, from.eight.Get<int64_t>()); return from.eight.ok;
        case 4: Whole(v, (int64_t)from.eight.Get<uint64_t>()); return from.eight.ok;
        case 5: Broken(v, from.eight.Get<double>()); return from.eight.ok;
        case 6: v.type = Kv::kText; v.text = String(lane->four.Get<int32_t>()); return lane->four.ok;
        case 7:                                // loose bytes: nothing here needs them
            v.type = Kv::kNull;
            if (version < 2) { const int32_t n = lane->four.Get<int32_t>(); if (n > 0) lane->one.Take((size_t)n); return lane->four.ok && lane->one.ok; }
            return true;
        case 8: {
            const int32_t n = lane->four.Get<int32_t>();
            if (!lane->four.ok || n < 0 || (size_t)n > types.left) return false;
            v.type = Kv::kList;
            v.items.resize((size_t)n);
            for (int32_t i = 0; i < n; i++) { const int t = Type(); if (!types.ok || !Value(t, *lane, v.items[i], depth + 1)) return false; }
            return true;
        }
        case 9: {
            const int32_t n = version >= 5 ? lengths.Get<int32_t>() : lane->four.Get<int32_t>();
            if (!lengths.ok || !lane->four.ok || n < 0 || (size_t)n > types.left) return false;
            v.type = Kv::kObject;
            v.items.resize((size_t)n);
            v.names.resize((size_t)n);
            for (int32_t i = 0; i < n; i++) {
                const int t = Type();
                v.names[i] = String(lane->four.Get<int32_t>());
                if (!types.ok || !lane->four.ok || !Value(t, *lane, v.items[i], depth + 1)) return false;
            }
            return true;
        }
        case 10: case 24: case 25: {
            const int64_t n = 10 == type ? (int64_t)lane->four.Get<int32_t>() : (int64_t)lane->one.Get<uint8_t>();
            const int t = Type();
            if (!types.ok || !lane->four.ok || !lane->one.ok || n < 0 || n > 4000000) return false;
            Lanes & each = 25 == type ? *aside : *lane;
            v.type = Kv::kList;
            v.items.reserve((size_t)(n < 4096 ? n : 4096));
            for (int64_t i = 0; i < n; i++) { v.items.emplace_back(); if (!Value(t, each, v.items.back(), depth + 1)) return false; }
            return true;
        }
        case 11: Whole(v, from.four.Get<int32_t>()); return from.four.ok;
        case 12: Whole(v, from.four.Get<uint32_t>()); return from.four.ok;
        case 13: Yes(v, true); return true;
        case 14: Yes(v, false); return true;
        case 15: case 26: Whole(v, 0); return true;
        case 16: case 27: Whole(v, 1); return true;
        case 17: Broken(v, 0.0); return true;
        case 18: Broken(v, 1.0); return true;
        case 19: Broken(v, from.four.Get<float>()); return from.four.ok;
        case 20: Whole(v, from.two.Get<int16_t>()); return from.two.ok;
        case 21: Whole(v, from.two.Get<uint16_t>()); return from.two.ok;
        case 22: Whole(v, from.one.Get<int8_t>()); return from.one.ok;
        case 23: Whole(v, from.one.Get<uint8_t>()); return from.one.ok;
        }
        return false;
    }
};

bool Unpack(int how, Reader & from, size_t packed, size_t plain, Bytes & out) {
    if (plain > kMostBytes) return false;
    if (0 == how) { const uint8_t * at = from.Take(plain); if (!at) return false; out.assign(at, at + plain); return true; }
    const uint8_t * at = from.Take(packed);
    if (!at) return false;
    if (0 == packed && 0 == plain) { out.clear(); return true; }
    return 1 == how ? Lz4(at, packed, out, plain) : 2 == how ? Zstd(at, packed, out, plain) : false;
}

bool Split(Reader & r, const uint8_t * start, int32_t ones, int32_t twos, int32_t fours, int32_t eights, Lanes & out) {
    if (ones < 0 || twos < 0 || fours < 0 || eights < 0) return false;
    if (ones) out.one = r.Part((size_t)ones);
    if (twos) { r.Align(2, start); out.two = r.Part((size_t)twos * 2); }
    if (fours) { r.Align(4, start); out.four = r.Part((size_t)fours * 4); }
    if (eights) { r.Align(8, start); out.eight = r.Part((size_t)eights * 8); }
    return r.ok;
}

bool Strings(Reader & from, int32_t count, std::vector<std::string> & out) {
    if (count < 0 || (size_t)count > from.left) return false;
    out.reserve((size_t)count);
    for (int32_t i = 0; i < count; i++) {
        const void * end = memchr(from.p, 0, from.left);
        if (!end) return false;
        const size_t n = (size_t)((const uint8_t *)end - from.p);
        out.emplace_back((const char *)from.p, n);
        from.Take(n + 1);
    }
    return true;
}

} // namespace

const Kv * Kv::Find(const char * name) const {
    for (size_t i = 0; i < names.size(); i++) if (names[i] == name) return &items[i];
    return nullptr;
}
const Kv & Kv::At(const char * name) const { static const Kv none; const Kv * v = Find(name); return v ? *v : none; }
int64_t Kv::Int(int64_t otherwise) const { return kBool == type || kInt == type || kReal == type ? number : otherwise; }
double Kv::Real(double otherwise) const { return kBool == type || kInt == type || kReal == type ? real : otherwise; }

bool ReadKv3(const uint8_t * data, size_t size, Kv & out) {
    out = Kv();
    Reader r(data, size);
    const uint32_t magic = r.Get<uint32_t>();
    const int version = (int)(magic & 255);
    if (0x4b563300u != (magic & 0xffffff00u) || version < 1 || version > 5) return false;
    r.Take(16);                                // which format, always the same one
    const uint32_t how = r.Get<uint32_t>();
    int32_t ones, twos = 0, fours, eights, typeCount = 0, total, packed, blobs = 0, blobBytes = 0;
    int32_t plain1 = 0, packed1 = 0, plain2 = 0, packed2 = 0, ones2 = 0, twos2 = 0, fours2 = 0, eights2 = 0, objects2 = 0;
    if (1 == version) {
        ones = r.Get<int32_t>(); fours = r.Get<int32_t>(); eights = r.Get<int32_t>(); total = r.Get<int32_t>();
        packed = (int32_t)r.left;
    } else {
        if (0 != r.Get<uint16_t>()) return false;      // packed with a dictionary we do not have
        r.Get<uint16_t>();
        ones = r.Get<int32_t>(); fours = r.Get<int32_t>(); eights = r.Get<int32_t>(); typeCount = r.Get<int32_t>();
        r.Get<uint32_t>();
        total = r.Get<int32_t>(); packed = r.Get<int32_t>(); blobs = r.Get<int32_t>(); blobBytes = r.Get<int32_t>();
    }
    if (version >= 4) { twos = r.Get<int32_t>(); r.Get<int32_t>(); }
    if (version >= 5) {
        plain1 = r.Get<int32_t>(); packed1 = r.Get<int32_t>(); plain2 = r.Get<int32_t>(); packed2 = r.Get<int32_t>();
        ones2 = r.Get<int32_t>(); twos2 = r.Get<int32_t>(); fours2 = r.Get<int32_t>(); eights2 = r.Get<int32_t>();
        r.Get<int32_t>(); objects2 = r.Get<int32_t>(); r.Get<int32_t>(); r.Get<int32_t>();
    } else {
        plain1 = total;
        packed1 = packed;
    }
    if (!r.ok || plain1 < 0 || packed1 < 0 || plain2 < 0 || packed2 < 0 || typeCount < 0 || blobs < 0 || blobBytes < 0 || objects2 < 0) return false;

    // Before version 5 zstd packs the loose bytes along with the rest.
    Bytes one, two;
    if (!Unpack((int)how, r, (size_t)packed1, (size_t)plain1 + (version < 5 && 2 == how ? (size_t)blobBytes : 0), one)) return false;
    Reader b(one.data(), std::min(one.size(), (size_t)plain1));
    Kv3 k;
    k.version = version;
    if (!Split(b, one.data(), ones, twos, fours, eights, k.first)) return false;
    const int32_t count = k.first.four.Get<int32_t>();
    if (!k.first.four.ok) return false;
    if (version >= 5) {
        if (!Strings(k.first.one, count, k.strings)) return false;
        if (!Unpack((int)how, r, (size_t)packed2, (size_t)plain2, two)) return false;
        Reader c(two.data(), two.size());
        k.lengths = c.Part((size_t)objects2 * 4);
        if (!Split(c, two.data(), ones2, twos2, fours2, eights2, k.own)) return false;
        k.types = c.Part((size_t)typeCount);
        if (!c.ok) return false;
        k.lane = &k.own;
        k.aside = &k.first;
    } else {
        if (0 == eights) b.Align(8, one.data());
        const uint8_t * from = b.p;
        if (!b.ok || !Strings(b, count, k.strings)) return false;
        const int64_t used = (int64_t)(b.p - from), n = 1 == version ? (int64_t)b.left - 4 : (int64_t)typeCount - used;
        if (n < 0) return false;
        k.types = b.Part((size_t)n);
        if (!b.ok) return false;
        k.lane = k.aside = &k.first;
    }
    const int type = k.Type();
    return k.types.ok && k.Value(type, *k.lane, out, 0);
}

// ---------------------------------------------------------------------------------
// The package
// ---------------------------------------------------------------------------------

namespace {
std::ifstream OpenFile(const std::string & name) {
#ifdef _WIN32
    // Steam's folder can have any letters in its name.
    std::wstring wide;
    for (size_t i = 0; i < name.size();) {
        uint32_t c = (uint8_t)name[i++];
        int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
        if (more) c &= 0x3fu >> more;
        for (; more && i < name.size(); more--) c = (c << 6) | ((uint8_t)name[i++] & 0x3f);
        if (c > 0xffff) { c -= 0x10000; wide.push_back((wchar_t)(0xd800 + (c >> 10))); c = 0xdc00 + (c & 0x3ff); }
        wide.push_back((wchar_t)c);
    }
    return std::ifstream(wide.c_str(), std::ios::binary);
#else
    return std::ifstream(name.c_str(), std::ios::binary);
#endif
}

bool ReadAt(const std::string & name, uint64_t at, size_t n, uint8_t * out) {
    std::ifstream f = OpenFile(name);
    return f && f.seekg((std::streamoff)at) && f.read((char *)out, (std::streamsize)n) && (size_t)f.gcount() == n;
}
} // namespace

bool Package::Open(const std::string & dirFile, const std::vector<std::string> & folders) {
    m_Files.clear();
    const std::string tail = "_dir.vpk";
    if (dirFile.size() <= tail.size() || 0 != dirFile.compare(dirFile.size() - tail.size(), tail.size(), tail)) return false;
    m_Stem = dirFile.substr(0, dirFile.size() - tail.size());

    uint32_t head[7] = {};
    if (!ReadAt(dirFile, 0, 12, (uint8_t *)head) || 0x55aa1234u != head[0] || (1 != head[1] && 2 != head[1])) return false;
    const uint32_t start = 2 == head[1] ? 28 : 12;
    if (head[2] > kMostBytes) return false;
    Bytes tree(head[2]);
    if (tree.empty() || !ReadAt(dirFile, start, tree.size(), tree.data())) return false;
    m_DataAt = start + head[2];

    Reader r(tree.data(), tree.size());
    auto word = [&r](std::string & out) {
        const void * end = r.ok && r.left ? memchr(r.p, 0, r.left) : nullptr;
        if (!end) { r.ok = false; return false; }
        const size_t n = (size_t)((const uint8_t *)end - r.p);
        out.assign((const char *)r.p, n);
        r.Take(n + 1);
        return n > 0;
    };
    std::string ext, path, name;
    while (word(ext)) while (word(path)) {
        bool ours = folders.empty();
        for (size_t i = 0; i < folders.size() && !ours; i++) ours = 0 == path.compare(0, folders[i].size(), folders[i]);
        while (word(name)) {
            File f;
            f.crc = r.Get<uint32_t>();
            const uint16_t before = r.Get<uint16_t>();
            f.archive = r.Get<uint16_t>();
            f.offset = r.Get<uint32_t>();
            f.length = r.Get<uint32_t>();
            if (0xffff != r.Get<uint16_t>()) r.ok = false;
            const uint8_t * p = r.Take(before);
            if (!r.ok) break;
            if (!ours) continue;
            f.preload.assign(p, p + before);
            m_Files[(" " == path ? std::string() : path + "/") + name + (" " == ext ? std::string() : "." + ext)] = f;
        }
    }
    if (!r.ok) m_Files.clear();
    return r.ok;
}

std::vector<std::string> Package::Names() const {
    std::vector<std::string> out;
    for (const auto & file : m_Files) out.push_back(file.first);
    return out;
}

bool Package::Has(const std::string & name) const { return m_Files.end() != m_Files.find(name); }

size_t Package::SizeOf(const std::string & name) const {
    const auto i = m_Files.find(name);
    return m_Files.end() == i ? 0 : i->second.preload.size() + i->second.length;
}

bool Package::Read(const std::string & name, Bytes & out, size_t most) const {
    out.clear();
    const auto i = m_Files.find(name);
    if (m_Files.end() == i) return false;
    const File & f = i->second;
    const size_t whole = f.preload.size() + f.length;
    if (whole > kMostBytes) return false;
    const size_t want = most && most < whole ? most : whole;
    out = f.preload;
    if (out.size() > want) out.resize(want);
    const size_t had = out.size();
    if (want > had) {
        out.resize(want);
        const bool inside = 0x7fff == f.archive;
        char number[16];
        snprintf(number, sizeof(number), "_%03u.vpk", (unsigned)f.archive);
        if (!ReadAt(m_Stem + (inside ? "_dir.vpk" : number), (uint64_t)f.offset + (inside ? m_DataAt : 0), want - had, &out[had])) { out.clear(); return false; }
    }
    if (want == whole && Crc(0, out.data(), out.size()) != f.crc) { out.clear(); return false; }
    return true;
}

// ---------------------------------------------------------------------------------
// The resource file
// ---------------------------------------------------------------------------------

namespace {

struct Block { char kind[5]; size_t at, size; };

bool ReadBlocks(const Bytes & file, std::vector<Block> & out, bool startOnly = false) {
    out.clear();
    Reader r(file.data(), file.size());
    r.Get<uint32_t>();
    const uint16_t header = r.Get<uint16_t>();
    r.Get<uint16_t>();
    const uint32_t offset = r.Get<uint32_t>(), count = r.Get<uint32_t>();
    if (!r.ok || 12 != header || count > 256 || offset < 8) return false;
    r.Take(offset - 8);
    for (uint32_t i = 0; i < count; i++) {
        Block b = {};
        const uint8_t * kind = r.Take(4);
        if (!kind) return false;
        memcpy(b.kind, kind, 4);
        const size_t here = (size_t)(r.p - file.data());
        b.at = here + r.Get<uint32_t>();
        b.size = r.Get<uint32_t>();
        if (!r.ok || (!startOnly && (b.at > file.size() || b.size > file.size() - b.at))) return false;
        out.push_back(b);
    }
    return true;
}

const Block * Named(const std::vector<Block> & blocks, const char * kind) {
    for (size_t i = 0; i < blocks.size(); i++) if (0 == strcmp(blocks[i].kind, kind)) return &blocks[i];
    return nullptr;
}

bool Tree(const Bytes & file, const Block * block, Kv & out) { return block && ReadKv3(file.data() + block->at, block->size, out); }

// --- pictures ---

struct PictureHead {
    int width = 0, height = 0, mips = 0;
    PictureFormat format = kNoPicture;
    int how = 0;                               // how the levels are packed: 0, 1 lz4, 2 zstd
    std::vector<uint32_t> sizes;               // of each packed level
    size_t dataAt = 0;
};

bool ReadPictureHead(const Bytes & file, PictureHead & h) {
    std::vector<Block> blocks;
    if (!ReadBlocks(file, blocks, true)) return false;
    const Block * data = Named(blocks, "DATA");
    if (!data || data->at > file.size() || data->size > file.size() - data->at) return false;
    h.dataAt = data->at + data->size;
    Reader r(file.data() + data->at, data->size);
    if (1 != r.Get<uint16_t>()) return false;
    const uint16_t flags = r.Get<uint16_t>();
    r.Take(16);
    h.width = r.Get<uint16_t>();
    h.height = r.Get<uint16_t>();
    const uint16_t deep = r.Get<uint16_t>();
    const uint8_t format = r.Get<uint8_t>();
    h.mips = r.Get<uint8_t>();
    r.Get<uint32_t>();
    const uint8_t * extraFrom = r.p;
    const uint32_t extraAt = r.Get<uint32_t>(), extras = r.Get<uint32_t>();
    // Not a cube, a volume or an array, which nothing on a gun is.
    if (!r.ok || deep > 1 || 0 != (flags & (0x0010 | 0x0020 | 0x0040 | 0x0100)) || h.width < 1 || h.height < 1 || h.width > 16384 || h.height > 16384 || h.mips < 1 || h.mips > 15) return false;
    switch (format) {
    case 1: h.format = kBc1; break;
    case 2: h.format = kBc3; break;
    case 3: case 33: h.format = kR8; break;
    case 4: h.format = kRgba8; break;
    case 20: h.format = kBc7; break;
    case 21: h.format = kBc5; break;
    case 27: h.format = kBc4; break;
    case 28: h.format = kBgra8; break;
    default: return false;
    }
    if (extras > 16) return false;
    Reader e(file.data() + data->at, data->size);
    e.Take((size_t)(extraFrom - e.p));
    e.Take(extraAt);
    for (uint32_t i = 0; i < extras && e.ok; i++) {
        const uint32_t kind = e.Get<uint32_t>();
        const uint8_t * from = e.p;
        const uint32_t at = e.Get<uint32_t>();
        e.Get<uint32_t>();
        if (4 != kind) continue;
        Reader m(from, (size_t)(file.data() + data->at + data->size - from));
        m.Take(at);                            // `size` covers these three alone, not the list
        h.how = (int)m.Get<uint32_t>();
        const uint8_t * listFrom = m.p;
        const uint32_t list = m.Get<uint32_t>(), count = m.Get<uint32_t>();
        if (!m.ok || h.how > 2 || count > 32) return false;
        Reader l(listFrom, (size_t)(m.p + m.left - listFrom));
        l.Take(list);
        for (uint32_t k = 0; k < count; k++) h.sizes.push_back(l.Get<uint32_t>());
        if (!l.ok || (h.how && (int)count < h.mips)) return false;
    }
    return e.ok;
}

size_t LevelBytes(const PictureHead & h, int level) {
    return (size_t)RowBytes(h.format, std::max(1, h.width >> level)) * (size_t)RowCount(h.format, std::max(1, h.height >> level));
}
size_t StoredBytes(const PictureHead & h, int level) {
    const size_t plain = LevelBytes(h, level);
    return h.how ? std::min((size_t)h.sizes[level], plain) : plain;
}
int FirstLevel(const PictureHead & h, int most) {
    int level = 0;
    while (level + 1 < h.mips && (h.width >> level > most || h.height >> level > most)) level++;
    return level;
}

} // namespace

int RowBytes(PictureFormat format, int width) {
    switch (format) {
    case kBc1: case kBc4: return (width + 3) / 4 * 8;
    case kBc3: case kBc5: case kBc7: return (width + 3) / 4 * 16;
    case kRgba8: case kBgra8: return width * 4;
    case kR8: return width;
    default: return 0;
    }
}
int RowCount(PictureFormat format, int height) { return kRgba8 == format || kBgra8 == format || kR8 == format ? height : (height + 3) / 4; }

size_t PictureNeeds(const Bytes & start, int most) {
    PictureHead h;
    if (!ReadPictureHead(start, h)) return 0;
    size_t n = h.dataAt;
    for (int level = h.mips - 1; level >= FirstLevel(h, most); level--) n += StoredBytes(h, level);
    return n;
}

bool ReadPicture(const Bytes & file, int most, Picture & out) {
    out = Picture();
    PictureHead h;
    if (!ReadPictureHead(file, h)) return false;
    const int first = FirstLevel(h, most);
    std::vector<Bytes> mips((size_t)(h.mips - first));
    // The smallest is stored first.
    Reader r(file.data() + h.dataAt, file.size() - h.dataAt);
    for (int level = h.mips - 1; level >= first; level--) {
        const size_t plain = LevelBytes(h, level), stored = StoredBytes(h, level);
        const uint8_t * at = r.Take(stored);
        if (!at || plain > kMostBytes) return false;
        Bytes & to = mips[(size_t)(level - first)];
        if (0 == h.how || stored >= plain) to.assign(at, at + plain);
        else if (!(1 == h.how ? Lz4(at, stored, to, plain) : Zstd(at, stored, to, plain))) return false;
    }
    out.format = h.format;
    out.width = std::max(1, h.width >> first);
    out.height = std::max(1, h.height >> first);
    // The card wants whole blocks at the top.
    if (out.format != kRgba8 && out.format != kBgra8 && out.format != kR8 && (out.width % 4 || out.height % 4)) return false;
    out.mips.swap(mips);
    return true;
}

// ---------------------------------------------------------------------------------
// The material
// ---------------------------------------------------------------------------------

bool ReadMaterial(const Bytes & file, Material & out) {
    std::vector<Block> blocks;
    if (!ReadBlocks(file, blocks)) return false;
    Kv data;
    if (Tree(file, Named(blocks, "DATA"), data)) {
        out.shader = data.At("m_shaderName").text;
        const Kv & pictures = data.At("m_textureParams");
        for (size_t i = 0; i < pictures.items.size(); i++) {
            const std::string & name = pictures.items[i].At("m_name").text, & value = pictures.items[i].At("m_pValue").text;
            if (value.empty()) continue;
            if ("g_tColor" == name || ("g_tColor1" == name && out.colour.empty())) out.colour = value;
            else if ("g_tNormal" == name || ("g_tNormal1" == name && out.normal.empty())) out.normal = value;
            else if ("g_tMetalness" == name || "g_tRoughness" == name) out.rough = value;
            else if ("g_tAmbientOcclusion" == name) out.occlusion = value;
        }
    } else if (const Block * refs = Named(blocks, "RERL")) {
        // An older kind of file. The names it refers to are in the open, and say what they are.
        Reader r(file.data() + refs->at, refs->size);
        const uint8_t * from = r.p;
        const uint32_t at = r.Get<uint32_t>(), count = r.Get<uint32_t>();
        if (!r.ok || count > 1000) return false;
        Reader l(from, refs->size);
        l.Take(at);
        for (uint32_t i = 0; i < count; i++) {
            l.Take(8);
            const uint8_t * here = l.p;
            const uint64_t to = l.Get<uint64_t>();
            if (!l.ok) return false;
            const size_t start = (size_t)(here - from);
            if (to >= refs->size - start) return false;
            const char * name = (const char *)here + to;
            const void * end = memchr(name, 0, refs->size - start - (size_t)to);
            if (!end) return false;
            const std::string value(name);
            if (value.size() < 5 || 0 != value.compare(value.size() - 5, 5, ".vtex")) continue;
            const size_t slash = value.rfind('/');
            const std::string leaf = std::string::npos == slash ? value : value.substr(slash + 1);
            const auto has = [&leaf](const char * w) { return std::string::npos != leaf.find(w); };
            if (has("mask")) continue;
            if (has("color") && out.colour.empty()) out.colour = value;
            else if (has("normal") && out.normal.empty()) out.normal = value;
            else if ((has("rough") || has("metalness")) && out.rough.empty()) out.rough = value;
            else if ((has("_ao_") || has("ambientocclusion")) && out.occlusion.empty()) out.occlusion = value;
        }
    }
    return !out.colour.empty();
}

// ---------------------------------------------------------------------------------
// The model
// ---------------------------------------------------------------------------------

namespace {

struct Field { std::string name; int index, format, offset; };
struct Buffer { Bytes data; uint32_t count = 0, stride = 0; std::vector<Field> fields; };

enum { kFloat4 = 2, kFloat3 = 6, kHalf4 = 10, kWide4 = 12, kFloat2 = 16, kByte4 = 28, kIndex4 = 30, kHalf2 = 34, kUnorm2 = 35, kSnorm2 = 37, kUint = 42 };   // DXGI's numbers

bool UnpackBuffer(Buffer & b, const uint8_t * at, size_t size, bool vertices, bool zstd, bool mesh) {
    const size_t plain = (size_t)b.count * b.stride;
    if (0 == b.stride || b.stride > 256 || plain > kMostBytes) return false;
    Bytes open;
    if (zstd) {
        size_t n = 0;
        if (size && !Zstd(at, size, open, std::max(plain + 65536, (size_t)1), &n)) return false;
        at = open.data();
        size = n;
    }
    if (!mesh) {
        if (size < plain) return false;
        b.data.assign(at, at + plain);
        return true;
    }
    b.data.assign(plain, 0);
    if (0 == b.count) return true;
    if (vertices) return 0 == b.stride % 4 && 0 == meshopt_decodeVertexBuffer(b.data.data(), b.count, b.stride, at, size);
    return (2 == b.stride || 4 == b.stride) && 0 == b.count % 3 && 0 == meshopt_decodeIndexBuffer(b.data.data(), b.count, b.stride, at, size);
}

std::string Upper(std::string s) { for (size_t i = 0; i < s.size(); i++) if (s[i] >= 'a' && s[i] <= 'z') s[i] -= 32; return s; }

// As they are written now: each buffer in a block of its own.
bool ReadBuffer(const Bytes & file, const std::vector<Block> & blocks, const Kv & k, bool vertices, Buffer & b) {
    b.count = (uint32_t)k.At("m_nElementCount").Int();
    b.stride = (uint32_t)k.At("m_nElementSizeInBytes").Int();
    const Kv & fields = k.At("m_inputLayoutFields");
    for (size_t i = 0; i < fields.items.size(); i++) {
        const Kv & f = fields.items[i];
        const Field one = { Upper(f.At("m_pSemanticName").text), (int)f.At("m_nSemanticIndex").Int(), (int)f.At("m_Format").Int(), (int)f.At("m_nOffset").Int() };
        b.fields.push_back(one);
    }
    const int64_t at = k.At("m_nBlockIndex").Int(-1);
    if (at < 0 || (size_t)at >= blocks.size() || 0 != k.At("m_bCompressedZ3").Int()) return false;
    const Block & block = blocks[(size_t)at];
    return UnpackBuffer(b, file.data() + block.at, block.size, vertices, 0 != k.At("m_bCompressedZSTD").Int(), 0 != k.At("m_bMeshoptCompressed").Int());
}

// And as they were: all in one block.
bool ReadOldBuffers(const Bytes & file, const Block & block, std::vector<Buffer> & vertices, std::vector<Buffer> & indices) {
    const uint8_t * base = file.data() + block.at;
    Reader r(base, block.size);
    uint32_t at[2], count[2];
    for (int i = 0; i < 2; i++) { at[i] = r.Get<uint32_t>(); count[i] = r.Get<uint32_t>(); }
    if (!r.ok || count[0] > 64 || count[1] > 64) return false;
    for (int kind = 0; kind < 2; kind++) {
        for (uint32_t i = 0; i < count[kind]; i++) {
            const size_t here = (size_t)(8 * kind) + at[kind] + 24u * i;
            if (here > block.size) return false;
            Reader e(base + here, block.size - here);
            Buffer b;
            b.count = e.Get<uint32_t>();
            const uint32_t size = e.Get<uint32_t>();
            b.stride = size & 0x3ffffff;
            const size_t refA = here + 8, refB = here + 16;
            const uint32_t fieldsAt = e.Get<uint32_t>(), fields = e.Get<uint32_t>(), dataAt = e.Get<uint32_t>(), total = e.Get<uint32_t>();
            if (!e.ok || fields > 32 || refA + fieldsAt > block.size || refB + dataAt > block.size || total > block.size - refB - dataAt) return false;
            Reader f(base + refA + fieldsAt, block.size - refA - fieldsAt);
            for (uint32_t n = 0; n < fields; n++) {
                const char * name = (const char *)f.Take(32);
                if (!name) return false;
                Field one = { std::string(name, strnlen(name, 32)), 0, 0, 0 };
                one.name = Upper(one.name);
                one.index = f.Get<int32_t>();
                one.format = (int)f.Get<uint32_t>();
                one.offset = (int)f.Get<uint32_t>();
                f.Take(12);
                if (!f.ok) return false;
                b.fields.push_back(one);
            }
            const bool packed = (uint64_t)b.count * b.stride > total;
            if (!UnpackBuffer(b, base + refB + dataAt, total, 0 == kind, packed && 0 != (size & 0x8000000), packed && 0 == (size & 0x4000000))) return false;
            (kind ? indices : vertices).push_back(b);
        }
    }
    return true;
}

float Half(uint16_t h) {
    const int e = (h >> 10) & 31, m = h & 1023;
    const float v = 0 == e ? ldexpf((float)m, -24) : 31 == e ? 0.0f : ldexpf((float)(m + 1024), e - 25);
    return h & 0x8000 ? -v : v;
}

// The normal and the tangent in 32 bits: 1 for the side, 11 for the turn, 10 and 10.
void Frame(uint32_t v, float n[3], float t[4]) {
    float x = (float)((v >> 12) & 0x3ff) / 1023.0f * 2.0f - 1.0f, y = (float)((v >> 22) & 0x3ff) / 1023.0f * 2.0f - 1.0f;
    const float z = 1.0f - fabsf(x) - fabsf(y), over = z < 0.0f ? (z < -1.0f ? 1.0f : -z) : 0.0f;
    x += x >= 0.0f ? -over : over;
    y += y >= 0.0f ? -over : over;
    const float len = sqrtf(x * x + y * y + z * z);
    n[0] = x / len; n[1] = y / len; n[2] = z / len;
    const float s = n[2] >= 0.0f ? 1.0f : -1.0f, a = -1.0f / (s + n[2]);
    // Two directions across it, and the tangent between them by the angle.
    const float b = n[0] * n[1] * a;
    const float p[3] = { 1.0f + s * n[0] * n[0] * a, s * b, -s * n[0] };
    const float q[3] = { n[1] * p[2] - n[2] * p[1], n[2] * p[0] - n[0] * p[2], n[0] * p[1] - n[1] * p[0] };
    const float turn = (float)((v >> 1) & 0x7ff) / 2047.0f * 6.2831853f;
    for (int k = 0; k < 3; k++) t[k] = p[k] * cosf(turn) + q[k] * sinf(turn);
    t[3] = v & 1 ? 1.0f : -1.0f;
}

// As it was before that: two bytes for each direction, by the same idea.
void OldDirection(float x, float y, float out[3]) {
    x -= 128.0f; y -= 128.0f;
    const float zs = x < 0 ? -1.0f : 1.0f, ts = y < 0 ? -1.0f : 1.0f;
    x = x * zs - (x < 0 ? 1.0f : 0.0f) - 64.0f;
    y = y * ts - (y < 0 ? 1.0f : 0.0f) - 64.0f;
    const float xs = x < 0 ? -1.0f : 1.0f, ys = y < 0 ? -1.0f : 1.0f;
    x = (x * xs - (x < 0 ? 1.0f : 0.0f)) / 63.0f;
    y = (y * ys - (y < 0 ? 1.0f : 0.0f)) / 63.0f;
    const float z = 1.0f - x - y, len = sqrtf(x * x + y * y + z * z);
    out[0] = x * xs / len; out[1] = y * ys / len; out[2] = z * zs / len;
}

const Field * Wanted(const Buffer & b, const char * name, int index) {
    for (size_t i = 0; i < b.fields.size(); i++) if (b.fields[i].name == name && b.fields[i].index == index) return &b.fields[i];
    return nullptr;
}

size_t FieldBytes(int format) {
    switch (format) {
    case kFloat4: return 16; case kFloat3: return 12; case kHalf4: case kFloat2: return 8;
    case kByte4: case kHalf2: case kUnorm2: case kSnorm2: case kUint: return 4;
    default: return 0;
    }
}

// The bones of each point, still by the numbers of its own mesh.
bool AddWeights(const Buffer & b, std::vector<Weight> & out, std::string & why) {
    const Field * bones = Wanted(b, "BLENDINDICES", 0), * shares = Wanted(b, "BLENDWEIGHT", 0);
    if (!shares) shares = Wanted(b, "BLENDWEIGHTS", 0);
    const size_t each = bones && kWide4 == bones->format ? 2 : 1;
    if (!bones || (kIndex4 != bones->format && kWide4 != bones->format) || (shares && kByte4 != shares->format)
        || bones->offset < 0 || (size_t)bones->offset + 4 * each > b.stride || (shares && (shares->offset < 0 || (size_t)shares->offset + 4 > b.stride))) { why = "its bones are written in a new way"; return false; }
    for (uint32_t i = 0; i < b.count; i++) {
        const uint8_t * p = b.data.data() + (size_t)i * b.stride, * q = p + bones->offset;
        Weight w;
        float sum = 0;
        for (int k = 0; k < 4; k++) {
            w.bone[k] = 2 == each ? q[2 * k] | q[2 * k + 1] << 8 : q[k];
            w.share[k] = shares ? (float)p[shares->offset + k] / 255.0f : 0 == k ? 1.0f : 0.0f;
            sum += w.share[k];
        }
        if (sum < 0.01f) { w.share[0] = sum = 1.0f; }
        for (int k = 0; k < 4; k++) w.share[k] /= sum;
        out.push_back(w);
    }
    return true;
}

bool AddVertices(const Buffer & b, std::vector<Vertex> & out, std::string & why) {
    const Field * at = Wanted(b, "POSITION", 0), * normal = Wanted(b, "NORMAL", 0), * tangent = Wanted(b, "TANGENT", 0), * uv = Wanted(b, "TEXCOORD", 0);
    if (!at || !normal || kFloat3 != at->format) { why = "its points are written in a new way"; return false; }
    const Field * all[4] = { at, normal, tangent, uv };
    for (int i = 0; i < 4; i++) if (all[i]) {
        const size_t n = FieldBytes(all[i]->format);
        if (0 == n || all[i]->offset < 0 || (size_t)all[i]->offset + n > b.stride) { why = "its points are written in a new way"; return false; }
    }
    const size_t from = out.size();
    out.resize(from + b.count);
    for (uint32_t i = 0; i < b.count; i++) {
        const uint8_t * p = b.data.data() + (size_t)i * b.stride;
        Vertex & v = out[from + i];
        memcpy(v.at, p + at->offset, 12);
        v.along[0] = 1.0f; v.along[1] = v.along[2] = 0.0f; v.along[3] = 1.0f;
        v.uv[0] = v.uv[1] = 0.0f;
        if (kUint == normal->format) {
            uint32_t frame;
            memcpy(&frame, p + normal->offset, 4);
            Frame(frame, v.out, v.along);
        } else if (kByte4 == normal->format) {
            const uint8_t * q = p + normal->offset;
            OldDirection(q[0], q[1], v.out);
            OldDirection(q[2], q[3], v.along);
            v.along[3] = q[3] < 128 ? -1.0f : 1.0f;
        } else if (kFloat3 == normal->format) {
            memcpy(v.out, p + normal->offset, 12);
            if (tangent && kFloat4 == tangent->format) memcpy(v.along, p + tangent->offset, 16);
        } else {
            why = "its surfaces are written in a new way";
            return false;
        }
        if (uv) {
            uint16_t h[2];
            memcpy(h, p + uv->offset, 4);
            switch (uv->format) {
            case kFloat2: case kFloat3: case kFloat4: memcpy(v.uv, p + uv->offset, 8); break;
            case kHalf2: case kHalf4: v.uv[0] = Half(h[0]); v.uv[1] = Half(h[1]); break;
            case kUnorm2: v.uv[0] = h[0] / 65535.0f; v.uv[1] = h[1] / 65535.0f; break;
            case kSnorm2: v.uv[0] = (int16_t)h[0] / 32767.0f; v.uv[1] = (int16_t)h[1] / 32767.0f; break;
            }
        }
        for (int k = 0; k < 3; k++) if (!(fabsf(v.at[k]) < 1000.0f) || !(fabsf(v.out[k]) < 2.0f)) { why = "its points make no sense"; return false; }
        for (int k = 0; k < 4; k++) if (!(fabsf(v.along[k]) < 2.0f)) v.along[k] = 0.0f;
        for (int k = 0; k < 2; k++) if (!(fabsf(v.uv[k]) < 1000.0f)) v.uv[k] = 0.0f;
    }
    return true;
}

int MaterialNamed(Model & model, const std::string & name) {
    for (size_t i = 0; i < model.materials.size(); i++) if (model.materials[i].name == name) return (int)i;
    Material m;
    m.name = name;
    model.materials.push_back(m);
    return (int)model.materials.size() - 1;
}

bool AddMesh(const Kv & mesh, const std::vector<Buffer> & vertices, const std::vector<Buffer> & indices, bool bones, Model & out, std::string & why) {
    std::map<int64_t, uint32_t> placed;                 // where each buffer went
    const Kv & objects = mesh.At("m_sceneObjects");
    for (size_t o = 0; o < objects.items.size(); o++) {
        const Kv & calls = objects.items[o].At("m_drawCalls");
        for (size_t c = 0; c < calls.items.size(); c++) {
            const Kv & call = calls.items[c];
            const Kv & kind = call.At("m_nPrimitiveType");
            if (Kv::kText == kind.type ? "RENDER_PRIM_TRIANGLES" != kind.text : 5 != kind.Int(5)) continue;
            const Kv & from = call.At("m_vertexBuffers");
            const Kv & index = call.At("m_indexBuffer");
            const int64_t vb = from.items.empty() ? -1 : from.items[0].At("m_hBuffer").Int(-1), ib = index.At("m_hBuffer").Int(-1);
            const int64_t start = call.At("m_nStartIndex").Int(), count = call.At("m_nIndexCount").Int(), base = call.At("m_nBaseVertex").Int();
            if (vb < 0 || (size_t)vb >= vertices.size() || ib < 0 || (size_t)ib >= indices.size() || start < 0 || count < 0
                || 0 != index.At("m_nBindOffsetBytes").Int() || 0 != from.items[0].At("m_nBindOffsetBytes").Int()) { why = "a part of it points nowhere"; return false; }
            const Buffer & ibuf = indices[(size_t)ib];
            if (start + count > (int64_t)ibuf.count || count % 3) { why = "a part of it runs past the end"; return false; }
            if (placed.end() == placed.find(vb)) {
                placed[vb] = (uint32_t)out.vertices.size();
                if (!AddVertices(vertices[(size_t)vb], out.vertices, why) || (bones && !AddWeights(vertices[(size_t)vb], out.weights, why))) return false;
            }
            const uint32_t at = placed[vb];
            const Kv & name = call.At("m_material");
            const Piece piece = { MaterialNamed(out, name.text.empty() ? call.At("m_pMaterial").text : name.text), (uint32_t)out.indices.size(), (uint32_t)count };
            for (int64_t i = start; i < start + count; i++) {
                uint32_t v = 0;
                memcpy(&v, ibuf.data.data() + (size_t)i * ibuf.stride, ibuf.stride);
                const int64_t which = (int64_t)v + base;
                if (which < 0 || which >= (int64_t)vertices[(size_t)vb].count) { why = "a part of it runs past the end"; return false; }
                out.indices.push_back(at + (uint32_t)which);
            }
            if (count) out.pieces.push_back(piece);
        }
    }
    return true;
}

// From a mesh's own numbers for its bones to the model's.
bool Renumber(const Kv & data, int64_t mesh, size_t from, Model & out) {
    const Kv & starts = data.At("m_remappingTableStarts"), & table = data.At("m_remappingTable");
    const size_t count = data.At("m_modelSkeleton").At("m_boneName").items.size();
    const int64_t start = (size_t)mesh < starts.items.size() ? starts.items[(size_t)mesh].Int(-1) : -1;
    if (start < 0) return false;
    for (size_t i = from; i < out.weights.size(); i++) for (int k = 0; k < 4; k++) {
        Weight & w = out.weights[i];
        const int64_t at = start + w.bone[k], bone = at < (int64_t)table.items.size() ? table.items[(size_t)at].Int(-1) : -1;
        if (bone >= 0 && (size_t)bone < count) w.bone[k] = (int)bone;
        else if (w.share[k] <= 0.0f) w.bone[k] = 0;
        else return false;
    }
    return true;
}

// The bones, each placed by the one it hangs from.
bool ReadBones(const Kv & data, Model & out) {
    const Kv & skeleton = data.At("m_modelSkeleton");
    const Kv & names = skeleton.At("m_boneName"), & parents = skeleton.At("m_nParent"), & at = skeleton.At("m_bonePosParent"), & turned = skeleton.At("m_boneRotParent");
    const size_t n = names.items.size();
    if (0 == n || n > 2048 || parents.items.size() != n || at.items.size() != n || turned.items.size() != n) return false;
    std::vector<MirvVrFigure::Turn3> turn(n);
    for (size_t i = 0; i < n; i++) {
        const Kv & p = at.items[i], & r = turned.items[i];
        const int64_t parent = parents.items[i].Int(-1);
        if (p.items.size() < 3 || r.items.size() < 4 || parent >= (int64_t)i) return false;
        const float q[4] = { (float)r.items[0].Real(), (float)r.items[1].Real(), (float)r.items[2].Real(), (float)r.items[3].Real() };
        MirvVrFigure::V3 here = MirvVrFigure::Vec((float)p.items[0].Real(), (float)p.items[1].Real(), (float)p.items[2].Real());
        turn[i] = MirvVrFigure::FromQuat(q);
        if (parent >= 0) {
            const float * from = out.bones[(size_t)parent].at;
            here = MirvVrFigure::Vec(from) + turn[(size_t)parent].Do(here);
            turn[i] = turn[(size_t)parent].Do(turn[i]);
        }
        if (!(fabsf(here.x) < 1000.0f) || !(fabsf(here.y) < 1000.0f) || !(fabsf(here.z) < 1000.0f)) return false;
        const Bone bone = { names.items[i].text, (int)parent, { here.x, here.y, here.z } };
        out.bones.push_back(bone);
    }
    return true;
}

// Where the muzzle flash goes, which tells the front of a gun from its back.
void FindMuzzle(const Kv & mesh, Model & out) {
    const Kv & list = mesh.At("m_attachments");
    const Kv & bones = mesh.At("m_skeleton").At("m_bones");
    for (size_t i = 0; i < list.items.size() && !out.hasMuzzle; i++) {
        const Kv * a = list.items[i].Find("value");
        if (!a) a = &list.items[i];
        if (std::string::npos == a->At("m_name").text.find("muzzle")) continue;
        const Kv & bone = a->At("m_influenceNames"), & at = a->At("m_vInfluenceOffsets");
        if (bone.items.empty() || at.items.empty() || at.items[0].items.size() < 3) continue;
        const double p[3] = { at.items[0].items[0].Real(), at.items[0].items[1].Real(), at.items[0].items[2].Real() };
        for (size_t b = 0; b < bones.items.size(); b++) {
            const Kv & m = bones.items[b].At("m_invBindPose");
            if (bones.items[b].At("m_boneName").text != bone.items[0].text || m.items.size() < 12) continue;
            // Back through the bone: its rows are a rotation and a shift, into the bone.
            double q[3] = {};
            for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) q[c] += m.items[(size_t)(r * 4 + c)].Real() * (p[r] - m.items[(size_t)(r * 4 + 3)].Real());
            for (int k = 0; k < 3; k++) out.muzzle[k] = (float)q[k];
            out.hasMuzzle = fabs(q[0]) < 200 && fabs(q[1]) < 200 && fabs(q[2]) < 200;
            break;
        }
    }
}

} // namespace

bool ReadModel(const ReadFile & read, const std::string & path, int detail, Model & out, std::string & why, bool bones, uint64_t shown) {
    out = Model();
    Bytes file;
    if (!read(path + "_c", file, 0)) { why = "it is not in the game's files"; return false; }
    std::vector<Block> blocks;
    Kv data, control;
    if (!ReadBlocks(file, blocks)) { why = "the file is of a new kind"; return false; }
    if (!Tree(file, Named(blocks, "DATA"), data) || !Tree(file, Named(blocks, "CTRL"), control)) { why = "its lists are written in a new way"; return false; }

    const Kv & masks = data.At("m_refLODGroupMasks"), & groups = data.At("m_refMeshGroupMasks");
    if (0 == shown) shown = (uint64_t)data.At("m_nDefaultMeshGroupMask").Int();
    // Bits that no body of it has would leave nothing at all.
    uint64_t there = 0;
    for (size_t i = 0; i < groups.items.size(); i++) there |= (uint64_t)groups.items[i].Int();
    if (there && 0 == (shown & there)) shown = (uint64_t)data.At("m_nDefaultMeshGroupMask").Int();
    uint64_t levels = 0;
    for (size_t i = 0; i < masks.items.size(); i++) levels |= (uint64_t)masks.items[i].Int();
    int level = detail < 0 ? 0 : detail > 31 ? 31 : detail;
    while (level > 0 && 0 == (levels >> level & 1)) level--;

    const Kv & meshes = control.At("embedded_meshes");
    for (size_t i = 0; i < meshes.items.size(); i++) {
        const Kv & one = meshes.items[i];
        const bool now = nullptr == one.Find("vbib_block");
        const int64_t which = one.At(now ? "m_nMeshIndex" : "mesh_index").Int(), at = one.At(now ? "m_nDataBlock" : "data_block").Int(-1);
        if (which < 0 || at < 0 || (size_t)at >= blocks.size()) { why = "a part of it is missing"; return false; }
        if ((size_t)which < masks.items.size() && levels && 0 == ((uint64_t)masks.items[(size_t)which].Int() >> level & 1)) continue;
        if (shown && (size_t)which < groups.items.size() && 0 == ((uint64_t)groups.items[(size_t)which].Int() & shown)) continue;
        std::vector<Buffer> vertices, indices;
        if (now) {
            const Kv & v = one.At("m_vertexBuffers"), & x = one.At("m_indexBuffers");
            if (v.items.size() > 64 || x.items.size() > 64) { why = "it has too many parts"; return false; }
            vertices.resize(v.items.size());
            indices.resize(x.items.size());
            for (size_t k = 0; k < v.items.size(); k++) if (!ReadBuffer(file, blocks, v.items[k], true, vertices[k])) { why = "its points are packed in a new way"; return false; }
            for (size_t k = 0; k < x.items.size(); k++) if (!ReadBuffer(file, blocks, x.items[k], false, indices[k])) { why = "its triangles are packed in a new way"; return false; }
        } else {
            const int64_t vbib = one.At("vbib_block").Int(-1);
            if (vbib < 0 || (size_t)vbib >= blocks.size() || !ReadOldBuffers(file, blocks[(size_t)vbib], vertices, indices)) { why = "its points are packed in a new way"; return false; }
        }
        Kv mesh;
        if (!Tree(file, &blocks[(size_t)at], mesh)) { why = "its lists are written in a new way"; return false; }
        const size_t had = out.weights.size();
        if (!AddMesh(mesh, vertices, indices, bones, out, why)) return false;
        if (bones && !Renumber(data, which, had, out)) { why = "its bones are numbered in a new way"; return false; }
        if (!out.hasMuzzle) FindMuzzle(mesh, out);
        if (out.vertices.size() > 1000000 || out.indices.size() > 6000000) { why = "it is far too big"; return false; }
    }
    if (out.indices.empty()) { why = "there is nothing in it"; return false; }
    if (bones && !ReadBones(data, out)) { why = "its bones are written in a new way"; return false; }

    // Only what is drawn counts for its size.
    for (int k = 0; k < 3; k++) { out.lo[k] = 1e9f; out.hi[k] = -1e9f; }
    for (size_t i = 0; i < out.indices.size(); i++) for (int k = 0; k < 3; k++) {
        const float v = out.vertices[out.indices[i]].at[k];
        out.lo[k] = std::min(out.lo[k], v);
        out.hi[k] = std::max(out.hi[k], v);
    }
    bool any = false;
    for (size_t i = 0; i < out.materials.size(); i++) {
        Bytes m;
        if (read(out.materials[i].name + "_c", m, 0) && ReadMaterial(m, out.materials[i])) any = true;
    }
    if (!any) { why = "none of its materials could be read"; return false; }
    return true;
}

bool Straighten(Model & model, float length, Stance stance, const float * likeForward, float usedForward[3]) {
    const float size[3] = { model.hi[0] - model.lo[0], model.hi[1] - model.lo[1], model.hi[2] - model.lo[2] };
    float f[3] = { 0, 0, 0 }, u[3] = { 0, 0, 1 };
    if (kFlat == stance) {
        // Made lying on its back, most likely: its thin way is its front, its long way across.
        int thin = 2, wide = 0;
        for (int k = 0; k < 3; k++) { if (size[k] < size[thin]) thin = k; if (size[k] > size[wide]) wide = k; }
        if (thin == wide) wide = (thin + 1) % 3;
        f[thin] = 1;
        u[2] = 0;
        u[3 - thin - wide] = 1;
    } else if (likeForward) {
        memcpy(f, likeForward, sizeof(f));
        if (fabsf(f[2]) > 0.5f) { f[0] = 1; f[1] = f[2] = 0; }
    } else {
        int along = size[0] >= size[1] ? 0 : 1;
        if (kAlong == stance && size[2] > 1.3f * size[along]) along = 2;      // made on its end
        const int high = 2 == along ? (size[0] >= size[1] ? 0 : 1) : 2, across = 3 - along - high;
        const float mid = 0.5f * (model.lo[along] + model.hi[along]);
        float sign;
        if (model.hasMuzzle && fabsf(model.muzzle[along] - mid) > 0.2f * size[along]) {
            sign = model.muzzle[along] > mid ? 1.0f : -1.0f;
        } else {
            // The muzzle end, or the point of a blade, is the thinner one.
            float lo[2][2] = { { 1e9f, 1e9f }, { 1e9f, 1e9f } }, hi[2][2] = { { -1e9f, -1e9f }, { -1e9f, -1e9f } };
            for (size_t i = 0; i < model.indices.size(); i++) {
                const float * p = model.vertices[model.indices[i]].at;
                const float where = (p[along] - model.lo[along]) / (size[along] > 0 ? size[along] : 1.0f);
                if (where > 0.25f && where < 0.75f) continue;
                const int end = where > 0.5f ? 1 : 0;
                lo[end][0] = std::min(lo[end][0], p[across]); hi[end][0] = std::max(hi[end][0], p[across]);
                lo[end][1] = std::min(lo[end][1], p[high]); hi[end][1] = std::max(hi[end][1], p[high]);
            }
            const float area0 = (hi[0][0] - lo[0][0]) * (hi[0][1] - lo[0][1]), area1 = (hi[1][0] - lo[1][0]) * (hi[1][1] - lo[1][1]);
            sign = area1 <= area0 ? 1.0f : -1.0f;
        }
        f[along] = sign;
        u[2] = 0;
        u[high] = 1;
    }
    if (usedForward) memcpy(usedForward, f, sizeof(f));

    const float inch = 0.0254f, longest = std::max(size[0], std::max(size[1], size[2])) * inch;
    if (!(longest > length * 0.4f && longest < length * 2.5f)) return false;
    // Forward becomes -z, up is y, and right is what is left.
    const float r[3] = { f[1] * u[2] - f[2] * u[1], f[2] * u[0] - f[0] * u[2], f[0] * u[1] - f[1] * u[0] };
    const float mid[3] = { 0.5f * (model.lo[0] + model.hi[0]), 0.5f * (model.lo[1] + model.hi[1]), 0.5f * (model.lo[2] + model.hi[2]) };
    const auto turn = [&](const float v[3], float out[3]) {
        const float x = v[0] * r[0] + v[1] * r[1] + v[2] * r[2], y = v[0] * u[0] + v[1] * u[1] + v[2] * u[2], z = -(v[0] * f[0] + v[1] * f[1] + v[2] * f[2]);
        out[0] = x; out[1] = y; out[2] = z;
    };
    const auto point = [&](const float v[3], float out[3]) { const float p[3] = { (v[0] - mid[0]) * inch, (v[1] - mid[1]) * inch, (v[2] - mid[2]) * inch }; turn(p, out); };
    for (size_t i = 0; i < model.vertices.size(); i++) {
        Vertex & v = model.vertices[i];
        const float p[3] = { v.at[0], v.at[1], v.at[2] }, n[3] = { v.out[0], v.out[1], v.out[2] }, t[3] = { v.along[0], v.along[1], v.along[2] };
        point(p, v.at);
        turn(n, v.out);
        turn(t, v.along);
    }
    float b[3];
    point(model.lo, b);
    for (int k = 0; k < 3; k++) { model.lo[k] = -fabsf(b[k]); model.hi[k] = fabsf(b[k]); }
    if (model.hasMuzzle) { const float m[3] = { model.muzzle[0], model.muzzle[1], model.muzzle[2] }; point(m, model.muzzle); }
    return true;
}

namespace {
} // namespace

bool Embody(Model & model, MirvVrFigure::Build & build, std::vector<MirvVrFigure::Skin> & skin, std::string & why) {
    using namespace MirvVrFigure;
    namespace Fig = MirvVrFigure;
    // CS2's names for the joints that a figure has.
    const auto called = [&](const std::string & name) { for (size_t i = 0; i < model.bones.size(); i++) if (model.bones[i].name == name) return (int)i; return -1; };
    int bone[kBones];
    for (int i = 0; i < kBones; i++) bone[i] = -1;
    const char * const middle[kSide] = { "pelvis", "spine_1", "spine_2", "spine_3", "neck_0", "head_0" };
    for (int i = 0; i < kSide; i++) bone[i] = called(middle[i]);
    for (int s = 0; s < 2; s++) {
        const std::string side = s ? "_R" : "_L";
        bone[Of(s, kClavicle)] = called("clavicle" + side);
        bone[Of(s, kUpperArm)] = called("arm_upper" + side);
        for (int k = kForearm; k <= kForearmB; k++) bone[Of(s, k)] = called("arm_lower" + side);
        bone[Of(s, kHand)] = called("hand" + side);
        bone[Of(s, kThigh)] = called("leg_upper" + side);
        bone[Of(s, kShin)] = called("leg_lower" + side);
        bone[Of(s, kFoot)] = called("ankle" + side);
        bone[Of(s, kToes)] = called("ball" + side);
        const char * const fingers[5] = { "finger_thumb_", "finger_index_", "finger_middle_", "finger_ring_", "finger_pinky_" };
        for (int f = 0; f < 5; f++) for (int j = 0; j < 3; j++) bone[Fig::Finger(s, f, j)] = called(fingers[f] + std::string(1, (char)('0' + j)) + side);
    }
    for (int i = 0; i < kBones; i++) if (bone[i] < 0) { why = "its bones have other names"; return false; }

    // The game's x is ahead and its z is up.
    const auto ours = [](const float p[3]) { return Vec(-p[1], p[2], -p[0]); };
    memset(&build, 0, sizeof(build));
    for (int i = 0; i < kBones; i++) build.joint[i] = ours(model.bones[(size_t)bone[i]].at);
    for (int s = 0; s < 2; s++) {
        for (int f = 0; f < 5; f++) { const Fig::V3 & a = build.joint[Fig::Finger(s, f, 1)], & b = build.joint[Fig::Finger(s, f, 2)]; build.tip[s][f] = b + (b - a) * 0.8f; }
        const Fig::V3 & ankle = build.joint[Of(s, kFoot)], & ball = build.joint[Of(s, kToes)];
        build.toe[s] = ball + Vec(ball.x - ankle.x, 0, ball.z - ankle.z) * 0.6f;
    }
    const int l = called("eyeball_l"), r = called("eyeball_r");
    build.eyes = l >= 0 && r >= 0 ? Mix(ours(model.bones[(size_t)l].at), ours(model.bones[(size_t)r].at), 0.5f) : build.joint[kHead] + Vec(0, 3.2f, -3.2f);

    // Somebody who stands on the ground with their arms and legs where a body has them.
    const Fig::V3 & hips = build.joint[kPelvis], & neck = build.joint[kNeck];
    const bool upright = build.eyes.y > 45.0f && build.eyes.y < 90.0f && neck.y < build.eyes.y && neck.y - hips.y > 8.0f && hips.y > 25.0f
        && build.joint[Of(1, kUpperArm)].x > 3.0f && build.joint[Of(0, kUpperArm)].x < -3.0f && build.joint[Of(1, kThigh)].x > 1.0f && build.joint[Of(0, kThigh)].x < -1.0f
        && fabsf(build.joint[Of(0, kFoot)].y) < 10.0f && build.joint[Of(0, kToes)].z < build.joint[Of(0, kFoot)].z;
    if (!upright) { why = "it does not stand the way CS2's characters do"; return false; }

    // CS2's camera sits lower than its characters' eyes. As tall as the camera has them, they
    // stand on the ground that is seen.
    const float scale = 1.626f / build.eyes.y;
    Scale(build, scale);
    for (size_t i = 0; i < model.vertices.size(); i++) {
        Vertex & v = model.vertices[i];
        const Fig::V3 at = ours(v.at) * scale, out = ours(v.out), along = ours(v.along);
        v.at[0] = at.x; v.at[1] = at.y; v.at[2] = at.z;
        v.out[0] = out.x; v.out[1] = out.y; v.out[2] = out.z;
        v.along[0] = along.x; v.along[1] = along.y; v.along[2] = along.z;
    }

    // Every other bone goes along with the nearest one up from it that a figure has.
    std::vector<int> as(model.bones.size(), kPelvis);
    for (size_t i = 0; i < model.bones.size(); i++) {
        const int parent = model.bones[i].parent;
        if (parent >= 0) as[i] = as[(size_t)parent];
        for (int k = 0; k < kBones; k++) if (bone[k] == (int)i && !(k >= kSide && ((k - kSide) % kPerSide == kForearmA || (k - kSide) % kPerSide == kForearmB))) as[i] = k;
        // Of the forearm's own twisting bones, the one nearer to the hand turns more with it.
        const std::string & name = model.bones[i].name;
        if (0 == name.compare(0, 9, "arm_lower") && std::string::npos != name.find("TWIST")) {
            const int s = std::string::npos != name.find("_R") ? 1 : 0;
            const Fig::V3 at = ours(model.bones[i].at) * scale, elbow = build.joint[Of(s, kForearm)], wrist = build.joint[Of(s, kHand)];
            as[i] = Of(s, Dot(at - elbow, wrist - elbow) > 0.5f * Dot(wrist - elbow, wrist - elbow) ? kForearmB : kForearmA);
        }
    }
    if (model.weights.size() != model.vertices.size()) { why = "some of its skin has no bones"; return false; }
    skin.resize(model.weights.size());
    for (size_t i = 0; i < skin.size(); i++) {
        const Weight & w = model.weights[i];
        Skin & o = skin[i];
        int n = 0;
        for (int k = 0; k < 4; k++) { o.bone[k] = 0; o.share[k] = 0; }
        for (int k = 0; k < 4; k++) {
            if (w.share[k] <= 0.0f || w.bone[k] < 0 || (size_t)w.bone[k] >= as.size()) continue;
            const int which = as[(size_t)w.bone[k]];
            int at = 0;
            while (at < n && o.bone[at] != which) at++;
            if (at == n) o.bone[n++] = (uint8_t)which;
            o.share[at] += w.share[k];
        }
        if (0 == n) o.share[0] = 1.0f;
    }

    // Without its head: nobody sees their own, and theirs would be round their eyes.
    std::vector<uint32_t> kept;
    std::vector<Piece> pieces;
    const auto head = [&](uint32_t v) { float much = 0; for (int k = 0; k < 4; k++) if (kHead == skin[v].bone[k]) much += skin[v].share[k]; return much > 0.35f || (much > 0.02f && model.vertices[v].at[1] > build.joint[kHead].y); };
    for (size_t p = 0; p < model.pieces.size(); p++) {
        const Piece & was = model.pieces[p];
        const uint32_t start = (uint32_t)kept.size();
        for (uint32_t i = 0; i + 2 < was.count; i += 3) {
            const uint32_t * t = &model.indices[was.start + i];
            if (head(t[0]) || head(t[1]) || head(t[2])) continue;
            kept.insert(kept.end(), t, t + 3);
        }
        const Piece now = { was.material, start, (uint32_t)kept.size() - start };
        if (now.count) pieces.push_back(now);
    }
    if (kept.empty()) { why = "there is nothing below its head"; return false; }
    model.indices.swap(kept);
    model.pieces.swap(pieces);
    return true;
}

namespace {

struct Named2 { int item; const char * model; const char * magazine; };
const Named2 kModels[] = {
    { 1, "deagle/weapon_pist_deagle", "deagle/weapon_pist_deagle_mag" }, { 2, "elite/weapon_pist_elite", "elite/weapon_pist_elite_mag" },
    { 3, "fiveseven/weapon_pist_fiveseven", "fiveseven/weapon_pist_fiveseven_mag" }, { 4, "glock18/weapon_pist_glock18", "glock18/weapon_pist_glock18_mag" },
    { 7, "ak47/weapon_rif_ak47", "ak47/weapon_rif_ak47_mag" }, { 8, "aug/weapon_rif_aug", "aug/weapon_rif_aug_mag" },
    { 9, "awp/weapon_snip_awp", "awp/weapon_snip_awp_mag" }, { 10, "famas/weapon_rif_famas", "famas/weapon_rif_famas_mag" },
    { 11, "g3sg1/weapon_snip_g3sg1", "g3sg1/weapon_snip_g3sg1_mag" }, { 13, "galilar/weapon_rif_galilar", "galilar/weapon_rif_galilar_mag" },
    { 14, "m249/weapon_mach_m249", "m249/weapon_mach_m249_mag" }, { 16, "m4a4/weapon_rif_m4a4", "m4a4/weapon_rif_m4a4_mag" },
    { 17, "mac10/weapon_smg_mac10", "mac10/weapon_smg_mac10_mag" }, { 19, "p90/weapon_smg_p90", "p90/weapon_smg_p90_mag" },
    { 23, "mp5sd/weapon_smg_mp5sd", "mp5sd/weapon_smg_mp5sd_mag" }, { 24, "ump45/weapon_smg_ump45", "ump45/weapon_smg_ump45_mag" },
    { 25, "xm1014/weapon_shot_xm1014", "shared/shells/shotgun/xm1014_bullet" }, { 26, "bizon/weapon_smg_bizon", "bizon/weapon_smg_bizon_mag" },
    { 27, "mag7/weapon_shot_mag7", "mag7/weapon_shot_mag7_mag" }, { 28, "negev/weapon_mach_negev", "negev/weapon_mach_negev_mag" },
    { 29, "sawedoff/weapon_shot_sawedoff", "shared/shells/shotgun/xm1014_bullet" }, { 30, "tec9/weapon_pist_tec9", "tec9/weapon_pist_tec9_mag" },
    { 31, "taser/weapon_pist_taser", nullptr }, { 32, "hkp2000/weapon_pist_hkp2000", "hkp2000/weapon_pist_hkp2000_mag" },
    { 33, "mp7/weapon_smg_mp7", "mp7/weapon_smg_mp7_mag" }, { 34, "mp9/weapon_smg_mp9", "mp9/weapon_smg_mp9_mag" },
    { 35, "nova/weapon_shot_nova", "shared/shells/shotgun/xm1014_bullet" }, { 36, "p250/weapon_pist_p250", "p250/weapon_pist_p250_mag" },
    { 38, "scar20/weapon_snip_scar20", "scar20/weapon_snip_scar20_mag" }, { 39, "sg556/weapon_rif_sg556", "sg556/weapon_rif_sg556_mag" },
    { 40, "ssg08/weapon_snip_ssg08", "ssg08/weapon_snip_ssg08_mag" }, { 41, "knife/knife_default_ct/weapon_knife_default_ct", nullptr },
    { 42, "knife/knife_default_ct/weapon_knife_default_ct", nullptr }, { 59, "knife/knife_default_t/weapon_knife_default_t", nullptr },
    { 43, "grenade/flashbang/weapon_flashbang", nullptr }, { 44, "grenade/hegrenade/weapon_hegrenade", nullptr },
    { 45, "grenade/smokegrenade/weapon_smokegrenade", nullptr }, { 46, "grenade/molotov/weapon_molotov", nullptr },
    { 47, "grenade/decoy/weapon_decoy", nullptr }, { 48, "grenade/incendiary/weapon_incendiarygrenade", nullptr },
    { 49, "c4/weapon_c4", nullptr }, { 60, "m4a1_silencer/weapon_rif_m4a1_silencer", "m4a1_silencer/weapon_rif_m4a1_silencer_mag" },
    { 61, "usp_silencer/weapon_pist_usp_silencer", "usp_silencer/weapon_pist_usp_silencer_mag" }, { 63, "cz75a/weapon_pist_cz75a", "cz75a/weapon_pist_cz75a_mag" },
    { 64, "revolver/weapon_pist_revolver", nullptr },
    { 500, "knife/knife_bayonet/weapon_knife_bayonet", nullptr }, { 503, "knife/knife_css/weapon_knife_css", nullptr },
    { 505, "knife/knife_flip/weapon_knife_flip", nullptr }, { 506, "knife/knife_gut/weapon_knife_gut", nullptr },
    { 507, "knife/knife_karambit/weapon_knife_karambit", nullptr }, { 508, "knife/knife_m9/weapon_knife_m9", nullptr },
    { 509, "knife/knife_tactical/weapon_knife_tactical", nullptr }, { 512, "knife/knife_falchion/weapon_knife_falchion", nullptr },
    { 514, "knife/knife_bowie/weapon_knife_bowie", nullptr }, { 515, "knife/knife_butterfly/weapon_knife_butterfly", nullptr },
    { 516, "knife/knife_push/weapon_knife_push", nullptr }, { 517, "knife/knife_cord/weapon_knife_cord", nullptr },
    { 518, "knife/knife_canis/weapon_knife_canis", nullptr }, { 519, "knife/knife_ursus/weapon_knife_ursus", nullptr },
    { 520, "knife/knife_navaja/weapon_knife_navaja", nullptr }, { 521, "knife/knife_outdoor/weapon_knife_outdoor", nullptr },
    { 522, "knife/knife_stiletto/weapon_knife_stiletto", nullptr }, { 523, "knife/knife_talon/weapon_knife_talon", nullptr },
    { 525, "knife/knife_skeleton/weapon_knife_skeleton", nullptr }, { 526, "knife/knife_kukri/weapon_knife_kukri", nullptr },
};
} // namespace

const char * WeaponModel(int item) {
    for (size_t i = 0; i < sizeof(kModels) / sizeof(kModels[0]); i++) if (kModels[i].item == item) return kModels[i].model;
    return nullptr;
}
const char * MagazineModel(int item) {
    for (size_t i = 0; i < sizeof(kModels) / sizeof(kModels[0]); i++) if (kModels[i].item == item) return kModels[i].magazine;
    return nullptr;
}

bool ReadData(const Bytes & file, size_t & at, size_t & size) {
    std::vector<Block> blocks;
    const Block * data = ReadBlocks(file, blocks) ? Named(blocks, "DATA") : nullptr;
    if (!data) return false;
    at = data->at;
    size = data->size;
    return true;
}

} // namespace MirvVrModels
