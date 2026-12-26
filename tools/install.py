#!/usr/bin/env python3
"""Install the game's files for Enter the Matrix: Recompiled from your own copy.

    tools/install.py SOURCE [--to DIR] [--allow-missing]

SOURCE is the folder the game is in, or a .zip of it (as the 2004 repack comes). It is only read, and nothing in
it is run. DIR defaults to ~/.local/share/etm-native/game, the folder the game looks in.

The program must be the one the translator knows: version 1.2, as in the 2004 repack (builds/etm12.py: Matrix.exe
and its three movie libraries, by SHA-256). The rest is checked against the list of that edition's files
(builds/etm12.manifest.sha256): missing files stop the setup (exit 3; --allow-missing goes on without them), and
files that differ, as in another language or a mod, are only counted. The repack's wrappers (its d3d9.dll, dsound.dll,
dinput8.dll, scripts/...) are left out: this port does their work itself.

A line starting with "@" is for the launcher: "@ 0.42 what it is doing". Exit codes: 0 ready, 1 another error,
2 not the known release, 3 files missing.
"""
import argparse
import hashlib
import os
import runpy
import shutil
import sys
import time
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_TO = os.path.expanduser('~/.local/share/etm-native/game')
MARK = '.installed-by-setup'
# the game's own folders: whatever is in them comes along (another language has files of its own)
FOLDERS = {'actors', 'animation', 'driving', 'effects', 'fonts', 'input', 'levels', 'movies', 'saved', 'shaders',
           'sound', 'text'}
# the repack's wrappers and the original's sound drivers and settings program: not used here
UNUSED = {'d3d9.dll', 'd3d9_proxy.dll', 'dinput8.dll', 'dsoal-aldrv.dll', 'dsound.dll', 'eax.dll', 'alsoft.ini',
          'xidi.32.dll', 'xidi.ini', 'errorrun.chk', 'matrixoptions.exe', 'mss32.dll', 'mssa3d.m3d', 'mssds3d.m3d',
          'mssdsp.flt', 'mssdx7.m3d', 'msseax.m3d', 'mssrsx.m3d', 'msssoft.m3d'}


class Stop(Exception):
    def __init__(self, text, code=1):
        super().__init__(text)
        self.code = code


def say(done, text):
    print('@ %.3f %s' % (done, text), flush=True)


def modules():
    """the files the translation is made from: {name in lower case: (name, sha256)}"""
    b = runpy.run_path(os.path.join(ROOT, 'builds', 'etm12.py'))
    return {m[1].lower(): (m[1], m[2]) for m in b['MODULES']}


def manifest():
    out = {}
    with open(os.path.join(ROOT, 'builds', 'etm12.manifest.sha256'), encoding='utf-8') as f:
        for line in f:
            h, p = line.rstrip('\n').split('  ', 1)
            out[p.lower()] = (p, h)
    return out


def wanted(rel):
    top, _, rest = rel.partition('/')
    if rest:
        return top.lower() in FOLDERS
    return rel.lower() not in UNUSED and not rel.lower().endswith('.asi')


class Folder:
    """a copy in a folder: the one given, one just below it, or the one above it (someone chose Levels)"""
    def __init__(self, path):
        top = self.look(path, 3) or self.look(os.path.dirname(path), 0)
        if not top:
            raise Stop('There is no Matrix.exe in %s' % path)
        self.top = top

    @staticmethod
    def look(d, depth):
        try:
            names = sorted(os.listdir(d))
        except OSError:
            return None
        if any(n.lower() == 'matrix.exe' for n in names):
            return d
        for n in names if depth else ():
            p = os.path.join(d, n)
            if os.path.isdir(p) and not os.path.islink(p):
                hit = Folder.look(p, depth - 1)
                if hit:
                    return hit
        return None

    def files(self):
        for dp, dn, fn in os.walk(self.top):
            dn.sort()
            for f in sorted(fn):
                p = os.path.join(dp, f)
                rel = os.path.relpath(p, self.top).replace(os.sep, '/')
                if os.path.isfile(p):
                    yield rel, os.path.getsize(p), p

    def open(self, key):
        return open(key, 'rb')


