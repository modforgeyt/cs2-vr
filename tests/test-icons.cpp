// Tests for MirvVrIcons.h: line drawings made here, as drawing programs write them. None of
// CS2's own is in this project.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <fstream>
#include <string>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrBody.h"
#include "../src/AfxHookSource2/MirvVrIcons.h"

using namespace MirvVrIcons;

static bool Make(const std::string & s, Icon & out, int w = 200, int h = 100) { return Draw(s.data(), s.size(), w, h, out); }
static float At(const Icon & i, double x, double y) { return i.a[(size_t)(int)(y * i.h) * i.w + (size_t)(int)(x * i.w)]; }
static float Light(const Icon & i, double x, double y) { return i.light[(size_t)(int)(y * i.h) * i.w + (size_t)(int)(x * i.w)]; }
static double Area(const Icon & i) { double s = 0; for (float a : i.a) s += a; return s / (double)i.a.size(); }
static std::string Svg(const std::string & in, const char * box = "0 0 20 10") { return std::string("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"") + box + "\">" + in + "</svg>"; }

static void TestShapes() {
    Icon i;
    check::Case("a shape is as large as fits, without the empty edge, and covers what it should");
    CHECK(Make(Svg("<path fill=\"#fff\" d=\"M5 2h10v5l-9 0z\"/>"), i) && 200 == i.w && 100 == i.h && At(i, .5, .5) > .99f && At(i, .01, .95) < .01f);
    CHECK(!Make(Svg("<path d=\"\"/>"), i) && !i.Is());
    CHECK(Make(Svg("<path fill=\"white\" d=\"M0,0 L20,0 0,10Z\"/>"), i) && fabs(Area(i) - 0.5) < 0.01 && At(i, .1, .1) > .99f && At(i, .9, .9) < .01f);
    CHECK(Make(Svg("<circle cx=\"10\" cy=\"5\" r=\"4\"/>"), i) && abs(i.w - 100) < 2 && abs(i.h - 100) < 2 && fabs(Area(i) - 3.14159265358979 / 4) < 0.01);
    CHECK(Make(Svg("<ellipse cx=\"10\" cy=\"5\" rx=\"8\" ry=\"4\"/>"), i) && 200 == i.w && fabs(Area(i) - 3.14159265358979 / 4) < 0.01);
    CHECK(Make(Svg("<polygon points=\"0,0 20 0 20,10 10,5 0,10\"/>"), i) && fabs(Area(i) - 0.75) < 0.01);
    CHECK(Make(Svg("<rect x=\"1\" y=\"1\" width=\"18\" height=\"8\" rx=\"4\"/>"), i) && fabs(Area(i) - (144 - 16 * (4 - 3.14159265358979)) / 144) < 0.01 && At(i, .005, .01) < .01f);

    check::Case("curves and arcs end where they say, also when their numbers stand close together");
    CHECK(Make(Svg("<path d=\"M2 5a3 3 0 106 0 3 3 0 00-6 0z\"/>"), i) && fabs(Area(i) - 3.14159265358979 / 4) < 0.01);
    CHECK(Make(Svg("<path d=\"M0 0C0 0 20 0 20 0S20 10 20 10L0 10Z M5 2.5v5h10V2.5z\" fill-rule=\"evenodd\"/>"), i) && fabs(Area(i) - 0.75) < 0.01 && At(i, .5, .5) < .01f);
    CHECK(Make(Svg("<path d=\"M0,10Q10-10 20,10z\"/>"), i) && fabs(Area(i) - 2.0 / 3) < 0.02);
    CHECK(Make(Svg("<path d=\"M0,10q5-10 10,0t10,0z\"/>"), i));
    CHECK(Make(Svg("<path d=\"M.5.5l1e1-.0-.5.5e1-10-.0z\"/>"), i) && 200 == i.w && 96 == i.h);

    check::Case("which way round a hole goes counts, unless it says otherwise");
    CHECK(Make(Svg("<path d=\"M0 0h20v10H0z M5 2.5h10v5H5z\"/>"), i) == false);              // one full sheet
    CHECK(Make(Svg("<path d=\"M0 0h20v10H0z M5 2.5v5h10v-5z\"/>"), i) && At(i, .5, .5) < .01f && At(i, .1, .5) > .99f);

    check::Case("lines with a width");
    CHECK(Make(Svg("<path fill=\"none\" stroke=\"#fff\" stroke-width=\"2\" d=\"M2 2H18V8\"/>"), i) && At(i, .5, .1) > .9f && At(i, .3, .8) < .01f && At(i, .95, .6) > .9f);
    CHECK(Make(Svg("<g stroke=\"#fff\" stroke-width=\"1\"><line x1=\"1\" y1=\"9\" x2=\"19\" y2=\"1\"/></g>"), i) && At(i, .5, .5) > .9f && At(i, .1, .1) < .01f);
}

static void TestStyles() {
    Icon i;
    check::Case("groups move and paint what is in them");
    CHECK(Make(Svg("<g transform=\"translate(10 5) rotate(90) scale(.5,1)\" fill=\"#808080\"><rect x=\"-4\" y=\"-8\" width=\"8\" height=\"15\"/><rect x=\"0\" y=\"6\" width=\"4\" height=\"2\"/><rect fill=\"#fff\" x=\"-4\" y=\"-1\" width=\"8\" height=\"2\"/></g>"), i));
    CHECK(200 == i.w && 50 == i.h && fabs(Light(i, .1, .5) - .5f) < .01f && Light(i, .5, .5) > .99f);
    CHECK(Make(Svg("<g transform=\"matrix(1 0 0 1 4 0)\"><g transform=\"translate(-4)\"><path d=\"M0 0h20v5h-5v5H0z\"/></g></g>"), i) && 200 == i.w && fabs(Area(i) - .875) < .01);

    check::Case("styles by class, as drawing programs write them");
    const std::string head = "<?xml version=\"1.0\"?><!-- Made > by hand --><!DOCTYPE svg PUBLIC \"-//W3C\" [ <!ENTITY ns \"http://x/\"> ]>";
    CHECK(Make(head + Svg("<style type=\"text/css\">\n\t.st0{fill:#FFFFFF;}\n\t.st1, .st2 {fill:none;stroke:#000 !important}\n</style><defs><style>.b{fill:#333}</style><path d=\"M0 0h1v1z\"/></defs>"
                          "<path class=\"st0\" d=\"M0 0h20v10H0z\"/><path class=\"x b\" d=\"M8 3h4v4H8z\"/>"), i) && At(i, .5, .5) > .99f && Light(i, .5, .5) < .3f);         // full, but in two tones
    CHECK(Make(head + Svg("<style>.st0{fill:#FFF}.b{fill:#333}</style><path class=\"st0\" d=\"M0 0h20L0 10z\"/><path class=\"x b\" d=\"M2 1h4v4H2z\"/>"), i) && Light(i, .05, .05) > .99f && fabs(Light(i, .2, .3) - .2f) < .02f && At(i, .2, .3) > .99f);
    CHECK(Make(Svg("<path style=\"fill:rgb(0,0,0);fill-opacity:.5\" d=\"M0 0h20L0 10z\"/>"), i) && fabs(At(i, .1, .1) - .5f) < .01f && Light(i, .1, .1) > .99f);     // black alone is a cut-out

    check::Case("what is not a shape is left out, with all that is in it");
    CHECK(Make(Svg("<switch><foreignObject requiredExtensions=\"&ns;\" x=\"0\" width=\"1\"><i:pgfRef id=\"a\"/><rect width=\"20\" height=\"10\"/></foreignObject><g><path d=\"M0 0h20L0 10z\"><title>gun</title></path></g></switch><i:pgf id=\"a\"><![CDATA[ x<rect>y ]]></i:pgf>"
                   "<clipPath id=\"c\"><rect width=\"20\" height=\"10\"/></clipPath><mask><rect width=\"20\" height=\"10\"/></mask><rect display=\"none\" width=\"20\" height=\"10\"/><path d=\"M0 0h20v10H0z\" fill=\"none\"/>"), i) && fabs(Area(i) - .5) < .01);
}

static void Put(MirvVrModels::Bytes & b, uint32_t v, int n) { for (int i = 0; i < n; i++) b.push_back((uint8_t)(v >> (8 * i))); }
static void Put(MirvVrModels::Bytes & b, const std::string & s) { b.insert(b.end(), s.begin(), s.end()); b.push_back(0); }
static uint32_t Crc(const MirvVrModels::Bytes & b) { uint32_t c = 0xffffffffu; for (size_t i = 0; i < b.size(); i++) { c ^= b[i]; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1))); } return ~c; }

