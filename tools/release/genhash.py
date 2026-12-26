"""One hash over the C a translation wrote (its declarations and its code), in GEN.

    genhash.py GEN              prints it (tools/release/build.sh: FUNCS_SHA256)
    genhash.py GEN EXPECTED     exit 0 when the file EXPECTED holds the same hash

The runtime in a download is compiled against these declarations, and the download was tested with this very
code: the player's translation must give the same (launcher/launcher.c).
"""
import glob
import hashlib
import os
import sys


def gen_hash(gen):
    names = sorted(os.path.basename(p) for p in glob.glob(os.path.join(gen, 'code_*.c')))
    if not names:
        sys.exit('no translated code in %s' % gen)
    h = hashlib.sha256()
    for n in ['funcs.h', 'funcs_weak.h', 'image.h', 'table.c', 'stubs.c'] + names:
        with open(os.path.join(gen, n), 'rb') as f:
            h.update(('%s %s\n' % (n, hashlib.sha256(f.read()).hexdigest())).encode())
    return h.hexdigest()


if __name__ == '__main__':
    have = gen_hash(sys.argv[1])
    print(have)
    if len(sys.argv) > 2:
        with open(sys.argv[2]) as f:
            sys.exit(0 if f.read().strip() == have else 1)
