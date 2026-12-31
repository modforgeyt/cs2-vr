# What this copy changes

This is a modified copy of [cs2-vr-spectator](https://github.com/vr-meta/cs2-vr-spectator)
by butschster (Apache-2.0), taken at commit `1573910`. The original licence, NOTICE and
THIRD-PARTY files are kept. Everything after that commit in this repository's history is a
change made here.

- Removed: the upstream release and weekly build workflows, and the agent skills that
  download upstream releases.
- Moved onto HLAE 2.194.0, made for the CS2 build of December 2026.
- SteamVR and the Valve Index, with vibration. Touch controllers still have bindings.
- New aiming: the hand is filtered, the game's delay is accounted for, and recoil is shown
  on the gun and never compensated.
- The gun is drawn at the hand. New button layout for playing. Swung grenades. A flat scope.
- A menu in VR for graphics, the gun and playing, and an fps counter with frame timing.
- The starter program picks SteamVR, asks for a mode and a map, joins private servers and
  refuses VAC-protected ones, and keeps its CS2 settings apart from the normal ones.
- The original README is in `docs/upstream`; its controller pictures were removed because the
  buttons are different.
- 0.2.0: magazines, shells and slides worked by hand; weapons, grenades and the bomb on the belt;
  [VR] asked for beside the name on a server.
- 0.2.2 (0.2.1 was never handed out), a bug check of everything. Fixed: the VR picture could not be got back after SteamVR
  closed; a window left over from the last map kept the controls from the next one; a gun never
  fired again if the left controller went off in the middle of a reload; the revolver's other fire
  went off before it was reloaded; buttons clicked over and over under SteamVR's own menu; walking
  and firing did not come back after another window had been in front; a magazine could go into a
  different gun; pulling a rifle's magazine also crouched; the graphics preset was lowered when a
  start failed for another reason; a refused picture size was asked for hundreds of times a second;
  log lines and stale weapon entries are checked before they are used; a CS2 update that moves the
  camera in memory no longer freezes the game.
- 0.3.0: the knife is swung and thrust by hand; a grenade's pin is pulled and the molotov lit by
  hand before either can be thrown; the right trackpad inspects. Every knife goes by its class if
  its number is not known, so one that CS2 adds later still hangs on the belt.
- 0.4.0: the bomb plants only after its code is typed on a keypad with a finger, held or lying; a
  note on the belt has the code. A lying bomb can be taken by reaching for it. The hands and the
  magazine are sent to a private server's VR add-on, if it answers. The name is only asked to say
  [VR] on a server without one.
- 0.5.0: CS2's own main menu can be stood in: the room behind it is loaded from the install as a
  map, with the player in the character's place and CS2's menu in front, and the menu's screen as
  the way back when that fails. The VR menu looks like CS2's settings. Fixed: the trigger pull that
  chose something in the VR menu also pressed whatever was behind it in CS2's menu; long hints
  were cut off.
- 0.5.1: the code is on a sticky note on the bomb itself, held or lying, and not on the belt.
- 0.6.0: the belt shows the magazines, shells, boxes or loaders CS2 says are left, with the number,
  and an empty one is empty. A full gun, or one with nothing left, keeps its magazine. A fresh one
  that is let go of is back on the belt. If CS2 breaks its reload off after the hand has finished,
  it is asked again. Bot matches in Deathmatch and Arms Race no longer have endless ammo. The belt:
  weapons can be put back; it stays in place when you look down, and follows a small turn of the
  body; a hand between two places does not flutter; the second fire grenade is not hidden by the
  first; words over the belt are the right way up for somebody looking down.
- 0.7.0: two belts, by team: a black webbing duty belt for CT, worn leather and canvas for T, with
  holsters, pouches, buckles and stitching, lit by the picture around the player and with shadows.
  The weapons, grenades, bomb and magazines on it are CS2's own models, read from the installed game
  while it runs, with detailed ones made by the mod where that fails. The pin, the lighter, the
  keypad and the note are remade. Settings for the belt's detail and for whose models it uses.
- 0.8.0: a body of your own, to be seen when you look down: chest, arms, hands, legs and boots that
  follow the headset and the two controllers. The knees bend, the feet step and stay where they are
  put. It is CS2's own character where that can be read from the install, and otherwise a CT and a T
  body made here. The belt and the vest hang on it. CS2's own arms and legs are left out of the
  picture in VR, and come back if the body is off. The body and the belt are hidden by what stands in
  front of them. A new Body page in the VR menu turns each of these off. Everything is written from
  scratch; nothing comes from any other body mod.
- 0.9.0: a walkie-talkie on the chest is the only way to talk: the microphone is open while the left
  hand holds it, blue for a CT's team, orange for a T's and red for everybody. Red needs the server's
  VR add-on. The right grip no longer talks, and CS2's open microphone is turned off in VR. Any gun
  can be held in one hand or two. In one, everything but a pistol drifts and is thrown off by its own
  shots; the left hand on its front steadies it, most of all with the eye behind the sights. It is
  the gun itself that moves, so shots go where it is seen to point; recoil is untouched and nothing
  helps the aim. A setting says how strong it is. Fixed: a grip still squeezed while a menu closed
  counted as a new squeeze.
- 0.9.1: hands that hold what is in them. Every finger closes joint by joint until it touches the
  thing, on hands of any size, CS2's own character's too: the radio with its display and its light in
  view, rifles and pistols in one hand or two with the first finger on the trigger, magazines,
  shells, the revolver's loader, the pin's ring, the lighter, the knife, grenades and the bomb. What
  the left hand carries now lies in its palm. New fingertips, nails and skin, and the stitches on a
  bent cuff stay on the cloth. How a gun, the belt and the radio work is unchanged.
- 0.9.2: pulling the slide of a loaded gun again throws a round out, until it is empty; the first pull
  after a fresh magazine is free, and so is the one after a shot from a bolt or a pump. It works over
  and over in one squeeze, a pump is worked from the hold, and a hand that only steadies the gun does
  nothing. The round is seen flying out, and a setting turns it off. In a match that runs in the
  player's own CS2, CS2's number of rounds is lowered with it, for the gun in the player's own hand
  and never upwards. A server's add-on can do the same when it answers `cs2vr_hello 3`; anywhere else
  the mod keeps count and holds the trigger. Fixed in reloading: when CS2 said it had finished a moment before the
  rounds were in, a second magazine could be used up; a shotgun's pump could only be worked after
  letting go of it.
- 1.0.0: the starter updates the mod itself, from the releases of this repository and nowhere else.
  It takes a download only if its SHA-256 is the one GitHub gives, and if it is this mod, whole and
  newer; the old files are kept until the new ones run, and a stop halfway is undone at the next
  start. Settings stay, nothing about the player is sent, and `cs2vr update off` turns it off. The zip
  now has a list of its files, `files.txt`. The mod in the headset is that of 0.9.2.
- 1.1.0: Linux, through Proton: `cs2vr-linux.sh` stands in CS2's launch options and starts the mod only when it is
  asked to, `cs2vr.exe` knows Proton's OpenXR, Steam and SteamVR on the Linux side, a quad goes in front of the
  world so that Proton 11.0 does not spoil the frame, and the window gets its size back from desktops that shrink it.
  Layouts for Quest without a trackpad, Vive wands, Windows Mixed Reality, Odyssey, Reverb G2, Cosmos, Focus 3 and
  Pico. The grip of controllers other than the Index has to be pressed further, so a resting finger is no crouch.
  A folder carried to another PC starts again from that PC's video settings. Fixed: room for one more layer in a frame.
- 1.2.0, after the first run in real CS2 on a Quest 3:
  - The hands are where the real hands are: they went by the controller's pointing ray and not by its handle.
    New hands on a real hand's shape, with nails and creases for a T and full gloves for a CT.
  - The gun, the knife and grenades in the hand are drawn by the mod, held where the hand is, with the skin that
    CS2 paints the player's own with. So nothing bobs any more. Dual Berettas: one for each hand.
  - Easier: taking a magazine from the pouch, cocking, pumping, throwing. New: auto reload.
  - The keypad takes any keys. A bomb on the ground plants the same way.
  - A display in the match with the minimap, who is alive, guns and health; and the player's view on the monitor.
  - New buttons, so that none does two things: crouch is the right stick pushed down, the VR menu is hold Y,
    the left stick click is only slow walk. A page in the VR menu lists them.
  - Body calibration. Bots on or off for every mode. A window for the starter on Windows and Linux, with the
    graphics settings.
  - The mod starts beside a private server on the same PC.
- 1.3.0:
  - The display in a match: the minimap is on a wristband on the left arm and lights up when it is looked at. Who
    is alive comes and goes with a tap on the left A (X); held, that button is still the scoreboard. The guns,
    grenades and rounds are not in it any more. It has CS2's look, with its own icons for health, armor and the
    teams, read from the installed game while it runs. What cannot be read is drawn by the mod.
  - Picking a side: standing in front of CS2's own T and CT, life-size, and pointing at one.
  - The teams coming on, at the start and at a side switch: through the eyes of the player's own character, with a
    view that holds still. One setting puts both back on CS2's screen.
  - Fixed: after a respawn the view turned to where the character faces only when the next menu opened.
- 1.4.0, after going through all of it:
  - Every menu in the manner of CS2's own: the VR menu, body calibration, picking a side, and the starter's window, which has
    the map pictures of the installed CS2. The VR menu has a new page, Display, and clicks with CS2's own sounds. The
    letters are two free fonts that come with the mod, so they look the same on every PC.
  - Dual Berettas: each gun has its own half of the rounds, an empty one stays open and clicks, and a setting has one trigger
    fire both in turn. A hand that reaches down to its hip reloads its gun, both hands reload both. Pulling both triggers at once fires both; before, one of them could be lost.
  - The hand that is drawn follows the fingers: off the trigger, pointing, and thumb up. Index and Quest controllers.
  - The VR menu, the window and the log say how fast it runs and what holds it back.
  - The picture comes back by itself after SteamVR was closed. SteamVR may also be started up to ten minutes late.
  - The window copies a report, says when CS2 is newer than the build the mod was made for, and says when CS2 closed by itself.
  - Fixed: a headset that takes only a few layers could lose the VR menu behind the display; one touch point
    that SteamVR refuses no longer costs the other buttons; words that did not fit their buttons in the window. The log
    names every field of CS2 that an update has moved, in one line.
- 1.5.0:
  - Shots start at the end of the barrel and go where it points, also over a wall or around a corner with the head behind it. Only on a private
    server with the VR add-on 1.2.0, which checks that an arm could reach there. On from the start; one setting puts shots back at the eyes.
    The aim is parallel to the barrel then, the server is told where the barrel is right before each shot, and the player's own tracers, holes
    and blood start there once the mod has seen from a few shots which of CS2's values is the place.
  - No crosshair while the gun, or the line it points along, is behind something.
  - Going down for real crouches in CS2 as well, and the floor stays where it is.
  - After a crash with shots from the barrel on, the next start has it off and says so.
- 1.6.0:
  - A practice range: a room of the mod's own with steel plates that swing, boards with rings, a score on the wall and a round
    of ten targets on time. CS2 runs underneath and does the shooting; what is hit is worked out from where the barrel points.
  - Still bots: a match on any of the usual maps with bots that stand still and don't shoot.
  - Both are modes of the starter and its window, in the player's own offline match only.
- 1.7.0:
  - On Windows the headset is found by itself, over Quest Link without SteamVR, Steam Link, Virtual Desktop or SteamVR, and may be connected
    before or after CS2 starts. Before, one VR program was picked at the start and kept. The PC's own choice of VR program is not changed.
  - The picture comes back by itself after any link has dropped, not only after SteamVR was closed, and also over another link than before.
  - The window says which link the headset came in over, that it waits for one, or that it is gone.
  - A headset that shows this game but gets no picture, which on a Quest looks like Meta's logo for good, gets a new connection after ten
    seconds. If Meta's own link does not get through, the window says so and what to try.
  - A headset that is connected late no longer makes the next start fall back to the Performance preset.
- 1.7.1: a joke version. The one to use is 1.7.0, and the versions after it.
