#!/usr/bin/env python3
"""cs2vr-linux.sh against a pretend Steam: a folder that looks like Steam's, a `steam` command that
starts CS2 with its launch options as Steam does, and a `proton` that is a plain Wine or, without
one, a stub that writes down what it was given.

    run.py [--starter cs2vr.exe --stand-ins <folder> --wine /usr/lib/wine/wine64]

Without the three only the script is tested, and that needs nothing but bash."""
import argparse, http.client, json, os, pty, re, select, shlex, shutil, signal, stat, subprocess, sys, tempfile, time, struct
from pathlib import Path

repo = Path(__file__).resolve().parents[2]
ap = argparse.ArgumentParser()
for a in ("--starter", "--stand-ins", "--wine"): ap.add_argument(a)
args = ap.parse_args()
real = bool(args.wine)
checks = fails = 0

if real:     # one Windows drive, made once and copied for each case
    template = Path(tempfile.mkdtemp(prefix="cs2vr-wine-")) / "prefix"
    wine_env = {"HOME": str(template.parent), "PATH": "/usr/bin:/bin", "WINEPREFIX": str(template), "WINEDEBUG": "-all", "WINEDLLOVERRIDES": "mscoree,mshtml="}
    if "DISPLAY" in os.environ: wine_env["DISPLAY"] = os.environ["DISPLAY"]
    subprocess.run([args.wine, "wineboot", "-i"], env=wine_env, check=True, stderr=subprocess.DEVNULL)
    subprocess.run(["wineserver", "-w"] if shutil.which("wineserver") else [str(Path(args.wine).parent / "wineserver64"), "-w"], env=wine_env)
    (template / "drive_c/openxr").mkdir(); (template / "drive_c/openxr/wineopenxr64.json").write_text("{}")

def check(ok, what, more=""):
    global checks, fails
    checks += 1
    if not ok:
        fails += 1
        print(f"  FAIL  {what}\n        {str(more)[-1500:]}")

