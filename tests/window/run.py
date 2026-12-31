#!/usr/bin/env python3
"""The window of cs2vr.exe, with this script for a browser: what it answers and what it refuses.

    run.py --exe <cs2vr.exe built with CS2VR_UPDATE_TEST> [--wine /usr/lib/wine/wine64] [--edge] [--picture <folder>]

--edge opens the page in this PC's real browser as well, and waits for it to arrive. --picture keeps what Edge
draws of it. The window of cs2vr-linux.sh is tried by tests/linux/run.py."""
import argparse, http.client, json, os, re, shutil, subprocess, sys, tempfile, threading, time
from pathlib import Path

repo = Path(__file__).resolve().parents[2]
ap = argparse.ArgumentParser(); ap.add_argument("--exe", required=True); ap.add_argument("--wine"); ap.add_argument("--edge", action="store_true"); ap.add_argument("--picture")
args = ap.parse_args()
checks = fails = 0
def check(ok, what, more=""):
    global checks, fails
    checks += 1
    if not ok: fails += 1; print(f"  FAIL  {what}\n        {str(more)[-1500:]}", flush=True)

def ask(address, path, body=None, key="", host=None, origin=None, kind="application/json"):
    at = address.split("/")[2]; c = http.client.HTTPConnection(at, timeout=30)
    h = {"Host": host or at, "X-Key": key}
    if body is not None: h["Content-Type"] = kind
    if origin: h["Origin"] = origin
    c.request("GET" if body is None else "POST", path, None if body is None else json.dumps(body), h)
    a = c.getresponse(); text = a.read().decode(); code, heads = a.status, dict(a.getheaders()); c.close()
    return code, (json.loads(text) if code == 200 and body is not None else text), heads

folder = Path(tempfile.mkdtemp(prefix="cs2vr window ü "))
shutil.copy(args.exe, folder / "cs2vr.exe"); shutil.copytree(repo / "window", folder / "window"); (folder / "settings").mkdir()
(folder / "settings/cs2vr.ini").write_text("server=192.168.7.7:27015\nautoUpdate=0\nbeltDown=70\n")
command = ([args.wine] if args.wine else []) + [str(folder / "cs2vr.exe")]

