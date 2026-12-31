# CS2 in VR on Linux

For any Linux that runs Steam and SteamVR: CachyOS, Arch, Ubuntu, Fedora, SteamOS and so on.

**Nobody has run this on a real Linux PC yet.** The start file and the mod's program were tried in plain
Wine with a stand-in for CS2. Proton, SteamVR on Linux and CS2 itself are what your test is for.

CS2's own Linux version is a different program, and the mod does not fit it. So Steam runs the Windows CS2 in
Proton. That costs some speed, and it is not what Valve makes CS2 for on Linux.

## What you need

- Steam from your Linux's own packages. SteamVR is not supported in the Flatpak or Snap one.
- CS2, and SteamVR with your headset already working in it.
- The graphics card's own driver, up to date. The mod asks for nothing else.

On CachyOS, Hello has "Install Gaming packages", or: `sudo pacman -S cachyos-gaming-meta cachyos-gaming-applications`.

## Once

1. Unzip all of `cs2vr-1.7.1.zip` into a folder in your home folder, like `~/cs2vr`.
2. In Steam, right-click Counter-Strike 2, Properties, **Compatibility**. Tick the box that forces a compatibility
   tool and pick **Proton 11.0**. On CachyOS `proton-cachyos` is as good: its OpenXR part already has a fix that
   the mod works around in Proton 11.0. Steam now downloads the Windows half of CS2, about 1.7 GB, and not the whole game again.
3. In the same window, **General**, Launch options, paste this, with your own folder in it:

       bash "/home/you/cs2vr/cs2vr-linux.sh" %command%

   `bash ~/cs2vr/cs2vr-linux.sh setup` prints the line ready to copy.

## Each time

1. Turn on the headset and start SteamVR. A Quest: connect it with Steam Link, which starts SteamVR.
2. In a terminal, in any shell:

       bash ~/cs2vr/cs2vr-linux.sh

   The mod's window opens in your browser: pick a mode, a map, bots on or off, and press Start. It has the graphics
   settings too. It needs Python 3, which nearly every Linux has. Without that, or without a browser, the same is
   asked in the terminal; `bash cs2vr-linux.sh text` does that always. Steam starts CS2 with the mod. The first time it may prepare
   shaders for some minutes.
3. Put the headset on once the window says it has a picture. Leave the window and the terminal open.

`bash cs2vr-linux.sh help` lists the rest, like `play de_dust2 --mode competitive`, `join 192.168.1.20` and `check`.

## Normal CS2, and matchmaking

CS2 started from Steam's Play button has no mod in it, also with the line in the launch options.

For matchmaking untick the box in step 2, so that Steam goes back to CS2's own Linux version (about 1.2 GB).
Players report that Valve's anti-cheat turns away CS2 in Proton. The mod itself always starts CS2 with
`-insecure` and never goes on such servers.

## Updates

The mod updates itself on Linux too, at a VR start. `bash cs2vr-linux.sh update off` stops that. This was tried in
plain Wine only. If it does not work in Proton, it says so in one line and starts the version you have.

## If something goes wrong

- **CS2 started without the mod, or does not start:** `bash cs2vr-linux.sh check` says which step is missing.
- **The picture in the headset is low and wide:** your desktop shrank the game's window to the monitor. The mod
  asks for its size again on KDE and GNOME. Sway and i3 want two lines in their config, and Hyprland a rule that floats CS2:

      for_window [class="cs2.exe"] floating enable
      floating_maximum_size -1 x -1

  Proton may give the window another class, `steam_app_730`. `swaymsg -t get_tree` shows it.
- **Nothing in the headset:** on Linux SteamVR has to run before CS2 starts, and Quest Link does not exist: use Steam Link. In SteamVR's settings, OpenXR, make SteamVR the
  OpenXR runtime. Then try Proton Experimental.
- **SteamVR itself does not show the headset:** that comes before the mod. On an Index, try another DisplayPort
  and fewer USB devices.
- **SteamVR closed or crashed:** start it again, then press `r` and Enter in the terminal.
- **It stutters:** the bottom of the VR menu's Graphics page says what holds it back. Preset, Performance is the first try. In SteamVR, set the resolution to 100%.

For a report send `game/csgo/console.log` from CS2's folder and `settings/linux/proton.txt` and `last-start.txt`
from the mod's. Look them over first: they can hold player names, server addresses and your user name.

## What it changes on your computer

Nothing outside the mod's folder but what it does on Windows as well: a small folder `game/csgo/cfg/cs2vr` in CS2
and CS2's own log. It needs no root, and `cs2vr-linux.sh` is a text file you can read.

To remove it, clear the launch options, untick the box, and delete the mod's folder and `game/csgo/cfg/cs2vr`.