class World:
    """One player's computer."""
    def __init__(self, windows=True, option=True, steamvr=True, running=True, cachyos=False, launch=None, mod="my mod's folder ü"):
        self.root = Path(tempfile.mkdtemp(prefix="cs2vr linux "))
        self.home, self.bin, self.out = self.root / "home", self.root / "bin", self.root / "out"
        for d in (self.home, self.bin, self.out): d.mkdir()
        self.steam = self.home / ".local/share/Steam"
        self.library = self.root / "disk 2/Steam Library"
        (self.steam / "steamapps/common").mkdir(parents=True)
        (self.home / ".steam").mkdir()
        (self.home / ".steam/root").symlink_to(self.steam)
        self.game = self.library / "steamapps/common/Counter-Strike Global Offensive"
        (self.game / "game/csgo/cfg").mkdir(parents=True)
        (self.game / "game/csgo/steam.inf").write_text("ClientVersion=2000955\n")
        self.windows(windows)
        (self.steam / "steamapps/libraryfolders.vdf").write_text(
            f'"libraryfolders"\n{{\n\t"0"\n\t{{\n\t\t"path"\t\t"{self.steam}"\n\t}}\n\t"1"\n\t{{\n\t\t"path"\t\t"{self.library}"\n\t}}\n}}\n')
        (self.library / "steamapps/appmanifest_730.acf").write_text('"AppState"\n{\n\t"appid"\t\t"730"\n\t"installdir"\t\t"Counter-Strike Global Offensive"\n}\n')
        if steamvr:
            (self.steam / "steamapps/common/SteamVR").mkdir()
            (self.steam / "steamapps/common/SteamVR/steamxr_linux64.json").write_text("{}")
            (self.steam / "steamapps/appmanifest_250820.acf").write_text('\t"installdir"\t\t"SteamVR"\n')
        cfg = self.steam / "userdata/1/730/local/cfg"; cfg.mkdir(parents=True)
        (cfg / "cs2_video.txt").write_text('"video.cfg"\n{\n\t"VendorID"\t\t"4318"\n\t"setting.defaultres"\t\t"1920"\n}\n')
        self.mod = self.home / mod
        (self.mod / "hook/x64").mkdir(parents=True); (self.mod / "cfg").mkdir()
        shutil.copy(repo / "cs2vr-linux.sh", self.mod)
        shutil.copytree(repo / "window", self.mod / "window")
        (self.mod / "files.txt").write_text("cs2vr 9.9.9\n"); (self.mod / "cfg/vr.cfg").write_text("// one\n")
        self.script = self.mod / "cs2vr-linux.sh"
        self.launch = launch if launch is not None else (f'bash "{self.script}" %command%' if option else "%command%")
        if option:
            (self.mod / "settings/linux").mkdir(parents=True)
            (self.mod / "settings/linux/launch-option").write_text(f"{self.script}\n")
        (self.mod / "settings").mkdir(exist_ok=True)
        (self.mod / "settings/cs2vr.ini").write_text("server=192.168.7.7\nautoUpdate=0\n")
        if real:
            shutil.copy(args.starter, self.mod / "cs2vr.exe"); shutil.copy(Path(args.stand_ins) / "AfxHookSource2.dll", self.mod / "hook/x64")
        else:
            (self.mod / "cs2vr.exe").touch(); (self.mod / "hook/x64/AfxHookSource2.dll").touch()
        self.env = {"HOME": str(self.home), "PATH": f"{self.bin}:/usr/bin:/bin", "CS2VR_TEST_OUT": str(self.out), "LANG": "C.UTF-8",
                    "SDL_VIDEODRIVER": "wayland", "PROTON_ENABLE_WAYLAND": "1"}
        self.pids = []
        self.tool("steam", self.pretend_steam())
        self.tool("proton", self.pretend_proton())
        if cachyos: self.tool("game-performance", '#!/bin/sh\necho yes > "$CS2VR_TEST_OUT/game-performance"\nexec "$@"\n')
        shutil.copy("/bin/bash", self.bin / "vrserver")      # a program that is called that, and waits
        if running: self.vr()

    def windows(self, there):
        d = self.game / "game/bin"; shutil.rmtree(d, ignore_errors=True); (d / ("win64" if there else "linuxsteamrt64")).mkdir(parents=True)
        if there:
            if real: shutil.copy(Path(args.stand_ins) / "cs2.exe", d / "win64/cs2.exe")
            else: (d / "win64/cs2.exe").touch()
        self.is_windows = there

    def tool(self, name, text):
        (self.bin / name).write_text(text); (self.bin / name).chmod(0o755)

    def pretend_steam(self):
        # Steam puts its own words where %command% stands and gives the line to a shell.
        return f'''#!/usr/bin/env python3
import os, shlex, subprocess, sys, time
out, url = {str(self.out)!r}, sys.argv[1]
open(out + "/steam-asked", "a").write(url + "\\n")
if url.endswith("/250820"): subprocess.Popen([{str(self.bin / "vrserver")!r}, "-c", "sleep 300; true"], start_new_session=True); sys.exit()
time.sleep(1)
if os.path.isdir({str(self.game / "game/bin/win64")!r}): words = ["env", "reaper=1", {str(self.bin / "proton")!r}, "waitforexitandrun", {str(self.game / "game/bin/win64/cs2.exe")!r}, "-steam"]
else: words = ["env", "reaper=1", "sh", "-c", 'umask > "$CS2VR_TEST_OUT/plain"', {str(self.game / "game/cs2.sh")!r}, "-steam"]
line = {self.launch!r}.replace("%command%", " ".join(shlex.quote(w) for w in words))
env = dict(os.environ, STEAM_COMPAT_CLIENT_INSTALL_PATH={str(self.steam)!r}, SteamGameId="730")
subprocess.Popen(["sh", "-c", line], env=env, stdin=subprocess.DEVNULL, start_new_session=True)
'''
    def pretend_proton(self):
        names = "CS2VR_STEAM CS2VR_STEAMVR CS2VR_PASSWORD PRESSURE_VESSEL_FILESYSTEMS_RW XR_RUNTIME_JSON SDL_VIDEODRIVER PROTON_ENABLE_WAYLAND"
        note = 'umask > "$CS2VR_TEST_OUT/umask"\nprintf "%s\\n" "$@" > "$CS2VR_TEST_OUT/proton-got"\nfor n in ' + names + '; do printf "%s=%s\\n" "$n" "${!n-unset}"; done > "$CS2VR_TEST_OUT/proton-env"\nshift\necho noise from Proton >&2\n'
        if real:
            prefix = self.root / "prefix"
            if not prefix.exists(): subprocess.run(["cp", "-a", str(template), str(prefix)], check=True)
            return f'#!/bin/bash\n{note}export WINEPREFIX={shlex.quote(str(prefix))} WINEDEBUG=-all\ncd {shlex.quote(str(Path(args.stand_ins).resolve()))}\nexec {shlex.quote(args.wine)} steam.exe "$@"\n'
        return f'#!/bin/bash\n{note}[[ "$1" == *cs2vr.exe ]] || exit 0\nprintf "cs2vr 9.9.9 (stub)\\r\\nThe headset has a picture. Put it on.\\r\\n"\nfor ((i=0;i<300;i++)); do [[ -f "$CS2VR_TEST_OUT/end" ]] && break; sleep 0.1; done\ntouch "$CS2VR_TEST_OUT/over"\nexit 0\n'

    def vr(self): self.pids.append(subprocess.Popen([str(self.bin / "vrserver"), "-c", "sleep 300; true"], env=self.env))
    def got(self, name):
        f = self.out / name
        return f.read_text() if f.exists() else ""
    def end_game(self, code=""): (self.out / "end").write_text(code)
    def wait_for(self, name, seconds=60, where=None):
        f = (where or self.out) / name; until = time.time() + seconds
        while time.time() < until and not f.exists(): time.sleep(0.1)
        time.sleep(0.3)            # there, and written
        return f.exists()
    def close(self):
        self.end_game(); time.sleep(0.3)
        for p in self.pids: p.kill(); p.wait()
        # Everything that this world started, and nothing else: it all has the world's folder in its environment.
        for _ in range(3):
            for d in Path("/proc").iterdir():
                if not d.name.isdigit() or int(d.name) == os.getpid(): continue
                try:
                    if f"CS2VR_TEST_OUT={self.out}".encode() in (d / "environ").read_bytes().split(b"\0"): os.kill(int(d.name), signal.SIGKILL)
                except OSError: pass
            time.sleep(0.1)
        if real: subprocess.run(["wineserver" if shutil.which("wineserver") else str(Path(args.wine).parent / "wineserver64"), "-k"], env=dict(self.env, WINEPREFIX=str(self.root / "prefix")), stderr=subprocess.DEVNULL)
        shutil.rmtree(self.root, ignore_errors=True)

