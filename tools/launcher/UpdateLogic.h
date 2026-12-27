#pragma once

// What the updater decides, and the formats it reads, with nothing in it that needs Windows
// or a network: GitHub's answer about the releases, SHA-256, the zip, and the list of files
// that every release carries. Updater.h does the downloading and the moving.
//
// Everything here is given bytes that came over the internet. Whatever does not fit is a "no"
// with a reason, never a guess.

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace Cs2VrUpdate {

// ---------------------------------------------------------------------------------
// Where updates come from: one place, written into the program
// ---------------------------------------------------------------------------------

const char * const kRepository = "modforgeyt/cs2-vr";
const size_t kMostList = 4u * 1024 * 1024;           // GitHub's answer about ten releases
const uint64_t kMostZip = 128ull * 1024 * 1024;      // the zip is about 6 MB
const uint64_t kLeastZip = 200 * 1024;               // less is a checksum or a note
const uint64_t kMostUnpacked = 512ull * 1024 * 1024;
const char * const kListName = "files.txt";

inline std::string Lower(std::string s) {
    for (size_t i = 0; i < s.size(); i++) if (s[i] >= 'A' && s[i] <= 'Z') s[i] = (char)(s[i] - 'A' + 'a');
    return s;
}

inline bool StartsWith(const std::string & s, const std::string & with) { return 0 == s.compare(0, with.size(), with); }

struct Url { std::string host, path; bool ok = false; };

// Only https, only a host name, no port, no name or password in it.
inline Url ParseUrl(const std::string & url) {
    Url out;
    if (!StartsWith(url, "https://") || url.size() > 8192) return out;
    for (size_t i = 0; i < url.size(); i++) if ((unsigned char)url[i] <= 32 || (unsigned char)url[i] > 126 || '\\' == url[i]) return out;
    const size_t slash = url.find('/', 8);
    if (std::string::npos == slash) return out;
    out.host = Lower(url.substr(8, slash - 8));
    out.path = url.substr(slash);
    if (out.host.empty()) return out;
    for (size_t i = 0; i < out.host.size(); i++) {
        const char c = out.host[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || '-' == c || '.' == c)) return out;
    }
    out.ok = true;
    return out;
}

// GitHub hands a download on to the place where it keeps its files.
inline bool IsGitHubHost(const std::string & host) {
    static const std::string files = ".githubusercontent.com";
    return "github.com" == host || "api.github.com" == host
        || (host.size() > files.size() && 0 == host.compare(host.size() - files.size(), files.size(), files));
}

// ---------------------------------------------------------------------------------
// Versions
// ---------------------------------------------------------------------------------

struct Version {
    int part[4] = { 0, 0, 0, 0 };
    bool known = false;

    std::string Text() const {
        std::string s = std::to_string(part[0]) + "." + std::to_string(part[1]) + "." + std::to_string(part[2]);
        return part[3] ? s + "." + std::to_string(part[3]) : s;
    }
    int Compare(const Version & o) const {
        for (int i = 0; i < 4; i++) if (part[i] != o.part[i]) return part[i] < o.part[i] ? -1 : 1;
        return 0;
    }
};

// The first number with a dot in it: "v1.0.2", "1.0", "CS2 VR 1.0.2". One that is marked as
// less than finished, "1.1.0-beta", is not one, and neither is a bare number.
inline Version ParseVersion(const std::string & text) {
    Version v;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] < '0' || text[i] > '9') continue;
        Version got;
        int n = 0;
        size_t p = i;
        for (;;) {
            size_t e = p;
            while (e < text.size() && text[e] >= '0' && text[e] <= '9') e++;
            if (e == p || e - p > 6 || n >= 4) { n = 0; break; }
            got.part[n++] = atoi(text.substr(p, e - p).c_str());
            p = e;
            if (p + 1 < text.size() && ('.' == text[p] || '_' == text[p]) && text[p + 1] >= '0' && text[p + 1] <= '9') { p++; continue; }
            break;
        }
        while (p < text.size() && text[p] >= '0' && text[p] <= '9') p++;
        const char after = p < text.size() ? text[p] : 0;
        const char next = p + 1 < text.size() ? text[p + 1] : 0;
        const bool letter = (after >= 'a' && after <= 'z') || (after >= 'A' && after <= 'Z')
            || (('-' == after || '+' == after) && ((next >= 'a' && next <= 'z') || (next >= 'A' && next <= 'Z')));
        if (n >= 2 && !letter) { got.known = true; return got; }
        if (n >= 2) return v;
        i = p > i ? p - 1 : i;
    }
    return v;
}

