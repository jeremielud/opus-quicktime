# rootown.py < in.cpio > out.cpio: gives every entry of an odc cpio archive to root:admin, so that building
# needs no administrator rights. Installers before Mac OS X 10.5 apply these owners to existing folders too.
import sys
d = sys.stdin.read(); o = []; p = 0
while 1:
    h = d[p:p + 76]
    if h[:6] != '070707': sys.exit('not an odc cpio archive')
    n, size = int(h[59:65], 8), int(h[65:76], 8); name = d[p + 76:p + 75 + n]; end = p + 76 + n + size
    mode = h[18:24]
    if name in ('.', './Library'): mode = '041775'
    o.append(h[:18] + mode + '%06o%06o' % (0, 80) + h[36:] + d[p + 76:end]); p = end
    if name == 'TRAILER!!!': break
sys.stdout.write(''.join(o) + '\0' * (-sum(map(len, o)) % 512))