class Window:
    """The player's terminal."""
    def __init__(self, world, *words):
        self.text = ""
        self.pid, self.fd = pty.fork()
        if not self.pid:
            os.chdir("/"); os.execvpe("bash", ["bash", str(world.script), *words], world.env)
    def read(self, seconds=0.2):
        if select.select([self.fd], [], [], seconds)[0]:
            try: data = os.read(self.fd, 65536)
            except OSError: return False
            if not data: return False
            self.text += data.decode("utf-8", "replace").replace("\r\n", "\n")
        return True
    def until(self, words, seconds=60):
        end = time.time() + seconds
        while time.time() < end:
            if words in self.text: return True
            if not self.read(): return words in self.text
        return False
    def type(self, line): os.write(self.fd, (line + "\n").encode())
    def close(self, seconds=30):
        end = time.time() + seconds
        while time.time() < end and self.read(): pass
        for _ in range(int(seconds * 10)):
            pid, status = os.waitpid(self.pid, os.WNOHANG)
            if pid: os.close(self.fd); return os.waitstatus_to_exitcode(status)
            time.sleep(0.1)
        os.kill(self.pid, signal.SIGKILL); os.waitpid(self.pid, 0); os.close(self.fd); return "hung"

def case(name): print("-", name, flush=True)

case("a match with bots, by the menu")
w = World(cachyos=True); t = Window(w)
check(t.until("A number (Enter for 1): "), "the first question", t.text)
check("cs2vr for Linux 9.9.9" in t.text and "the Windows one is there" in t.text and "(running)" in t.text, "what it found", t.text)
t.type("1"); check(t.until("Which game mode?"), "modes", t.text); t.type("4")
check(t.until("Which map?"), "maps", t.text); t.type("3")
check(t.until("(Enter for yes)"), "bots", t.text); t.type("n")
check(t.until("The headset has a picture. Put it on."), "the starter's words reach the window", t.text + w.got("proton-got"))
mod = str(w.mod)
got = w.got("proton-got").splitlines()
win = lambda p: "Z:" + str(p).replace("/", "\\")
check(got == ["waitforexitandrun", mod + "/cs2vr.exe", "play", "de_inferno", "--mode", "deathmatch", "--no-bots", "--cs2", win(w.game)], "what Proton was given", got)
env = dict(l.split("=", 1) for l in w.got("proton-env").splitlines())
check(env["CS2VR_STEAM"] == str(w.steam) and env["CS2VR_STEAMVR"] == "1" and env["CS2VR_PASSWORD"] == "", "what the starter is told", env)
check(env["PRESSURE_VESSEL_FILESYSTEMS_RW"] == f"{mod}:{w.steam}:{w.steam}/steamapps/common/SteamVR", "what the container may see", env)
check(env["XR_RUNTIME_JSON"] == f"{w.steam}/steamapps/common/SteamVR/steamxr_linux64.json", "SteamVR is the runtime", env)
check(env["SDL_VIDEODRIVER"] == env["PROTON_ENABLE_WAYLAND"] == "unset", "no Wayland", env)
check(w.got("game-performance") == "yes\n", "CachyOS's game mode")
check(w.got("umask") == subprocess.run(["bash", "-c", "umask"], capture_output=True, text=True).stdout, "the game's files are made as always", w.got("umask"))
check(t.until("remote control") and "noise from Proton" not in t.text, "Proton's noise stays out", t.text)
if real:
    check(w.wait_for("hooked.txt"), "CS2 started", t.text); check(w.got("hooked.txt") == "yes\n", "the hook is in it", w.got("hooked.txt"))
    c = w.got("command.txt")
    check(all(x in c for x in ("-insecure", "+map de_inferno", "+game_type 1", "+game_mode 2", "-w 2016 -h 2240")) and "-steam" not in c.split("cs2.exe")[1].split(), "CS2's command line", c)
    e = dict(l.split("=", 1) for l in w.got("environment.txt").replace("\r", "").splitlines())
    check(e["XR_RUNTIME_JSON"] == r"C:\openxr\wineopenxr64.json", "Proton's own OpenXR", e)
    check(e["USRLOCALCSGO"] == win(w.mod / "settings") and e["AFXVR_MATCH"] == "1" and e["CS2VR_PASSWORD"] == e["CS2VR_STEAM"] == "", "the hook's environment", e)
    check('"4318"' in (w.mod / "settings/cfg/cs2_video.txt").read_text() and "2016" in (w.mod / "settings/cfg/cs2_video.txt").read_text(), "the video file begins as the player's own")
    t.type("r"); time.sleep(3); t.type("say hello there"); time.sleep(3)
    check(w.got("orders.txt").replace("\r", "").splitlines() == ["mirv_vr_xr start", "say hello there"], "orders reach the game", w.got("orders.txt"))
