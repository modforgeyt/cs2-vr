#!/usr/bin/env python3
"""The updater against a pretend GitHub. See README.md beside this."""
import argparse, hashlib, http.server, io, json, os, shutil, ssl, subprocess, sys, tempfile, threading, time, zipfile

ap = argparse.ArgumentParser()
ap.add_argument('--old', required=True)
ap.add_argument('--new', default='')
ap.add_argument('--zip', default='', help='only this: put the finished zip in, over a test build with a lower version')
ap.add_argument('--run', default='', help='what to start it with, e.g. wine64')
ap.add_argument('--small', default='', help='a folder on a disk that is nearly full')
ap.add_argument('--only', default='')
args = ap.parse_args()
WINDOWS = os.name == 'nt'
REPO = 'modforgeyt/cs2-vr'
sys.stdout.reconfigure(encoding='utf-8', errors='replace')
OLD, NEW = open(args.old, 'rb').read(), open(args.new or args.old, 'rb').read()
sha = lambda b: hashlib.sha256(b).hexdigest()

PLAYER = {'settings/cs2vr.ini': b'belt=0\nserver=192.168.1.20\n', 'settings/cfg/cs2_video.txt': b'mine', 'my notes.txt': b'do not touch', 'hook/x64/mine.txt': b'mine too'}
V100 = {'cs2vr.exe': OLD, 'hook/x64/AfxHookSource2.dll': b'hook one' * 5000, 'hook/x64/gone.dll': b'gone in 1.0.1', 'cfg/vr.cfg': b'one', 'README.md': b'read me'}
PICTURE = os.urandom(220000)     # so that the zip is as large as the updater wants it
V101 = {'docs/images/picture.png': PICTURE, 'cs2vr.exe': NEW, 'hook/x64/AfxHookSource2.dll': b'hook two' * 6000, 'hook/resources/new/thing.acs': b'new in 1.0.1', 'cfg/vr.cfg': b'two', 'README.md': b'read me'}

def listed(version, files):
    f = dict(files)
    f['files.txt'] = ('cs2vr %s\n' % version + ''.join('%s  %s\n' % (sha(files[n]), n) for n in sorted(files))).encode()
    return f

def zipped(files, folder=''):
    b = io.BytesIO()
    with zipfile.ZipFile(b, 'w', zipfile.ZIP_DEFLATED) as z:
        for n in files: z.writestr(folder + n, files[n])
    return b.getvalue()

OLD_TREE, NEW_TREE = listed('1.0.0', V100), listed('1.0.1', V101)
GOOD = zipped(NEW_TREE)
assert len(GOOD) > 200 * 1024, 'the updater looks for more than 200 KB'

