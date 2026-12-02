#!/usr/bin/env python3
"""Convierte la pantalla de un Xvfb (-fbdir: archivo Xvfb_screen0 en formato XWD, 24/32 bits) a PNG. Uso: xwd2png.py XWD PNG"""
import struct, sys, zlib
d = open(sys.argv[1], 'rb').read()
h = struct.unpack('>25I', d[:100]); hs, ver, fmt, depth, w, hgt = h[0], h[1], h[2], h[3], h[4], h[5]; bo, bpp, bpl, ncol = h[7], h[11], h[12], h[19]
off = hs + ncol * 12; rows = []
for y in range(hgt):
    r = d[off + y * bpl: off + y * bpl + w * 4]
    px = bytearray(w * 3)
    if bo == 0: px[0::3], px[1::3], px[2::3] = r[2::4], r[1::4], r[0::4]   # LSBFirst: B G R X
    else: px[0::3], px[1::3], px[2::3] = r[1::4], r[2::4], r[3::4]
    rows.append(b'\x00' + bytes(px))
def ch(t, b): return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b) & 0xffffffff)
open(sys.argv[2], 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, hgt, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(b''.join(rows), 6)) + ch(b'IEND', b''))
