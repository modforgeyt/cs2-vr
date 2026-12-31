#!/usr/bin/env python3
"""The window of cs2vr-linux.sh. cs2vr-linux.sh runs it; it needs nothing but Python itself.

It shows starter.html in a browser window and does what is pressed there, by running
cs2vr-linux.sh once more with the words that a person would have typed.

- It listens on 127.0.0.1 only, so no other PC reaches it, and answers only to a key that it
  gave to the one window it opened.
- It writes the mod's own settings file and nothing else, asks for no root, and sends nothing to
  the internet.

tools/launcher/Window.inl is the same thing on Windows; tests/window/run.py tries both.
"""
import hmac
import json
import os
import re
import secrets
import shutil
import signal
import struct
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.dirname(os.path.realpath(__file__)))
HOME = os.path.expanduser('~')
SCRIPT = os.path.join(HERE, 'cs2vr-linux.sh')
SETTINGS = os.path.join(HERE, 'settings')
INI = os.path.join(SETTINGS, 'cs2vr.ini')
# What the page may change, and what each is before anything was changed: as in MirvVrSettings.h.
KEYS = {'preset': 1, 'resolution': 100, 'msaa': 4, 'shadows': 1, 'textures': 1, 'particles': 0, 'occlusion': 0, 'shaders': 0, 'gear': 1,
        'showFps': 0, 'bots': 1, 'autoReload': 0, 'mirror': 1, 'seated': 0, 'gunShots': 1, 'autoUpdate': 1}
MADE_FOR = '2000955'                                # the CS2 build, as in MirvVrVersion.h
BADGES = b'panorama/images/map_icons'
MODES = ('casual', 'competitive', 'wingman', 'deathmatch', 'armsrace', 'practice', 'range', 'stillbots')
LEFT = 150                                          # seconds without the page before this ends by itself
NO_BROWSER = 3                                      # what cs2vr-linux.sh takes for: ask in the terminal


def say(text):
    try:
        print(text, flush=True)
    except (OSError, ValueError):
        pass                                        # the terminal is gone


def version():
    try:
        with open(os.path.join(HERE, 'files.txt')) as f:
            return f.readline().split()[1]
    except (OSError, IndexError):
        return '?'


def ini_lines():
    try:
        with open(INI, encoding='utf-8', errors='replace') as f:
            return [line.rstrip('\r\n') for line in f]
    except OSError:
        return []


def map_badges(folder):
    """The badges that CS2 has of its maps, as SVG text by map, read out of the installed game and
    kept nowhere: as in tools/launcher/MapBadges.h, which says how the file is made."""
    found = {}
    stem = os.path.join(folder, 'pak01')
    try:
        with open(stem + '_dir.vpk', 'rb') as f:
            magic, kind, size = struct.unpack('<3I', f.read(12))
            if magic != 0x55aa1234 or kind not in (1, 2) or size > 64 << 20:
                return found
            start = 28 if kind == 2 else 12
            f.seek(start)
            tree = f.read(size)
        wanted = b'\0' + BADGES + b'\0'
        ending = tree.find(b'vsvg_c\0')
        at = tree.find(wanted, max(ending, 0)) + len(wanted)
        if ending < 0 or at < len(wanted):
            return found
        while len(found) < 80:
            end = tree.index(b'\0', at)
            name = tree[at:end].decode('ascii', 'replace')
            if not name:
                break
            _, before, archive, offset, length, last = struct.unpack_from('<IHHIIH', tree, end + 1)
            if last != 0xffff:
                break
            at = end + 19 + before
            if not name.startswith('map_icon_') or length > 400000:
                continue
            path, offset = (stem + '_dir.vpk', start + size + offset) if archive == 0x7fff else ('%s_%03d.vpk' % (stem, archive), offset)
            with open(path, 'rb') as f:
                f.seek(offset)
                body = tree[end + 19:at] + f.read(length)
            words = re.search(rb'<svg[^\0]*</svg>', body, re.S)
            if words:
                found[name[9:]] = words.group().decode('utf-8', 'replace')
    except (OSError, ValueError, struct.error):
        pass
    return found