class Zip:
    def __init__(self, path):
        try:
            self.z = zipfile.ZipFile(path)
        except (zipfile.BadZipFile, OSError) as e:
            raise Stop('%s cannot be opened (%s): was the download complete?' % (os.path.basename(path), e))
        self.names = {}
        for i in self.z.infolist():
            n = i.filename.replace('\\', '/')
            if not i.is_dir() and not n.endswith('/'):
                self.names[n] = i
        exes = sorted((n.count('/'), n) for n in self.names if n.lower().rsplit('/', 1)[-1] == 'matrix.exe')
        if not exes:
            raise Stop('There is no Matrix.exe in %s' % os.path.basename(path))
        self.top = exes[0][1][:-len('matrix.exe')]
        if any(i.flag_bits & 1 for i in self.names.values()):
            raise Stop('%s has a password: unpack it first, then choose the folder' % os.path.basename(path))

    def files(self):
        for n, i in sorted(self.names.items()):
            if n.startswith(self.top):
                yield n[len(self.top):], i.file_size, i

    def open(self, key):
        try:
            return self.z.open(key)
        except NotImplementedError:
            raise Stop('This zip is packed in a way that cannot be read here: unpack it first, then choose the folder')


def source(path):
    if os.path.isdir(path):
        return Folder(path)
    if not os.path.exists(path):
        raise Stop('%s is not there' % path)
    if path.lower().endswith('.exe'):
        return Folder(os.path.dirname(path))
    if path.lower().endswith('.zip') or zipfile.is_zipfile(path):
        return Zip(path)
    raise Stop('%s is not a folder or a .zip: unpack it first, then choose the folder' % os.path.basename(path))


def safe(rel):
    """a path that stays inside the folder (a zip can name anything)"""
    parts = rel.split('/')
    return not rel.startswith('/') and all(p not in ('', '.', '..') and ':' not in p and '\0' not in p for p in parts)


def copy(src, key, dst):
    h = hashlib.sha256()
    with src.open(key) as f, open(dst, 'wb') as o:
        while True:
            b = f.read(1 << 20)
            if not b:
                return h.hexdigest()
            h.update(b)
            o.write(b)


def hash_of(src, key):
    h = hashlib.sha256()
    with src.open(key) as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()


def listing(d):
    """every file and link in a folder with its size and time; a link to a folder is one entry, not gone into"""
    out = set()
    for r, ds, fs in os.walk(d):
        for n in fs + [x for x in ds if os.path.islink(os.path.join(r, x))]:
            p = os.path.join(r, n)
            if n == MARK and r == d:
                continue
            i = os.lstat(p)
            out.add('%d %d %s' % (i.st_size, i.st_mtime_ns, os.path.relpath(p, d)))
    return out


def ours(d, partly=False):
    """this setup made the folder and nothing was added to it or changed since. Only such a folder is ever deleted"""
    m = os.path.join(d, MARK)
    if os.path.islink(d) or not os.path.isfile(m):
        return False
    with open(m, encoding='utf-8', errors='surrogateescape') as f:
        known = f.read().splitlines()
    return known == ['copying'] if partly else listing(d) <= set(known)


def some(names):
    return ', '.join(names[:3]) + (', ...' if len(names) > 3 else '')


