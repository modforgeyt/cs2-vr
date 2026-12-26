// The walkie-talkie on the chest, joined to the left hand, the server's add-on and CS2's voice
// chat. The rules are in MirvVrRadio.h. Part of MirvVrXr.cpp, included inside its anonymous
// namespace.

// Red for everybody; for the team alone blue as a CT and orange as a T.
void RadioColour(float out[3]) {
    static const float colours[3][3] = { { 1.0f, 0.10f, 0.07f }, { 0.10f, 0.42f, 1.0f }, { 1.0f, 0.23f, 0.01f } };
    memcpy(out, colours[AfxVrRadio::kAll == g_Radio.channel ? 0 : 2 == g_Facts.team ? 2 : 1], 3 * sizeof(float));
}

// Once a frame while playing, after the hands have been to the belt and the gun: a squeeze that
// was for one of those is not one for the radio.
void RadioInHand() {
    using namespace AfxVrRadio;
    const double now = NowSeconds();

    // Another life, map or side is another radio.
    static unsigned life = 0, pawn = 0;
    static bool alive = false;
    static std::string map;
    const bool lives = g_Facts.valid && g_Facts.alive;
    if (lives != alive || pawn != g_Facts.pawnId || map != g_Link.map) {
        life++;
        alive = lives;
        pawn = g_Facts.pawnId;
        map = g_Link.map;
    }

    Input in;
    in.now = now;
    in.may = g_Settings.radio && lives && (2 == g_Facts.team || 3 == g_Facts.team) && kAimHand == g_AimMethod;
    in.team = g_Facts.team;
    in.life = life;
    in.handValid = g_HandValid[0] && g_LeftTracked;
    if (in.handValid) {
        const float at[3] = { g_HandPose[0].position.x, g_HandPose[0].position.y, g_HandPose[0].position.z };
        in.atRadio = AfxVrBody::AtRadio(at, g_Spots, g_BeltFilled, kReach);
    }
    in.squeezed = g_SoftSqueeze[0].down;
    in.grab = g_LeftGrabs && !g_LeftTaken && !g_Reload.inHand && !g_Reload.gripping;
    static bool was = false;
    const bool trigger = GetPressed(g_SeekBackAction);
    in.button = trigger && !was;
    was = trigger;
    in.addon = g_Link.Radio();

    const bool at = in.may && in.atRadio && !in.squeezed && !g_Radio.held;
    if (at && !g_HandAtRadio) Buzz(0, 0.25f, 12.0f);
    g_HandAtRadio = at;

    const int events = g_Radio.Step(in);
    if (events & kTook) { g_LeftTaken = true; Buzz(0, 0.6f, 35.0f); }
    if (events & kLetGo) Buzz(0, 0.3f, 15.0f);
    if (events & kSwitched) Buzz(0, 0.8f, 50.0f);
    if (events & kRefused) { Buzz(0, 0.3f, 90.0f); g_RadioSays = "No red channel here: this server has no radio add-on"; g_RadioSaysUntil = now + 3.0; }
    if (events & (kTook | kSwitched)) advancedfx::Message("AFXVR: radio in the hand, %s\n", kAll == g_Radio.channel ? "red, for everybody" : "for the team");
    if (g_Radio.line) QueueCommand(g_Radio.line);
    g_TalkNow = g_Radio.mic;
}

// Once a frame whatever else goes on, so that nothing can leave the microphone open: whoever
// wants it open has to say so in every frame.
void TalkOrNot() {
    const double now = NowSeconds();
    const bool want = g_TalkNow;
    g_TalkNow = false;
    if (const char * command = g_Microphone.Step(want, now)) QueueCommand(command);
    if (!g_Settings.radio) return;
    // CS2 can be set to listen all the time. With a radio on the chest it is not. These are the
    // settings of CS2 in VR, which are kept apart from the usual ones.
    static double next = 0.0;
    if (now < next) return;
    next = now + 3.0;
    if (g_Facts.valid && AfxVr_ReadNumber("voice_vox", 0.0f, 9.0f, 0.0f) > 0.5f) {
        QueueCommand("voice_vox 0");
        advancedfx::Message("AFXVR: CS2's open microphone is off, as you talk with the radio.\n");
    }
}

// The radio in the hand, and words for whoever reaches for it.
void DrawRadio(const XrPosef & head) {
    const double now = NowSeconds();
    XrVector3f at = {};
    std::string says;
    if (g_Radio.held) {
        // In the fist, its antenna past the thumb and its front to where the palm looks.
        const XrQuaternionf inHand = { -0.5f, -0.5f, 0.5f, 0.5f };
        const XrQuaternionf q = QuatMul(g_HandPose[0].orientation, inHand);
        const XrVector3f up = Turned(q, 0.0f, 0.022f, 0.0f);
        at = { g_HandPose[0].position.x + up.x, g_HandPose[0].position.y + up.y, g_HandPose[0].position.z + up.z };
        AddItem(MirvVrGear::kRadio, at, q, 1.0f);
        if (MirvVrProps::Item * item = AddItem(MirvVrGear::kRadioLight, at, q, 1.0f)) {
            RadioColour(item->tint);
            item->self = g_Radio.mic ? 1.0f : 0.0f;
        }
        at.y += 0.17f;
        const bool all = AfxVrRadio::kAll == g_Radio.channel;
        says = all ? "Everybody hears you" : "Your team hears you";
        // Who hears it is the server's own rule there, and nobody here can see it.
        if (!all && !g_Link.Radio()) says = "Talking, normally to your team";
        if (!g_Radio.mic) says = "Changing channel";
        else if (g_Settings.hints) says += !g_Link.Radio() ? "" : all ? ". Trigger: team only" : ". Trigger: everybody";
    } else if (g_HandAtRadio) {
        at = { g_Spots.radio[0], g_Spots.radio[1] + 0.13f, g_Spots.radio[2] };
        says = "Radio: hold it to talk";
    }
    if (g_Radio.held && now < g_RadioSaysUntil) says = g_RadioSays;
    if (says.empty() || !(g_Settings.hints || g_Radio.held)) return;
    g_HintText = says;
    g_HintPose.position = at;
    g_HintPose.orientation = Facing(at, head);
}