def settings():
    found = dict(KEYS)
    server = ''
    for line in ini_lines():
        name, _, value = line.partition('=')
        if name in KEYS and re.fullmatch(r'-?\d{1,6}', value):
            found[name] = int(value)
        elif name == 'server':
            server = value
    return found, server


def save(asked):
    """Changes the lines that the page may change, and keeps every other one. The mod itself puts
    a number that makes no sense right."""
    new = {k: int(v) for k, v in asked.items() if k in KEYS and isinstance(v, (int, bool)) and -999999 < v < 999999}
    kept = [line for line in ini_lines() if line and line.partition('=')[0] not in new]
    os.makedirs(SETTINGS, exist_ok=True)
    with open(INI + '.new', 'w', encoding='utf-8') as f:
        f.write(''.join(line + '\n' for line in kept + ['%s=%d' % item for item in new.items()]))
    os.replace(INI + '.new', INI)


def read_text(path, most=8 << 20):
    """The end of a file, if it is a long one."""
    try:
        with open(path, 'rb') as f:
            size = f.seek(0, os.SEEK_END)
            f.seek(max(0, size - most))
            return f.read().decode('utf-8', 'replace')
    except OSError:
        return ''


def clean(line):
    """Nothing in it that says who somebody is or where: as CleanLine in WindowLogic.h."""
    line = re.sub(r'[\x00-\x1f\x7f]', ' ', line)[:400].rstrip()
    line = re.sub(r'([\\/](?:users|home)[\\/])[^\\/"]*', r'\1...', line, flags=re.I)
    line = re.sub(r'(\+connect )\S+', r'\1(address)', line)
    return re.sub(r'(?<![\d.])\d{1,3}(?:\.\d{1,3}){3}(?!\d|\.\d)(?::\d+)?', '(address)', line)


def headset_words(line):
    """What the mod says of the headset, for the player: HeadsetWords in LauncherLogic.h has the same."""
    said = re.search(r'AFXVR: headset: (.*?)[ .]*$', line)
    said = said.group(1) if said else ''
    if said.startswith('none yet'):
        return 'Waiting for a headset', 'Connect it, and the picture comes by itself.'
    if said.startswith('found '):
        return 'Headset found', 'Connected %s. Put it on.' % said[6:]
    if said.startswith('on, '):
        return 'You\'re in VR', 'Connected %s.' % said[4:]
    if said.startswith('gone'):
        return 'The headset is gone', 'Connect it again, and the picture comes back by itself.'
    if said.startswith('held up'):
        return 'Waiting for Quest Link', 'Open it in the headset. Stuck on the Meta logo? Restart the Quest and the PC, or use Steam Link.'
    if said.startswith('closed'):
        return 'The picture is closed', 'The button brings it back, and so does connecting the headset again.'
    return None


def mod_lines(log):
    found = [clean(line[line.index('AFXVR'):]) for line in log.splitlines() if 'AFXVR' in line]
    return found if len(found) <= 400 else found[:150] + ['... %d more ...' % (len(found) - 400)] + found[-250:]


def last_speed(log):
    found = re.findall(r'AFXVR: speed: ([^\n]*)', log)
    return clean(found[-1]).split(' | ')[0] if found else ''


def newer_cs2(installed):
    if not installed or installed == MADE_FOR:
        return ''
    if int(installed) > int(MADE_FOR):
        return "CS2 was updated after this version of the mod was made. If VR does not work now, wait for the mod's next version."
    return 'This CS2 is older than the one the mod was made for. Let Steam update CS2 first.'


def system_name():
    name = dict(re.findall(r'^(PRETTY_NAME)="?([^"\n]*)', read_text('/etc/os-release'), re.M)).get('PRETTY_NAME', 'Linux')
    return '%s, Linux %s.' % (name, os.uname().release)