def install(path, to, allow_missing):
    src = source(path)
    if isinstance(src, Folder) and os.path.realpath(src.top) in (os.path.realpath(to), os.path.realpath(to + '.new')):
        raise Stop('That is the folder this port keeps its own copy in: choose another')
    known, need = manifest(), modules()
    # one entry a path, by the known spelling (copies made on Windows differ in case)
    files, folders = {}, {}
    for rel, size, key in src.files():
        if not safe(rel) or not wanted(rel):
            continue
        low = rel.lower()
        if low in known:
            rel = known[low][0]
        else:                                  # (a folder is spelled one way, or the game would see two)
            d, _, f = rel.rpartition('/')
            rel = (folders.setdefault(d.lower(), d) + '/' if d else '') + f
        if '/' in rel:
            folders.setdefault(rel.rpartition('/')[0].lower(), rel.rpartition('/')[0])
        files.setdefault(low, (rel, size, key))

    # the program first: the answer comes before gigabytes are copied
    say(0, 'checking the program')
    for low, (name, want) in need.items():
        if low not in files:
            raise Stop('%s is missing from this copy' % name)
        have = hash_of(src, files[low][2])
        if have != want:
            raise Stop('This is another release of the game: its %s is not the one this port was made from. It needs '
                       'version 1.2, as in the 2004 repack. (sha256 %s)' % (name, have), 2)
    missing = sorted(p for low, (p, _) in known.items()
                     if low not in files and wanted(p) and not low.startswith('saved/')
                     and low.rsplit('.', 1)[-1] not in ('txt', 'pdf', 'rtf', 'wps', 'zip', 'ini'))
    if missing and not allow_missing:
        raise Stop('%d of the game\'s files are missing from this copy: %s' % (len(missing), some(missing)), 3)

    total = sum(f[1] for f in files.values())
    parent = os.path.dirname(to)
    os.makedirs(parent, exist_ok=True)
    new, n = to + '.new', 1
    while os.path.lexists(new) and not ours(new, True):         # (someone else's: another name)
        n += 1
        new = '%s.new%d' % (to, n)
    if os.path.lexists(new):                   # (what a stopped run of this left)
        shutil.rmtree(new)
    free = shutil.disk_usage(parent).free
    if free < total + (1 << 30):
        raise Stop('Not enough free space: the game takes %.1f GB here and building it 1 GB more, and there are %.1f GB '
                   'free' % (total / 1e9, free / 1e9))
    os.makedirs(new)
    with open(os.path.join(new, MARK), 'w') as f:
        f.write('copying\n')
    done, differ, shown = 0, [], 0
    made = set()
    try:
        for low in sorted(files):
            rel, size, key = files[low]
            dst = os.path.join(new, *rel.split('/'))
            d = os.path.dirname(dst)
            if d not in made:
                os.makedirs(d, exist_ok=True)
                made.add(d)
            h = copy(src, key, dst)
            if low in known and h != known[low][1] and not low.endswith('.ini'):
                differ.append(rel)
            done += size
            if time.monotonic() - shown > 0.2:
                shown = time.monotonic()
                say(done / max(total, 1), 'copied %.1f of %.1f GB' % (done / 1e9, total / 1e9))
    except (OSError, EOFError, zipfile.BadZipFile, RuntimeError) as e:
        shutil.rmtree(new, ignore_errors=True)
        raise Stop('A file could not be copied (%s): %s' % (rel, e))
    with open(os.path.join(new, MARK), 'w', encoding='utf-8', errors='surrogateescape') as f:
        f.write('\n'.join(sorted(listing(new))) + '\n')

    # in place at once; an earlier copy goes only when it is this setup's own, untouched, else it is kept beside
    if os.path.lexists(to):
        mine = ours(to)
        old = to + '.old'
        n = 1
        while os.path.lexists(old):
            n += 1
            old = '%s.old%d' % (to, n)
        os.rename(to, old)
        os.rename(new, to)
        if mine:
            shutil.rmtree(old, ignore_errors=True)
        else:
            print('the earlier game folder is kept as %s' % old)
    else:
        os.rename(new, to)
    say(1, 'copied')
    if missing:
        print('note: %d files are missing: %s' % (len(missing), some(missing)))
    if differ:
        print('note: %d files differ from the 2004 repack\'s (a mod or another language?): %s' % (len(differ), some(differ)))
    print('%d files ready in %s' % (len(files), to))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('source')
    ap.add_argument('--to', default=DEFAULT_TO)
    ap.add_argument('--allow-missing', action='store_true')
    a = ap.parse_args()
    try:
        install(os.path.abspath(os.path.expanduser(a.source)), os.path.abspath(os.path.expanduser(a.to)), a.allow_missing)
    except Stop as e:
        print(e)
        sys.exit(e.code)


if __name__ == '__main__':
    main()
