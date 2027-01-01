#!/usr/bin/env python3
"""publish.sh against a pretend `gh`, in a small repository of its own: what it publishes, and
every reason not to. Reaches no GitHub."""
import hashlib, io, json, os, shutil, subprocess, sys, tempfile, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
GH = r'''#!/usr/bin/env python3
import hashlib, json, os, subprocess, sys
S = os.environ['PRETEND']; s = json.load(open(S)); a = sys.argv[1:]; s['calls'].append(a)
def done(code=0): json.dump(s, open(S, 'w')); sys.exit(code)
def say(x):
    if '--jq' in a: sys.stdout.write(subprocess.run(['jq', '-r', a[a.index('--jq') + 1]], input=json.dumps(x), text=True, capture_output=True, check=True).stdout)
if a[:2] == ['release', 'create']:
    if s.get('refuse') == 'files': s['releases'].append({'id': 7, 'tag_name': a[2], 'draft': True, 'assets': []}); done(1)
    files = [f for f in a[3:] if f.endswith('.zip')]
    assets = [{'name': os.path.basename(f), 'digest': 'sha256:' + hashlib.sha256(open(f, 'rb').read()).hexdigest()} for f in files]
    if s.get('rename'): assets[0]['name'] = assets[0]['name'].replace('1.0.0', '1_0_0')
    if s.get('spoil'): assets[1]['digest'] = 'sha256:' + '0' * 64
    s['releases'].append({'id': 7, 'tag_name': a[2], 'draft': '--draft' in a, 'assets': assets, 'title': a[a.index('--title') + 1], 'notes': open(a[a.index('--notes-file') + 1]).read(), 'target': a[a.index('--target') + 1]}); done()
assert a[0] == 'api', a
method = a[a.index('-X') + 1] if '-X' in a else 'GET'
path = next(x for x in a[1:] if x.startswith('repos/')).split('?')[0][len('repos/me/it/'):]
if s.get('down') and path.startswith(s['down']): done(1)
if path.startswith('git/matching-refs/tags/'): say([{'ref': 'refs/tags/' + t} for t in s['tags'] if t.startswith(path.split('/')[-1])])
elif path == 'releases': say(s['releases'])
elif path.startswith('releases/'):
    r = next(r for r in s['releases'] if str(r['id']) == path.split('/')[1])
    if method == 'DELETE': s['releases'].remove(r)
    elif method == 'PATCH':
        if s.get('refuse') == 'show': done(1)
        assert 'draft=false' in a; r['draft'] = False; r['prerelease'] = 'prerelease=true' in a; r['latest'] = 'make_latest=true' in a; assert r['latest'] or 'make_latest=false' in a; s['tags'].append(r['tag_name'])
    else: say(r)
elif path.endswith('/zip'): sys.stdout.buffer.write(open(s['zip'], 'rb').read())
elif path.endswith('/artifacts'): say({'artifacts': s['artifacts']})
else: raise SystemExit('? ' + path)
done()
'''
base = tempfile.mkdtemp(); fails = checks = 0

# A pretend zip: each server file has a number of its own, and the kit's has it inside too.
def zipped(text, inside='1.0.0'):
    b = io.BytesIO()
    with zipfile.ZipFile(b, 'w') as z:
        z.writestr('a.txt', text)
        if text == 'cs2-private-server': z.writestr('cs2-private-server/files.txt', 'cs2-private-server %s\r\n0  README.txt\r\n' % inside)
    return b.getvalue()

def git(*a, repo): return subprocess.run(['git', '-c', 'user.name=t', '-c', 'user.email=t@t', *a], cwd=repo, check=True, capture_output=True, text=True).stdout.strip()

def case(name, want, say='', mode='publish', files=None, after=None, server='1.0.0', inside=None, joke=False, **state):
    global fails, checks
    repo = os.path.join(base, 'repo'); shutil.rmtree(repo, ignore_errors=True); os.makedirs(repo + '/release'); os.makedirs(repo + '/src'); os.makedirs(repo + '/bin')
    open(repo + '/bin/gh', 'w').write(GH); os.chmod(repo + '/bin/gh', 0o755)
    git('init', '-q', repo=repo); open(repo + '/src/a.cpp', 'w').write('1'); open(repo + '/VERSION', 'w').write('1.0.0\n'); git('add', 'src', 'VERSION', repo=repo); git('commit', '-qm', '1', repo=repo); source = git('rev-parse', 'HEAD', repo=repo)
    data = {'cs2vr-1.0.0.zip': zipped('cs2vr')}
    data.update({'%s-%s.zip' % (n, server): zipped(n, inside or server) for n in ('cs2-private-server', 'vr-addon-for-rented-servers')})
    sha = {n: hashlib.sha256(d).hexdigest() for n, d in data.items()}
    lines = ['version 1.0.0', 'build 5', 'source ' + source] + ['%s  %s' % (sha[n], n) for n in data]
    for n, d in data.items():
        if not n.startswith('cs2vr'): open(repo + '/release/' + n, 'wb').write(d)
    open(repo + '/mod.zip', 'wb').write(data['cs2vr-1.0.0.zip'])
    if files: lines = files(lines, repo) or lines
    open(repo + '/release/files.txt', 'w').write('\n'.join(lines) + '\n'); open(repo + '/release/description.md', 'w').write('Hello **there**\n'); shutil.copy(HERE + '/publish.sh', repo + '/release/')
    if after: after(repo)
    git('add', '.', repo=repo); git('commit', '-qm', '2', repo=repo); head = git('rev-parse', 'HEAD', repo=repo)
    s = dict({'calls': [], 'tags': [], 'releases': [], 'artifacts': [{'id': 9, 'name': 'cs2vr-1.0.0', 'expired': False}, {'id': 8, 'name': 'symbols', 'expired': False}], 'zip': repo + '/mod.zip'}, **state)
    before = json.loads(json.dumps(s['releases'])); json.dump(s, open(base + '/s', 'w'))
    p = subprocess.run(['bash', 'release/publish.sh', mode], cwd=repo, capture_output=True, text=True, env=dict(os.environ, PATH=repo + '/bin:' + os.environ['PATH'], PRETEND=base + '/s', GITHUB_REPOSITORY='me/it', GITHUB_SHA=head, GITHUB_STEP_SUMMARY=base + '/summary'))
    s = json.load(open(base + '/s')); out = p.stdout + p.stderr
    shown = [r for r in s['releases'] if not r['draft'] and r not in before]; changed = any('-X' in c or c[0] == 'release' for c in s['calls'])
    if want == 'published':
        r = shown[0] if shown else {}
        ok = p.returncode == 0 and len(s['releases']) == 1 and r.get('tag_name') == 'v1.0.0' and r['title'] == 'CS2 VR 1.0.0' + (' (a joke)' if joke else '') and r['prerelease'] == joke and r['latest'] != joke and r['notes'] == 'Hello **there**\n' and r['target'] == (source if joke else head) and {x['name']: x['digest'][7:] for x in r['assets']} == sha
    elif want == 'checked': ok = p.returncode == 0 and not changed and 'nothing was published' in out
    else: ok = p.returncode != 0 and 'Nothing was published' in out and s['releases'] == before and not shown and (want == 'undone' or not changed)
    checks += 1
    if not ok or say not in out: fails += 1; print('FAIL', name, p.returncode, s['releases']); print(out)
    else: print('ok  ', name)