class GitHub:
    """Says what a test tells it to, and remembers what it was asked."""
    def __init__(self, tls=False):
        self.reset()
        outer = self
        class Handler(http.server.BaseHTTPRequestHandler):
            protocol_version = 'HTTP/1.1'
            def log_message(self, *a): pass
            def do_GET(self):
                host = self.headers.get('X-Host', self.headers.get('Host', ''))
                outer.asked.append((host, self.path, dict(self.headers)))
                try: outer.answer(self, host)
                except (BrokenPipeError, ConnectionError): pass
        self.server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
        self.server.daemon_threads = True
        self.server.handle_error = lambda *a: None         # a program that hangs up is what some of these are about
        if tls:
            c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); c.load_cert_chain(tls); self.server.socket = c.wrap_socket(self.server.socket, server_side=True)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.at = '127.0.0.1:%d' % self.server.server_address[1]
    def reset(self):
        self.asked = []; self.releases = []; self.files = {}; self.status = 200; self.raw = None; self.stall = 0; self.cut = {}; self.to = None; self.slow = 0
    def release(self, tag, files, digest=True, **more):
        assets = []
        for name, data in files.items():
            url = 'https://github.com/%s/releases/download/%s/%s' % (REPO, tag, name)
            self.files['/%s/releases/download/%s/%s' % (REPO, tag, name)] = data
            assets.append({'name': name, 'state': 'uploaded', 'size': len(data), 'browser_download_url': url, 'digest': digest if isinstance(digest, str) else 'sha256:' + sha(data) if digest else None})
        self.releases.insert(0, dict({'tag_name': tag, 'name': 'CS2 in VR ' + tag, 'draft': False, 'prerelease': False, 'html_url': 'https://github.com/%s/releases/tag/%s' % (REPO, tag), 'body': 'What is "new" {1.9.9} \U0001f600', 'assets': assets}, **more))
    def answer(self, h, host):
        def send(status, body, kind='application/json', location=None, claim=None):
            h.send_response(status); h.send_header('Content-Type', kind); h.send_header('Content-Length', str(claim or len(body)))
            if location: h.send_header('Location', location)
            h.end_headers(); h.wfile.write(body)
            if claim: h.close_connection = True
        if host == 'api.github.com':
            time.sleep(self.stall)
            if self.raw is not None: return send(self.status, self.raw)
            if self.status != 200: return send(self.status, b'{"message":"Not Found"}')
            assert h.path == '/repos/%s/releases?per_page=10' % REPO, h.path
            return send(200, json.dumps(self.releases).encode())
        if host == 'github.com' and h.path in self.files: return send(302, b'', location=self.to or 'https://release-assets.githubusercontent.com' + h.path + '?sig=abc%2Fdef')
        path = h.path.split('?')[0]
        if host == 'release-assets.githubusercontent.com' and path in self.files:
            data = self.files[path]
            time.sleep(self.slow)
            if path in self.cut: return send(200, data[:self.cut[path]], claim=len(data))
            return send(200, data, 'application/octet-stream')
        send(404, b'nothing')

base = tempfile.mkdtemp(prefix='cs2vr update ')
github = GitHub()
fails = checks = 0

def put(root, files):
    for n, data in files.items():
        p = os.path.join(root, *n.split('/')); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'wb').write(data)

def tree(root):
    out = {}
    for d, _, names in os.walk(root):
        for n in names:
            p = os.path.join(d, n); out[os.path.relpath(p, root).replace(os.sep, '/')] = open(p, 'rb').read()
    return {n: b for n, b in out.items() if not n.startswith('update/')}

def install(where=None):
    root = os.path.join(where or base, 'VR m\u00f6d (1)')
    for i in range(50):
        shutil.rmtree(root, ignore_errors=True)
        if not os.path.exists(root): break
        time.sleep(0.1)
    put(root, OLD_TREE); put(root, PLAYER)
    return root

def start(root, *words, env=None, exe='cs2vr.exe', wait=True, at=None):
    e = dict(os.environ) if WINDOWS else {k: os.environ[k] for k in ('HOME', 'PATH', 'DISPLAY', 'WINEPREFIX') if k in os.environ}
    if not WINDOWS: e.update(WINEDEBUG='-all', LANG='C.UTF-8', LC_ALL='C.UTF-8')
    e.update(env or {}, CS2VR_TEST_GITHUB=at or github.at)
    p = subprocess.Popen((args.run.split() if args.run else []) + [os.path.join(root, *exe.split('/'))] + list(words or ('menu',)), env=e, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, cwd=base)
    if not wait: return p
    out = p.communicate(timeout=120)[0].decode('utf-8', 'replace').replace('\r', '')
    return p.returncode, out

def check(ok, what, out=''):
    global fails, checks
    checks += 1
    if not ok:
        fails += 1
        print('  FAIL', what); print('\n'.join('      | ' + l for l in out.split('\n')[:25]))

