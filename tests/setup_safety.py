#!/usr/bin/env python3
"""tests/setup_safety.py [--launcher PROGRAM]: the setup never deletes anything of the player's (cases after Test Drive 6's).
On throwaway folders with a small stand-in for the game: tools/install.py, or with --launcher the launcher's own setup
(its compiler only fails: the copy and the clearing are what is tested)."""
import argparse, hashlib, os, shutil, subprocess, sys, tempfile, zipfile
from concurrent.futures import ThreadPoolExecutor
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ap = argparse.ArgumentParser(); ap.add_argument('--launcher'); a = ap.parse_args()
os.makedirs(ROOT + '/work', exist_ok=True)
T = tempfile.mkdtemp(prefix='setup.', dir=ROOT + '/work')
CODE = ('Matrix.exe', 'DivxMediaLib.dll', 'DivxDecoder.dll', 'FileParser.dll')
DATA = ('Levels/a.wad', 'sound/b.adx', 'actors/C.dcx')
sha = lambda t: hashlib.sha256(t.encode()).hexdigest()

# a bundle: the real install.py, with a list and a program check for the stand-in
B = T + '/bundle'
for d in ('/builds', '/tools', '/zig', '/python/bin'): os.makedirs(B + d)
shutil.copy(ROOT + '/tools/install.py', B + '/tools/')
open(B + '/builds/etm12.manifest.sha256', 'w').write(''.join('%s  %s\n' % (sha('A' + n), n) for n in CODE + DATA))
open(B + '/builds/etm12.py', 'w').write('MODULES = %r\n' % [(n, n, sha(n)) for n in CODE])
open(B + '/zig/zig', 'w').write('#!/bin/sh\nexit 1\n'); os.chmod(B + '/zig/zig', 0o755)
os.symlink(sys.executable, B + '/python/bin/python3.14')


def put(p, t):
    os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'w').write(t)


def game(d, mark, exe=True, readonly=False):
    for n in CODE: put(d + '/' + n, n if exe else 'another program')
    for n in DATA: put(d + '/' + n, mark + n)
    if readonly:
        for r, ds, fs in os.walk(d, topdown=False):
            for f in fs: os.chmod(os.path.join(r, f), 0o444)
            os.chmod(r, 0o555)
    return d


def snap(d):
    out = {}
    for r, ds, fs in os.walk(d):
        for f in fs: out[os.path.relpath(os.path.join(r, f), d)] = open(os.path.join(r, f), 'rb').read()
    return out


def setup(user, src):
    if a.launcher:
        return subprocess.run([os.path.abspath(a.launcher), '--setup-from', src, '--no-launch'], capture_output=True, text=True, timeout=60,
                              env=dict(os.environ, ETM_USER=user, ETM_BUNDLE=B, SDL_VIDEO_DRIVER='offscreen'))
    return subprocess.run([sys.executable, '-I', '-B', B + '/tools/install.py', src, '--to', user + '/game'], capture_output=True, text=True)


