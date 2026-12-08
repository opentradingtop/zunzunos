#!/usr/bin/env python3
"""Icono de la app "MT5 Mac" (mac/mt5/MT5Mac.icns): velas japonesas sobre un fondo
oscuro con la forma redondeada de los iconos de macOS. Dibujo propio, sin marcas de
terceros.

Uso: python3 -I tools/mkicono_mt5.py mac/mt5/MT5Mac.icns [vista.png]
"""
import io
import struct
import sys

from PIL import Image, ImageDraw, ImageFilter

LADO = 1024


def degradado(w, h, arriba, abajo):
    img = Image.new("RGB", (w, h))
    px = img.load()
    for y in range(h):
        t = y / (h - 1)
        c = tuple(int(arriba[i] + (abajo[i] - arriba[i]) * t) for i in range(3))
        for x in range(w):
            px[x, y] = c
    return img


def dibujar():
    s = 4  # supermuestreo para bordes suaves
    L = LADO * s
    img = Image.new("RGBA", (L, L), (0, 0, 0, 0))

    # Placa redondeada (rejilla de iconos de macOS: 824 px de 1024 con margen).
    m = 100 * s
    placa = (m, m, L - m, L - m)
    radio = 185 * s
    sombra = Image.new("RGBA", (L, L), (0, 0, 0, 0))
    ImageDraw.Draw(sombra).rounded_rectangle(
        (placa[0], placa[1] + 12 * s, placa[2], placa[3] + 12 * s), radio, fill=(0, 0, 0, 110))
    sombra = sombra.filter(ImageFilter.GaussianBlur(18 * s))
    img.alpha_composite(sombra)

    fondo = degradado(L, L, (22, 33, 62), (8, 12, 26)).convert("RGBA")
    mascara = Image.new("L", (L, L), 0)
    ImageDraw.Draw(mascara).rounded_rectangle(placa, radio, fill=255)
    img.paste(fondo, (0, 0), mascara)

    d = ImageDraw.Draw(img)
    x0, x1 = placa[0], placa[2]
    y0, y1 = placa[1], placa[3]
    ancho = x1 - x0

    # Rejilla tenue (en una capa aparte: ImageDraw no mezcla la transparencia).
    rejilla = Image.new("RGBA", (L, L), (0, 0, 0, 0))
    dr = ImageDraw.Draw(rejilla)
    for i in range(1, 5):
        y = y0 + (y1 - y0) * i // 5
        dr.line((x0 + 60 * s, y, x1 - 60 * s, y), fill=(255, 255, 255, 22), width=3 * s)
    img.alpha_composite(rejilla)
    d = ImageDraw.Draw(img)

    # Velas: (centro relativo, apertura, cierre, máximo, mínimo) en 0..1 desde abajo.
    velas = [
        (0.17, 0.30, 0.22, 0.36, 0.15),
        (0.31, 0.24, 0.40, 0.46, 0.19),
        (0.45, 0.40, 0.34, 0.47, 0.28),
        (0.59, 0.35, 0.55, 0.62, 0.31),
        (0.73, 0.55, 0.50, 0.61, 0.44),
        (0.87, 0.51, 0.74, 0.82, 0.47),
    ]
    verde = (38, 208, 124, 255)
    rojo = (240, 72, 86, 255)
    zona_baja = y1 - 120 * s
    zona_alta = y0 + 110 * s

    def ay(v):
        return zona_baja - (zona_baja - zona_alta) * v

    cuerpo = 70 * s
    for cx, ap, ci, mx, mn in velas:
        x = x0 + ancho * cx
        color = verde if ci >= ap else rojo
        d.line((x, ay(mx), x, ay(mn)), fill=color, width=12 * s)
        top, bot = ay(max(ap, ci)), ay(min(ap, ci))
        d.rounded_rectangle((x - cuerpo / 2, top, x + cuerpo / 2, bot), 12 * s, fill=color)

    # Línea de tendencia con brillo.
    puntos = [(x0 + ancho * cx, ay((ap + ci) / 2 + 0.06)) for cx, ap, ci, _, _ in velas]
    brillo = Image.new("RGBA", (L, L), (0, 0, 0, 0))
    ImageDraw.Draw(brillo).line(puntos, fill=(120, 200, 255, 150), width=26 * s, joint="curve")
    brillo = brillo.filter(ImageFilter.GaussianBlur(14 * s))
    img.alpha_composite(brillo)
    d = ImageDraw.Draw(img)
    d.line(puntos, fill=(160, 220, 255, 255), width=10 * s, joint="curve")
    for p in puntos[-1:]:
        r = 20 * s
        d.ellipse((p[0] - r, p[1] - r, p[0] + r, p[1] + r), fill=(230, 245, 255, 255))

    return img.resize((LADO, LADO), Image.LANCZOS)


def png(img, lado):
    b = io.BytesIO()
    img.resize((lado, lado), Image.LANCZOS).save(b, "PNG", optimize=True)
    return b.getvalue()


def icns(img):
    # Tipos con PNG dentro (macOS 10.7 y posteriores).
    tipos = [
        (b"icp4", 16), (b"icp5", 32), (b"icp6", 64), (b"ic07", 128), (b"ic08", 256),
        (b"ic09", 512), (b"ic10", 1024), (b"ic11", 32), (b"ic12", 64), (b"ic13", 256),
        (b"ic14", 512),
    ]
    trozos = b""
    for tipo, lado in tipos:
        datos = png(img, lado)
        trozos += tipo + struct.pack(">I", len(datos) + 8) + datos
    return b"icns" + struct.pack(">I", len(trozos) + 8) + trozos


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    img = dibujar()
    with open(sys.argv[1], "wb") as f:
        f.write(icns(img))
    if len(sys.argv) > 2:
        img.resize((512, 512), Image.LANCZOS).save(sys.argv[2])


if __name__ == "__main__":
    main()
