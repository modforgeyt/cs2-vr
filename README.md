# CS2 in VR

**This is a joke version. The one to use is 1.7.0, under Releases.** It plays the same.

Play Counter-Strike 2 in PC VR, against bots or on a private server. For Windows 10 and 11, and for
Linux that runs Steam and SteamVR.

**Version 1.1.0 has run in a real CS2 on a Quest 3. This one, 1.7.1, has not yet.** It has what came out of
that first run, and more. It builds and passes its tests against a stand-in for the game; how it feels in a headset
is what your test is for. See What has been tried, below. On Linux read `LINUX.md` first: starting is a
little different there.

## Headsets

Any headset that SteamVR runs, and a Quest over Quest Link or Virtual Desktop without SteamVR. The mod is a PC
program: a Quest shows it over a link and does not run it by itself.

| Headset | How | Buttons |
|---|---|---|
| Valve Index | SteamVR | its own layout |
| Quest 2, 3, 3S, Pro | Quest Link by cable or Air Link (Windows), Steam Link, Virtual Desktop | its own layout |
| Vive, Vive Pro | SteamVR | its own layout, on the wands' trackpads |
| Vive Cosmos, Focus 3 | SteamVR | the Quest's |
| Windows Mixed Reality, Odyssey, Reverb G2 | SteamVR | their own layout |
| Pico 4, Neo 3 | SteamVR | the Quest's |
| PS VR2 with the PC adapter, Steam Frame, others | SteamVR | SteamVR fits them to one of these by itself, or you do it in SteamVR's controller settings |

**On Windows the mod finds the headset by itself.** Connect it before or after you press Start in VR, over whichever
link you like: there is nothing to pick. The window says which one it found, or that it waits for one. If the link drops, connect
again and the picture comes back. The mod starts none of these programs for you, except that Windows starts SteamVR for a
connected Index, and it changes nothing about which VR program your PC normally uses. On Linux, SteamVR has to run first.

- **Quest Link:** the Meta Horizon Link app on the PC, then Quest Link in the headset's settings, by cable or Air Link.
  SteamVR is not needed. If Meta's app keeps the mod out of the headset, allow Unknown Sources in its settings, under General.
- **Steam Link:** open Steam Link in the headset and connect to the PC. SteamVR comes up by itself.
- **Wi-Fi:** use 5 GHz or better, with the PC on a cable.
- **One at a time:** while SteamVR has the headset, the picture goes there, also over Quest Link.

## What has been tried

| | Tried | Not tried |
|---|---|---|
| Real CS2 | version 1.1.0, once | everything that is new since |
| Headsets | version 1.1.0 on a Quest 3; 1.7.0 on a pretend one, with Index, Quest, Vive and Windows MR controllers, over a pretend Quest Link, Steam Link and SteamVR, connected late and dropped | an Index, a Quest 2 and all others |
| Windows | the starter, the updater and the unit tests, on GitHub's Windows Server 2022 and 2025, close relatives of Windows 10 and 11 | Windows 10 and 11 themselves |
| Linux | the starter in Ubuntu 24.04's own Wine, with a pretend Steam and a pretend CS2; window sizes under KDE's, GNOME's and Sway's window managers | Proton, SteamVR on Linux, any real Linux PC |

## What it does to your PC

- It uses the CS2 that Steam already installed. No game file is changed or replaced.
- It adds a small folder `game\csgo\cfg\cs2vr` and CS2 writes its log to
  `game\csgo\console.log`. Your normal CS2 video settings and keys are kept apart.
- CS2 started this way always has `-insecure`: any server with VAC off works. Matchmaking and servers with VAC on do not,
  and that protects you: VAC bans accounts for a changed CS2.
  CS2 started from Steam as usual is not touched.
- `cs2vr.exe` puts a file, `hook\x64\AfxHookSource2.dll`, into the running game. That is
  how the mod works, and it is also what some antivirus programs warn about. The programs
  are not signed, so Windows SmartScreen may warn too. GitHub shows a SHA-256 beside the zip on
  the release page: compare it with your file's (`Get-FileHash` in PowerShell) before you run
  anything, and do not turn your antivirus off.
- On Windows 11, Smart App Control blocks programs that are not signed, and has no exception for single
  ones. Where it is on, the mod does not start. New PCs often have it on: Windows Security, App &
  browser control shows it. Whether to turn it off is your decision, and it protects more than this.
- At each start it asks GitHub whether there is a new version of the mod. See Updates below.

## Install and start

This is for Windows. For Linux see `LINUX.md`.

