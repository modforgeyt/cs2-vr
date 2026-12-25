# CS2 in VR: early test version

Play Counter-Strike 2 on a Valve Index through SteamVR, against bots or on a private server.

**This version has never been run in real CS2 or a headset.** It builds, its aiming and
settings pass automatic tests, and the starter program was tried with a stand-in for the
game. The rest is what the first test is for.

## What it does to your PC

- It uses the CS2 that Steam already installed. No game file is changed or replaced.
- It adds a small folder `game\csgo\cfg\cs2vr` and CS2 writes its log to
  `game\csgo\console.log`. Your normal CS2 video settings and keys are kept apart.
- CS2 started this way always has `-insecure`: matchmaking and VAC servers will not work.
  CS2 started from Steam as usual is not touched.
- `cs2vr.exe` puts a file, `hook\x64\AfxHookSource2.dll`, into the running game. That is
  how the mod works, and it is also what some antivirus programs warn about. The programs
  are not signed, so Windows SmartScreen may warn too. Compare the zip's SHA-256 with the
  one you were given before you run anything, and do not turn your antivirus off.

## Install and start

1. Close CS2. Unzip the whole folder somewhere you can write to, like Documents.
2. Turn on the Index and start SteamVR. Wait until both controllers show as on.
3. Run `cs2vr.exe`. Press 1 for bots, then pick a mode and a map.
4. Put the headset on once the window says it is sending frames.

`cs2vr.exe check` looks for problems without starting the game.

## Controllers

| | Left | Right |
|---|---|---|
| Stick | walk, the way you look | left / right turns, up / down changes weapon |
| Stick click | slow walk on / off | reload; hold to drop the weapon |
| Trigger | use: plant, defuse, pick up | fire, throw |
| Grip squeeze | crouch | talk |
| A | scoreboard while held | jump |
| B | buy menu | second fire: scope, silencer, short throw |
| Trackpad press | VR menu; hold for Escape | up 1, right 2, down 3, left 4, middle 5 |

On a CS2 screen, point with the right hand and pull the trigger. While you have no team,
left A joins T and left B joins CT.

A grenade goes where you swing your hand as you let go of the trigger. Let go with the hand
still, and it goes where you point.

## First test

Start a bot match and stop at the first check that fails.

1. SteamVR shows CS2, and CS2's picture reaches the headset.
2. Both eyes agree: nothing is doubled, tilted or the wrong size, and turning your head
   turns the view.
3. Left stick walks where you look, right stick turns.
4. The crosshair follows your right hand without shaking, and shots land on it.
5. The gun sits in your hand at the right size, and firing never shakes your view.

Then close the game and send back `game\csgo\console.log`. It holds the frame timing. It can
also hold player names and server addresses, so look it over first.

## Known limits

- Every CS2 update can break this. It was made for the 16 December 2026 build (2000955).
- 80 fps is a target. Nobody has measured it yet.
- Spread is off in bot matches the starter program sets up (`weapon_accuracy_nospread 1`),
  so shots go where the gun points. The gun still climbs.
- Reloading is a button and an animation, not something you do with your hands.
- Through a scope you see a flat, enlarged picture in front of you.
- The VR menu, the scope, thrown grenades and joining a server from inside VR are in this
  version but untested, and are not part of the first test.

## If something goes wrong

- Nothing in the headset: close CS2, check SteamVR shows the Index, run `cs2vr.exe check`.
- Game too slow: left trackpad, Graphics, Preset, Performance. Some settings need a restart.
- To undo all settings: delete the `settings` folder beside `cs2vr.exe`.

## Remove it

Delete this folder and `game\csgo\cfg\cs2vr`. If you ever want to be sure of CS2 itself, use
Steam's "Verify integrity of game files".

## Where it comes from

A changed copy of [cs2-vr-spectator](https://github.com/vr-meta/cs2-vr-spectator) by
butschster (Apache-2.0), built on [HLAE](https://github.com/advancedfx/advancedfx) (MIT).
`CHANGES.md` says what is different, `THIRD-PARTY.md` lists everything else. None of Valve's
files are included.
