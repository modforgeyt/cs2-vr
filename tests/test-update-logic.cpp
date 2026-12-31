// Tests for tools/launcher/UpdateLogic.h: what the updater makes of GitHub's answers, of zips
// and of its own plan. The downloading and moving is tried with the real program: tests/update.
#include <string.h>
#include <string>
#include <vector>
#include "check.h"
#include "../tools/launcher/UpdateLogic.h"

using namespace Cs2VrUpdate;

static Version V(const char * s) { return ParseVersion(s); }
static bool Is(const char * s, const char * text) { const Version v = V(s); return v.known && v.Text() == text; }

static void TestVersions() {
    check::Case("versions as people write them");
    CHECK(Is("1.0.0", "1.0.0") && Is("v1.0.2", "1.0.2") && Is("1.0", "1.0.0") && Is("CS2 VR 1.2.3 for the Index", "1.2.3") && Is("cs2vr-1_0_1", "1.0.1") && Is("1.0.0.7", "1.0.0.7") && Is("V 2.10", "2.10.0"));
    CHECK(!V("").known && !V("v1").known && !V("release").known && !V("CS2 VR").known && !V("1.1.0-beta").known && !V("1.1.0rc1").known && !V("1.").known && !V("1.2.3.4.5").known && !V("12345678.1").known);
    CHECK(Is("1.0.1.", "1.0.1") && Is("1.0.1 - fixes", "1.0.1") && Is("1.0.1-1", "1.0.1"));
    CHECK(V("1.0.10").Compare(V("1.0.9")) > 0 && V("1.0").Compare(V("1.0.0")) == 0 && V("0.9.9").Compare(V("1.0")) < 0 && V("2.0").Compare(V("1.99.99")) > 0);
}

static std::string A(const char * name, long size, const char * digest = "sha256:0000000000000000000000000000000000000000000000000000000000000000", const char * url = nullptr) {
    return std::string("{\"name\":\"") + name + "\",\"state\":\"uploaded\",\"size\":" + std::to_string(size) + ",\"digest\":" + (digest ? std::string("\"") + digest + "\"" : "null")
        + ",\"browser_download_url\":\"" + (url ? url : "https://github.com/modforgeyt/cs2-vr/releases/download/v1/" ) + (url ? "" : name) + "\"}";
}
static std::string R(const char * tag, const std::string & assets, const char * more = "") {
    return std::string("{\"tag_name\":\"") + tag + "\",\"name\":\"Title \\u00e9 \\\"x\\\" 9.9.9\",\"draft\":false,\"prerelease\":false,\"body\":\"{\\n \\\"tag_name\\\": \\\"v8.0.0\\\" }\"," + more
        + "\"html_url\":\"https://github.com/modforgeyt/cs2-vr/releases/tag/" + tag + "\",\"assets\":[" + assets + "]}";
}
static Choice Pick(const std::string & list, const char * mine = "1.0.0") {
    std::vector<Release> r;
    Choice none; none.note = "not a list";
    return ReadReleases("[" + list + "]", r) ? Choose(r, V(mine)) : none;
}