def line(i, old, new):
    def f(lines, repo): lines[i] = lines[i].replace(old, new); return lines
    return f
case('everything is right', 'published')
case('only a check', 'checked', mode='check')
case('neither word', 'stopped', 'say "check"', mode='')
case('the tag is there', 'stopped', 'a tag v1.0.0 already', tags=['v1.0.0'])
case('a tag that only begins the same', 'published', tags=['v1.0.0-old', 'v1.0.01'])
case('a draft is there', 'stopped', 'Delete it', releases=[{'id': 1, 'tag_name': 'v1.0.0', 'draft': True, 'assets': []}])
case('the mod\'s zip is another', 'stopped', 'cs2vr-1.0.0.zip has the SHA-256', files=lambda l, r: open(r + '/mod.zip', 'wb').write(zipped('x')) and None)
case('a server\'s zip is another', 'stopped', 'cs2-private-server-1.0.0.zip has the SHA-256', files=lambda l, r: open(r + '/release/cs2-private-server-1.0.0.zip', 'wb').write(zipped('x')) and None)
case('a server\'s zip is missing', 'stopped', 'is missing', files=lambda l, r: os.remove(r + '/release/cs2-private-server-1.0.0.zip'))
case('two files on the list', 'stopped', 'lists 2 files', files=lambda l, r: l[:-1])
case('server files that keep an older number', 'published', server='0.9.0')
case('a check of such files', 'checked', mode='check', server='0.9.0')
case('a mod of another version', 'stopped', 'has no cs2vr-1.0.0.zip', files=line(3, '1.0.0', '0.9.0'))
case('a kit whose name is not what is inside', 'stopped', 'holds "cs2-private-server 0.9.0"', inside='0.9.0')
case('a server file without a number', 'stopped', 'has no vr-addon-for-rented-servers with', files=line(5, '-1.0.0', ''))
case('one server file twice', 'stopped', 'has no vr-addon', files=line(5, 'vr-addon-for-rented-servers', 'cs2-private-server'))
case('no version', 'stopped', 'no version', files=line(0, '1.0.0', 'one'))
case('the build is gone', 'stopped', '30 days', artifacts=[{'id': 9, 'name': 'cs2vr-1.0.0', 'expired': True}])
case('a build without the mod', 'stopped', 'no single', artifacts=[])
case('the code changed since', 'stopped', 'src/a.cpp', after=lambda r: open(r + '/src/a.cpp', 'w').write('2'))
case('the Linux start file changed since', 'stopped', 'cs2vr-linux.sh', after=lambda r: open(r + '/cs2vr-linux.sh', 'w').write('2'))
# One for fun has its code on a branch of its own, so main may be different.
beside = lambda l, r: l[:1] + ['kind joke'] + l[1:]
case('a joke version', 'published', joke=True, files=beside)
case('a joke version whose code is not on main', 'published', joke=True, files=beside, after=lambda r: open(r + '/src/a.cpp', 'w').write('2'))
case('a check of one', 'checked', 'no updater offers', mode='check', joke=True, files=beside)
case('another kind', 'stopped', 'only "joke"', files=lambda l, r: l[:1] + ['kind fun'] + l[1:])
case('the code is of another version', 'stopped', 'is not version', files=lambda l, r: [x.replace('version 1.0.0', 'version 1.0.1').replace('cs2vr-1.0.0', 'cs2vr-1.0.1') for x in l])
case('GitHub does not list tags', 'stopped', 'which tags', down='git/')
case('GitHub does not list releases', 'stopped', 'which releases', down='releases')
case('the download breaks', 'stopped', 'could not be downloaded', down='actions/artifacts/')
case('an upload is refused', 'undone', 'did not take', refuse='files')
case('GitHub renames a file', 'undone', 'not right', rename=True)
case('an upload is damaged', 'undone', 'not right', spoil=True)
case('the last step is refused', 'undone', 'did not show', refuse='show')
shutil.rmtree(base)
print('%d checks, %d failures' % (checks, fails)); sys.exit(1 if fails else 0)