def which(root):
    t = tree(root)
    def ini(b): return b'server=192.168.1.20' in b and b'belt=0' in b
    if not ini(t.get('settings/cs2vr.ini', b'')): return 'the settings are gone'
    t['settings/cs2vr.ini'] = PLAYER['settings/cs2vr.ini']
    t = {n: b for n, b in t.items() if n in PLAYER or not n.startswith('settings/')}
    if t == dict(OLD_TREE, **PLAYER): return 'old'
    if t == dict(NEW_TREE, **PLAYER): return 'new'
    want = dict(OLD_TREE, **PLAYER)
    return 'neither: ' + ', '.join(sorted(set(t) ^ set(want)) + [n for n in t if n in want and t[n] != want[n] and t[n] != NEW_TREE.get(n)])

def case(name):
    if args.only and args.only not in name: return False
    print('- ' + name, flush=True); github.reset(); return True

def stays(name, setup, say, **k):
    if not case(name): return
    root = install(); setup()
    code, out = start(root, **k)
    check(which(root) == 'old', 'files: ' + which(root), out)
    check(say in out, 'does not say "%s"' % say, out)
    check('cs2vr 1.0.0' in out and 'cs2vr 1.0.1' not in out and ('OpenXR' in out), 'the old version does not simply go on', out)
    check(not os.path.exists(os.path.join(root, 'update', 'new')) or 'was not put in' in out, 'leftovers', out)
    return root

def updates(name, setup, **k):
    if not case(name): return
    root = install(); setup()
    code, out = start(root, **k)
    check(which(root) == 'new', 'files: ' + which(root), out)
    check('Updated from 1.0.0 to 1.0.1' in out and 'cs2vr 1.0.1' in out and out.count('OpenXR ') == 1, 'the new version did not take over', out)
    github.releases = [r for r in github.releases if any(a['name'].startswith('cs2vr-') or a['name'].startswith('document') for a in r['assets'])]
    code, out = start(root)
    check('newest version' in out and which(root) == 'new' and not os.path.exists(os.path.join(root, 'update', 'old')), 'the second start', out)
    return root

if args.zip:
    data = open(args.zip, 'rb').read()
    with zipfile.ZipFile(args.zip) as z: inside = {n.filename: z.read(n) for n in z.infolist() if not n.filename.endswith('/')}
    version = inside['files.txt'].split(b'\n')[0].split()[1].decode()
    root = os.path.join(base, 'the mod'); put(root, {'cs2vr.exe': OLD}); put(root, PLAYER)
    github.release('v' + version, dict({'cs2-private-server-%s.zip' % version: GOOD}, **{'cs2vr-%s.zip' % version.replace('.', '_'): data}))
    code, out = start(root, 'update'); print(out)
    check(code == 0 and 'to %s. Your settings' % version in out and tree(root) == dict(inside, **PLAYER), 'the finished zip does not go in', out)
    code, out = start(root, '--version'); check(out.strip() == 'cs2vr ' + version, 'and does not run', out)
    print('::notice::%s  %d bytes, %d files, SHA-256 %s' % (os.path.basename(args.zip), len(data), len(inside), sha(data)))
    shutil.rmtree(base, ignore_errors=True); sys.exit(1 if fails else 0)

SERVER = {'cs2-private-server-1.0.1.zip': GOOD, 'vr-addon-for-rented-servers-1.0.1.zip': GOOD, 'cs2_private_server_1_0_1.bin': GOOD, 'vr_addon_for_rented_servers_1_0_1.bin': GOOD}

# --- it works ---
if updates('a new version', lambda: github.release('v1.0.1', dict(SERVER, **{'cs2vr-1.0.1.zip': GOOD}))) is not None:
    hosts = [h for h, _, _ in github.asked]
    check(set(hosts) <= {'api.github.com', 'github.com', 'release-assets.githubusercontent.com'}, 'asked elsewhere: %s' % hosts)
    for h, p, head in github.asked:
        sent = {k: v for k, v in head.items() if k.lower() not in ('host', 'x-host', 'connection', 'accept')}
        check(sent == {'User-Agent': 'cs2vr-updater'}, 'says more than it should: %s' % head)
        check('1.0.0' not in p, 'says which version it is: ' + p)