1. Close CS2. Download `cs2vr-1.7.1.zip` and unzip all of it into a folder of its own, somewhere you can write to, like Documents.
2. Run `cs2vr.exe`. Its window opens: pick a mode and a map, switch bots on or off, and press Start in VR.
3. Connect the headset, before that or after: Quest Link, Steam Link, Virtual Desktop, or SteamVR for an Index. Switch both controllers on.
4. Put the headset on once the window says that it found it.
5. The first time, the mod asks you to stand straight, hold your arms out and pull both triggers. That gives
   your body its height and the length of your arms.

**The window** looks like CS2's own menu, with the map pictures of your installed CS2. Play starts a match, joins
your server or opens CS2's own menu in VR. Settings has the graphics and the most used switches, the same ones as
the menu in VR. Help has the buttons, and copies a report if something is wrong. It is a page in Edge or Chrome that only this PC can open. Without a browser, or with
`cs2vr.exe --text`, the same is asked in the black window. `cs2vr.exe check` looks for problems without
starting the game.

**Without bots:** switch Bots off in the window, or VR menu, Play page, Bots in my match. It works for every
mode, and you have the map to yourself. The round clock runs as always.

**On another PC:** unzip it there as well. If you copy the whole folder, your VR settings come along, and
the graphics settings start again from that PC's own card.

## Updates