static void TestReleases() {
    check::Case("which release, and which file of it");
    const long mb = 6000000;
    Choice c = Pick(R("v1.0.1", A("cs2vr-1.0.1.zip", mb)));
    CHECK(c.found && "1.0.1" == c.release.version.Text() && 1 == c.release.assets.size() && c.note.empty());
    CHECK(!Pick(R("v1.0.0", A("cs2vr-1.0.0.zip", mb))).found && !Pick(R("v0.9.2", A("cs2vr-0.9.2.zip", mb))).found && !Pick("").found);
    CHECK(Pick("").note.empty() && Pick(R("v1.0.0", "")).note.empty());
    // In any order, the newest counts; a draft and one that is not finished do not.
    c = Pick(R("v1.0.2", A("cs2vr-1.0.2.zip", mb)) + "," + R("v1.0.10", A("cs2vr-1.0.10.zip", mb)) + "," + R("1.0.3", A("cs2vr-1.0.3.zip", mb)));
    CHECK(c.found && "1.0.10" == c.release.version.Text());
    std::string draft = R("v3.0.0", A("cs2vr-3.0.0.zip", mb)), early = R("v2.0.0", A("cs2vr-2.0.0.zip", mb));
    draft.replace(draft.find("\"draft\":false"), 13, "\"draft\":true"); early.replace(early.find("\"prerelease\":false"), 18, "\"prerelease\":true");
    CHECK(!Pick(draft + "," + early).found);
    // One that is only for fun is marked as not finished: nobody is offered it, whoever took it by
    // hand is not taken back, and gets the next real one like everybody else.
    {
        std::string joke = R("v1.7.1", A("cs2vr-1.7.1.zip", mb));
        joke.replace(joke.find("\"prerelease\":false"), 18, "\"prerelease\":true");
        const std::string now = joke + "," + R("v1.7.0", A("cs2vr-1.7.0.zip", mb)), later = R("v1.7.2", A("cs2vr-1.7.2.zip", mb)) + "," + now;
        c = Pick(now, "1.6.0"); CHECK(c.found && "1.7.0" == c.release.version.Text());
        CHECK(!Pick(now, "1.7.0").found && !Pick(now, "1.7.1").found);
        c = Pick(later, "1.7.0"); CHECK(c.found && "1.7.2" == c.release.version.Text());
        c = Pick(later, "1.7.1"); CHECK(c.found && "1.7.2" == c.release.version.Text());
    }
    // The server's files are beside it.
    const std::string server = A("cs2-private-server-1.0.1.zip", mb) + "," + A("vr-addon-for-rented-servers-1.0.1.zip", mb) + "," + A("cs2_private_server_1_0_1.bin", mb) + "," + A("vr_addon_for_rented_servers_1_0_1 (1).zip", mb);
    c = Pick(R("v1.0.1", server + "," + A("cs2vr-1.0.1.zip", mb)));
    CHECK(c.found && 1 == c.release.assets.size() && "cs2vr-1.0.1.zip" == c.release.assets[0].name);
    // A release with only those is passed over, and the one before it has the mod.
    c = Pick(R("v1.0.2", server) + "," + R("v1.0.1", A("cs2vr-1.0.1.zip", mb)));
    CHECK(c.found && "1.0.1" == c.release.version.Text());
    c = Pick(R("v1.0.2", server));
    CHECK(!c.found && std::string::npos != c.note.find("cs2vr-1.0.2.zip"));

    // The server's 1.0.2, with the mod as it was, or with the mod's 1.0.1.
    c = Pick(R("v1.0.2", server + "," + A("cs2vr-1_0_0.zip", mb))); CHECK(!c.found && c.note.empty());
    c = Pick(R("v1.0.2", server + "," + A("cs2vr-1.0.0.1.zip", mb)) + "," + R("v1.0.1", A("cs2vr-1.0.0.zip", mb))); CHECK(!c.found && c.note.empty());
    c = Pick(R("v1.0.2", server + "," + A("cs2vr-1.0.0.zip", mb) + "," + A("cs2vr-1.0.1.zip", mb))); CHECK(c.found && 1 == c.release.assets.size() && "1.0.1" == c.release.assets[0].version.Text());

    check::Case("names a phone has changed");
    const char * const same[] = { "cs2vr-1_0_1.zip", "cs2vr-1.0.1.bin", "CS2VR.1.0.1.ZIP", "cs2vr_1_0_1_zip", "cs2vr-1.0.1.1.zip", "cs2vr101.zip", "cs2-vr-1.0.1.zip" };
    for (size_t i = 0; i < sizeof(same) / sizeof(same[0]); i++) { c = Pick(R("v1.0.1", server + "," + A(same[i], mb))); CHECK(c.found && c.release.assets[0].named && same[i] == c.release.assets[0].name); }
    c = Pick(R("v1.0.1", server + "," + A("document_4711.bin", mb)));
    CHECK(c.found && 1 == c.release.assets.size() && !c.release.assets[0].named);          // looked into, and the list inside decides
    CHECK(!LooksLikeTheMod("cs2vr-1.0.1-source.zip") && !LooksLikeTheMod("cs2vr.zip") && !LooksLikeTheMod("cs2-vr-addon-1.0.zip"));
    CHECK(!Pick(R("v1.0.1", A("cs2vr-1.0.1.zip.sha256", 90))).found);

    check::Case("a file from anywhere else is not one of ours");
    const char * const bad[] = { "https://github.com/somebody/cs2-vr/releases/download/v1/cs2vr-1.0.1.zip", "http://github.com/modforgeyt/cs2-vr/releases/download/v1/cs2vr-1.0.1.zip",
        "https://github.com.evil.example/modforgeyt/cs2-vr/releases/download/v1/x.zip", "https://github.com/modforgeyt/cs2-vr/releases/download/../../../../x/y/z.zip", "https://github.com@evil.example/modforgeyt/cs2-vr/releases/download/x.zip", "" };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) CHECK(!Pick(R("v1.0.1", A("cs2vr-1.0.1.zip", mb, "sha256:0000000000000000000000000000000000000000000000000000000000000000", bad[i]))).found);
    CHECK(!Pick(R("v1.0.1", A("cs2vr-1.0.1.zip", 900000000))).found && !Pick(R("v1.0.1", A("cs2vr-1.0.1.zip", -5))).found);
    c = Pick(R("v1.0.1", A("cs2vr-1.0.1.zip", mb, nullptr))); CHECK(c.found && c.release.assets[0].sha256.empty());
    c = Pick(R("v1.0.1", A("cs2vr-1.0.1.zip", mb, "md5:abc"))); CHECK(c.found && c.release.assets[0].sha256.empty());

    check::Case("addresses");
    CHECK(ParseUrl("https://api.github.com/x?y=1").ok && !ParseUrl("https://github.com").ok && !ParseUrl("https://github.com:444/x").ok && !ParseUrl("https://a@github.com/x").ok && !ParseUrl("https://github.com/a b").ok && !ParseUrl("https://github.com/a\r\nX: y").ok && !ParseUrl("ftp://github.com/").ok);
    CHECK(IsGitHubHost("github.com") && IsGitHubHost("release-assets.githubusercontent.com") && !IsGitHubHost("githubusercontent.com.evil.example") && !IsGitHubHost("evilgithubusercontent.com") && !IsGitHubHost("notgithub.com") && !IsGitHubHost(""));

    check::Case("answers that are no list of releases");
    std::vector<Release> r;
    const char * const junk[] = { "", "{}", "[", "[1,]", "[{\"a\":}]", "<html>", "{\"message\":\"Not Found\"}", "[{\"tag_name\":\"v1.0.1\"", "[\"\\u12\"]", "[tru]", "[] x", "null" };
    for (size_t i = 0; i < sizeof(junk) / sizeof(junk[0]); i++) CHECK(!ReadReleases(junk[i], r) || ('[' == junk[i][0] && r.empty() && 0 == strcmp(junk[i], "[]")));
    CHECK(!ReadReleases(std::string(100000, '['), r) && ReadReleases("[1,null,\"x\",{\"tag_name\":5},{\"assets\":7,\"tag_name\":\"1.0.5\"}]", r) && 1 == r.size());
}