def words_for(asked):
    """The words for cs2vr-linux.sh, the password, and what is wrong with it if something is."""
    def text(key):
        return asked.get(key) if isinstance(asked.get(key), str) else ''
    what = text('what')
    if what == 'menu':
        return ['menu'], '', ''
    if what == 'join':
        server, password = text('server'), text('password')
        if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9.-]{0,100}(:\d{1,5})?', server):
            return [], '', 'That does not look like a server address. It is like 192.168.1.20 or 192.168.1.20:27015.'
        if not re.fullmatch(r'([A-Za-z0-9_.][A-Za-z0-9_.-]{0,63})?', password):
            return [], '', 'The password can only have letters, digits, dots, dashes and underscores.'
        return ['join', server], password, ''
    if what == 'play':
        if text('mode') not in MODES or not re.fullmatch(r'[A-Za-z0-9_][A-Za-z0-9_/-]{0,95}', text('map')):
            return [], '', 'Pick a mode and a map first.'
        return ['play', text('map'), '--mode', text('mode')] + ([] if asked.get('bots') else ['--no-bots']), '', ''
    return [], '', 'Pick what to start first.'


class Window:
    def __init__(self):
        self.lock = threading.RLock()
        self.port = 0
        self.key = secrets.token_hex(16)
        self.ticket = secrets.token_hex(16)
        self.contact = time.monotonic()
        self.met = self.leaving = False
        self.end = threading.Event()
        self.state, self.problem, self.title, self.last, self.log = 'idle', '', '', '', []
        self.steps = None
        self.child = None
        self.game = self.build = self.note = self.speed = ''

    def view(self):
        found, server = settings()
        with self.lock:
            return {'system': 'linux', 'version': version(), 'server': server, 'settings': found, 'state': self.state,
                    'note': self.note, 'speed': self.speed, 'problem': self.problem, 'title': self.title, 'last': self.last, 'log': list(self.log), 'steps': self.steps}

    def cs2(self):
        """What the installed CS2 is, and what the last game left in its console.log."""
        inf = read_text(os.path.join(self.game, 'game/csgo/steam.inf')) if self.game else ''
        build = dict(re.findall(r'^(ClientVersion)=(\d{1,9})\s*$', inf, re.M)).get('ClientVersion', '')
        log = read_text(os.path.join(self.game, 'game/csgo/console.log')) if self.game else ''
        with self.lock:
            self.build, self.note, self.speed = build, newer_cs2(build), last_speed(log)
        return log

    def report(self):
        log = self.cs2()
        with self.lock:
            said = [clean(line) for line in self.log if 'AFXVR' not in line and not line.lstrip().startswith('server ')]
        chosen = [clean(line) for line in ini_lines() if line and not line.startswith(('server=', 'menuSpot='))]
        return '\n'.join(['CS2 in VR %s, made for CS2 build %s. This CS2 is build %s. %s' % (version(), MADE_FOR, self.build or 'unknown', system_name()),
                          '', 'Settings: ' + ' '.join(chosen), '', 'The last start:', *said, '', 'From the game:', *(mod_lines(log) or ['nothing']), ''])

    def look(self):
        """What is there and what is still to do in Steam, as cs2vr-linux.sh sees it."""
        steps, problem = None, ''
        try:
            done = subprocess.run(['bash', SCRIPT, 'state'], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                  env=dict(os.environ, CS2VR_WINDOW='1'), timeout=60, start_new_session=True)
            text = done.stdout.decode(errors='replace')
        except (OSError, subprocess.TimeoutExpired) as e:
            text = 'STOP  %s' % e
        known = dict(re.findall(r'^(windows|option|tool|line|game) (.*)$', text, re.M))
        stops = re.findall(r'^\s*STOP\s+(.*)$', text, re.M)
        if stops:
            problem = '\n'.join(stops)
        elif known.get('windows') == 'no' or known.get('option') == 'no':
            steps = {'tool': known.get('tool', 'Proton 11.0'), 'line': known.get('line', '')}
        with self.lock:
            self.steps, self.problem, self.game = steps, problem, known.get('game', self.game)
        self.cs2()

    def start(self, words, password):
        environment = dict(os.environ, CS2VR_WINDOW='1')
        environment.pop('CS2VR_PASSWORD', None)
        if password:
            environment['CS2VR_PASSWORD'] = password     # not on the command line, where others can read it
        try:
            self.child = subprocess.Popen(['bash', SCRIPT, *words], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                          stderr=subprocess.STDOUT, env=environment, start_new_session=True)
        except OSError as e:
            with self.lock:
                self.state, self.problem = 'idle', str(e)
            return
        threading.Thread(target=self.follow, args=(self.child,), daemon=True).start()

    def follow(self, child):
        stops = []
        for raw in child.stdout:
            line = re.sub(r'\x1b\[[0-9;?]*[A-Za-z]|[\x00-\x1f\x7f]', '', raw.decode(errors='replace')).rstrip()[:400]
            if not line:
                continue
            with self.lock:
                self.log = (self.log + [line])[-300:]
                stop = re.match(r'\s*STOP\s+(.*)', line)
                if stop:
                    stops.append(stop.group(1))
                headset = headset_words(line)
                if headset:
                    self.title, self.last = headset
                elif 'The headset has a picture' in line:
                    self.state = 'running'
                    if self.title != 'You\'re in VR':
                        self.title, self.last = 'You\'re in VR', 'The headset has a picture.'
                elif 'CS2 is starting with the hook' in line:
                    self.state, self.title, self.last = 'running', 'CS2 is loading', 'The picture in the headset comes in a moment.'
                elif 'Still nothing from the hook' in line:
                    self.title, self.last = 'Nothing in the headset yet', 'The messages below say why.'
                elif self.state == 'starting' and re.match(r'\s*(Asking Steam|SteamVR is not running|Still waiting|Switch on)', line):
                    self.last = line.strip()
        code = child.wait()
        self.cs2()
        with self.lock:
            self.problem = '\n'.join(stops) or ('It did not start. The messages at the bottom say more.' if code else '')
            self.state, self.title, self.last, self.child = 'idle', '', '', None

    def press(self, name, body):
        self.leaving = name == 'bye'
        if name == 'report':
            return {'text': self.report()}
        if name == 'badges':
            return map_badges(os.path.join(self.game, 'game/csgo')) if self.game else {}
        with self.lock:
            free = self.state == 'idle'
        if name == 'look' and free:
            self.look()
        elif name == 'save' and free:
            try:
                save(body)
            except OSError as e:
                with self.lock:
                    self.problem = 'The settings could not be saved: %s' % e
        elif name == 'start' and free:
            words, password, why = words_for(body)
            with self.lock:
                self.problem = why
                if not why:
                    self.state, self.log, self.title, self.last = 'starting', [], '', ''
            if not why:
                self.start(words, password)
        elif name == 'again' and self.state == 'running':
            # Orders for the game go through a file: see follow() in cs2vr-linux.sh.
            orders = os.path.join(SETTINGS, 'linux', 'orders.txt')
            try:
                with open(orders + '.new', 'w') as f:
                    f.write('mirv_vr_xr start\n')
                os.replace(orders + '.new', orders)
                self.last = 'Asked the headset for its picture again.'
            except OSError as e:
                self.last = 'That did not reach the game: %s' % e
        return self.view()