`cs2vr.exe` updates itself. At each start it looks at the releases of
[modforgeyt/cs2-vr](https://github.com/modforgeyt/cs2-vr/releases) on GitHub. If there is a newer
version, it downloads that, puts it in place and goes on with it. Without internet, or if anything is
not right, it says so in one line and starts the version you have.

- **What it checks:** the download has to match the SHA-256 that GitHub gives for it, and it has to be
  this mod, whole and newer. It never goes back to an older version, and never updates while CS2 runs.
- **What stays:** your `settings` folder and every file you added. A file of the mod that you changed
  yourself is replaced.
- **If it is cut off,** by a power cut for example, the next start puts the old version back. Should
  `cs2vr.exe` itself be missing then, run the one in `update\old` once.
- **What it cannot check:** whoever can publish on that GitHub page can publish an update. The programs
  are not signed, so nothing beyond GitHub proves who made them.
- **What it sends:** the question, and nothing about you. GitHub sees your internet address, as any
  website does.
- **To turn it off:** `cs2vr.exe update off`, and `update on` to turn it on again. `cs2vr.exe update`
  looks right now, and `cs2vr.exe --no-update` skips it once.

Version 0.9.2 and older cannot do this. Unzip 1.0.0 into a new folder, and copy your old `settings`
folder into it if you want to keep it.

## The practice range

**Not tried in real CS2 yet.** Pick **Practice range** in the window, and a side in the headset. You stand
in a shooting range that the mod draws around you: four steel plates and three boards, 7 to 23 yards away, and a score
over the lanes. CS2 runs underneath and does everything about the gun: its sound, its recoil, its rounds and
reloading by hand. You are alone in it, spare magazines never run out, and B on the left hand opens CS2's buy menu for any gun.

- **Just shoot:** plates ring and swing. Boards keep their holes and count 5 to 10 points by the ring, 10 for the middle
  and for the ring on the head.
- **A round on time:** shoot the blue plate on the left. After 3, 2, 1 one target at a time lights up green, ten of them.
  The board shows your time and your best one since you started CS2. Shoot the blue plate again to start over.
- **Turn** with the right stick or your body. The left stick does nothing here. Recenter on the VR menu's Play page puts
  the lanes in front of you again.
- **Where a shot goes** is worked out by the mod, from where the barrel points, with the climb of the shots before it.
  CS2's small random spread is not in it, as in every match that is started here. How much a spray climbs
  is an estimate until somebody has compared it with CS2's own bullet holes. All pellets of a shotgun count as one shot, and
  grenades and the knife do nothing to the targets.
- Nothing is sent anywhere, and the score is not kept when CS2 closes.

**Still bots** is the other choice: a map of CS2's with nine bots that stand still and don't shoot. All of them
are targets, whichever side you pick, and CS2 itself says how much a hit does. They come back a moment after you hit them.

Both only exist in your own offline match. They need CS2's cheat switch, `sv_cheats`, for bots that stand and spare ammo
that never ends. It is on in these two matches only, and every other match that you start from the window turns it off.

## Picking your side

CS2 shows a terrorist and a counter-terrorist while you pick. In the headset you stand right in front of
them, life-size: they are CS2's own characters, in its own map. **Point at one and pull the trigger.** The
sign in front of you says the same, and has "Let CS2 pick" and "Just watch".

When a match starts and when the teams switch sides, CS2 shows your whole team. There you see it through
the eyes of your own character. The view does not move by itself, because that makes people sick: a short
blink takes you there and back, and you look around with your head.

- **If CS2 has no such scene,** as on some community maps, you get its normal window on a screen.
- **If it is not clear which character is yours,** you stand still where CS2's camera is.
- **Turn it off:** VR menu, Display page, Picking a side, side switch: Screen.
- Players on a normal screen see it as always.

## CS2's main menu, from the inside

Pick CS2's own menu in the window. CS2's menu comes up on a screen first. After a few seconds the mod
loads the room behind that menu, and you stand where the character stands, with CS2's own menu
in front of you. Point with the right hand and pull the trigger. The room, the menu and
its pictures all come from your installed CS2.

- **Move:** the left stick walks you around the room and the right stick turns you. Your place is
  remembered.
- **Start a match:** use CS2's own Play page for bots and practice. Your private server is in the
  VR menu: Play page, Join my server.
- **Matchmaking does not work**, because CS2 runs with `-insecure`. CS2 says so itself when you try.
- **After a match:** VR menu, Play page, Leave this match brings you back to the room. If you leave
  another way you get the screen, and CS2's own menu in the VR menu takes you to the room.
- **Turn it off:** VR menu, Display page, Main menu: Screen.

Nobody has seen CS2 load that room as a map yet. If it does not come up within a minute, or CS2
closed while loading it last time, you keep CS2's real menu on the screen. If you press
something in CS2's menu before the room loads, the room waits 45 seconds.

## Your body

Look down and you see yourself: chest, arms, legs and boots, dressed for your team. It goes by the
headset and the two controllers, and the rest is worked out.

- **Calibrate:** VR menu, Body page, Calibrate my body. Stand straight, arms out to the sides, pull both
  triggers. It is kept on this PC. I play, on the same page, switches between standing and sitting.
- **Hands and arms:** your hands are where the controllers are, and the elbows and shoulders follow.
  Fingers close with the grip and the trigger, and round whatever you hold: a gun, a magazine, the
  radio, a pin. With Index and Quest controllers, a finger off the trigger lies straight along the gun, and your
  empty hand can point and give a thumbs-up.
- **Legs:** the knees bend when you crouch or sit, and the feet step when you walk or turn.
- **CS2's own character:** the mod tries the one your player has, read from your installed game. If
  that does not work you get the mod's own CT or T body. `console.log` says which.
- **No head and no chin** in view, as in most VR games: they would sit on your eyes.
- **Off, or partly off:** VR menu, Body page. My body hides it. Arms on the gun brings CS2's own
  arms back. Walls and guns hide it stops the game's picture from covering your body, in case that
  goes wrong.

Friends on a normal screen do not see this body. They see CS2's own, and your hands if the server
has the VR add-on.

## What hangs on you

Everything hangs on you and is taken by hand. **Look down** and there it is; a buzz
and a name tell you that you are touching it. Squeeze the grip to take it.

- **Right hand:** rifle at the front right, pistol on the right hip, Zeus behind it, knife at
  the front left, bomb in the middle. Grenades hang in a row on your chest: decoy, HE, flash,
  smoke, fire.
- **Left hand:** ammo on the left hip, a lighter there while you hold a molotov, and the
  walkie-talkie on your left chest strap.
- **Put it back:** hold what you have at its own empty place, muzzle down, and squeeze. A gun
  leaves you with the knife, anything else with a gun, because CS2 never leaves a hand empty.

### Walkie-talkie

Reach for the radio on your left chest strap and squeeze the grip. You talk for as long as you hold
it, wherever you hold it. Let go, and the microphone closes. No other button opens it.

| Light | Who hears you |
|---|---|
| Blue | your team, when you are CT |
| Orange | your team, when you are T |
| Red | everybody |

- The radio is for the left hand, the grenade under it for the right. A hand gets the one it is nearer to.
- It starts on your team. **The left trigger, while you hold the radio,** switches to red and back. A
  new match or side starts on your team again.
- **Red needs a private server with the VR add-on** of version 1.0.0. Anywhere else the
  radio says so and stays on your team. Who hears a team's voice there is the server's own rule.
- The microphone also closes when you die, change side, open a menu, take the headset off or lose
  the controller. Then let go and grab the radio again.
- Voice has to be on in CS2's own audio settings, and the microphone is the one chosen there. For
  the Index's own, that is the headset's. CS2's open microphone is turned off while you play in VR.
- **Off:** VR menu, Play page, Walkie-talkie. Then the mod has no way to talk.

### How it looks

A CT wears a black webbing duty belt with a holster and closed pouches. A T wears worn leather and
canvas. It changes with your team.

- **CS2's own models:** the guns, knives, grenades, bomb and most magazines on the belt are meant to
  be CS2's, read from your installed game while it runs. Nothing is copied or changed. They show in
  their standard finish on the belt. The gun in your hand is another matter: see Your skins.
- **The mod's own:** the belts, pouches, shells, pin, lighter, keypad and note. The mod also has its
  own stand-in for every weapon, which you see if CS2's cannot be read. To compare, change Body
  and weapon models on the VR menu's Body page.
- **Belt detail** on the Graphics page sets how fine it is, with shadows from Medium up. The presets
  set it too.

### Your skins

The gun in your hand shows the skin that you own and have equipped, and so do the knife and both Dual
Berettas. The mod takes it from what CS2 itself paints your weapon with, so it can only be your own: there is
no list to pick from.

- **What does not come along:** stickers, charms, name tags and the StatTrak counter. For those, VR menu,
  Gun page, Gun in my hand, CS2's: then CS2 draws its own gun, all of it, and the hands fit it less well.
- **If CS2 gives no skin,** you see the normal finish. A server that is not signed in to Steam may give everybody
  the normal one. This has not been tried in real CS2 yet, so say what you see.

### Ammo

The left hip shows what CS2 says you have left for the gun in your hand, with the number beside
it. An empty place is a magazine you have used. The number turns yellow at the last one and red at none.

- CS2 counts whole magazines since March 2026: 2 to 4 for each gun, 32 shells for a shotgun with a
  tube. Rounds left in a magazine you take out are lost.
- A fresh magazine you let go of, or put back on your hip with another squeeze, is on the belt again.
- A full gun keeps its magazine, and so does one with none left on the belt.
- Deathmatch and Arms Race have endless ammo in CS2. Bot matches started here turn that off. On a
  server that has it, the belt shows the endless sign.

### One hand or two

Every gun can be held in one hand. What differs is how still it is.

| | One hand | Two hands | Two hands, eye behind the sights |
|---|---|---|---|
| Pistols | almost still | a little stiller | still |
| All other guns | drift, and jump with every shot | almost still | still |

- **Take hold:** put your left hand on the front of the gun, where the handguard is. It buzzes. Squeeze
  the grip and keep it squeezed. On a pistol, squeeze round the right hand.
- The gun then points along the line between your two hands. A pistol still goes by the right one.
- **Crouch** with the left trigger while both hands are on the gun, or go down yourself.
- The drift is in the gun itself: shots go where you see it point, also with spread turned off. Big
  guns drift most, and walking makes it worse.
- **How much:** VR menu, Gun page, Gun in one hand: Steady, A little shaky, Shaky or Very shaky.
- The Zeus counts as a pistol.
- **Dual Berettas:** one in each hand. The right trigger fires the right one and the left trigger the left one,
  each to where it points. Each has its own half of the 30 rounds. One that is empty stays open and only clicks, while the
  other goes on with what it has. To use something while you hold them, press B.
  *Reload:* reach down to your hips with both hands, and both are reloaded; no button. The right hand at the right hip
  reloads only the right gun, the left hand at the left hip only the left one. A click of the right stick reloads both as well.
  It takes CS2's own time, and neither gun fires while CS2 reloads. CS2 has one magazine for the pair, so one gun alone costs as
  much as both; the other one right after it is free, as long as it has not fired in between.
  *One trigger, like normal CS2:* VR menu, Gun page, Dual Berettas. The right trigger then fires left and right in turn, and
  the left trigger is use again. Others in the match see CS2's own movement, which goes left, right, left.
- If the left controller is off, no gun drifts, and the right trigger has the rounds of both Berettas.

CS2's recoil is untouched, in one hand or two. Two hands take nothing off it.

### Shooting from cover

**Since 1.5.0, and not tried in real CS2.** CS2 fires from your eyes. With this on, a shot starts at the end of the
barrel and goes where the barrel points. So you can hold a gun over a wall or around a corner, keep your head down, and
guess where they are.

- **Where it works:** on your own private server with the VR add-on 1.2.0, which is in the server kit 1.7.0. "Just me" in the
  kit's window is such a server on this PC, with bots. In a bot match without a server, on an older add-on and on anybody
  else's server, shots start at your eyes as before.
- **It is on from the start.** To turn it off: Settings, Shots start at the barrel in the window, or VR menu, Gun page, Shots
  start at. The line under that page says what it is doing right now.
- **Blind is blind:** while your gun is behind something, there is no crosshair and nothing else that says what it points at.
- **Not through walls:** your arm has to have a real way there, over or round the edge, and no further than an arm reaches. The
  server checks that for each shot. If it is not so, that shot starts at your eyes.
- **It needs a few shots first.** The server and the mod each find CS2's own numbers for a shot by watching a few calm ones.
  Until those are clear nothing is moved. If they never are, the menu and `console.log` say so.
- **After a crash** of CS2 while it was on, it is off at the next start, and the window says so.
- **Two hands, one hand, Dual Berettas:** all the same, each Beretta from its own barrel. Guns that shake in one hand still do.
- Through a scope, shots go where the scope looks, from your eyes. Knife, Zeus and grenades are as before.

**Crouching for real:** go down in your room by more than a foot, and your player crouches in CS2 too, so that others do
not see your head over the wall. If you sit down to rest, press Recenter on the VR menu's Play page. To turn it off:
Body page, Crouch when I really do. It is off by itself when you play sitting.

### Reloading

1. Tap the right stick to drop the old magazine, or squeeze it with your left hand and pull
   it out.
2. Reach into the pouch on your left hip and squeeze to take a fresh one.
3. Bring it to the gun. The place glows, and it goes in by itself.
4. Squeeze the glowing handle, slide, bolt or pump and pull it back. Now the gun fires.

The Dual Berettas are reloaded by reaching down to your hips: see One hand or two.

Shotguns that take shells skip step 1: bring a shell to the gun, then pump. The revolver takes
a loader, and the machine guns take a box.

**Auto reload:** VR menu, Reload page. With it on, an empty gun is loaded for you. The button still works before that.

If the left controller goes flat or is switched off, reloading goes back to the button: click
the right stick. The gun does not fire until you have done all of it. CS2 still decides how long a reload takes
and how much ammo you have, so your hands can be slower than the button but never faster. A gun
you put away half loaded comes back half loaded.

**Pulling the slide again wastes a round.** The first pull after a fresh magazine loads the gun and
costs nothing. Every pull after that throws the loaded round out, until the gun is empty. You see it
fly out, and a line says how many are left.

- One round goes for each full pull back, about 2½ inches. Let the slide go forward again before the next.
- Hold a pump shotgun by its pump and work it back and forward, quickly. About 2½ inches back is enough, and
  your hand need not go straight.
- After a shot from a bolt-action or a pump shotgun, the next pull is free: it loads the next round.
- Holding a gun steady with your left hand throws nothing out. The revolver has no slide, so it wastes
  nothing.
- To turn it off: VR menu, Reload page, Slide pulled again.

| | CS2's own bullet count |
|---|---|
| Bot matches | goes down with each round |
| Private server with the VR add-on of version 1.0.0 | goes down with each round |
| Any other private server | stays too high. The mod counts for you, stops the gun when it is really empty and lets you change the magazine, but CS2's screen shows the old number until the next reload |

### Knife

Swing it to slash, thrust it forward to stab. One swing is one attack, and it goes where the
blade went. Trigger and B still slash and stab. CS2 decides the damage, the reach and how soon
you can attack again, so very fast swings do not all count.

### Grenades

1. Put your left hand on the glowing ring and squeeze.
2. Pull it out. Now the grenade can be thrown: hold the trigger, swing, let go.

For a molotov, squeeze your left hip to take the lighter and hold the flame to the rag for a
moment. The incendiary grenade has a pin like the others.

A grenade you put away has its pin back in. If the left controller is off, the trigger throws
without any of this.

### Bomb

The bomb does not plant until its code is typed. **Any keys count:** the code fills in by itself, so you can
just mash the keypad, seven presses.

1. Stand in a bomb site and take the bomb from the middle of your belt. A keypad shows above it.
2. Press the keys with your left index finger. The code on the note is Counter-Strike's own, 7355608.
   C clears.
3. Stand still until the bomb is planted. If you walk, it stops; hold the trigger to go on.

With the right code typed outside a site, hold the trigger once you stand in one. A bomb on the
ground near you shows a keypad too, or reach down to it and pull a trigger to pick it up.

| A bomb on the ground | Bot matches, servers without the add-on | Private server with the VR add-on |
|---|---|---|
| Type the code | your player picks it up and plants it at your feet | it is armed where it lies |
| Touch it with your feet | CS2 picks it up; no setting stops that | in a bomb site it stays until you pull a trigger |

Friends on a normal screen plant the usual way, and pick a lying bomb up with E there. If the left controller is off, so do you.

### Friends seeing your hands

A private server with the VR add-on is told where your two hands and your magazine are, twenty
times a second, over the game's own connection. The mod asks first. Without an answer it sends
nothing more than that question, three times on a map at most. The add-on comes with the private
server kit, or on its own for a rented server.

### The display in a match

Only you see it, in the headset:

| | |
|---|---|
| Your left wrist | the minimap, CS2's own, in a wristband. It lights up when you look at it, like a watch, and turns to stay upright |
| Bottom right | your health, armor and money |
| Top right | who is still alive, T and CT, after a tap on the left A (Quest: X). Tap again and it is gone. It never says where anybody is |

Your weapons are on your belt and in your hand, so the display does not repeat them. How many rounds are left in
the gun is not shown either. The number on your left hip is what you have left to reload with.

It has CS2's look: its icons, opened in your installed CS2 while it runs, and the HUD color you chose there. An
icon that cannot be read is drawn by the mod instead. CS2's own letters are sealed, so the numbers are in a free font that is close to them.

With both hands on a gun the wristband is turned away from you. Let go with the left hand for a look. The map stays
dark while your gun is in front of it. While you are dead, or the left controller is off, it is at the top left.

VR menu, Display page: Minimap puts it at the top left for good. Display in a match changes between this
one and CS2's own, which has the rounds as well, and the other rows make it bigger and move its corners apart.

### The VR menu

It is set out like CS2's settings, and clicks with CS2's own menu sounds.
Anywhere on a row with a box ticks it; elsewhere the arrows at both ends change the value. At the bottom of the Graphics page it says
how fast the game runs in the headset and what holds it back.

### On the PC's screen

The monitor shows what the player in VR sees, so others in the room can watch. CS2's own menus stay as they are.

### One in VR, one on a normal PC

Both can play in one match. Start the private server on either PC, and join it from both: the VR player with
Join a server in the window, the other from CS2 as usual. With the VR add-on on the server, the one at the PC
sees where the hands of the one in VR are. The mod also starts on a PC that runs the server.

## Controllers

The same list is in the VR menu, on the Buttons page, for the controllers you hold. This is the Index. The
others come after it.

| | Left | Right |
|---|---|---|
| Stick | walk, the way you look | turn; pushed down, crouch; pushed up, look at your weapon |
| Stick click | slow walk on / off | old magazine out; hold to drop the gun |
| Trigger | use: defuse, open, pick up the bomb; the radio's channel while you hold it; the left one of the Dual Berettas | fire, slash, throw, plant |
| Index finger | the keys of the bomb's keypad | |
| Grip squeeze | grab: ammo, the slide, a grenade's pin, the lighter, the front of the gun, the walkie-talkie | take from the belt |
| A | tap: who is alive, on and off; hold: the scoreboard | jump |
| B | tap, buy menu; hold, VR menu | second fire: scope, silencer, stab, short throw |
| Trackpad press | VR menu; hold for Escape | look at your weapon |

**Quest, Pico, Reverb G2, Cosmos, Focus 3:** the same, with X and Y for the left A and B, and no
trackpads. The VR menu is **hold Y**. The left menu button does it too, where SteamVR does not keep it.

**Vive wands** have no stick and no A or B, so the trackpads do it all:

| | Left | Right |
|---|---|---|
| Thumb on the pad | walk | |
| Pad pressed left / right | who is alive (hold: scoreboard) / buy menu | turn |
| Pad pressed up / down | | jump / second fire |
| Pad pressed in the middle | slow walk on / off | old magazine out; hold to drop the gun |
| Menu button | VR menu; hold for Escape | look at your weapon |

**Windows Mixed Reality and Odyssey** have the sticks, and no A or B: press the trackpad up for A and down for
B. The left menu button is the VR menu. The right one, or the right trackpad's middle, looks at your weapon.

**Vive wands** have too few buttons for all of it, so there an empty left grip still crouches.

On a CS2 screen, point with the right hand and pull the trigger. While you have no team,
left A joins T and left B joins CT.

A grenade goes where you swing your hand as you let go of the trigger. Let go with the hand
still, and it goes where you point.

**VR menu, Reload page:** move the belt up or down, turn hand reloading, grenade pins, knife
swings, the bomb's code or the belt off, turn auto reload on, choose how hard a knife swing has to be, work bolts and pumps after
every shot, or stop a second pull of the slide from wasting a round. **Gun page:** where shots start, and how much a gun drifts in one hand. **Body page:** crouching for real, your body, whose arms hold the gun, and whether body and weapons are CS2's
models or the mod's. **Play page:** stop showing your hands to others, or take the walkie-talkie off.
**Display page:** what you see in a match, the minimap, the PC's screen, the main menu and picking a side.

## Test

Start a match in Practice, first with bots off, and stop at the first check that fails.

*The practice range:* does the room stay still around you while you look, turn and crouch, with the floor
under your feet? Do shots hit where the gun points, near and far? Then shoot a short spray at a wall in a normal match and at the end
wall of the range from the same distance: does it climb as much? Do the still bots really stand still?

*Quest Link, SteamVR closed:* press Start in VR with the headset off, then connect. Does the picture come by itself, and does the
  window say "Connected over Quest Link"? Pull the cable or stop Air Link, and connect again: is it back?

0. Picking your side: do a T and a CT stand in front of you, as big as people? Does pointing at one and
   pulling the trigger join it?

1. CS2's picture reaches the headset, and both eyes agree. Turning your head turns the view.
2. Left stick walks where you look, right stick turns.
3. Your hands are where your real hands are, and turn as they do. The gun sits in the hand at the right size,
   and shots land on the crosshair, near and far. Nothing bobs while you walk.
4. Look down: do you see your chest, arms, legs and boots? Crouch, sit, turn and walk. Do the feet
   stay on the ground, and do the elbows look right? Is there one pair of arms on the gun, not two?
   Stand behind a low wall: it should cover your legs. Do your hands close on the gun, the magazine
   and the radio, or do they stand off them or sink in?
5. The belt is at your waist, and right for your team. Take the knife, the pistol, the
   rifle and a grenade. Are the weapons on it CS2's own? Do any point the wrong way?
6. Reload a Glock and an AK-47 by hand, start to finish. The number on your left hip goes down by
   one each time and matches CS2's own. At 0 there is nothing to take.
7. The same with a Nova, an AWP, a Negev and the R8 revolver.
8. Pull the trigger halfway through a reload: it must not fire. Then pull the slide of a loaded AK-47
   and Glock four times. Three rounds should fly out, and CS2's own number should go down by three.
   To see that number, set Display in a match to CS2's.
   Pump a loaded Nova the same way. Fire with your left hand on the gun: nothing may fly out.
9. Take the knife: a swing slashes once, a thrust stabs once, and walking or reaching for the
   belt does nothing. Press the right trackpad (Quest: right stick up) to inspect it.
10. Pull a grenade's pin and throw it. Light a molotov and throw that. Without the pin or the
   flame, the trigger must do nothing.
11. Equip a weapon skin and a knife you own in normal CS2. See whether both show in your hand in a match,
    and then on your private server.
12. As a terrorist in a bomb site, take the bomb. The trigger alone must not plant it. Mash seven keys and
    stand still: it plants.
13. Drop the bomb (hold the right stick click), step back and mash the keys on it.
14. Fire an AK-47 in one hand, then with your left hand on its front, then with your eye behind the
    sights. Each should be steadier than the one before. Is one hand too shaky, or not enough? Do
    the same with a Glock, which should be fine in one.
15. On your private server, ask a friend whether your name says [VR].
16. In a match, look at your left wrist as at a watch. Does the minimap light up in the ring, whole and upright, and
    does the wristband sit on your sleeve? Tap the left A (Quest: X): does the list of who is alive come and go, and
    does holding it still show the scoreboard? Are the icons for health and armor CS2's?
17. In Competitive, let the sides switch: do you see your team through your own character's eyes, and does the view
    hold still?
18. On the server, grab the radio and talk to a friend on your team. Let go: they must hear nothing. With the
    VR add-on, switch to red and ask somebody on the other side.
19. On your own server, "Just me" with bots: fire a few calm single shots from different places. Does the line at the bottom of the
    VR menu's Gun page say that shots start at the barrel? Then hold the gun over a low wall with your head
    behind it: is the crosshair gone, do the bullets land beyond the wall, and do the tracers come out of the gun?
20. Go down on your knees: does your player crouch, and does the floor stay where it is?

Then close the game and send back `game\csgo\console.log`. It has the frame timing, a line for
each shot, what became of shots from the barrel, and a line for each step of a reload. It can also hold player names and server
addresses, so look it over first.

## Known limits

- Every CS2 update can break this. It was made for the 16 December 2026 build (2000955).
- The picture is made at the Index's size and shape, 2016 x 2240 for each eye at 100%. On another headset it is
  fitted; Resolution in the VR menu makes it finer or lighter.
- 80 fps is a target. Nobody has measured it yet. The log has a line a minute that starts with `AFXVR: speed`.
- Spread is off in bot matches the starter program sets up (`weapon_accuracy_nospread 1`),
  so shots go where the gun points. The gun still climbs.
- The gun in your hand is drawn by the mod, from CS2's own model. If CS2 does not let its own be left out, you
  get CS2's gun and arms at your hand instead, with their own movements. `console.log` says which.
- Lowering CS2's own bullet count in a bot match goes by where that number lies in the December build,
  checked again each time before it is touched. If it cannot be found, the mod counts for itself, as
  on a server without the add-on. It is only ever lowered, and only for the gun in your own hand.
- On a server where CS2's own count stays too high, your belt can hold one magazine less than CS2's
  screen says: you changed one that CS2 thought was full. The belt is right until the next round.
- After the first shell, CS2 keeps feeding shells by itself until you pump and fire.
- Skins: the mod shows only what CS2 itself paints your weapon with. Whether CS2 loads your inventory when it
  is started this way is not known yet. On the private server it may also depend on its login token.
- When you hold the trigger, CS2 still plays its own animation of pulling the pin or lighting
  the rag, after yours.
- How the hands close on CS2's own guns is set by the size of real grips. On some guns the fingers may
  stand off or sink in a little; say which.
- CS2's own models, on the belt and as your body, have never been tried with the real game's files.
  If one is wrong, set Body and weapon models to The mod's.
- With only a headset and two controllers, elbows, knees and feet are a good guess, not a measurement.
  If you kneel on one knee, the body crouches on both.
- Your body casts no shadow on the map, and CS2's light on it is worked out from the picture.
- The belt cannot show your skins: CS2 paints those only on the weapon in your hand.
- Walls, the ground and the gun should cover your body and belt where they are in front. The mod first
  checks that it reads CS2's depth right; until it does, body and belt are drawn over everything.
- In the menu's room you do not see a body of your own. CS2 may show its pause menu's extra
  buttons for a moment.
- The talking uses CS2's own voice chat. Nobody has tried it from VR yet, and bots do not hear you.
- CS2 shows its own left hand on the gun when Arms on the gun is on, whatever yours does.
- The gun hand is the right one. There is no left-handed layout yet.
- [VR] by your name is a request to the server. A real server may ignore it.
- Players on a normal screen see CS2's own body and reload, not your real arms. The server add-on
  is meant to change that, and has not been tried with this version yet.
- The keypad and the note are flat pictures with drawn relief. CS2 still plays its own typing on the bomb.
- The revolver fires after you hold the trigger for a moment. B fans it.
- Where shots start at your eyes, trust the crosshair and not the barrel very close up: your hand is beside your eye, and the
  two lines meet about 50 feet out. Where they start at the barrel, the two are one.
- Shots from the barrel depend on two functions of CS2 that nobody has documented. A CS2 update can move them. Then
  shots start at your eyes until there is a new version.
- Through a scope you see a flat, enlarged picture in front of you.
- The VR menu, the scope, thrown grenades and joining a server from inside VR are in this
  version but untested.

## If something goes wrong

- Nothing in the headset: look at what the window says. "Waiting for a headset" means that no VR program on the PC has one
  right now, so check that Meta's app, SteamVR or Virtual Desktop shows it as connected. `cs2vr.exe check` lists what is there.
- The Quest stays on the Meta logo: before CS2 has a picture, that is Meta's own link not getting through, and the mod cannot
  repair it. It keeps waiting and shows its picture as soon as the link is up. Restart the Quest and the PC with the cable in,
  and update the graphics card's driver. On a PC with a second graphics chip in the processor, players report that switching that
  one off helps. Or connect with Steam Link instead, without restarting CS2. If the logo comes while you play, the mod makes a
  new connection by itself after about ten seconds.
- The link dropped, or SteamVR closed or crashed: connect again, and the picture comes back by itself. If you closed CS2
  in the headset's own menu it stays closed: press Picture gone? Put it back. On Linux press that too, or `r` and Enter
  in the terminal.
- It picks the wrong one: `cs2vr.exe --text --runtime meta` or `--runtime steamvr` uses only that one.
- Quest Link stutters: close SteamVR. Over Link the two get in each other's way.
- Game too slow: the bottom of the VR menu's Graphics page says what holds it back. Preset, Performance is the first try. That also makes the belt simpler. It starts on
  Balanced on every card. An RTX 3090 has less to spare than an RTX 4080, so try Performance there first if it stutters.
  Some settings need a restart.
- An update does not go in: the line says why. You can always download the zip by hand and unzip it
  over this folder; `settings` stays.
- To tell somebody what is wrong: Help, Copy a report in the window. It has what the mod wrote down and your settings, and no
  names, addresses or passwords. You paste it yourself; nothing is sent.
- To undo all settings: delete the `settings` folder beside `cs2vr.exe`.

## Remove it

Delete this folder and `game\csgo\cfg\cs2vr`. If you ever want to be sure of CS2 itself, use
Steam's "Verify integrity of game files".

## Where it comes from

A changed copy of [cs2-vr-spectator](https://github.com/vr-meta/cs2-vr-spectator) by
butschster (Apache-2.0), built on [HLAE](https://github.com/advancedfx/advancedfx) (MIT).
`CHANGES.md` says what is different, `THIRD-PARTY.md` lists everything else. None of Valve's
files are included.