// As CS2 packs one: a resource whose data begin with a checksum and how many pictures it names.
static MirvVrModels::Bytes Packed(const std::string & svg) {
    MirvVrModels::Bytes f;
    Put(f, (uint32_t)(28 + 6 + svg.size()), 4); Put(f, 12, 2); Put(f, 0, 2); Put(f, 8, 4); Put(f, 1, 4);
    f.push_back('D'); f.push_back('A'); f.push_back('T'); f.push_back('A');
    Put(f, 8, 4); Put(f, (uint32_t)(6 + svg.size()), 4);
    Put(f, 0x12345678u, 4); Put(f, 0, 2);
    f.insert(f.end(), svg.begin(), svg.end());
    return f;
}

static void TestSet() {
    check::Case("out of a package like CS2's, and nothing where there is none");
    const std::string gun = Svg("<path fill=\"#fff\" d=\"M0 0h20v3h-8v7h-4V3H0z\"/>");
    const std::vector<std::pair<std::string, std::string>> files = { { "ak47", gun }, { "awp", "<svg viewBox=\"0 0 1" }, { "deagle", "no drawing" } };
    MirvVrModels::Bytes tree, data;
    Put(tree, std::string("vsvg_c")); Put(tree, std::string("panorama/images/icons/equipment"));
    for (const auto & f : files) {
        const MirvVrModels::Bytes b = Packed(f.second);
        Put(tree, f.first); Put(tree, Crc(b), 4); Put(tree, 0, 2); Put(tree, 0x7fff, 2); Put(tree, (uint32_t)data.size(), 4); Put(tree, (uint32_t)b.size(), 4); Put(tree, 0xffff, 2);
        data.insert(data.end(), b.begin(), b.end());
    }
    tree.push_back(0); tree.push_back(0); tree.push_back(0);
    MirvVrModels::Bytes pak;
    Put(pak, 0x55aa1234u, 4); Put(pak, 2, 4); Put(pak, (uint32_t)tree.size(), 4);
    for (int k = 0; k < 4; k++) Put(pak, 0, 4);
    pak.insert(pak.end(), tree.begin(), tree.end()); pak.insert(pak.end(), data.begin(), data.end());
    { std::ofstream f("./pak01_dir.vpk", std::ios::binary); f.write((const char *)pak.data(), (std::streamsize)pak.size()); CHECK((bool)f); }
    Set s;
    CHECK(!s.OfItem(7).Is());
    s.Use(".");
    CHECK(s.Open() && 480 == s.OfItem(7).w && 240 == s.OfItem(7).h);
    CHECK(1 == s.ReadSoFar() && !s.OfItem(9).Is() && !s.OfItem(1).Is() && !s.OfItem(16).Is() && !s.OfItem(9999).Is() && !s.OfItem(9).Is());
    CHECK(3 == s.Missed());                          // each is tried once
    s.Use("");
    CHECK(!s.Open() && !s.OfItem(7).Is());
    s.Use("./nowhere");
    CHECK(!s.Open());
    remove("./pak01_dir.vpk");

    check::Case("every weapon has a name for its icon");
    for (int k = 1; k < 70; k++) CHECK((nullptr != AfxVrBody::GunByIndex(k)) == (nullptr != NameOf(k)));
}