class Page(BaseHTTPRequestHandler):
    window = None
    protocol_version = 'HTTP/1.0'
    timeout = 10

    def log_message(self, *_):
        pass

    def send(self, code, kind='text/plain', body=b'', nonce=''):
        self.send_response(code)
        for name, value in (('Content-Type', kind + '; charset=utf-8'), ('Content-Length', str(len(body))), ('Cache-Control', 'no-store'),
                            ('X-Content-Type-Options', 'nosniff'), ('Referrer-Policy', 'no-referrer'), ('Cross-Origin-Resource-Policy', 'same-origin'),
                            ('Content-Security-Policy', "default-src 'none'; connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'"
                             + ("; script-src 'nonce-%s'; style-src 'nonce-%s'; font-src data:; img-src data:" % (nonce, nonce) if nonce else ''))):
            self.send_header(name, value)
        self.end_headers()
        self.wfile.write(body)

    def ours(self):
        """Only the page at our own address: no other site, and no other name for this PC."""
        own = '127.0.0.1:%d' % self.window.port
        return self.headers.get('Host') == own and self.headers.get('Origin', 'http://' + own) == 'http://' + own

    def do_GET(self):
        if not self.ours() or self.path != '/':
            return self.send(404)
        nonce = secrets.token_hex(16)
        with open(os.path.join(HERE, 'window', 'starter.html'), encoding='utf-8') as f:
            page = f.read()
        try:
            with open(os.path.join(HERE, 'window', 'fonts.css'), encoding='utf-8') as f:
                page = page.replace('/*FONTS*/', f.read())
        except OSError:
            pass                                    # then it is this PC's own letters
        self.send(200, 'text/html', page.replace('NONCE', nonce).encode(), nonce)

    def do_POST(self):
        w = self.window
        size = self.headers.get('Content-Length', '')
        if not self.ours() or self.headers.get('Content-Type') != 'application/json' or not re.fullmatch(r'\d{1,4}', size):
            return self.send(403)
        try:
            body = json.loads(self.rfile.read(int(size)))
        except ValueError:
            return self.send(403)
        if not isinstance(body, dict):
            return self.send(403)
        name = self.path[5:] if self.path.startswith('/api/') else ''
        if name == 'open':                          # the one-time key in the address
            with w.lock:
                good = bool(w.ticket) and hmac.compare_digest(str(body.get('ticket')).encode(), w.ticket.encode())
                if good:
                    w.ticket = ''
            if not good:
                return self.send(403)
            w.met, w.leaving, w.contact = True, False, time.monotonic()
            return self.answer({'key': w.key})
        if not hmac.compare_digest(self.headers.get('X-Key', '').encode(), w.key.encode()):
            return self.send(403)
        w.contact = time.monotonic()
        if name not in ('state', 'look', 'save', 'start', 'again', 'report', 'badges', 'bye'):
            return self.send(404)
        self.answer(w.press(name, body))

    def answer(self, data):
        self.send(200, 'application/json', json.dumps(data).encode())


