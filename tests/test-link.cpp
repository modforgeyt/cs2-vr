// Which way a headset comes in, and when it is looked for again (MirvVrLink.h).
#include "../src/AfxHookSource2/MirvVrLink.h"
#include "check.h"
#include <stdio.h>

using namespace AfxVrLink;

static const std::string kSteam = "D:\\SteamLibrary\\steamapps\\common\\SteamVR\\steamxr_win64.json";
static const std::string kQuest = "C:\\Program Files\\Meta Horizon\\Support\\oculus-runtime\\oculus_openxr_64.json";
static const std::string kDesk = "C:\\Program Files\\Virtual Desktop Streamer\\OpenXR\\virtualdesktop-openxr.json";
static const std::string kMixed = "C:\\WINDOWS\\system32\\MixedRealityRuntime.json";

static std::string Asked(const std::vector<std::string> & have, const Pc & pc, const std::string & active = "", const std::string & given = "") {
    std::string out;
    for (int i : Order(have, given, active, pc)) { const Kind k = KindOf(have[i]); out += kSteamVr == k ? 's' : kMeta == k ? 'm' : kVirtualDesktop == k ? 'v' : 'o'; }
    return out;
}

static void RunTests() {
    check::Case("which runtime is whose");
    {
        CHECK(kSteamVr == KindOf(kSteam)); CHECK(kMeta == KindOf(kQuest)); CHECK(kVirtualDesktop == KindOf(kDesk)); CHECK(kOther == KindOf(kMixed));
        CHECK(kMeta == KindOf("C:\\Program Files\\Oculus\\Support\\oculus-runtime\\oculus_openxr_64.json"));
        CHECK(kVirtualDesktop == KindOf("D:\\Oculus Games\\Virtual Desktop Streamer\\OpenXR\\virtualdesktop-openxr.json"));
        CHECK(kSteamVr == KindOfName("SteamVR/OpenXR")); CHECK(kMeta == KindOfName("Oculus")); CHECK(kMeta == KindOfName("Meta XR")); CHECK(kVirtualDesktop == KindOfName("VirtualDesktopXR"));
        CHECK(kOther == KindOf("C:\\Users\\metalhead\\runtime.json"));
        CHECK(IsBaseStationHeadset("USB\\VID_046D&PID_C52B\\1\nUSB\\VID_28DE&PID_2300\\LHR-1\n")); CHECK(IsBaseStationHeadset("usb\\vid_28de&pid_2000\\x"));
        CHECK(!IsBaseStationHeadset("USB\\VID_28DE&PID_1142\\1\nUSB\\VID_2833&PID_0186\\2\n")); CHECK(!IsBaseStationHeadset(""));
    }

    check::Case("the list from the launcher");
    {
        CHECK(Split("").empty()); CHECK(Split("|||").empty());
        const std::vector<std::string> two = Split(kSteam + "|" + kQuest);
        CHECK(2 == two.size() && kSteam == two[0] && kQuest == two[1]);
        CHECK(1 == Split(kQuest).size()); CHECK(1 == Split(kQuest + "|").size());
    }

    const std::vector<std::string> all = { kSteam, kQuest, kDesk }, both = { kSteam, kQuest };
    Pc none;
    Pc service; service.metaService = true;                       // Meta's app is installed: its service always runs
    check::Case("a Quest over Link: Meta's, whatever Windows' choice is");
    {
        CHECK("m" == Asked(both, service, kSteam)); CHECK("m" == Asked(both, service, kQuest)); CHECK("m" == Asked(both, service));
        CHECK("vm" == Asked(all, service, kSteam)); CHECK("mv" == Asked(all, service, kQuest)); CHECK("vm" == Asked(all, service, kDesk));
        // Its service is stopped: asking could hang for minutes.
        CHECK("" == Asked({ kQuest }, none, kQuest));
    }
    check::Case("SteamVR runs: that and nothing else, until it has had no headset for a while");
    {
        Pc pc = service; pc.steamVr = true;
        CHECK("s" == Asked(all, pc, kQuest));
        pc.steamVrEmpty = 19.0; CHECK("s" == Asked(all, pc, kQuest));
        pc.steamVrEmpty = 21.0; CHECK("smv" == Asked(all, pc, kQuest));
        CHECK("m" == Asked({ kQuest }, pc));                          // it runs from a place that nobody knows
    }
    check::Case("an Index starts SteamVR by itself, and a Quest that is on its way never does");
    {
        Pc index = service; index.baseStationHeadset = true;
        CHECK("sm" == Asked(both, index)); CHECK("svm" == Asked(all, index, kSteam));
        CHECK("s" == Asked({ kSteam }, none)); CHECK("s" == Asked({ kSteam }, index));
        CHECK("s" == Asked(both, none, kSteam));                      // Meta's app is there and switched off
        CHECK("vs" == Asked({ kSteam, kDesk }, none, kSteam)); CHECK("v" == Asked({ kSteam, kDesk }, none, kDesk));
        CHECK("m" == Asked(both, service, kSteam));
        // Somebody who has just closed SteamVR does not get it back by itself.
        index.steamVrClosed = true; CHECK("m" == Asked(both, index)); index.metaService = false; CHECK("" == Asked(both, index));
        index.steamVr = true; CHECK("s" == Asked(both, index));
    }
    check::Case("other headsets, and what the player was given");
    {
        const std::vector<std::string> mixed = { kSteam, kMixed, kQuest };
        CHECK("o" == Asked(mixed, none, kMixed)); CHECK("om" == Asked(mixed, service, kMixed)); CHECK("m" == Asked(mixed, service, kSteam));
        CHECK("vm" == Asked(all, service, kQuest, kDesk)); CHECK("m" == Asked(both, service, "", "D:\\not there.json"));
        CHECK("mv" == Asked(all, service, Lower(kQuest)));            // Windows' folders come in any case
        CHECK("" == Asked({}, service, kQuest));
    }

    check::Case("how often: quick, then slower, and never so that the game stutters all the time");
    {
        CHECK(2.0 == NextIn(1, 0.5)); CHECK(5.0 == NextIn(kQuickTries, 0.01)); CHECK(10.0 == NextIn(400, 0.4)); CHECK(20.0 == NextIn(400, 9.0));
        CHECK(std::string("over Quest Link") == Words(kMeta, "Oculus Quest3")); CHECK(std::string("over Steam Link") == Words(kSteamVr, "SteamVR/OpenXR : vrlink"));
        CHECK(std::string("through SteamVR") == Words(kSteamVr, "SteamVR/OpenXR : lighthouse")); CHECK(std::string("over Virtual Desktop") == Words(kVirtualDesktop, ""));
    }

    check::Case("the cable comes out: back as soon as it is in again");
    {
        Back b;
        CHECK(!b.Waiting() && !b.Step(0, -1, 0));
        b.Gone(kLost, kMeta, 0, 100); CHECK(b.Waiting() && !b.WantsToKnow() && !b.Meant());
        CHECK(!b.Step(0, -1, 101)); CHECK(b.Step(0, -1, 102.5)); CHECK(!b.Waiting()); CHECK(!b.Step(0, -1, 200));
    }
    check::Case("CS2 closed in the headset: left alone until the headset was away");
    {
        Back b;
        b.Gone(kToldToGo, kMeta, 0, 100); CHECK(b.WantsToKnow() && b.Meant());
        for (int t = 105; t < 4000; t += 5) CHECK(!b.Step(0, 1, t));
        CHECK(b.Step(0, 0, 4000)); CHECK(!b.Waiting());
        b.Gone(kToldToGo, kVirtualDesktop, 0, 100); CHECK(!b.Step(0, 0, 101)); CHECK(!b.Meant()); CHECK(b.Step(0, 0, 103));
        b.Gone(kToldToGo, kMeta, 0, 100); b.Stop(); CHECK(!b.Step(0, 0, 200));
    }
    check::Case("SteamVR: only CS2 closed in it, itself closed, started again");
    {
        Back b;
        b.Gone(kToldToGo, kSteamVr, 77, 100); CHECK(!b.WantsToKnow() && b.Meant());
        for (int t = 103; t < 900; t += 3) CHECK(!b.Step(77, -1, t));
        CHECK(!b.Step(0, -1, 900)); CHECK(!b.Step(0, -1, 903)); CHECK(b.Step(0, -1, 906));      // closed: a Quest may come in another way now
        b.Gone(kToldToGo, kSteamVr, 77, 100);
        CHECK(!b.Step(0, -1, 103)); CHECK(!b.Step(78, -1, 106)); CHECK(!b.Step(78, -1, 109)); CHECK(b.Step(78, -1, 112));
        // It fell over and is the same one: only a part of it did.
        b.Gone(kLost, kSteamVr, 77, 100); CHECK(!b.Step(77, -1, 103)); CHECK(!b.Meant()); CHECK(b.Step(77, -1, 111));
        b.Gone(kLost, kSteamVr, 77, 100); CHECK(!b.Step(0, -1, 103)); CHECK(b.Step(0, -1, 109));
    }
    check::Case("SteamVR comes up while the picture is somewhere else");
    {
        Wrong w;
        CHECK(!w.Step(true, true, kMeta, false, 0)); CHECK(!w.Step(true, true, kMeta, false, 7)); CHECK(w.Step(true, true, kMeta, false, 8.1));
        // Not while it is seen, not over a glance at the headset's menu, not when it is SteamVR's own.
        CHECK(!w.Step(true, true, kMeta, false, 10)); CHECK(!w.Step(true, true, kMeta, true, 15)); CHECK(!w.Step(true, true, kMeta, false, 19)); CHECK(!w.Step(true, true, kMeta, false, 26));
        for (int t = 100; t < 200; t++) { CHECK(!w.Step(true, true, kSteamVr, false, t)); CHECK(!w.Step(false, true, kMeta, false, t)); CHECK(!w.Step(true, false, kMeta, false, t)); }
    }
    check::Case("a Quest that stays on Meta's logo");
    {
        CHECK(IsQuest("USB\\VID_2833&PID_0186\\1WMHH")); CHECK(!IsQuest("USB\\VID_28DE&PID_2300\\LHR\nUSB\\VID_046D&PID_2833\\5")); CHECK(!IsQuest(""));
        LogoOnly l;
        CHECK(!l.Step(true, false, 0)); CHECK(!l.Step(true, false, 44)); CHECK(l.Step(true, false, 45)); CHECK(l.Step(true, false, 90));
        CHECK(!l.Step(true, true, 91)); CHECK(!l.Step(true, false, 92)); CHECK(!l.Step(false, false, 120)); CHECK(!l.Step(true, false, 140)); CHECK(!l.Step(true, false, 184)); CHECK(l.Step(true, false, 185));
    }
    check::Case("a headset that shows this game and gets no picture");
    {
        // Ninety frames a second: a new connection after ten seconds, then after twenty, forty, eighty and no sooner.
        NoPicture n;
        std::vector<int> at;
        for (int f = 0; f < 90 * 400; f++) if (n.Step(true, false, f / 90.0)) at.push_back((int)(f / 90.0));
        CHECK(7 == at.size() && 10 == at[0] && 30 == at[1] && 70 == at[2] && 150 == at[3] && 230 == at[4]);
        // One picture and it starts over; one now and then is enough.
        CHECK(!n.Step(true, true, 400));
        for (int f = 0; f < 90 * 60; f++) CHECK(!n.Step(true, 0 == f % 800, 401 + f / 90.0));
        // The headset on the table, and a game that stands still while it loads.
        for (int f = 0; f < 90 * 60; f++) CHECK(!n.Step(false, false, 500 + f / 90.0));
        for (int f = 0; f < 100; f++) CHECK(!n.Step(true, false, 600 + f));
    }
}
CHECK_MAIN()