static void TestBroken() {
    check::Case("whatever is in the file, it comes back");
    Icon i;
    const std::string whole = "<?xml version='1.0'?><svg viewBox='0 0 40 10'><style>.a{fill:#fff}.b,#c{stroke:#123;stroke-width:.2}</style><g transform='rotate(10 1 2) scale(1.1)' class='b'><path class='a' id='c' d='M1 2c1-1 2 2 3 3s4 1 5 0 1-4 9 1a4 3 20 11-3 2t1 1 2 0V9H3z'/><polyline points='1,2 3,4'/><circle r='3' cx='20' cy='5'/></g></svg>";
    CHECK(Make(whole, i));
    for (size_t n = 0; n < whole.size(); n++) CHECK(!Make(whole.substr(0, n), i));
    const char odd[] = { 0, '<', '>', '"', '\'', '9', '-', 'e', '.', 'A', 'z', '/', '{', ' ', (char)200 };
    for (size_t n = 0; n < whole.size(); n++) for (char c : odd) { std::string bad = whole; bad[n] = c; Make(bad, i, 60, 30); CHECK(i.a.size() == (size_t)i.w * i.h && i.light.size() == i.a.size()); for (float a : i.a) if (!(a >= 0 && a <= 1.001f)) { CHECK(false); break; } }
    std::string deep = "<svg viewBox='0 0 9 9'>";
    for (int k = 0; k < 5000; k++) deep += "<g>";
    CHECK(!Make(deep, i));
    std::string many = "<svg viewBox='0 0 9 9'><path d='M0 0";
    for (int k = 0; k < 200000; k++) many += "l1 1";
    CHECK(!Make(many + "z'/></svg>", i) || i.Is());
    CHECK(!Make("<svg viewBox='0 0 1e300 1'><path d='M0 0h1v1z'/></svg>", i));
    CHECK(!Make("<svg viewBox='0 0 9 9'><path transform='scale(1e6)' d='M0 0h1e6v1e6z'/></svg>", i));
    CHECK(!Draw(whole.data(), whole.size(), 0, 5, i) && !Draw(whole.data(), whole.size(), 99999, 5, i));
}

int main() {
    TestShapes();
    TestStyles();
    TestSet();
    TestBroken();

}