w.end_game(); check(t.close() == 0, "ends with the game", t.text); check("console.log" in t.text, "says where the log is", t.text)
check(not (w.mod / "settings/linux/wanted").exists() and not (w.mod / "settings/linux/running").exists(), "nothing left behind")
w.close()

case("the practice range and the bots that stand still, by the menu")
for picked, asks, command, told, inside in (("7", False, ["de_dust2", "--mode", "range"], "1", ("bot_quota 0", "bot_kick all", "sv_infinite_ammo 2")),
                                            ("8", True, ["de_mirage", "--mode", "stillbots"], "2", ("bot_quota 10", "bot_stop 1", "bot_dont_shoot 1"))):
    w = World(); t = Window(w)
    check(t.until("A number (Enter for 1): "), "the first question", t.text); t.type("1")
    check(t.until("Which game mode?"), "modes", t.text); t.type(picked)
    if asks: check(t.until("Which map?"), "maps", t.text); t.type("2")
    check(t.until("The headset has a picture. Put it on."), "it starts", t.text + w.got("proton-got"))
    check("Bots?" not in t.text and (asks or "Which map?" not in t.text), "asks what it need not", t.text)
    check(w.got("proton-got").splitlines()[2:5] == ["play"] + command[:1] + command[1:2] and command[2] in w.got("proton-got"), "what Proton was given", w.got("proton-got"))
    if real:
        check(w.wait_for("environment.txt"), "CS2 started", t.text)
        e = dict(l.split("=", 1) for l in w.got("environment.txt").replace("\r", "").splitlines() if "=" in l)
        check(e["AFXVR_RANGE"] == told, "the hook is told", e)
        c = w.got("command.txt"); check(all(x in c for x in ("-insecure", "+game_type 3", "+game_mode 0")), "CS2's command line", c)
        rules = (w.game / "game/csgo/cfg/cs2vr/match.cfg").read_text(); check(all(x + "\n" in rules for x in inside), "the rules of the match", rules)
    w.end_game(); t.close(); w.close()