updates('a name that a phone has changed', lambda: github.release('v1.0.1', dict(SERVER, **{'cs2vr-1_0_1.bin': GOOD})))
updates('a name that says nothing', lambda: github.release('1.0.1', dict(SERVER, **{'document_4711.bin': GOOD})))
updates('zipped again as a folder', lambda: github.release('1.0.1', {'cs2vr-1.0.1.zip': zipped(NEW_TREE, 'cs2vr-1.0.1/')}))
updates('newer releases with only the server\'s files, a draft, one that is not finished', lambda: (github.release('v1.0.1', {'cs2vr-1.0.1.zip': GOOD}), github.release('v1.0.2', SERVER), github.release('v3.0.0', {'cs2vr-3.0.0.zip': GOOD}, draft=True), github.release('v4.0.0', {'cs2vr-4.0.0.zip': GOOD}, prerelease=True)))

updates('the server\'s 1.0.2, which comes with the mod\'s 1.0.1', lambda: github.release('v1.0.2', dict(SERVER, **{'cs2vr-1_0_1.zip': GOOD})))

# --- it leaves things as they are ---
stays('the server\'s 1.0.1, which comes with this version of the mod', lambda: github.release('v1.0.1', dict(SERVER, **{'cs2vr-1.0.0.zip': zipped(OLD_TREE)})), 'This is the newest version')
stays('no internet', lambda: None, 'Could not look for a new version', at='127.0.0.1:9')
stays('a private repository', lambda: setattr(github, 'status', 404), 'may be private')
stays('no releases yet', lambda: None, 'This is the newest version')
stays('too many questions', lambda: setattr(github, 'status', 403), 'wants a break')
stays('GitHub is broken', lambda: setattr(github, 'status', 502), 'made no sense')
stays('a hotel\'s sign-in page', lambda: setattr(github, 'raw', b'<html>Please sign in</html>'), 'made no sense')
stays('an answer that never comes', lambda: setattr(github, 'stall', 20), 'took too long')
stays('the same version', lambda: github.release('v1.0.0', {'cs2vr-1.0.0.zip': GOOD}), 'This is the newest version')
stays('an older version', lambda: github.release('v0.9.2', {'cs2vr-0.9.2.zip': GOOD}), 'This is the newest version')
stays('an older version under a new name', lambda: github.release('v1.0.1', {'cs2vr-1.0.1.zip': zipped(OLD_TREE)}), 'the file in it is version 1.0.0')
stays('a wrong hash', lambda: github.release('v1.0.1', {'cs2vr-1.0.1.zip': GOOD}, digest='sha256:' + '0' * 64), 'SHA-256 is wrong')
stays('no hash', lambda: github.release('v1.0.1', {'cs2vr-1.0.1.zip': GOOD}, digest=False), 'gives no SHA-256')
def cut(): github.release('v1.0.1', {'cs2vr-1.0.1.zip': GOOD}); github.cut['/%s/releases/download/v1.0.1/cs2vr-1.0.1.zip' % REPO] = 150000
stays('a download that is cut off', cut, 'was not put in')
def away(to): github.release('v1.0.1', {'cs2vr-1.0.1.zip': GOOD}); github.to = to
stays('sent on to somewhere that is not GitHub', lambda: away('https://evil.example/cs2vr.zip'), 'not GitHub')
stays('sent on to a page without https', lambda: away('http://github.com/x'), 'not GitHub')
stays('sent on in circles', lambda: away('https://github.com/%s/releases/download/v1.0.1/cs2vr-1.0.1.zip' % REPO), 'on and on')
stays('only the server\'s files', lambda: github.release('v1.0.1', SERVER), 'without a file for the mod')
broken = dict(NEW_TREE, **{'hook/x64/AfxHookSource2.dll': b'something else' * 5000})
root = stays('a file that is not the one on the list', lambda: github.release('v1.0.1', {'cs2vr-1.0.1.zip': zipped(broken)}), 'damaged')
if root:
    n = sum('releases/download' in p for _, p, _ in github.asked)
    code, out = start(root)
    check(sum('releases/download' in p for _, p, _ in github.asked) == n and 'looked at before' in out, 'downloaded again at the next start', out)