def browsers():
    """A browser that can show a page as a window of its own comes first, then the usual one."""
    for name in ('google-chrome-stable', 'google-chrome', 'chromium', 'chromium-browser', 'brave', 'brave-browser', 'vivaldi-stable', 'vivaldi',
                 'microsoft-edge-stable', 'microsoft-edge', 'com.google.Chrome', 'org.chromium.Chromium', 'com.brave.Browser'):
        path = shutil.which(name) or next((p for d in ('/var/lib/flatpak/exports/bin', os.path.join(HOME, '.local/share/flatpak/exports/bin'))
                                           for p in [os.path.join(d, name)] if os.access(p, os.X_OK)), None)
        if path:
            yield [path, '--app=%s', '--window-size=1120,900']
    for name in ('xdg-open', 'firefox', 'librewolf', 'zen-browser', 'org.mozilla.firefox'):
        if shutil.which(name):
            yield [shutil.which(name), '%s']


def show(address, seen):
    """Opens the address, and tries the next way if a browser fails or no page comes from it."""
    for command in browsers():
        try:
            child = subprocess.Popen([x.replace('%s', address) for x in command], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                                     stderr=subprocess.DEVNULL, start_new_session=True, cwd=HOME)
        except OSError:
            continue
        end = time.monotonic() + 15
        while time.monotonic() < end:
            if seen():
                return True
            if child.poll() not in (None, 0):
                break
            time.sleep(0.2)
    return seen()


def main():
    w = Page.window = Window()
    try:
        server = ThreadingHTTPServer(('127.0.0.1', 0), Page)
    except OSError as e:
        say('Could not open the window: %s' % e)
        return NO_BROWSER
    server.daemon_threads = True
    w.port = server.server_address[1]
    for number in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
        signal.signal(number, lambda *_: w.end.set())
    threading.Thread(target=server.serve_forever, daemon=True).start()
    w.look()

    address = 'http://127.0.0.1:%d/#%s' % (w.port, w.ticket)
    if os.environ.get('CS2VR_TEST_WINDOW'):         # the tests are the browser
        say('window ' + address)
    else:
        say('  The window opens in your browser. To choose here in the terminal instead:\n\n    bash cs2vr-linux.sh text\n')
        if not show(address, lambda: w.met or w.end.is_set()):
            return NO_BROWSER
    while not w.end.wait(1):
        quiet = time.monotonic() - w.contact
        if w.state == 'idle' and quiet > (8 if w.leaving else LEFT):
            break
    if w.child:
        say('  CS2 goes on. Close it in the game.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