def begin(tested=True):
    env = dict(os.environ)
    if tested: env["CS2VR_TEST_WINDOW"] = "1"
    p = subprocess.Popen(command, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    said = []
    def read():
        for line in p.stdout: said.append(line.decode("utf-8", "replace").rstrip())
    threading.Thread(target=read, daemon=True).start()
    for _ in range(600):
        found = [l for l in said if l.startswith("window http")]
        if found: return p, found[0].split()[1], said
        if p.poll() is not None: break
        time.sleep(0.1)
    print("\n".join(said)); sys.exit("no window")

print("- the page, and who gets it")
p, address, said = begin()
ticket = address.split("#")[1]
code, page, heads = ask(address, "/")
check(code == 200 and "Graphics in the headset" in page and "NONCE" not in page and "/*FONTS*/" not in page and "font/woff2;base64," in page and re.search(r'<script nonce="[0-9a-f]{32}">', page), "the page", page[:300])
check("script-src 'nonce-" in heads.get("Content-Security-Policy", "") and "font-src data:" in heads.get("Content-Security-Policy", "") and heads.get("Cache-Control") == "no-store", "its rules", heads)
check(ask(address, "/", host="evil.example")[0] == 404 and ask(address, "/settings/cs2vr.ini")[0] == 404 and ask(address, "/..%2fcs2vr.exe")[0] == 404, "nothing else")
check(ask(address, "/api/state", {})[0] == 403 and ask(address, "/api/state", {}, "0" * 32)[0] == 403, "no key, no answer")
check(ask(address, "/api/open", {"ticket": "0" * 32})[0] == 403 and ask(address, "/api/open", {"ticket": ticket}, origin="https://evil.example")[0] == 403, "no other site")
check(ask(address, "/api/open", {"ticket": ticket}, kind="text/plain")[0] == 403, "no plain form of another site")
code, a, _ = ask(address, "/api/open", {"ticket": ticket}); check(code == 200 and re.fullmatch(r"[0-9a-f]{32}", a["key"]), "the ticket", a); key = a["key"]
check(ask(address, "/api/open", {"ticket": ticket})[0] == 403, "works once")
check(ask(address, "/api/nothing", {}, key)[0] == 404, "no such press")

check(isinstance(ask(address, "/api/badges", {}, key)[1], dict), "the badges of the maps, or none")

print("- settings")
v = ask(address, "/api/state", {}, key)[1]
check(v["state"] == "idle" and v["system"] == "windows" and v["server"] == "192.168.7.7:27015" and v["settings"]["autoUpdate"] == 0 and v["settings"]["bots"] == 1, "the state", v)
v = ask(address, "/api/save", {"bots": 0, "resolution": 70, "preset": 3, "beltDown": 40, "server": "1.1.1.1"}, key)[1]
ini = (folder / "settings/cs2vr.ini").read_text()
check(v["settings"]["bots"] == 0 and v["settings"]["resolution"] == 70 and v["server"] == "192.168.7.7:27015" and "beltDown=70" in ini and "bots=0" in ini, "saved", ini)

print("- pressing start")
v = ask(address, "/api/start", {"what": "play", "mode": "casual", "map": "a;quit"}, key)[1]; check(v["state"] == "idle" and v["problem"], "a bad map", v)
v = ask(address, "/api/start", {"what": "join", "server": "10.0.0.5", "password": "a b"}, key)[1]; check(v["state"] == "idle" and "password" in v["problem"], "a bad password", v)
ask(address, "/api/start", {"what": "join", "server": "10.0.0.5", "password": "sec.ret_1"}, key)
for _ in range(400):
    v = ask(address, "/api/state", {}, key)[1]
    if v["state"] == "idle": break
    time.sleep(0.1)
check(v["state"] == "idle" and "Counter-Strike 2 was not found" in v["problem"] or "The Windows CS2 is not there" in v["problem"] or "hook" in v["problem"], "says why it did not start", v)
check(any("cs2vr" in l for l in v["log"]) and "sec.ret_1" not in json.dumps(v), "what it said, without the password", v["log"])
r = ask(address, "/api/report", {}, key)[1]["text"]
check(r.startswith("CS2 in VR ") and "resolution=70" in r and "The last start:" in r and "STOP" in r and "192.168" not in r and "10.0.0.5" not in r and "sec.ret_1" not in r, "a report without addresses", r)
check(ask(address, "/api/report", {})[0] == 403, "and only for the page")
ask(address, "/api/bye", {}, key)
try: code = p.wait(30)
except subprocess.TimeoutExpired: code = "goes on"; p.kill()
check(code == 0, "closes with its page", code)

if args.edge:
    print("- in this PC's own browser")
    p, address, said = begin(); p.kill()                         # its address is one the browser cannot know
    env = dict(os.environ, CS2VR_TEST_BROWSER="1")
    p = subprocess.Popen(command, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    try: out = p.communicate(timeout=90)[0].decode("utf-8", "replace")
    except subprocess.TimeoutExpired: p.kill(); out = p.communicate()[0].decode("utf-8", "replace")
    print(out)
    check("the page is there" in out, "the page arrives", out)

def the_edge():
    return next(Path(os.environ[v]) / "Microsoft/Edge/Application/msedge.exe" for v in ("ProgramFiles(x86)", "ProgramFiles") if (Path(os.environ[v]) / "Microsoft/Edge/Application/msedge.exe").exists())

if args.edge:
    # The page alone, with a made-up answer for a program: every word inside what it is in, in the
    # letters that Windows has. What sticks out is written into the page, and Edge prints that.
    print("- every word has room")
    keys = "preset resolution msaa shadows textures particles occlusion shaders gear showFps bots autoReload mirror seated gunShots autoUpdate".split()
    base = {"system": "windows", "version": "9.99.99", "server": "", "settings": dict.fromkeys(keys, 1), "note": "", "speed": "", "problem": "", "title": "", "last": "", "log": [], "steps": None, "state": "idle"}
    long = "CS2 was updated after this version of the mod was made. If VR does not work now, wait for the mod's next version."
    cases = {"ready": base, "all of it": dict(base, note=long, problem=long, log=["x" * 390, "y y " * 90], speed="71 of 90 frames a second (lowest 48). The graphics card is the limit: lower the resolution."),
             "running": dict(base, state="running", title="CS2 is loading", last="The picture in the headset comes in a moment."),
             "closed": dict(base, state="running", title="The picture is closed", last="The button brings it back, and so does connecting the headset again."),
             "held up": dict(base, state="running", title="Waiting for Quest Link", last="Open it in the headset. Stuck on the Meta logo? Restart the Quest and the PC, or use Steam Link."),
             "linux": dict(base, system="linux", steps={"tool": "proton-cachyos, or Proton 11.0", "line": 'bash "/home/somebody/Games/a rather long folder/cs2vr/cs2vr-linux.sh" %command%'})}
    measure = """addEventListener('load',()=>setTimeout(()=>{const out=[];for(const tab of document.querySelectorAll('#nav button')){tab.click();const walk=document.createTreeWalker(document.body,NodeFilter.SHOW_TEXT);
      for(let t;t=walk.nextNode();){const e=t.parentElement;if(!t.data.trim()||!e.offsetParent||e.closest('script,style,option'))continue;const r=document.createRange();r.selectNodeContents(t);
        for(const b of r.getClientRects())for(let p=e;p&&p!==document.documentElement;p=p.parentElement){if(p.scrollHeight>p.clientHeight+1&&getComputedStyle(p).overflowY==='auto')break;const q=p.getBoundingClientRect();
          if(b.right>q.right+1||b.left<q.left-1){out.push(t.data.trim().slice(0,40)+' in '+p.tagName+'.'+p.className);break}}}
      if(document.documentElement.scrollWidth>innerWidth+1)out.push(tab.textContent+' is wider than the window')}
      const n=document.createElement('p');n.id='measured';n.textContent='MEASURED '+document.querySelectorAll('button').length+' ['+[...new Set(out)].join(' | ')+']';document.body.append(n)},1500))"""
    html = (repo / "window/starter.html").read_text(encoding="utf-8").replace("/*FONTS*/", (repo / "window/fonts.css").read_text(encoding="utf-8"))
    badge = {"de_dust2": '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 9 9"><path d="M0 0h9v9z"/></svg>'}
    for name, answer in cases.items():
        stub = "history.replaceState=()=>{};window.fetch=async u=>({status:200,ok:true,json:async()=>u.endsWith('open')?{key:'k'}:u.endsWith('badges')?" + json.dumps(badge) + ":" + json.dumps(answer) + "});" + measure
        at = folder / "measure.html"; at.write_text(html.replace("<script nonce", "<script>" + stub + "</script><script nonce", 1), encoding="utf-8")
        for width in (1120, 820, 560):
            done = subprocess.run([str(the_edge()), "--headless=new", "--disable-gpu", f"--user-data-dir={folder / f'edge-m-{width}-{len(name)}'}", f"--window-size={width},900", "--virtual-time-budget=6000", "--dump-dom", at.as_uri() + "#t"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=90)
            found = re.search(r">MEASURED (\d+) \[(.*?)\]<", done.stdout.decode("utf-8", "replace"), re.S)
            check(found and int(found.group(1)) > 15 and not found.group(2), f"{name}, {width} wide", found.group(0) if found else done.stdout[-400:])

if args.picture:
    print("- a picture")
    Path(args.picture).mkdir(parents=True, exist_ok=True)
    edge = the_edge()
    for name, size in (("starter-window.png", "1120,900"), ("starter-window-long.png", "1120,2200"), ("starter-window-narrow.png", "560,1600")):
        out = Path(args.picture).resolve() / name
        # A profile of its own: Edge gives the page to one that is still closing, and takes no
        # picture. Once more if it was slow all the same.
        for again in range(2):
            p, address, said = begin()
            subprocess.run([str(edge), "--headless=new", "--disable-gpu", "--hide-scrollbars", f"--user-data-dir={folder / f'edge-{size}-{again}'}", f"--screenshot={out}", f"--window-size={size}", "--timeout=8000", address], timeout=90)
            p.kill(); p.wait()
            if out.exists() and out.stat().st_size > 20000: break
        check(out.exists() and out.stat().st_size > 20000, name)

for _ in range(10):
    shutil.rmtree(folder, ignore_errors=True)
    if not folder.exists(): break
    time.sleep(1)
print(f"\n{checks} checks, {fails} failures")
sys.exit(1 if fails else 0)