// ---------------------------------------------------------------------------------
// JSON, as much of it as there is
// ---------------------------------------------------------------------------------

struct Json {
    enum Kind { kNull, kBool, kNumber, kText, kList, kObject } kind = kNull;
    bool yes = false;
    double number = 0.0;
    std::string text;
    std::vector<Json> items;                 // of a list, or the values of an object
    std::vector<std::string> names;          // of an object

    const Json & operator[](const char * name) const {
        static const Json none;
        if (kObject == kind) for (size_t i = 0; i < names.size(); i++) if (names[i] == name) return items[i];
        return none;
    }
};

class JsonReader {
public:
    static bool Read(const std::string & text, Json & out) {
        JsonReader r(text);
        if (!r.Value(out, 0)) return false;
        r.Space();
        return r.at == text.size();
    }

private:
    const std::string & s;
    size_t at = 0;
    explicit JsonReader(const std::string & text) : s(text) {}
    JsonReader & operator=(const JsonReader &);

    void Space() { while (at < s.size() && (' ' == s[at] || '\t' == s[at] || '\r' == s[at] || '\n' == s[at])) at++; }
    bool Is(char c) { Space(); if (at < s.size() && c == s[at]) { at++; return true; } return false; }
    bool Word(const char * w) { const size_t n = strlen(w); if (0 != s.compare(at, n, w)) return false; at += n; return true; }