case("the same from Steam, with nobody asking: no mod")
for windows in (True, False):
    w = World(windows=windows)
    subprocess.run([str(w.bin / "steam"), "steam://rungameid/730"], env=w.env)
    if windows:
        check(w.wait_for("proton-got"), "it starts"); time.sleep(0.5)
        check(w.got("proton-got").splitlines() == ["waitforexitandrun", str(w.game / "game/bin/win64/cs2.exe"), "-steam"], "exactly what Steam would have started", w.got("proton-got"))
        check("SDL_VIDEODRIVER=wayland" in w.got("proton-env") and "CS2VR_STEAM=unset" in w.got("proton-env"), "and nothing else changed", w.got("proton-env"))
    else:
        check(w.wait_for("plain"), "the Linux CS2 starts"); time.sleep(0.5)
        check(w.got("plain") == subprocess.run(["bash", "-c", "umask"], capture_output=True, text=True).stdout, "with the player's own umask", w.got("plain"))
    w.close()

case("a request whose window is gone is no request")
w = World(); (w.mod / "settings/linux/wanted").write_text("999999\n\nplay\nde_dust2\n")
subprocess.run([str(w.bin / "steam"), "steam://rungameid/730"], env=w.env)
check(w.wait_for("proton-got") and "cs2vr.exe" not in w.got("proton-got"), "no mod", w.got("proton-got"))
w.close()

case("a private server on the same PC is not in the way")
w = World(); shutil.copy("/bin/bash", w.bin / "cs2")
w.pids.append(subprocess.Popen([str(w.bin / "cs2"), "-c", "sleep 300; true", "-dedicated"], env=w.env)); t = Window(w, "play", "de_dust2")
check(t.until("Put it on.", 90), "starts beside it", t.text); w.end_game(); t.close(); w.close()
w = World(); shutil.copy("/bin/bash", w.bin / "cs2"); w.pids.append(subprocess.Popen([str(w.bin / "cs2"), "-c", "sleep 300; true", "-novid"], env=w.env)); t = Window(w, "play", "de_dust2")
check(t.close() == 1 and "CS2 is running. Close it first." in t.text, "but a game is", t.text); w.close()

case("the window")
def ask(address, path, body=None, key="", host=None, origin=None, kind="application/json"):
    at = address.split("/")[2]; c = http.client.HTTPConnection(at, timeout=70)
    h = {"Host": host or at, "X-Key": key}
    if body is not None: h["Content-Type"] = kind
    if origin: h["Origin"] = origin
    c.request("GET" if body is None else "POST", path, None if body is None else json.dumps(body), h)
    a = c.getresponse(); text = a.read().decode(); code = a.status; c.close()
    return code, (json.loads(text) if code == 200 and body is not None else text)