static void TestHash() {
    check::Case("SHA-256 and CRC-32 by the standard's own examples");
    CHECK("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" == Sha256Of(""));
    CHECK("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" == Sha256Of("abc"));
    CHECK("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1" == Sha256Of("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"));
    CHECK("cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0" == Sha256Of(std::string(1000000, 'a')));
    Sha256 h;
    const std::string s(1000, 'q');
    for (size_t i = 0; i < s.size(); i += 7) h.Add(s.data() + i, i + 7 > s.size() ? s.size() - i : 7);
    CHECK(h.Done() == Sha256Of(s));
    CHECK(0xcbf43926u == Crc32("123456789") && 0 == Crc32(""));
}

// A zip made here, not packed.
static void Put(std::string & s, uint32_t v, int n) { for (int i = 0; i < n; i++) s += (char)(v >> (8 * i)); }
struct Made { std::string body, list; int count = 0; };
static void Add(Made & z, const std::string & name, const std::string & data, uint32_t outside = 0, int madeBy = 0, int method = 0, const std::string & packed = "") {
    const std::string & raw = method ? packed : data;
    const uint32_t at = (uint32_t)z.body.size(), crc = Crc32(data);
    Put(z.body, 0x04034b50, 4); Put(z.body, 20, 2); Put(z.body, 0, 2); Put(z.body, (uint32_t)method, 2); Put(z.body, 0, 4); Put(z.body, crc, 4); Put(z.body, (uint32_t)raw.size(), 4); Put(z.body, (uint32_t)data.size(), 4); Put(z.body, (uint32_t)name.size(), 2); Put(z.body, 0, 2);
    z.body += name + raw;
    Put(z.list, 0x02014b50, 4); z.list += (char)20; z.list += (char)madeBy; Put(z.list, 20, 2); Put(z.list, 0, 2); Put(z.list, (uint32_t)method, 2); Put(z.list, 0, 4); Put(z.list, crc, 4); Put(z.list, (uint32_t)raw.size(), 4); Put(z.list, (uint32_t)data.size(), 4);
    Put(z.list, (uint32_t)name.size(), 2); Put(z.list, 0, 2); Put(z.list, 0, 2); Put(z.list, 0, 2); Put(z.list, 0, 2); Put(z.list, outside, 4); Put(z.list, at, 4);
    z.list += name;
    z.count++;
}
static std::string Close(const Made & z, const std::string & comment = "") {
    std::string s = z.body + z.list;
    Put(s, 0x06054b50, 4); Put(s, 0, 4); Put(s, (uint32_t)z.count, 2); Put(s, (uint32_t)z.count, 2); Put(s, (uint32_t)z.list.size(), 4); Put(s, (uint32_t)z.body.size(), 4); Put(s, (uint32_t)comment.size(), 2);
    return s + comment;
}
typedef std::vector<std::pair<std::string, std::string> > Files;
static Files Mod() { Files f; f.push_back(std::make_pair("cs2vr.exe", "the starter")); f.push_back(std::make_pair("hook/x64/AfxHookSource2.dll", "the hook")); f.push_back(std::make_pair("cfg/vr.cfg", "")); return f; }
static std::string ListOf(const char * version, const Files & files) { std::string s = std::string("cs2vr ") + version + "\r\n"; for (size_t i = 0; i < files.size(); i++) s += Sha256Of(files[i].second) + "  " + files[i].first + "\r\n"; return s; }
static std::string ZipOf(const Files & files, const std::string & list, const std::string & folder = "") {
    Made z;
    for (size_t i = 0; i < files.size(); i++) Add(z, folder + files[i].first, files[i].second);
    if (!list.empty()) Add(z, folder + "files.txt", list);
    return Close(z);
}

