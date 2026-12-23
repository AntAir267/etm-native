#!/usr/bin/env python3
"""tools/plist_merge.py OUT.txt IN.txt...: pipeline lists (the toolkit's tools/vk9/vk_plist.py text form) as
one, each pipeline once. The back buffer's keys (its format, A8R8G8B8, is no texture target's) are written
for one sample, their sample positions the usual ones: runtime/vk_d3d9.c key_samples puts this run's
antialiasing in, so the lists of runs at any setting come to the same lines."""
import struct, sys
from collections import Counter

out, ins = sys.argv[1], sys.argv[2:]
head, keysize, seen, lines, kinds = [], None, set(), [], Counter()
for p in ins:
    for l in open(p):
        l = l.strip()
        if not l or l.startswith('#'):
            if l and l not in head:
                head.append(l)
            continue
        if l.startswith('keysize '):
            n = int(l.split()[1])
            if keysize not in (None, n):
                sys.exit('%s: keys of %d bytes, not %d' % (p, n, keysize))
            keysize = n
            continue
        k, _, el = l.partition(' ')
        k = bytearray.fromhex(k)
        fmt, = struct.unpack_from('<I', k, 36)      # PipeKey: samples at 26, center at 35, rtfmt at 36
        kinds[(fmt, k[26])] += 1
        if fmt == 21:
            k[26], k[35] = 1, 0
        l = k.hex() + ' ' + el
        if l not in seen:
            seen.add(l)
            lines.append(l)
with open(out, 'w') as f:
    f.write('\n'.join(head + ['keysize %d' % keysize] + lines) + '\n')
print('%s: %d pipelines (target format, samples: %s)' % (out, len(lines), dict(kinds)))