for ready in (True, False):
    w = World(windows=ready, option=ready, running=ready)
    if ready: (w.game / "game/csgo/steam.inf").write_text("ClientVersion=2000999\n")
    w.env.update(CS2VR_TEST_WINDOW="1", CS2VR_TEST_WAIT="1"); t = Window(w)
    check(t.until("window http://127.0.0.1:") and t.until("\n", 1), "opens", t.text); t.read(1)
    address = re.search(r"window (\S+)", t.text).group(1); ticket = address.split("#")[1]
    if ready:
        code, page = ask(address, "/"); check(code == 200 and "Graphics in the headset" in page and "NONCE" not in page, "the page")
        check(ask(address, "/", host="evil.example")[0] == 404 and ask(address, "/../cs2vr-linux.sh")[0] == 404, "nothing else")
        check(ask(address, "/api/state", {})[0] == 403 and ask(address, "/api/open", {"ticket": "0" * 32})[0] == 403, "no key, no answer")
        check(ask(address, "/api/open", {"ticket": ticket}, origin="https://evil.example")[0] == 403 and ask(address, "/api/open", {"ticket": ticket}, kind="text/plain")[0] == 403, "no other site")
    code, a = ask(address, "/api/open", {"ticket": ticket}); check(code == 200, "the ticket", a); key = a["key"]
    check(ask(address, "/api/open", {"ticket": ticket})[0] == 403, "works once")
    code, v = ask(address, "/api/state", {}, key); check(code == 200 and v["state"] == "idle" and v["server"] == "192.168.7.7" and v["settings"]["autoUpdate"] == 0 and v["settings"]["bots"] == 1, "the state", v)
    if ready:
        check(v["steps"] is None and v["problem"] == "" and "updated after" in v["note"] and v["speed"] == "", "nothing to do first, and a newer CS2 is told of", v)
        v = ask(address, "/api/save", {"bots": 0, "resolution": 80, "beltDown": 1, "server": "x"}, key)[1]; ini = (w.mod / "settings/cs2vr.ini").read_text()
        check(v["settings"]["bots"] == 0 and sorted(ini.split()) == ["autoUpdate=0", "bots=0", "resolution=80", "server=192.168.7.7"], "settings", ini)
        v = ask(address, "/api/start", {"what": "play", "mode": "casual", "map": "a;b"}, key)[1]; check(v["state"] == "idle" and v["problem"], "a bad map", v)
        ask(address, "/api/start", {"what": "join", "server": "10.0.0.5", "password": "pass.w_1"}, key)
        for _ in range(900):
            v = ask(address, "/api/state", {}, key)[1]
            if v["state"] != "starting": break
            time.sleep(0.1)
        check(real or not (w.out / "over").exists(), "while the game runs, and not when it is over")
        check(v["state"] == "running" and "picture" in v["last"], "runs", v); check("CS2VR_PASSWORD=pass.w_1" in w.got("proton-env") and "pass.w_1" not in w.got("proton-got") + json.dumps(v), "the password arrives, unseen", w.got("proton-env"))
        check(ask(address, "/api/save", {"bots": 1}, key)[1]["settings"]["bots"] == 0, "nothing changes under a running game")
        ask(address, "/api/again", {}, key); check(real or (w.mod / "settings/linux/orders.txt").read_text() == "mirv_vr_xr start\n", "the picture again")
        if real: (w.mod / "settings/shots").write_text("")          # as the hook does while shots start at the barrel
        w.end_game("c0000005")
        for _ in range(300):
            v = ask(address, "/api/state", {}, key)[1]
            if v["state"] == "idle": break
            time.sleep(0.1)
        check(v["state"] == "idle" and ("CS2 crashed (0xc0000005)" in v["problem"] if real else not v["problem"]), "ends with the game, and says when that crashed", v)
        if real: check("so that is off now" in v["problem"] and v["settings"]["gunShots"] == 0 and "gunShots=0" in (w.mod / "settings/cs2vr.ini").read_text() and (w.mod / "settings/shots-off").exists() and not (w.mod / "settings/shots").exists(), "and shots from the barrel are off after it", v)
        svg = b"<svg>dust</svg>"; one = lambda name, at, size: name + b"\0" + struct.pack("<IHHIIH", 0, 0, 0, at, size, 0xffff)
        tree = b"vsvg_c\0panorama/images/map_icons\0" + one(b"map_icon_de_dust2", 3, len(svg) + 4) + one(b"map_icon_de_far", 999, 9) + b"\0\0\0"
        (w.game / "game/csgo/pak01_000.vpk").write_bytes(b"abc\1\2" + svg + b"\0\0"); (w.game / "game/csgo/pak01_dir.vpk").write_bytes(struct.pack("<7I", 0x55aa1234, 2, len(tree), 0, 0, 0, 0) + tree)
        found = ask(address, "/api/badges", {}, key)[1]; check(found == {"de_dust2": svg.decode()}, "the badges of the maps", found)
        (w.game / "game/csgo/pak01_dir.vpk").write_bytes(struct.pack("<7I", 0x55aa1234, 2, len(tree), 0, 0, 0, 0) + tree[:50]); check(ask(address, "/api/badges", {}, key)[1] == {}, "none out of half a file")
        for f in ("pak01_000.vpk", "pak01_dir.vpk"): (w.game / "game/csgo" / f).unlink()
        text = ask(address, "/api/report", {}, key)[1]["text"]
        check("This CS2 is build 2000999" in text and "resolution=80" in text and "The last start:" in text and "192.168" not in text and "10.0.0.5" not in text and "pass.w_1" not in text, "a report without addresses", text)
        check(ask(address, "/api/report", {})[0] == 403, "and only for the page")
        if real: check(v["speed"] == "88 of 90 frames a second." and "AFXVR: submitting frames" in text and "somebody" not in text, "how fast it was, and what the mod said", (v["speed"], text))
        ask(address, "/api/bye", {}, key); check(t.close(30) == 0, "and closes with its page", t.text)
    else:
        check(v["steps"] and v["steps"]["tool"] == "Proton 11.0" and v["steps"]["line"] == f'bash "{w.script}" %command%', "the two steps", v)
        os.kill(t.pid, signal.SIGINT); t.close()
    w.close()