stays('something else altogether', lambda: github.release('v1.0.1', {'cs2vr-1.0.1.zip': zipped({'a.txt': os.urandom(300000)})}), 'it is not the mod')
stays('a name that leads out of the folder', lambda: github.release('v1.0.1', {'cs2vr-1.0.1.zip': zipped(dict(NEW_TREE, **{'../../evil.exe': NEW}))}), 'not allowed')
stays('a new program that does not start', lambda: github.release('v1.0.1', {'cs2vr-1.0.1.zip': zipped(listed('1.0.1', dict(V101, **{'cs2vr.exe': os.urandom(300000)})))}), 'does not start here')

if case('the switches'):
    root = install(); github.release('v1.0.1', {'cs2vr-1.0.1.zip': GOOD})
    code, out = start(root, 'menu', '--no-update'); check(which(root) == 'old' and not github.asked, '--no-update', out)
    code, out = start(root, 'check'); check(which(root) == 'old' and not github.asked, 'check', out)
    code, out = start(root, '--version'); check(out.strip() == 'cs2vr 1.0.0' and code == 0 and not github.asked, '--version', out)
    code, out = start(root, 'update', 'off'); check(code == 0 and 'stays as it is' in out, 'off', out)
    code, out = start(root); check(which(root) == 'old' and not github.asked, 'asked although it is off', out)
    code, out = start(root, 'update', 'on'); check(code == 0 and not github.asked, 'on', out)
    code, out = start(root, 'update'); check(code == 0 and which(root) == 'new' and 'Updated from' in out and 'OpenXR' not in out, 'update, now', out)
    code, out = start(root, 'update'); check(code == 0 and 'newest version' in out, 'and once more', out)

# --- stopped, or failing, at every single step ---
def steps(name, env_of, expect):
    if not case(name): return
    for n in range(1, 200):
        root = install(); github.reset(); github.release('v1.0.1', {'cs2vr-1.0.1.zip': GOOD})
        code, out = start(root, env=env_of(n))
        first = which(root)
        done = expect(n, code, out, first, root)
        # The next start, with no GitHub to help it. If the program itself is gone, the one kept from before.
        exe = 'cs2vr.exe' if os.path.exists(os.path.join(root, 'cs2vr.exe')) else 'update/old/cs2vr.exe'
        code, out2 = start(root, 'menu', '--no-update', exe=exe)
        if exe != 'cs2vr.exe': print('    step %d: without cs2vr.exe for an instant' % n); check('back as it was' in out2, 'not rescued', out2); code, out2 = start(root, 'menu', '--no-update')
        check(which(root) in ('old', 'new'), 'step %d, afterwards: %s' % (n, which(root)), out + out2)
        check(('cs2vr 1.0.1' if which(root) == 'new' else 'cs2vr 1.0.0') in out2 and 'OpenXR' in out2, 'step %d, and it does not run' % n, out2)
        code, out3 = start(root)
        check(which(root) == 'new', 'step %d, and it cannot be updated after that: %s' % (n, which(root)), out3)
        if done: print('    %d steps' % (n - 1)); return
    check(False, 'no end to it')

def stopped(n, code, out, first, root): return 'cs2vr 1.0.1' in out
steps('the PC goes off, at each step', lambda n: {'CS2VR_TEST_STOP': str(n)}, stopped)
def failed(n, code, out, first, root):
    if 'cs2vr 1.0.1' in out: return True
    check(first == 'old' and 'OpenXR' in out, 'step %d fails: %s' % (n, first), out)
    return False
steps('one thing fails, at each step', lambda n: {'CS2VR_TEST_FAIL': str(n)}, failed)
steps('everything fails from a step on, putting back as well', lambda n: {'CS2VR_TEST_FAIL': str(n), 'CS2VR_TEST_FAIL_ON': '1'}, stopped)

