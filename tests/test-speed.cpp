// Tests for MirvVrSpeed.h, what is said about the speed, and MirvVrSounds.h, the menus' sounds.
#include <string>
#include <vector>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrSpeed.h"
#include "../src/AfxHookSource2/MirvVrSounds.h"

static void RunTests() {
    using namespace AfxVrSpeed;
    check::Case("what holds it back");
    CHECK_STR("Fast enough.", Advice(89, 90, 5, 9));
    CHECK_STR("The graphics card is the limit: lower the resolution.", Advice(71, 90, 5, 13));
    CHECK_STR("The processor is the limit: fewer bots or a lower refresh rate.", Advice(71, 90, 12, 6));
    CHECK_STR("Held at half: turn off Motion Smoothing in SteamVR.", Advice(45, 90, 5, 6));
    CHECK_STR("The graphics card is the limit: lower the resolution.", Advice(45, 90, 5, 14));
    CHECK_STR("", Advice(70, 90, 4, 5));
    CHECK_STR("", Advice(70, 0, 4, 5));

    check::Case("a minute of playing, without what comes right after a map has loaded");
    Minute m;
    int full = 0;
    for (int i = 0; i < 3; i++) CHECK(!m.Add(5, 90, 90));
    for (int i = 0; i < 30; i++) full += m.Add(i == 7 ? 60.0f : 90.0f, 5, 8);
    CHECK(1 == full && 60 == m.lowest && m.fps > 88.9f && m.fps < 89.1f && 5 == m.gameMs && 8 == m.cardMs);
    for (int i = 0; i < 29; i++) full += m.Add(90, 5, 8);
    m.Pause();
    for (int i = 0; i < 32; i++) full += m.Add(80, 5, 8);
    CHECK(1 == full && m.Add(80, 5, 8) && 80 == m.lowest);

    using namespace AfxVrSounds;
    check::Case("the sounds the game has, by the names that it has");
    const std::vector<std::string> all = { "sounds/ui/armsrace_level_up.vsnd_c", "sounds/ui/buttonclick.vsnd_c", "sounds/ui/buttonrollover.vsnd_c", "sounds/ui/menu_back.vsnd_c" };
    CHECK("sounds/ui/buttonrollover.vsnd_c" == Best(kOver, all) && "sounds/ui/buttonclick.vsnd_c" == Best(kPress, all) && "sounds/ui/menu_back.vsnd_c" == Best(kClose, all) && Best(kOpen, all).empty());
    CHECK("sounds/ui/new/big_button_press_9.vsnd_c" == Best(kPress, { "sounds/ui/a.vsnd_c", "sounds/ui/new/big_button_press_9.vsnd_c" }) && Best(kOver, {}).empty());
    CHECK("sounds/weapons/clipempty_pistol.vsnd_c" == Best(kDry, { "sounds/ui/clipempty.vsnd_c", "sounds/weapons/clipempty_rifle.vsnd_c", "sounds/weapons/clipempty_pistol.vsnd_c" }) && Best(kDry, all).empty());
    CHECK("play \\sounds\\ui\\buttonclick" == Command("sounds/ui/buttonclick.vsnd_c"));
    CHECK(Command("").empty() && Command(".vsnd_c").empty() && Command("sounds/ui/a;quit.vsnd_c").empty() && Command("sounds/ui/a b.vsnd_c").empty() && Command("sounds/ui/a\".vsnd_c").empty() && Command("sounds/ui/a.wav").empty());
}
CHECK_MAIN()