case("joining a server, with a password")
w = World(); t = Window(w, "join", "192.168.1.20:27015")
check(t.until("Password (Enter for none): "), "asks", t.text); t.type("se_cr.et-1")
if real: check(t.until("CS2 is starting with the hook in it", 90), "goes on", t.text)
else: check(t.until("Put it on."), "goes on", t.text)
check(w.got("proton-got").splitlines()[2:4] == ["join", "192.168.1.20:27015"] and "se_cr.et-1" not in w.got("proton-got"), "the password is on no command line of Linux's", w.got("proton-got"))
check("CS2VR_PASSWORD=se_cr.et-1" in w.got("proton-env") and "se_cr.et-1" not in t.text, "but it arrives, unseen", t.text)
if real: check(w.wait_for("command.txt") and "+password se_cr.et-1 +connect 192.168.1.20:27015" in w.got("command.txt"), "CS2 is told", w.got("command.txt"))
for f in (w.mod / "settings").rglob("*"):
    if f.is_file(): check(b"se_cr.et-1" not in f.read_bytes(), f"not kept in {f.name}")
if real: (w.mod / "settings/shots").write_text("")
w.end_game(); t.close()
if real: check(not (w.mod / "settings/shots").exists() and not (w.mod / "settings/shots-off").exists() and "gunShots=1" in (w.mod / "settings/cs2vr.ini").read_text(), "an ordinary end leaves shots from the barrel on")
w.close()

case("a first time: the two steps, then SteamVR")
w = World(windows=False, option=False, running=False); w.launch = f'bash "{w.script}" %command%'; w.tool("steam", w.pretend_steam()); t = Window(w, "menu")
check(t.until("Press Enter when both are done"), "the steps", t.text)
check(f'bash "{w.script}" %command%' in t.text and "1.7 GB" in t.text and "Proton 11.0" in t.text, "the line to paste", t.text)
w.windows(True); t.type("")
check(t.until("Press Enter when SteamVR shows them"), "SteamVR is started", t.text); t.type("")
check(t.until("Put it on."), "and then CS2", t.text); check((w.mod / "settings/linux/launch-option").read_text() == f"{w.script}\n", "the launch options are remembered")
w.end_game(); t.close(); w.close()

case("things that are wrong")
w = World(windows=False); t = Window(w, "play", "de_dust2"); check(t.until("Press Enter when both"), "steps again", t.text); t.type(""); check(t.close() == 1 and "The Windows CS2 is not there yet" in t.text, "no Windows CS2", t.text); w.close()
w = World(option=False); (w.mod / "settings/linux").mkdir(parents=True); (w.mod / "settings/linux/launch-option").write_text(f"{w.script}\n")
w.tool("proton", "#!/bin/bash\nexec " + shlex.quote(str(w.bin / "cs2.exe")) + " -c 'sleep 20; true'\n"); shutil.copy("/bin/bash", w.bin / "cs2.exe")
t = Window(w, "play", "de_dust2"); check(t.close() == 1 and "CS2 started without the mod" in t.text, "no launch option", t.text); check(not (w.mod / "settings/linux/wanted").exists(), "the request is taken back")
w.close()
w = World(); w.tool("proton", "#!/bin/bash\necho no such luck >&2\nexit 1\n"); t = Window(w, "play", "de_dust2")
check(t.close() == 0 and "did not get as far as the mod" in t.text and "no such luck" in t.text, "a Proton that gives up at once", t.text); w.close()
w = World(steamvr=False, running=False); t = Window(w, "menu"); check(t.close() == 1 and "SteamVR is not installed" in t.text, "no SteamVR", t.text); w.close()
w = World()
for words, said in ((("join", "x;rm"), "server address"), (("play", "../a b"), "map name"), (("play",), "map name"), (("watch", "/nothing.dem"), "no demo"), (("update",), "update on"), (("update", "maybe"), "update on")):
    t = Window(w, *words); check(t.close() == 1 and said in t.text, f"{words}", t.text)