static void TestPackage() {
    check::Case("a zip that is the mod, whole and newer");
    const Files mod = Mod();
    const std::string good = ZipOf(mod, ListOf("1.0.1", mod));
    Unpacked u;
    std::string why;
    CHECK(OpenPackage(good, V("1.0.1"), V("1.0.0"), u, why) && 3 == u.files.size() && "the hook" == u.files[1].second && why.empty());
    CHECK(OpenPackage(ZipOf(mod, ListOf("1.0.1", mod), "cs2vr-1.0.1/"), V("1.0.1"), V("1.0.0"), u, why) && "cs2vr.exe" == u.files[0].first);

    CHECK(OpenPackage(good, V("1.0.2"), V("1.0.0"), u, why, V("1.0.1")));

    check::Case("and everything that is not");
    CHECK(!OpenPackage(good, V("1.0.2"), V("1.0.0"), u, why, V("1.0.3")) && !OpenPackage(good, V("1.0.2"), V("1.0.1"), u, why, V("1.0.1")));
    CHECK(!OpenPackage(good, V("1.0.2"), V("1.0.0"), u, why) && std::string::npos != why.find("1.0.2"));      // the wrong zip under a new name
    CHECK(!OpenPackage(good, V("1.0.1"), V("1.0.1"), u, why) && !OpenPackage(good, V("1.0.1"), V("2.0.0"), u, why));
    CHECK(!OpenPackage(ZipOf(mod, ""), V("1.0.1"), V("1.0.0"), u, why) && "it is not the mod" == why);
    Files less = mod; less.pop_back();
    CHECK(!OpenPackage(ZipOf(less, ListOf("1.0.1", mod)), V("1.0.1"), V("1.0.0"), u, why) && !OpenPackage(ZipOf(mod, ListOf("1.0.1", less)), V("1.0.1"), V("1.0.0"), u, why));
    Files other = mod; other[1].second = "another hook";
    CHECK(!OpenPackage(ZipOf(other, ListOf("1.0.1", mod)), V("1.0.1"), V("1.0.0"), u, why) && std::string::npos != why.find("damaged"));
    Files player = mod; player.push_back(std::make_pair("settings/cs2vr.ini", "x"));
    CHECK(!OpenPackage(ZipOf(player, ListOf("1.0.1", player)), V("1.0.1"), V("1.0.0"), u, why));
    Files noHook = mod; noHook.erase(noHook.begin() + 1);
    CHECK(!OpenPackage(ZipOf(noHook, ListOf("1.0.1", noHook)), V("1.0.1"), V("1.0.0"), u, why));
    // Cut off anywhere, or one byte wrong anywhere: never taken for whole and different.
    int cut = 0, changed = 0;
    for (size_t n = 0; n < good.size(); n++) if (OpenPackage(good.substr(0, n), V("1.0.1"), V("1.0.0"), u, why)) cut++;
    for (size_t n = 0; n < good.size(); n++) for (int bit = 0; bit < 8; bit++) {
        std::string s = good;
        s[n] = (char)(s[n] ^ (1 << bit));
        if (OpenPackage(s, V("1.0.1"), V("1.0.0"), u, why) && (u.files[0].second != mod[0].second || u.files[1].second != mod[1].second)) changed++;
    }
    CHECK(0 == cut && 0 == changed);

    check::Case("names that lead out of the folder, links, the same file twice");
    const char * const bad[] = { "../x", "a/../../x", "/x", "C:/x", "a//b", "a/./b", "x.", "x ", "con", "NUL.txt", "a/com1.dll", "a:b", "a\x01", "\\\\server\\x", "caf\xc3\xa9", "x|y", "" };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) { CHECK(!IsSafeName(bad[i])); Made z; Add(z, bad[i], "x"); std::vector<ZipFile> in; CHECK(!ZipList(Close(z), in, why)); }
    CHECK(IsSafeName("hook/x64/AfxHookSource2.dll") && IsSafeName("docs/images/a b.png") && IsSafeName("console.txt") && !IsSafeName(std::string(300, 'a')));
    std::vector<ZipFile> in;
    { Made z; Add(z, "a", "x"); Add(z, "A", "y"); CHECK(!ZipList(Close(z), in, why)); }
    { Made z; Add(z, "a", "/etc/passwd", 0xa1ff0000u, 3); CHECK(!ZipList(Close(z), in, why)); }
    { Made z; Add(z, "a\\b.txt", "x"); CHECK(ZipList(Close(z, "a comment"), in, why) && "a/b.txt" == in[0].name); }
    CHECK(!ZipList("", in, why) && !ZipList(std::string(100000, 'P'), in, why));
}