    static void Utf8(unsigned c, std::string & out) {
        if (c < 0x80) out += (char)c;
        else if (c < 0x800) { out += (char)(0xc0 | (c >> 6)); out += (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { out += (char)(0xe0 | (c >> 12)); out += (char)(0x80 | ((c >> 6) & 63)); out += (char)(0x80 | (c & 63)); }
        else { out += (char)(0xf0 | (c >> 18)); out += (char)(0x80 | ((c >> 12) & 63)); out += (char)(0x80 | ((c >> 6) & 63)); out += (char)(0x80 | (c & 63)); }
    }
    bool Hex(unsigned & out) {
        if (at + 4 > s.size()) return false;
        out = 0;
        for (int i = 0; i < 4; i++) {
            const char c = s[at++];
            out = out * 16 + (unsigned)(c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 1000);
            if (out > 0xffff) return false;
        }
        return true;
    }
    bool Text(std::string & out) {
        if (!Is('"')) return false;
        while (at < s.size()) {
            const char c = s[at++];
            if ('"' == c) return true;
            if ((unsigned char)c < 32) return false;
            if ('\\' != c) { out += c; continue; }
            if (at >= s.size()) return false;
            const char e = s[at++];
            switch (e) {
            case '"': case '\\': case '/': out += e; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                unsigned a = 0, b = 0;
                if (!Hex(a)) return false;
                if (a >= 0xd800 && a < 0xdc00 && Word("\\u")) { if (!Hex(b)) return false; a = b >= 0xdc00 && b < 0xe000 ? 0x10000 + ((a - 0xd800) << 10) + (b - 0xdc00) : 0xfffd; }
                else if (a >= 0xd800 && a < 0xe000) a = 0xfffd;
                Utf8(a, out);
                break;
            }
            default: return false;
            }
        }
        return false;
    }
    bool Value(Json & v, int deep) {
        if (deep > 32) return false;
        Space();
        if (at >= s.size()) return false;
        if (Is('{')) {
            v.kind = Json::kObject;
            if (Is('}')) return true;
            do {
                std::string name;
                Space();
                if (!Text(name) || !Is(':')) return false;
                v.names.push_back(name);
                v.items.push_back(Json());
                if (!Value(v.items.back(), deep + 1)) return false;
            } while (Is(','));
            return Is('}');
        }
        if (Is('[')) {
            v.kind = Json::kList;
            if (Is(']')) return true;
            do { v.items.push_back(Json()); if (!Value(v.items.back(), deep + 1)) return false; } while (Is(','));
            return Is(']');
        }
        if ('"' == s[at]) { v.kind = Json::kText; return Text(v.text); }
        if (Word("true")) { v.kind = Json::kBool; v.yes = true; return true; }
        if (Word("false")) { v.kind = Json::kBool; return true; }
        if (Word("null")) return true;
        const size_t from = at;
        while (at < s.size() && at - from < 40 && ((s[at] >= '0' && s[at] <= '9') || '-' == s[at] || '+' == s[at] || '.' == s[at] || 'e' == s[at] || 'E' == s[at])) at++;
        if (at == from) return false;
        char * end = nullptr;
        const std::string digits = s.substr(from, at - from);
        v.kind = Json::kNumber;
        v.number = strtod(digits.c_str(), &end);
        return end && !*end;
    }
};

// ---------------------------------------------------------------------------------
// Which file of which release
// ---------------------------------------------------------------------------------

struct Asset {
    std::string name, url, sha256;           // the hash as GitHub worked it out; empty if it says none
    uint64_t size = 0;
    bool named = false;                      // called what the mod is called
    Version version;                         // if its name has one
};

struct Release { Version version; std::string page; std::vector<Asset> assets; };

inline bool IsSha256(const std::string & s) {
    if (64 != s.size()) return false;
    for (size_t i = 0; i < s.size(); i++) if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return false;
    return true;
}

// A phone that uploads a file may write cs2vr-1_0_1.zip or cs2vr-1.0.1.bin for cs2vr-1.0.1.zip,
// so only letters and digits count. The server's files are in the same release and begin the
// same way.
inline bool LooksLikeTheMod(const std::string & name) {
    std::string plain;
    const std::string low = Lower(name);
    for (size_t i = 0; i < low.size(); i++) if ((low[i] >= 'a' && low[i] <= 'z') || (low[i] >= '0' && low[i] <= '9')) plain += low[i];
    return StartsWith(plain, "cs2vr") && plain.size() > 5 && plain[5] >= '0' && plain[5] <= '9' && std::string::npos == plain.find("source");
}

inline bool LooksLikeSomethingElse(const std::string & name) {
    const std::string low = Lower(name);
    static const char * const others[] = { "server", "addon", "add-on", "add_on", "source", "symbol", ".txt", ".sha", ".md", ".pdb", ".png", ".jpg", ".mp4" };
    for (size_t i = 0; i < sizeof(others) / sizeof(others[0]); i++) if (std::string::npos != low.find(others[i])) return true;
    return false;
}

inline bool NewerFirst(const Release & a, const Release & b) { return a.version.Compare(b.version) > 0; }

// GitHub's list of releases, finished ones only, the newest version first. False: not such a list.
inline bool ReadReleases(const std::string & text, std::vector<Release> & out, const std::string & repository = kRepository) {
    Json list;
    out.clear();
    if (!JsonReader::Read(text, list) || Json::kList != list.kind) return false;
    const std::string from = "https://github.com/" + repository + "/releases/";
    for (size_t i = 0; i < list.items.size(); i++) {
        const Json & r = list.items[i];
        if (Json::kObject != r.kind || r["draft"].yes || r["prerelease"].yes) continue;
        Release release;
        release.version = ParseVersion(r["tag_name"].text);
        if (!release.version.known && std::string::npos == r["tag_name"].text.find('.')) release.version = ParseVersion(r["name"].text);
        if (!release.version.known) continue;
        release.page = StartsWith(Lower(r["html_url"].text), Lower(from)) ? r["html_url"].text : from;
        const Json & assets = r["assets"];
        for (size_t k = 0; k < assets.items.size(); k++) {
            const Json & a = assets.items[k];
            Asset asset;
            asset.name = a["name"].text;
            asset.url = a["browser_download_url"].text;
            const double size = a["size"].number;
            if (Json::kObject != a.kind || (Json::kText == a["state"].kind && "uploaded" != a["state"].text)) continue;
            if (!(size >= (double)kLeastZip && size <= (double)kMostZip)) continue;
            asset.size = (uint64_t)size;
            if (!StartsWith(Lower(asset.url), Lower(from) + "download/") || !ParseUrl(asset.url).ok || std::string::npos != asset.url.find("..")) continue;
            const std::string digest = Lower(a["digest"].text);
            if (StartsWith(digest, "sha256:") && IsSha256(digest.substr(7))) asset.sha256 = digest.substr(7);
            asset.named = LooksLikeTheMod(asset.name);
            if (asset.named) asset.version = ParseVersion(asset.name);
            if (!asset.named && LooksLikeSomethingElse(asset.name)) continue;
            release.assets.push_back(asset);
        }
        std::stable_sort(release.assets.begin(), release.assets.end(), [](const Asset & a, const Asset & b) { return a.named && !b.named; });
        out.push_back(release);
    }
    std::stable_sort(out.begin(), out.end(), NewerFirst);
    return true;
}

struct Choice { bool found = false; Release release; std::string note; };

// The newest release after this version that has the mod in it. A release also holds the files that
// did not change, so version 1.0.2 of the server may come with cs2vr-1.0.1.zip.
// One that has only the server's
// files is passed over; one with a file nobody can name is looked into if there is no better.
inline Choice Choose(const std::vector<Release> & releases, const Version & mine) {
    Choice c;
    const Release * unsure = nullptr;
    for (size_t i = 0; i < releases.size(); i++) {
        if (releases[i].version.Compare(mine) <= 0) break;
        if (releases[i].assets.empty()) { if (c.note.empty()) c.note = "Version " + releases[i].version.Text() + " is out, but without a file for the mod. It should be called cs2vr-" + releases[i].version.Text() + ".zip."; continue; }
        if (!releases[i].assets[0].named) { if (!unsure) unsure = &releases[i]; continue; }
        c.release = releases[i];
        c.release.assets.clear();
        for (size_t k = 0; k < releases[i].assets.size(); k++) {
            // The fourth number is a phone's: it writes a second copy as 1.0.0.1.
            Version v = releases[i].assets[k].version;
            v.part[3] = mine.part[3];
            if (releases[i].assets[k].named && (!v.known || v.Compare(mine) > 0)) c.release.assets.push_back(releases[i].assets[k]);
        }
        c.found = !c.release.assets.empty();
        return c;
    }
    if (unsure) { c.found = true; c.release = *unsure; if (c.release.assets.size() > 3) c.release.assets.resize(3); }
    return c;
}

// ---------------------------------------------------------------------------------
// SHA-256 and CRC-32
// ---------------------------------------------------------------------------------

class Sha256 {
public:
    Sha256() {
        static const uint32_t start[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
        memcpy(h, start, sizeof(h));
    }
    void Add(const void * data, size_t n) {
        const unsigned char * p = (const unsigned char *)data;
        total += n;
        while (n > 0) {
            const size_t take = std::min(n, sizeof(part) - have);
            memcpy(part + have, p, take);
            have += take; p += take; n -= take;
            if (sizeof(part) == have) { Block(part); have = 0; }
        }
    }
    std::string Done() {
        const uint64_t bits = total * 8;
        const unsigned char one = 0x80, none = 0;
        Add(&one, 1);
        while (56 != have) Add(&none, 1);
        unsigned char length[8];
        for (int i = 0; i < 8; i++) length[i] = (unsigned char)(bits >> (56 - 8 * i));
        Add(length, 8);
        static const char digits[] = "0123456789abcdef";
        std::string out;
        for (int i = 0; i < 8; i++) for (int k = 28; k >= 0; k -= 4) out += digits[(h[i] >> k) & 15];
        return out;
    }

private:
    uint32_t h[8];
    unsigned char part[64];
    size_t have = 0;
    uint64_t total = 0;

    static uint32_t Turn(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
    void Block(const unsigned char * p) {
        static const uint32_t k[64] = {
            0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
            0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
            0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
            0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
        uint32_t w[64], v[8];
        for (int i = 0; i < 16; i++) w[i] = ((uint32_t)p[4 * i] << 24) | ((uint32_t)p[4 * i + 1] << 16) | ((uint32_t)p[4 * i + 2] << 8) | p[4 * i + 3];
        for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (Turn(w[i - 15], 7) ^ Turn(w[i - 15], 18) ^ (w[i - 15] >> 3)) + w[i - 7] + (Turn(w[i - 2], 17) ^ Turn(w[i - 2], 19) ^ (w[i - 2] >> 10));
        memcpy(v, h, sizeof(v));
        for (int i = 0; i < 64; i++) {
            const uint32_t a = v[7] + (Turn(v[4], 6) ^ Turn(v[4], 11) ^ Turn(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + k[i] + w[i];
            const uint32_t b = (Turn(v[0], 2) ^ Turn(v[0], 13) ^ Turn(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            for (int j = 7; j > 0; j--) v[j] = v[j - 1];
            v[4] += a;
            v[0] = a + b;
        }
        for (int i = 0; i < 8; i++) h[i] += v[i];
    }
};

inline std::string Sha256Of(const std::string & s) { Sha256 h; h.Add(s.data(), s.size()); return h.Done(); }

inline uint32_t Crc32(const std::string & s) {
    static uint32_t table[256];
    static bool made = false;
    if (!made) { for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1; table[i] = c; } made = true; }
    uint32_t c = 0xffffffffu;
    for (size_t i = 0; i < s.size(); i++) c = table[(c ^ (unsigned char)s[i]) & 255] ^ (c >> 8);
    return ~c;
}

// ---------------------------------------------------------------------------------
// The zip
// ---------------------------------------------------------------------------------

// Deflate, as RFC 1951 has it. True only if exactly `size` bytes came out.
class Inflate {
public:
    static bool Run(const unsigned char * from, size_t n, size_t size, std::string & out) {
        Inflate f(from, n, size, out);
        out.clear();
        out.reserve(size);
        return f.All() && out.size() == size;
    }

private:
    struct Tree { short count[16], symbol[288]; };
    const unsigned char * in;
    size_t left, most;
    std::string & out;
    uint32_t held = 0;
    int bits = 0;
    bool bad = false;

    Inflate(const unsigned char * from, size_t n, size_t size, std::string & to) : in(from), left(n), most(size), out(to) {}
    Inflate & operator=(const Inflate &);

    int Take(int n) {
        while (bits < n) {
            if (0 == left) { bad = true; return 0; }
            held |= (uint32_t)*in++ << bits;
            left--;
            bits += 8;
        }
        const int v = (int)(held & ((1u << n) - 1));
        held >>= n;
        bits -= n;
        return v;
    }
    // How many codes are missing from it; below nought, too many.
    static int Build(Tree & t, const unsigned char * lengths, int n) {
        memset(t.count, 0, sizeof(t.count));
        for (int i = 0; i < n; i++) t.count[lengths[i]]++;
        if (n == t.count[0]) return 0;
        int room = 1;
        for (int i = 1; i < 16; i++) { room = (room << 1) - t.count[i]; if (room < 0) return room; }
        short at[16];
        at[1] = 0;
        for (int i = 1; i < 15; i++) at[i + 1] = (short)(at[i] + t.count[i]);
        for (int i = 0; i < n; i++) if (lengths[i]) t.symbol[at[lengths[i]]++] = (short)i;
        return room;
    }
    int Decode(const Tree & t) {
        int code = 0, first = 0, index = 0;
        for (int i = 1; i < 16; i++) {
            code |= Take(1);
            if (bad) return -1;
            const int count = t.count[i];
            if (code - count < first) return t.symbol[index + (code - first)];
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        bad = true;
        return -1;
    }
    bool Codes(const Tree & lengths, const Tree & ways) {
        static const short base[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
        static const short more[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
        static const short far1[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
        static const short far2[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
        for (;;) {
            int s = Decode(lengths);
            if (s < 0) return false;
            if (s < 256) { if (out.size() >= most) return false; out += (char)s; continue; }
            if (256 == s) return true;
            s -= 257;
            if (s >= 29) return false;
            size_t length = (size_t)(base[s] + Take(more[s]));
            const int d = Decode(ways);
            if (d < 0 || d >= 30) return false;
            const size_t back = (size_t)(far1[d] + Take(far2[d]));
            if (bad || back > out.size() || length > most - out.size()) return false;
            while (length--) out += out[out.size() - back];
        }
    }
    bool All() {
        for (int last = 0; !last;) {
            last = Take(1);
            const int kind = Take(2);
            if (bad || 3 == kind) return false;
            Tree lengths, ways;
            unsigned char l[320];
            if (0 == kind) {
                held = 0; bits = 0;
                if (left < 4) return false;
                const size_t n = (size_t)in[0] | ((size_t)in[1] << 8), other = (size_t)in[2] | ((size_t)in[3] << 8);
                in += 4; left -= 4;
                if (n != (~other & 0xffff) || n > left || n > most - out.size()) return false;
                out.append((const char *)in, n);
                in += n; left -= n;
                continue;
            }
            if (1 == kind) {
                for (int i = 0; i < 288; i++) l[i] = (unsigned char)(i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8);
                Build(lengths, l, 288);
                for (int i = 0; i < 30; i++) l[i] = 5;
                Build(ways, l, 30);
            } else {
                static const unsigned char order[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
                const int nl = Take(5) + 257, nd = Take(5) + 1, nc = Take(4) + 4;
                if (bad || nl > 286 || nd > 30) return false;
                memset(l, 0, sizeof(l));
                for (int i = 0; i < nc; i++) l[order[i]] = (unsigned char)Take(3);
                if (bad || 0 != Build(lengths, l, 19)) return false;
                memset(l, 0, sizeof(l));
                for (int i = 0; i < nl + nd;) {
                    const int s = Decode(lengths);
                    if (s < 0) return false;
                    if (s < 16) { l[i++] = (unsigned char)s; continue; }
                    int same = 0, times = 0;
                    if (16 == s) { if (0 == i) return false; same = l[i - 1]; times = 3 + Take(2); }
                    else times = 17 == s ? 3 + Take(3) : 11 + Take(7);
                    if (bad || i + times > nl + nd) return false;
                    while (times--) l[i++] = (unsigned char)same;
                }
                if (0 == l[256]) return false;
                unsigned char far3[32];
                memcpy(far3, l + nl, (size_t)nd);
                int room = Build(lengths, l, nl);
                if (room && (room < 0 || nl != lengths.count[0] + lengths.count[1])) return false;
                room = Build(ways, far3, nd);
                if (room && (room < 0 || nd != ways.count[0] + ways.count[1])) return false;
            }
            if (!Codes(lengths, ways)) return false;
        }
        return !bad;
    }
};

// A name that can only be a file inside the folder it is unpacked into, on Windows.
inline bool IsSafeName(const std::string & name) {
    if (name.empty() || name.size() > 180 || '/' == name[0] || '/' == name[name.size() - 1]) return false;
    size_t from = 0;
    while (from <= name.size()) {
        size_t to = name.find('/', from);
        if (std::string::npos == to) to = name.size();
        const std::string part = name.substr(from, to - from);
        if (part.empty() || "." == part || ".." == part || '.' == part[part.size() - 1] || ' ' == part[part.size() - 1]) return false;
        for (size_t i = 0; i < part.size(); i++) {
            const unsigned char c = (unsigned char)part[i];
            if (c < 32 || c > 126 || strchr("\\:*?\"<>|", c)) return false;
        }
        std::string stem = Lower(part.substr(0, part.find('.')));
        if ("con" == stem || "prn" == stem || "aux" == stem || "nul" == stem) return false;
        if (4 == stem.size() && (StartsWith(stem, "com") || StartsWith(stem, "lpt"))) return false;
        from = to + 1;
    }
    return true;
}

struct ZipFile { std::string name; uint32_t crc = 0, packed = 0, size = 0, at = 0; int method = 0; };

inline uint32_t Little(const std::string & s, size_t at, int n) {
    uint32_t v = 0;
    for (int i = 0; i < n; i++) v |= (uint32_t)(unsigned char)s[at + (size_t)i] << (8 * i);
    return v;
}

// What is in it, from the list at its end. Folders are left out. A zip with a link, a password
// or a name that leads out of the folder is refused whole.
inline bool ZipList(const std::string & zip, std::vector<ZipFile> & out, std::string & why) {
    out.clear();
    why = "it is not a zip, or not all of one";
    if (zip.size() < 22) return false;
    size_t end = zip.size() - 22;
    const size_t lowest = zip.size() > 22 + 65535 ? zip.size() - 22 - 65535 : 0;
    while (0x06054b50u != Little(zip, end, 4)) { if (end == lowest) return false; end--; }
    const size_t count = Little(zip, end + 10, 2), bytes = Little(zip, end + 12, 4), start = Little(zip, end + 16, 4);
    if (start > end || bytes > end - start || count > 4000) return false;
    size_t p = start;
    uint64_t total = 0;
    std::map<std::string, bool> seen;
    for (size_t i = 0; i < count; i++) {
        if (p + 46 > start + bytes || 0x02014b50u != Little(zip, p, 4)) return false;
        const uint32_t flags = Little(zip, p + 8, 2), outside = Little(zip, p + 38, 4), madeBy = Little(zip, p + 5, 1);
        const size_t nameSize = Little(zip, p + 28, 2), extra = Little(zip, p + 30, 2), comment = Little(zip, p + 32, 2);
        ZipFile f;
        f.method = (int)Little(zip, p + 10, 2);
        f.crc = Little(zip, p + 16, 4);
        f.packed = Little(zip, p + 20, 4);
        f.size = Little(zip, p + 24, 4);
        f.at = Little(zip, p + 42, 4);
        if (p + 46 + nameSize + extra + comment > start + bytes) return false;
        f.name = zip.substr(p + 46, nameSize);
        p += 46 + nameSize + extra + comment;
        // Windows' own zipping writes the wrong slash.
        for (size_t k = 0; k < f.name.size(); k++) if ('\\' == f.name[k]) f.name[k] = '/';
        if (!f.name.empty() && '/' == f.name[f.name.size() - 1]) {
            if (0 != f.size || !IsSafeName(f.name.substr(0, f.name.size() - 1))) { why = "it has a folder that is no folder"; return false; }
            continue;
        }
        if (!IsSafeName(f.name)) { why = "it has a file with a name that is not allowed"; return false; }
        if (seen[Lower(f.name)]) { why = "it has a file twice"; return false; }
        seen[Lower(f.name)] = true;
        if (3 == madeBy && 0xa000u == ((outside >> 16) & 0xf000u)) { why = "it has a link in it"; return false; }
        if (0 != (flags & 1) || (0 != f.method && 8 != f.method)) { why = "it is packed in a way that is not read here"; return false; }
        total += f.size;
        if (total > kMostUnpacked) { why = "it is too big"; return false; }
        out.push_back(f);
    }
    why.clear();
    return !out.empty();
}

inline bool ZipRead(const std::string & zip, const ZipFile & f, std::string & out) {
    out.clear();
    if ((size_t)f.at + 30 > zip.size() || 0x04034b50u != Little(zip, f.at, 4)) return false;
    const size_t data = (size_t)f.at + 30 + Little(zip, (size_t)f.at + 26, 2) + Little(zip, (size_t)f.at + 28, 2);
    if (data > zip.size() || f.packed > zip.size() - data) return false;
    if (0 == f.method) { if (f.packed != f.size) return false; out = zip.substr(data, f.size); }
    else if (!Inflate::Run((const unsigned char *)zip.data() + data, f.packed, f.size, out)) return false;
    return Crc32(out) == f.crc;
}

// ---------------------------------------------------------------------------------
// The list every release carries: what it is, and each of its files with its hash
//
//     cs2vr 1.0.0
//     <sha-256>  hook/x64/AfxHookSource2.dll
// ---------------------------------------------------------------------------------

struct Package {
    Version version;
    std::vector<std::pair<std::string, std::string> > files;     // name, hash
    bool Has(const std::string & name) const {
        for (size_t i = 0; i < files.size(); i++) if (Lower(files[i].first) == Lower(name)) return true;
        return false;
    }
};

// What the player's own folder holds beside the mod, and no release may touch.
inline bool IsThePlayers(const std::string & name) {
    const std::string low = Lower(name);
    return StartsWith(low, "settings/") || StartsWith(low, "update/") || "settings" == low || "update" == low;
}

inline bool ParsePackage(const std::string & text, Package & out) {
    out = Package();
    std::map<std::string, bool> seen;
    for (size_t p = StartsWith(text, "\xef\xbb\xbf") ? 3 : 0, line = 0; p < text.size(); line++) {
        size_t e = text.find('\n', p);
        if (std::string::npos == e) e = text.size();
        std::string s = text.substr(p, e - p);
        p = e + 1;
        while (!s.empty() && ('\r' == s[s.size() - 1] || ' ' == s[s.size() - 1])) s.resize(s.size() - 1);
        if (0 == line) {
            if (!StartsWith(s, "cs2vr ")) return false;
            out.version = ParseVersion(s.substr(6));
            if (!out.version.known) return false;
            continue;
        }
        if (s.empty()) continue;
        if (s.size() < 67 || ' ' != s[64] || ' ' != s[65] || !IsSha256(s.substr(0, 64))) return false;
        const std::string name = s.substr(66);
        if (!IsSafeName(name) || IsThePlayers(name) || Lower(kListName) == Lower(name) || seen[Lower(name)]) return false;
        seen[Lower(name)] = true;
        out.files.push_back(std::make_pair(name, s.substr(0, 64)));
    }
    return out.version.known && out.Has("cs2vr.exe") && out.Has("hook/x64/AfxHookSource2.dll");
}

// Whether a downloaded zip is the mod in the version that its release or its name says, whole, and
// newer than this one. The files come out checked.
struct Unpacked { Package package; std::string list; std::vector<std::pair<std::string, std::string> > files; };

inline bool OpenPackage(const std::string & zip, const Version & release, const Version & mine, Unpacked & out, std::string & why, const Version & named = Version()) {
    std::vector<ZipFile> in;
    out = Unpacked();
    if (!ZipList(zip, in, why)) return false;

    // Packed as a folder, by somebody who unpacked it first and zipped it again: the same thing.
    std::string folder;
    bool all = true;
    const size_t slash = in[0].name.find('/');
    if (std::string::npos != slash) folder = in[0].name.substr(0, slash + 1);
    for (size_t i = 0; i < in.size(); i++) all = all && !folder.empty() && StartsWith(in[i].name, folder);
    if (all) for (size_t i = 0; i < in.size(); i++) in[i].name = in[i].name.substr(folder.size());

    const ZipFile * list = nullptr;
    for (size_t i = 0; i < in.size(); i++) if (Lower(in[i].name) == kListName) list = &in[i];
    if (!list || list->size > 1024 * 1024 || !ZipRead(zip, *list, out.list) || !ParsePackage(out.list, out.package)) { why = "it is not the mod"; return false; }
    if (0 != out.package.version.Compare(release) && !(named.known && 0 == out.package.version.Compare(named))) { why = "the release is called " + release.Text() + " and the file in it is version " + out.package.version.Text(); return false; }
    if (out.package.version.Compare(mine) <= 0) { why = "it is not newer"; return false; }
    if (in.size() != out.package.files.size() + 1) { why = "its files are not the ones on its list"; return false; }
    for (size_t i = 0; i < in.size(); i++) {
        if (&in[i] == list) continue;
        std::string hash;
        for (size_t k = 0; k < out.package.files.size(); k++) if (out.package.files[k].first == in[i].name) hash = out.package.files[k].second;
        std::string data;
        if (hash.empty()) { why = "its files are not the ones on its list"; return false; }
        if (!ZipRead(zip, in[i], data) || Sha256Of(data) != hash) { why = "a file in it is damaged: " + in[i].name; return false; }
        out.files.push_back(std::make_pair(in[i].name, data));
    }
    return true;
}

// ---------------------------------------------------------------------------------
// Changing the files, so that it can be undone at any moment
//
// Everything is moved, one file at a time: the old one to update\old, the new one to its place.
// The plan is written down first. A PC that goes off halfway finds it at the next start.
// ---------------------------------------------------------------------------------

struct Move { std::string name; bool had = false, gets = false; };       // there was one; there is a new one

struct Plan { std::string from, to; std::vector<Move> moves; };

inline std::string PlanText(const Plan & p) {
    std::string s = "cs2vr update " + p.from + " " + p.to + "\n";
    for (size_t i = 0; i < p.moves.size(); i++) s += std::string(p.moves[i].had ? "o" : "-") + (p.moves[i].gets ? "n " : "- ") + p.moves[i].name + "\n";
    return s + "end\n";
}

// False for one that was itself cut off: then nothing has been moved yet.
inline bool ParsePlan(const std::string & text, Plan & out) {
    out = Plan();
    size_t p = 0;
    bool ended = false;
    for (int line = 0; p < text.size(); line++) {
        const size_t e = text.find('\n', p);
        if (std::string::npos == e || ended) return false;
        const std::string s = text.substr(p, e - p);
        p = e + 1;
        if (0 == line) {
            if (!StartsWith(s, "cs2vr update ")) return false;
            const size_t space = s.find(' ', 13);
            if (std::string::npos == space) return false;
            out.from = s.substr(13, space - 13);
            out.to = s.substr(space + 1);
        } else if ("end" == s) {
            ended = true;
        } else {
            if (s.size() < 4 || ('o' != s[0] && '-' != s[0]) || ('n' != s[1] && '-' != s[1]) || ' ' != s[2] || !IsSafeName(s.substr(3)) || IsThePlayers(s.substr(3))) return false;
            Move m;
            m.had = 'o' == s[0];
            m.gets = 'n' == s[1];
            m.name = s.substr(3);
            out.moves.push_back(m);
        }
    }
    return ended;
}

} // namespace Cs2VrUpdate