if case('two at once'):
    root = install(); github.release('v1.0.1', {'cs2vr-1.0.1.zip': GOOD}); github.slow = 4
    a = start(root, wait=False); time.sleep(2.5)
    code, out = start(root); check(code == 1 and 'in another window' in out, 'both go on', out)
    out = a.communicate(timeout=60)[0].decode('utf-8', 'replace'); check(which(root) == 'new' and 'cs2vr 1.0.1' in out, 'the first one', out)

if args.small and case('a disk with no room'):
    root = install(args.small); github.release('v1.0.1', {'cs2vr-1.0.1.zip': GOOD})
    code, out = start(root); check(which(root) == 'old' and 'the disk is full' in out and 'OpenXR' in out, 'a full disk: ' + which(root), out)

if WINDOWS:
    import ctypes
    if case('a file that another program holds'):
        root = install(); github.release('v1.0.1', {'cs2vr-1.0.1.zip': GOOD})
        k = ctypes.WinDLL('kernel32'); k.CreateFileW.restype = ctypes.c_void_p
        h = k.CreateFileW(os.path.join(root, 'hook', 'x64', 'AfxHookSource2.dll'), 0x80000000, 1, None, 3, 0, None)
        code, out = start(root); check(which(root) == 'old' and 'was not put in' in out and 'OpenXR' in out, 'held: ' + which(root), out)
        k.CloseHandle(ctypes.c_void_p(h)); code, out = start(root); check(which(root) == 'new', 'let go of', out)
    if case('CS2 is running'):
        root = install(); github.release('v1.0.1', {'cs2vr-1.0.1.zip': GOOD})
        game = os.path.join(base, 'cs2.exe'); shutil.copy(os.path.join(os.environ['SystemRoot'], 'System32', 'PING.EXE'), game)
        p = subprocess.Popen([game, '-n', '60', '127.0.0.1'], stdout=subprocess.DEVNULL)
        time.sleep(1); check(p.poll() is None, 'the stand-in for CS2 does not run'); code, out = start(root); check(which(root) == 'old' and not github.asked and 'STOP' in out, 'updates under a running game', out)
        code, out = start(root, 'update'); check(which(root) == 'old' and 'Close it first' in out, 'update', out)
        p.kill(); p.wait(); code, out = start(root); check(which(root) == 'new', 'and after it', out)
    if case('a folder that may not be written to'):
        root = install(); github.release('v1.0.1', {'cs2vr-1.0.1.zip': GOOD})
        subprocess.run(['icacls', root, '/deny', '*S-1-1-0:(OI)(CI)(WD,AD,WEA,WA,DE,DC)'], stdout=subprocess.DEVNULL, check=True)
        code, out = start(root); check('cannot be written to' in out and 'cs2vr 1.0.1' not in out, 'no word of it', out)
        subprocess.run(['icacls', root, '/remove:d', '*S-1-1-0'], stdout=subprocess.DEVNULL, check=True); check(which(root) == 'old', which(root), out)

openssl = shutil.which('openssl') or r'C:\Program Files\Git\usr\bin\openssl.exe'
if os.path.exists(openssl) and case('somebody who only says that they are GitHub'):
    pem = os.path.join(base, 'k.pem'); key = os.path.join(base, 'key.pem')
    subprocess.run([openssl, 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '2', '-subj', '/CN=api.github.com', '-keyout', key, '-out', pem], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=dict(os.environ, MSYS_NO_PATHCONV='1'))
    open(pem, 'ab').write(open(key, 'rb').read())
    fake = GitHub(tls=pem); fake.release('v1.0.1', {'cs2vr-1.0.1.zip': GOOD})
    root = install(); code, out = start(root, env={'CS2VR_TEST_TLS': '1'}, at=fake.at)
    check(which(root) == 'old' and not fake.asked and 'Could not look' in out, 'believed', out); print('    ' + next((l for l in out.split('\n') if 'Could not' in l), ''))

shutil.rmtree(base, ignore_errors=True)
print('\n%d checks, %d failures' % (checks, fails))
sys.exit(1 if fails else 0)