static void TestInflate() {
    check::Case("packed data: what zlib made, and rubbish");
    // "hello hello hello hello, cs2vr" and 300 times 'a', by zlib at its best.
    static const unsigned char words[] = { 0xcb,0x48,0xcd,0xc9,0xc9,0x57,0xc8,0x40,0x27,0x75,0x14,0x92,0x8b,0x8d,0xca,0x8a,0x00 };
    static const unsigned char many[] = { 0x4b,0x4c,0x1c,0x05,0xc4,0x02,0x00 };
    std::string out;
    CHECK(Inflate::Run(words, sizeof(words), 30, out) && "hello hello hello hello, cs2vr" == out);
    CHECK(Inflate::Run(many, sizeof(many), 300, out) && std::string(300, 'a') == out);
    CHECK(!Inflate::Run(words, sizeof(words), 29, out) && !Inflate::Run(words, sizeof(words), 31, out) && !Inflate::Run(words, 9, 30, out) && !Inflate::Run(words, 0, 0, out));
    unsigned seed = 5;
    int ran = 0;
    for (int run = 0; run < 60000; run++) {
        unsigned char junk[80];
        for (size_t i = 0; i < sizeof(junk); i++) { seed = seed * 1103515245u + 12345u; junk[i] = (unsigned char)(seed >> 16); }
        if (run & 1) { memcpy(junk, words, sizeof(words)); junk[(seed >> 8) % sizeof(words)] ^= (unsigned char)(1 << (seed % 8)); }
        if (Inflate::Run(junk, 1 + (seed >> 20) % sizeof(junk), (seed >> 5) % 400, out)) ran++;
    }
    printf("  %d of 60000 came out as some text of the right length\n", ran);
}

static void TestPlan() {
    check::Case("the plan, read back as it was written, and not at all when it was cut off");
    Plan p;
    p.from = "1.0.0"; p.to = "1.0.1";
    Move m;
    m.name = "cfg/new one.cfg"; m.gets = true; p.moves.push_back(m);
    m.name = "cfg/gone.cfg"; m.had = true; m.gets = false; p.moves.push_back(m);
    m.name = "cs2vr.exe"; m.gets = true; p.moves.push_back(m);
    const std::string text = PlanText(p);
    Plan q;
    CHECK(ParsePlan(text, q) && "1.0.0" == q.from && "1.0.1" == q.to && 3 == q.moves.size() && "cfg/new one.cfg" == q.moves[0].name && !q.moves[0].had && q.moves[1].had && !q.moves[1].gets && q.moves[2].had && q.moves[2].gets);
    for (size_t n = 0; n < text.size(); n++) CHECK(!ParsePlan(text.substr(0, n), q));
    CHECK(!ParsePlan("cs2vr update 1 2\non ../x\nend\n", q) && !ParsePlan("cs2vr update 1 2\non settings/cs2vr.ini\nend\n", q));
}

int main() {
    TestVersions();
    TestReleases();
    TestHash();
    TestPackage();
    TestInflate();
    TestPlan();
    printf("\n%d checks, %d failures\n", check::Checks(), check::Failures());
    return check::Failures() ? 1 : 0;
}
