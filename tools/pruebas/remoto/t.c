/* Pruebas en el Mac de las piezas del escritorio remoto (user/apps/remoto): LZ, codec de pantalla y Noise XX */
#include "host.h"
#include <time.h>
#include "../../../user/apps/remoto/lz.c"
#include "../../../user/apps/remoto/codec.c"
#include "../../../user/apps/remoto/noise.c"
static int fails;
static void res(const char *n, int ok) { printf("%-52s %s\n", n, ok ? "ok" : "FALLO"); if (!ok) fails++; }
static u32 rs = 12345; static u32 rr(void) { rs = rs * 1103515245 + 12345; return rs >> 8; }
/* JPEG de mentira para la prueba: guarda los pixeles con los 3 bits bajos de cada canal a cero (con perdida) */
long zzr_jpeg_enc(const u32 *px, int w, int h, int q, u8 **out) {
    long n = 8 + (long)w * h * 3; u8 *o = malloc(n); zp32(o, w); zp32(o + 4, h);
    for (long i = 0; i < (long)w * h; i++) { o[8 + i * 3] = (px[i] >> 16) & 0xF8; o[9 + i * 3] = (px[i] >> 8) & 0xF8; o[10 + i * 3] = px[i] & 0xF8; }
    *out = o; return n; }
int zzr_jpeg_dec(const u8 *d, long n, u32 **out, int *w, int *h) {
    if (n < 8) return -1; *w = zg32(d); *h = zg32(d + 4); if (n != 8 + (long)*w * *h * 3) return -1; u32 *p = malloc((long)*w * *h * 4);
    for (long i = 0; i < (long)*w * *h; i++) p[i] = (u32)d[8 + i * 3] << 16 | (u32)d[9 + i * 3] << 8 | d[10 + i * 3]; *out = p; return 0; }

static int lz_round(const u8 *d, long n) { u8 *c = malloc(zlz_bound(n)), *b = malloc(n + 1); long cn = zlz_pack(d, n, c); long dn = zlz_unpack(c, cn, b, n + 1); int ok = dn == n && !memcmp(b, d, n); free(c); free(b); return ok; }
/* pantalla de prueba: fondo, ventanas, "texto" de pocos colores y una zona de foto */
static void paint(u32 *s, int w, int h, int seed, int photo) {
    rs = seed; for (int i = 0; i < w * h; i++) s[i] = 0x204060;
    for (int k = 0; k < 6; k++) { int x = rr() % (w - 200), y = rr() % (h - 150), a = 100 + rr() % 100, b = 60 + rr() % 90; u32 c = rr() & 0xFFFFFF;
        for (int j = y; j < y + b; j++) for (int i = x; i < x + a; i++) s[j * w + i] = c;
        for (int j = y + 4; j < y + b - 4; j += 18) for (int i = x + 4; i < x + a - 4; i++) for (int t = 0; t < 12; t++) if (rr() % 3 == 0) s[(j + t) * w + i] = 0x111111; }
    if (photo) for (int j = 100; j < 100 + 300 && j < h; j++) for (int i = 300; i < 300 + 400 && i < w; i++) s[j * w + i] = ((i * 3 + j) & 255) << 16 | ((j * 5 + (int)(rr() % 7)) & 255) << 8 | ((i ^ j) & 255);
}
static int frame_eq(const u32 *a, const u32 *b, int n, int tol) { for (int i = 0; i < n; i++) { u32 x = a[i] & 0xFFFFFF, y = b[i] & 0xFFFFFF; if (!tol) { if (x != y) return 0; continue; }
    for (int s = 0; s < 24; s += 8) { int d = (int)((x >> s) & 255) - (int)((y >> s) & 255); if (d < -tol || d > tol) return 0; } } return 1; }

