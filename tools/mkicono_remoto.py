#!/usr/bin/env python3
"""Icono del escritorio remoto para Linux (64x64, PNG sin metadatos): una pantalla con una flecha. Uso: mkicono_remoto.py SALIDA.png"""
import struct, sys, zlib
W = H = 64; px = [[(0, 0, 0, 0)] * W for _ in range(H)]
def rect(x0, y0, x1, y1, c):
    for y in range(max(0, y0), min(H, y1)):
        for x in range(max(0, x0), min(W, x1)): px[y][x] = c
def rrect(x0, y0, x1, y1, r, c):
    for y in range(y0, y1):
        for x in range(x0, x1):
            dx = max(x0 + r - x - 0.5, 0, x - (x1 - r) + 0.5); dy = max(y0 + r - y - 0.5, 0, y - (y1 - r) + 0.5)
            if dx * dx + dy * dy <= r * r: px[y][x] = c
TEAL, DARK, WHITE = (14, 116, 144, 255), (11, 59, 60, 255), (255, 255, 255, 255)
rrect(2, 2, 62, 62, 12, TEAL)
rrect(10, 14, 54, 44, 3, WHITE); rect(13, 17, 51, 41, DARK); rect(28, 44, 36, 50, WHITE); rect(20, 50, 44, 53, WHITE)
for i in range(12):   # flecha hacia la pantalla
    rect(22 + i, 23 + i // 2, 24 + i, 35 - i // 2, WHITE)
rect(16, 27, 24, 31, WHITE)
raw = b''.join(b'\x00' + bytes(v for p in row for v in p) for row in px)
def ch(t, b): return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b) & 0xffffffff)
open(sys.argv[1], 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 6, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw, 9)) + ch(b'IEND', b''))