t = Window(w, "join", "a.b"); t.until("none): "); t.type("-insecure +x"); check(t.close() == 1 and "The password can only" in t.text, "a bad password", t.text)
t = Window(w); t.until("for 1): "); t.type("7"); check(t.close() == 1 and "none of the three" in t.text, "a bad choice", t.text)
t = Window(w, "check"); check(t.close() == 0 and "seen" in t.text and not w.got("steam-asked"), "check starts nothing", t.text)
t = Window(w, "help"); check(t.close() == 0 and "cs2vr-linux.sh play de_dust2" in t.text and "#" not in t.text, "help", t.text)
for v in ("off", "on"):
    t = Window(w, "update", v); check(t.close() == 0, v, t.text)
    ini = (w.mod / "settings/cs2vr.ini").read_text(); check(ini == f"server=192.168.7.7\nautoUpdate={int(v == 'on')}\n", "the setting", ini)
t = Window(w); t.until("for 1): "); t.type("2"); check(t.until("(Enter for 192.168.7.7)"), "the last server", t.text); os.kill(t.pid, signal.SIGINT); t.close()
w.close()
w = World(mod="a$b"); t = Window(w, "check"); check(t.close() == 1 and "Move the mod" in t.text, "a folder Steam cannot use", t.text); w.close()

case("Ctrl+C while Steam gets ready takes the request back")
w = World(); w.tool("steam", "#!/bin/sh\nexit 0\n"); t = Window(w, "play", "de_dust2")
check(t.until("Asking Steam"), "asked", t.text); time.sleep(1); f = w.mod / "settings/linux/wanted"
check(f.exists() and stat.S_IMODE(f.stat().st_mode) == 0o600, "only the player can read it")
os.write(t.fd, b"\x03"); check(t.close() == 130 and not f.exists(), "taken back", t.text); w.close()

case("the player's own launch options and OpenXR stay")
w = World(); w.launch = f'game-performance env MANGOHUD=1 bash "{w.script}" %command% -novid'; w.tool("steam", w.pretend_steam()); w.tool("game-performance", '#!/bin/sh\necho yes >> "$CS2VR_TEST_OUT/game-performance"\nexec "$@"\n')
(w.home / ".config/openxr/1").mkdir(parents=True); (w.home / ".config/openxr/1/active_runtime.json").write_text('{"runtime": {"library_path": "/x/SteamVR/bin/linux64/vrclient.so"}}')
t = Window(w, "watch", str(w.game / "game/csgo/steam.inf")); check(t.until("Put it on.", 90) or real, "starts", t.text)
check("XR_RUNTIME_JSON=unset" in w.got("proton-env"), "SteamVR is the usual one already", w.got("proton-env"))
check(w.got("proton-got").splitlines()[3] == win(w.game / "game/csgo/steam.inf"), "the demo's place", w.got("proton-got"))
w.end_game(); t.close(); w.close()

case("the modes and maps are those of cs2vr.exe")
h = (repo / "tools/launcher/LauncherLogic.h").read_text(); s = (repo / "cs2vr-linux.sh").read_text()
usual = " ".join(re.search(r'CS2VR_USUAL_MAPS (.*?)\ninline', h, re.S).group(1).replace("\\\n", " ").replace('"', " ").split())
check(re.search(r'usual_maps="([^"]*)"', s).group(1) == usual, "the usual maps", usual)
table = re.findall(r'\{ "(\w+)",\s+"([^"]+)",\s+\d, \d, \d+,\s+(CS2VR_USUAL_MAPS|"[^"]*"), -?\d \}', h)
check(" ".join(m[0] for m in table) == re.search(r'modes=\(([^)]*)\)', s).group(1), "the modes", table)
check(" ".join(f'"{m[1]}"' for m in table) == re.search(r'titles=\(([^)]*)\)', s).group(1), "their names", table)
for name, _, maps in table:
    said = subprocess.run(["bash", "-c", re.search(r'usual_maps=.*', s).group(0) + "\n" + re.search(r'maps_of\(\) \{.*?\n\}', s, re.S).group(0) + f"\nmaps_of {name}"], capture_output=True, text=True).stdout.strip()
    check(said == (usual if maps == "CS2VR_USUAL_MAPS" else maps.strip('"')), f"the maps of {name}", said)

if real: shutil.rmtree(template.parent, ignore_errors=True)
print(f"\n{checks} checks, {fails} failures")
sys.exit(1 if fails else 0)
