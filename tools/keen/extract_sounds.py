#!/usr/bin/env python3
"""Extract SOUNDS.CK2 / SOUNDS.CK3 from the LZEXE-packed KEEN2.EXE / KEEN3.EXE.

The Steam "Commander Keen" collection ships no separate sounds file for
episodes 2 and 3; the data sits inside the executable.

Usage: python extract_sounds.py KEEN2.EXE SOUNDS.CK2
"""
import struct
import sys


def unlzexe(path):
    d = open(path, 'rb').read()
    h = struct.unpack('<14H', d[:28])
    if d[0x1c:0x20] != b'LZ91':
        raise SystemExit('not an LZEXE 0.91 executable')
    cs, hdr = h[11], h[4]
    inf = struct.unpack('<8H', d[(cs + hdr) << 4:((cs + hdr) << 4) + 16])
    pos = [(cs - inf[4] + hdr) << 4]
    st = {'buf': 0, 'cnt': 16}

    def word():
        w = d[pos[0]] | (d[pos[0] + 1] << 8)
        pos[0] += 2
        return w

    def byte():
        b = d[pos[0]]
        pos[0] += 1
        return b

    def bit():
        b = st['buf'] & 1
        st['cnt'] -= 1
        if st['cnt'] > 0:
            st['buf'] >>= 1
        else:
            st['buf'] = word()
            st['cnt'] = 16
        return b

    st['buf'] = word()
    out = bytearray()
    while True:
        if bit():
            out.append(byte())
            continue
        if not bit():
            ln = (bit() << 1) | bit()
            ln += 2
            span = byte() | 0xff00
        else:
            span = byte()
            ln = byte()
            span |= ((ln & ~7) << 5) | 0xe000
            ln = (ln & 7) + 2
            if ln == 2:
                ln = byte()
                if ln == 0:
                    break
                if ln == 1:
                    continue
                ln += 1
        span -= 0x10000
        for _ in range(ln):
            out.append(out[len(out) + span])
    return bytes(out)


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    img = unlzexe(sys.argv[1])
    start = img.find(b'SND\0')
    if start < 0:
        raise SystemExit('no sound block found')
    length = struct.unpack('<H', img[start + 4:start + 6])[0]
    open(sys.argv[2], 'wb').write(img[start:start + length])
    print('wrote %s (%d bytes)' % (sys.argv[2], length))


if __name__ == '__main__':
    main()
