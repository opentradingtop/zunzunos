/* Compresor LZ77 rapido del escritorio remoto (formato propio, sin codigos de entropia: prima la velocidad).
   Secuencias: un byte de control (4 bits altos: literales, 4 bajos: largo de la copia - 4; 15 = siguen bytes de
   255 en 255), los literales, la distancia de la copia (2 bytes, 1..65535) y los bytes extra del largo. La ultima
   secuencia lleva solo literales. Coincidencias de 4 bytes como minimo, buscadas con una tabla hash. */
#define LZ_HB 14
long zlz_bound(long n) { return n + n / 255 + 16; }
static u32 lz_h(const u8 *p) { u32 v; memcpy(&v, p, 4); return (v * 2654435761u) >> (32 - LZ_HB); }
static u8 *lz_len(u8 *o, long v) { while (v >= 255) { *o++ = 255; v -= 255; } *o++ = (u8)v; return o; }
long zlz_pack(const u8 *in, long n, u8 *out) {
    /* la tabla no se borra en cada llamada: guarda posicion + base, y la base sube con cada entrada (lo de llamadas
       anteriores queda por debajo y no vale). Solo la usa el hilo que codifica los cuadros. */
    static u32 tab[1 << LZ_HB]; static u64 base = 1; u8 *o = out; long i = 0, lit = 0;
    if (base + (u64)n + 65536 >= 0xFFFFFFFFu) { memset(tab, 0, sizeof tab); base = 1; }
    while (i + 12 <= n) {
        u32 h = lz_h(in + i); long c = (long)tab[h] - (long)base; tab[h] = (u32)(i + base);
        if (c < 0 || c >= i || i - c > 65535 || memcmp(in + c, in + i, 4)) { i++; continue; }
        long m = 4; while (i + m < n - 5 && in[c + m] == in[i + m]) m++;
        long ll = i - lit, ml = m - 4; u8 *t = o++; *t = (u8)((ll < 15 ? ll : 15) << 4 | (ml < 15 ? ml : 15));
        if (ll >= 15) o = lz_len(o, ll - 15);
        memcpy(o, in + lit, ll); o += ll;
        long d = i - c; *o++ = (u8)d; *o++ = (u8)(d >> 8);
        if (ml >= 15) o = lz_len(o, ml - 15);
        for (long k = i + 1; k < i + m && k + 4 <= n; k += 3) tab[lz_h(in + k)] = (u32)(k + base);
        i += m; lit = i;
    }
    base += (u64)n + 1;
    long ll = n - lit; *o++ = (u8)((ll < 15 ? ll : 15) << 4);
    if (ll >= 15) o = lz_len(o, ll - 15);
    memcpy(o, in + lit, ll); o += ll;
    return o - out;
}
long zlz_unpack(const u8 *in, long n, u8 *out, long cap) {
    const u8 *p = in, *e = in + n; u8 *o = out, *oe = out + cap;
    while (p < e) {
        u32 t = *p++; long ll = t >> 4, ml = t & 15;
        if (ll == 15) { u32 b; do { if (p >= e) return -1; b = *p++; ll += b; } while (b == 255); }
        if (ll > e - p || ll > oe - o) return -1;
        memcpy(o, p, ll); o += ll; p += ll;
        if (p == e) break;                                  /* ultima secuencia: solo literales */
        if (e - p < 2) return -1; long d = p[0] | p[1] << 8; p += 2;
        if (ml == 15) { u32 b; do { if (p >= e) return -1; b = *p++; ml += b; } while (b == 255); }
        ml += 4; if (!d || d > o - out || ml > oe - o) return -1;
        const u8 *s = o - d; for (long k = 0; k < ml; k++) o[k] = s[k];   /* puede solaparse: byte a byte */
        o += ml;
    }
    return o - out;
}