def case(name):
    """mine: what the player has, all of which must still be somewhere under the case's folder; want: game/'s mark"""
    d = T + '/' + name; user = d + '/user'; g = user + '/game'; os.makedirs(user)
    mine, src, want, kept = d + '/mine', None, None, None       # kept: where mine must be afterwards (default: in place)
    if name == 'fresh': src, want = game(mine, 'A'), 'A'
    elif name == 'read-only-twice': src, want = game(mine, 'A', readonly=True), 'A'; setup(user, src)
    elif name.startswith('game-is-a-link'):
        game(mine, 'A'); os.symlink(mine, g); want = 'A'
        src = {'mine': mine, 'link': g}.get(name.rsplit('-', 1)[1])
        if not src: src, want = game(d + '/other', 'B'), 'B'
    elif name == 'link-inside-game': game(mine, 'A'); game(g, 'C'); os.symlink(mine, g + '/movies'); src, want = game(d + '/other', 'B'), 'B'
    elif name == 'link-inside-our-copy':
        game(mine, 'A'); setup(user, game(d + '/first', 'A')); os.symlink(mine, g + '/movies'); src, want = game(d + '/other', 'B'), 'B'
    elif name == 'own-game-folder': mine, kept = game(g, 'A'), g + '.old'; src, want = game(d + '/other', 'B'), 'B'
    elif name in ('added-a-mod', 'changed-a-file'):
        setup(user, game(d + '/first', 'A')); put(g + ('/Levels/mod.wad' if name[0] == 'a' else '/Levels/a.wad'), 'my own work')
        mine, kept = g, g + '.old'; src, want = game(d + '/other', 'B'), 'B'
    elif name == 'copy-inside-our-copy': setup(user, game(d + '/first', 'A')); mine = game(g + '/disc', 'B'); kept = g + '.old/disc'; src, want = mine, 'B'
    elif name == 'zip-inside-our-copy':
        setup(user, game(d + '/first', 'A')); game(d + '/z', 'B')
        with zipfile.ZipFile(g + '/copy.zip', 'w') as z:
            for n in CODE + DATA: z.write(d + '/z/' + n, n)
        mine, kept = g, g + '.old'; src, want = g + '/copy.zip', 'B'
    elif name == 'game-itself': mine = src = game(g, 'A'); want = 'A'
    elif name == 'own-game.new': mine = game(g + '.new', 'A'); put(mine + '/notes.txt', 'mine'); src, want = game(d + '/other', 'B'), 'B'
    elif name == 'choose-game.new': mine = src = game(g + '.new', 'A')
    elif name == 'game.new-is-a-link': game(mine, 'A'); os.symlink(mine, g + '.new'); src, want = game(d + '/other', 'B'), 'B'
    elif name == 'no-game-there': mine = game(g, 'A'); src, want = d + '/empty', 'A'; os.makedirs(src)
    elif name == 'incomplete': mine = game(g, 'A'); src, want = game(d + '/bad', 'B'), 'A'; os.remove(src + '/Levels/a.wad')
    elif name == 'another-release': mine = game(g, 'A'); src, want = game(d + '/bad', 'B', exe=False), 'A'
    elif name.startswith('copy-stops'):
        if name.endswith('link'): game(mine, 'A'); os.symlink(mine, g)
        else: mine = game(g, 'A')
        src, want = game(d + '/bad', 'B'), 'A'; os.chmod(src + '/sound/b.adx', 0)
    elif name in ('build-is-a-link', 'setup-build-is-a-link'): game(mine, 'A'); os.symlink(mine, user + '/' + name[:-10]); src, want = game(d + '/other', 'B'), 'B'
    elif name == 'own-build-folder': mine = user + '/build'; put(mine + '/x.txt', 'mine'); src, want = game(d + '/other', 'B'), 'B'
    before = snap(mine); r = setup(user, src); after = snap(kept or mine); bad = []
    lost = [x for x in before if after.get(x) != before[x]]
    if lost: bad.append("LOST %d of the player's %d files (%s)" % (len(lost), len(before), lost[0]))
    got = open(g + '/Levels/a.wad').read()[:1] if os.path.exists(g + '/Levels/a.wad') else None
    if want and got != want: bad.append('game/ holds %s, wanted %s' % (got, want))
    left = [x for x in os.listdir(user) if '.new' in x and not name.endswith(('own-game.new', 'choose-game.new', 'game.new-is-a-link'))]
    if left: bad.append('left over: %s' % left)
    return name, bad, (r.stdout + r.stderr).strip().splitlines()[-1:]


NAMES = ['fresh', 'read-only-twice', 'game-is-a-link-choose-mine', 'game-is-a-link-choose-link', 'game-is-a-link-choose-another',
         'link-inside-game', 'link-inside-our-copy', 'own-game-folder', 'added-a-mod', 'changed-a-file', 'copy-inside-our-copy',
         'zip-inside-our-copy', 'game-itself', 'own-game.new', 'choose-game.new', 'game.new-is-a-link', 'no-game-there', 'incomplete',
         'another-release', 'copy-stops', 'copy-stops-game-a-link', 'build-is-a-link', 'setup-build-is-a-link', 'own-build-folder']
with ThreadPoolExecutor(4) as ex: res = list(ex.map(case, NAMES))
for n, bad, last in res: print('%-4s %s%s' % ('FAIL' if bad else 'ok', n, ': ' + '; '.join(bad) + ' ' + ' '.join(last)[:160] if bad else ''))
for r, ds, fs in os.walk(T):
    os.chmod(r, 0o755)
    for f in fs:
        if not os.path.islink(os.path.join(r, f)): os.chmod(os.path.join(r, f), 0o644)
shutil.rmtree(T)
f = sum(1 for x in res if x[1]); print('setup safety: ' + ('%d of %d FAIL' % (f, len(res)) if f else 'PASS (%d cases)' % len(res))); sys.exit(1 if f else 0)