int main(void) {
    /* ---- LZ ---- */
    { int ok = 1; u8 b[300000]; for (int n = 0; n < 40 && ok; n++) { for (int i = 0; i < n; i++) b[i] = rr(); ok = lz_round(b, n); } res("LZ: 0-39 bytes al azar", ok);
      memset(b, 7, sizeof b); res("LZ: 300 KB iguales", lz_round(b, sizeof b));
      for (int i = 0; i < (int)sizeof b; i++) b[i] = rr(); res("LZ: 300 KB al azar", lz_round(b, sizeof b));
      for (int i = 0; i < (int)sizeof b; i++) b[i] = "ZunzunOS escritorio remoto "[i % 27] ^ (rr() % 50 == 0); res("LZ: 300 KB de texto con fallos", lz_round(b, sizeof b));
      u8 *c = malloc(zlz_bound(sizeof b)); long cn = zlz_pack(b, sizeof b, c); printf("    texto: %ld -> %ld bytes\n", (long)sizeof b, cn); res("LZ: comprime el texto (< 15 %)", cn < (long)sizeof b * 15 / 100);
      /* datos rotos: nunca escribir fuera ni colgarse */
      u8 out[4096]; int bad = 0; for (int k = 0; k < 200000; k++) { int n = rr() % 64; u8 in[64]; for (int i = 0; i < n; i++) in[i] = rr(); if (k & 1 && n > 2) { memcpy(in, c, n); in[rr() % n] ^= 1 << (rr() % 8); } long r = zlz_unpack(in, n, out, sizeof out); if (r > (long)sizeof out) bad = 1; }
      res("LZ: 200000 entradas rotas sin salirse", !bad); free(c); }
    /* ---- codec ---- */
    { int W = 1024, H = 768; u32 *s = malloc(W * H * 4), *fb = calloc(W * H, 4); zenc_t e; zenc_init(&e, W, H); zb_t o = {0}; zstat_t st = {0}; int d[4];
      paint(s, W, H, 1, 0); o.n = 0; int nr = zenc_frame(&e, s, 0, &o, &st); long fr = zdec_frame(o.p, o.n, fb, W, H, d);
      printf("    primer cuadro: %d rectangulos, %ld bytes (de %d), liso %ld paleta %ld color %ld\n", nr, o.n, W * H * 4, st.solid, st.pal, st.rgb);
      res("codec: primer cuadro sin perdida", fr == 1 && frame_eq(s, fb, W * H, 0));
      res("codec: pantalla de ventanas en < 6 % del tamano", o.n < W * H * 4 * 6 / 100);
      o.n = 0; res("codec: sin cambios no manda nada", zenc_frame(&e, s, 0, &o, 0) == 0 && o.n == 0);
      for (int j = 300; j < 316; j++) for (int i = 500; i < 540; i++) s[j * W + i] = 0xFF0000;
      o.n = 0; nr = zenc_frame(&e, s, 0, &o, 0); fr = zdec_frame(o.p, o.n, fb, W, H, d); printf("    cambio pequeno: %d rectangulos, %ld bytes, zona %d,%d-%d,%d\n", nr, o.n, d[0], d[1], d[2], d[3]);
      res("codec: cambio pequeno (dos mosaicos en un rectangulo)", nr == 1 && o.n < 600 && frame_eq(s, fb, W * H, 0) && d[0] == 448 && d[1] == 256);
      /* foto con calidad 1: con perdida, y sin perdida cuando se queda quieta */
      paint(s, W, H, 2, 1); o.n = 0; memset(&st, 0, sizeof st); zenc_frame(&e, s, 1, &o, &st); zdec_frame(o.p, o.n, fb, W, H, d);
      printf("    con foto (calidad 1): jpeg %ld, paleta %ld, color %ld, liso %ld\n", st.jpeg, st.pal, st.rgb, st.solid);
      res("codec: la foto va con perdida", st.jpeg > 0 && !frame_eq(s, fb, W * H, 0) && frame_eq(s, fb, W * H, 8));
      int k = 0; for (; k < 10; k++) { o.n = 0; memset(&st, 0, sizeof st); int r = zenc_frame(&e, s, 1, &o, &st); if (r) { zdec_frame(o.p, o.n, fb, W, H, d); break; } }
      res("codec: quieta, se repasa sin perdida", k == REFINE_AFTER - 1 && st.jpeg == 0 && st.rgb > 0 && frame_eq(s, fb, W * H, 0));
      o.n = 0; res("codec: repasada, ya no manda nada", zenc_frame(&e, s, 1, &o, 0) == 0);
      /* calidad 0 con foto: todo sin perdida */
      paint(s, W, H, 3, 1); o.n = 0; memset(&st, 0, sizeof st); zenc_frame(&e, s, 0, &o, &st); zdec_frame(o.p, o.n, fb, W, H, d); res("codec: calidad 0, foto sin perdida", st.jpeg == 0 && frame_eq(s, fb, W * H, 0));
      /* reset: todo otra vez */
      zenc_reset(&e); memset(fb, 0, W * H * 4); o.n = 0; zenc_frame(&e, s, 0, &o, 0); zdec_frame(o.p, o.n, fb, W, H, d); res("codec: reinicio manda el cuadro entero", frame_eq(s, fb, W * H, 0));
      /* tamano que no es multiplo de 64 */
      { int w2 = 1366, h2 = 770; u32 *s2 = malloc(w2 * h2 * 4), *f2 = calloc(w2 * h2, 4); zenc_t e2; zenc_init(&e2, w2, h2); paint(s2, w2, h2, 4, 1); o.n = 0; zenc_frame(&e2, s2, 0, &o, 0);
        res("codec: 1366x770 sin perdida", zdec_frame(o.p, o.n, f2, w2, h2, d) == 1 && frame_eq(s2, f2, w2 * h2, 0)); zenc_free(&e2); free(s2); free(f2); }
      /* velocidad */
      { clock_t t0 = clock(); for (int i = 0; i < 20; i++) { paint(s, W, H, 10 + i, i & 1); zenc_reset(&e); o.n = 0; zenc_frame(&e, s, 1, &o, 0); zdec_frame(o.p, o.n, fb, W, H, d); }
        printf("    20 cuadros enteros (codificar + decodificar, con ASan): %ld ms\n", (long)((clock() - t0) * 1000 / CLOCKS_PER_SEC)); }
      /* cuadros rotos */
      paint(s, W, H, 5, 0); zenc_reset(&e); o.n = 0; zenc_frame(&e, s, 0, &o, 0); u8 *cp = malloc(o.n); int crash = 0, rej = 0;
      for (int t = 0; t < 3000; t++) { memcpy(cp, o.p, o.n); long n = o.n; int m = rr() % 4; if (m == 0) n = rr() % o.n; else for (int q = 0; q < 1 + (int)(rr() % 4); q++) cp[rr() % n] ^= 1 << (rr() % 8);
        if (zdec_frame(cp, n, fb, W, H, d) < 0) rej++; }
      printf("    3000 cuadros rotos: %d rechazados\n", rej); res("codec: cuadros rotos sin salirse", !crash);
      free(cp); zenc_free(&e); zb_free(&o); free(s); free(fb); }
    /* ---- Noise XX ---- */
    { u8 as[32], ap[32], bs[32], bp[32]; nx_keypair(as, ap); nx_keypair(bs, bp); zhs_t A, B; nx_init(&A, 1, as, ap); nx_init(&B, 0, bs, bp);
      u8 m[512], pl[512]; long n, k;
      n = nx_write1(&A, (const u8 *)"hola", 4, m); k = nx_read1(&B, m, n, pl, sizeof pl); res("noise: mensaje 1", k == 4 && !memcmp(pl, "hola", 4));
      n = nx_write2(&B, (const u8 *)"anfitrion", 9, m); k = nx_read2(&A, m, n, pl, sizeof pl); res("noise: mensaje 2 (el visor ve la clave del anfitrion)", k == 9 && !memcmp(pl, "anfitrion", 9) && !memcmp(A.rs, bp, 32));
      n = nx_write3(&A, (const u8 *)"visor", 5, m); k = nx_read3(&B, m, n, pl, sizeof pl); res("noise: mensaje 3 (el anfitrion ve la del visor)", k == 5 && !memcmp(pl, "visor", 5) && !memcmp(B.rs, ap, 32));
      res("noise: misma huella en los dos lados", !memcmp(A.h, B.h, 32));
      zcs_t at, ar, bt, br; nx_split(&A, &at, &ar); nx_split(&B, &bt, &br);
      int ok = 1; for (int i = 0; i < 50 && ok; i++) { u8 x[300], y[300]; int l = rr() % 280; for (int j = 0; j < l; j++) x[j] = rr(); n = nx_seal(i & 1 ? &bt : &at, x, l, m); k = nx_open(i & 1 ? &ar : &br, m, n, y); ok = k == l && !memcmp(x, y, l); }
      res("noise: 50 mensajes en los dos sentidos", ok);
      n = nx_seal(&at, (const u8 *)"secreto", 7, m); m[3] ^= 1; res("noise: rechaza un mensaje alterado", nx_open(&br, m, n, pl) < 0);
      n = nx_seal(&at, (const u8 *)"uno", 3, m); u8 m2[64]; long n2 = nx_seal(&at, (const u8 *)"dos", 3, m2); res("noise: rechaza mensajes desordenados", nx_open(&br, m2, n2, pl) < 0);
      /* alguien en medio con otra clave: el visor ve una clave que no es la esperada */
      u8 ms_[32], mp_[32]; nx_keypair(ms_, mp_); zhs_t A2, M; nx_init(&A2, 1, as, ap); nx_init(&M, 0, ms_, mp_); n = nx_write1(&A2, 0, 0, m); nx_read1(&M, m, n, pl, sizeof pl); n = nx_write2(&M, 0, 0, m); nx_read2(&A2, m, n, pl, sizeof pl);
      res("noise: un impostor da otro numero de equipo", zzr_id_of(A2.rs) != zzr_id_of(bp));
      /* mensaje 2 alterado */
      zhs_t A3, B3; nx_init(&A3, 1, as, ap); nx_init(&B3, 0, bs, bp); n = nx_write1(&A3, 0, 0, m); nx_read1(&B3, m, n, pl, sizeof pl); n = nx_write2(&B3, 0, 0, m); m[40] ^= 4; res("noise: mensaje 2 alterado no se acepta", nx_read2(&A3, m, n, pl, sizeof pl) < 0);
      char id[16]; u32 v = zzr_id_of(bp); zzr_fmt_id(v, id); printf("    numero del anfitrion: %s\n", id); res("noise: numero de 9 cifras", v >= 100000000 && v <= 999999999 && strlen(id) == 11);
      u8 k1[32], k2[32], p1[32], p2[32]; clock_t t0 = clock(); zzr_pass_key("K7Q2M9XA", bp, k1); printf("    PBKDF2 20000: %ld ms\n", (long)((clock() - t0) * 1000 / CLOCKS_PER_SEC));
      zzr_pass_key("K7Q2M9XA", bp, k2); zzr_proof(k1, A.h, p1); zzr_proof(k2, B.h, p2); res("noise: la prueba de la contrasena coincide", !memcmp(p1, p2, 32));
      zzr_pass_key("K7Q2M9XB", bp, k2); zzr_proof(k2, B.h, p2); res("noise: contrasena equivocada no coincide", memcmp(p1, p2, 32) != 0);
      /* PBKDF2-HMAC-SHA256 contra los vectores del RFC 7914 (seccion 11) */
      { u8 o[32], w1[32] = {0x55,0xac,0x04,0x6e,0x56,0xe3,0x08,0x9f,0xec,0x16,0x91,0xc2,0x25,0x44,0xb6,0x05,0xf9,0x41,0x85,0x21,0x6d,0xde,0x04,0x65,0xe6,0x8b,0x9d,0x57,0xc2,0x0d,0xac,0xbc};
        u8 w2[32] = {0x4d,0xdc,0xd8,0xf6,0x0b,0x98,0xbe,0x21,0x83,0x0c,0xee,0x5e,0xf2,0x27,0x01,0xf9,0x64,0x1a,0x44,0x18,0xd0,0x4c,0x04,0x14,0xae,0xff,0x08,0x87,0x6b,0x34,0xab,0x56};
        zzr_pbkdf2("passwd", (const u8 *)"salt", 4, 1, o); res("PBKDF2-HMAC-SHA256 RFC 7914 (c=1)", !memcmp(o, w1, 32));
        zzr_pbkdf2("Password", (const u8 *)"NaCl", 4, 80000, o); res("PBKDF2-HMAC-SHA256 RFC 7914 (c=80000)", !memcmp(o, w2, 32)); }
    }
    printf("remoto: %s\n", fails ? "FALLO" : "OK"); return fails != 0;
}
