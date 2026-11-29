/* Nectar: gdi32. Los HDC dibujan en el lienzo de la ventana de ZunzunOS o en un mapa de bits en memoria (32 bits
   0x00RRGGBB, igual que un DIB de 32 bits). Texto con la tipografia del sistema (8x16) escalada. */
#include "nx.h"

static inline u32 rgb(u32 c) { if ((c >> 24) == 1) c = 0; return (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF); }   /* COLORREF -> pixel */
static inline u32 cref(u32 p) { return (p & 0xFF) << 16 | (p & 0xFF00) | (p >> 16 & 0xFF); }
static const u32 SYSC[31] = {0xC8C8C8, 0x000000, 0xD1B499, 0xDBCDBF, 0xF0F0F0, 0xFFFFFF, 0x646464, 0x000000, 0x000000, 0x000000, 0xB4B4B4, 0xFCF7F4, 0xABABAB, 0xD77800, 0xFFFFFF,
    0xF0F0F0, 0xA0A0A0, 0x6D6D6D, 0x000000, 0x544E43, 0xFFFFFF, 0x696969, 0xE3E3E3, 0x000000, 0xE1FFFF, 0xB5B5B5, 0xCC6600, 0xEAD1B9, 0xF2E4D7, 0xFF9933, 0xF0F0F0};   /* COLORREF */
static u32 WINAPI gd_GetSysColor(int i) { return i >= 0 && i < 31 ? SYSC[i] : 0; }

/* ---------- objetos ---------- */
enum { GO_PEN = 1, GO_BRUSH, GO_FONT, GO_BITMAP, GO_RGN, GO_DC, GO_PAL };
typedef struct {
    int type, stock;
    int pstyle, pwidth; u32 pcol;                       /* pluma */
    int bstyle; u32 bcol;                                 /* pincel (0 solido, 1 hueco) */
    int fh, fweight, fital, funder, fstrike, fscale; char fface[32]; u8 lf[92];   /* fuente */
    u32 *px; int bw, bh, bpp, topdown, dib; u8 *bits; u32 pal[256]; int npal; int sel;   /* mapa de bits */
    int r0, r1, r2, r3;                                   /* region (rectangulo) */
    void *dc;
} nx_go;
#define MAXGO 8192
static nx_go *GO[MAXGO]; static volatile int golock;
#define GBASE 0x1A000000u
static u64 go_new(int type) { nx_lock(&golock); for (int i = 1; i < MAXGO; i++) if (!GO[i]) { nx_go *o = nx_calloc(sizeof *o); o->type = type; GO[i] = o; nx_unlock(&golock); return GBASE | i << 2; } nx_unlock(&golock); return 0; }
static nx_go *go_get(u64 h, int type) { u32 v = (u32)h; if ((v & 0xFF000003) != GBASE) return 0; u32 i = (v & 0xFFFFFF) >> 2; if (i >= MAXGO || !GO[i] || (type && GO[i]->type != type)) return 0; return GO[i]; }
static int go_free(u64 h) { nx_go *o = go_get(h, 0); if (!o || o->stock) return o != 0; if (o->type == GO_BITMAP && o->sel) return 0; u32 i = ((u32)h & 0xFFFFFF) >> 2;
    if (o->type == GO_BITMAP) { if (o->px && (u8 *)o->px != o->bits) nx_free(o->px); if (o->bits) nx_free(o->bits); } GO[i] = 0; nx_free(o); return 1; }

/* ---------- contextos ---------- */
typedef struct { u64 pen, brush, font, bmp; u32 tcol, bkcol, dcb, dcp; int bkmode, rop2, align, cx, cy, vox, voy, wox, woy, crgn, c0, c1, c2, c3; } dcstate;
typedef struct nx_dc { u64 self; u32 hwnd; int mem, client, paint; int p0, p1, p2, p3; dcstate s; dcstate stack[16]; int nst; } nx_dc;
static u64 stock[20];
static nx_dc *dc_get(u64 h) { nx_go *o = go_get(h, GO_DC); return o ? o->dc : 0; }
static void dc_defaults(nx_dc *d) { d->s.pen = stock[7]; d->s.brush = stock[0]; d->s.font = stock[13]; d->s.tcol = 0; d->s.bkcol = 0xFFFFFF; d->s.dcb = 0xFFFFFF; d->s.dcp = 0; d->s.bkmode = 2; d->s.rop2 = 13; }
u64 gdi_dc_new(u32 hwnd, int client) { u64 h = go_new(GO_DC); nx_go *o = go_get(h, 0); nx_dc *d = nx_calloc(sizeof *d); o->dc = d; d->self = h; d->hwnd = hwnd; d->client = client; dc_defaults(d); return h; }
/* los da u32w.c: lienzo y recorte de una ventana (coordenadas del lienzo); 0 si no se puede dibujar */
int u32_dc_target(u32 hwnd, int client, u32 **px, int *w, int *h, int *ox, int *oy, int *x0, int *y0, int *x1, int *y1);
void u32_dirty(u32 hwnd);
typedef struct { u32 *px; int w, h, x0, y0, x1, y1, ox, oy, rop; nx_dc *d; } rc_t;
static int rc_get(nx_dc *d, rc_t *r) {
    memset(r, 0, sizeof *r); r->d = d; r->rop = d->s.rop2;
    if (d->mem) { nx_go *b = go_get(d->s.bmp, GO_BITMAP); if (!b || !b->px) return 0; r->px = b->px; r->w = b->bw; r->h = b->bh; r->x1 = b->bw; r->y1 = b->bh; }
    else if (!u32_dc_target(d->hwnd, d->client, &r->px, &r->w, &r->h, &r->ox, &r->oy, &r->x0, &r->y0, &r->x1, &r->y1)) return 0;
    if (d->paint) { r->x0 = MAX(r->x0, d->p0 + r->ox); r->y0 = MAX(r->y0, d->p1 + r->oy); r->x1 = MIN(r->x1, d->p2 + r->ox); r->y1 = MIN(r->y1, d->p3 + r->oy); }
    if (d->s.crgn) { r->x0 = MAX(r->x0, d->s.c0 + r->ox); r->y0 = MAX(r->y0, d->s.c1 + r->oy); r->x1 = MIN(r->x1, d->s.c2 + r->ox); r->y1 = MIN(r->y1, d->s.c3 + r->oy); }
    r->x0 = MAX(r->x0, 0); r->y0 = MAX(r->y0, 0); r->x1 = MIN(r->x1, r->w); r->y1 = MIN(r->y1, r->h);
    r->ox += d->s.vox - d->s.wox; r->oy += d->s.voy - d->s.woy;
    if (!d->mem) u32_dirty(d->hwnd); else { nx_go *b = go_get(d->s.bmp, GO_BITMAP); if (b) b->sel |= 2; }
    return r->x1 > r->x0 && r->y1 > r->y0;
}
static inline void rpx(rc_t *r, int x, int y, u32 c) {   /* x, y del dispositivo */
    if (x < r->x0 || y < r->y0 || x >= r->x1 || y >= r->y1) return; u32 *p = r->px + y * r->w + x;
    switch (r->rop) { case 13: *p = c; break; case 7: *p ^= c; break; case 6: *p = ~*p & 0xFFFFFF; break; case 1: *p = 0; break; case 16: *p = 0xFFFFFF; break;
        case 10: *p = ~(*p ^ c) & 0xFFFFFF; break; case 9: *p &= c; break; case 15: *p |= c; break; case 4: *p = ~c & 0xFFFFFF; break; case 11: break; default: *p = c; }
}
static void rhl(rc_t *r, int x0, int x1, int y, u32 c) {   /* [x0, x1) */
    if (y < r->y0 || y >= r->y1) return; x0 = MAX(x0, r->x0); x1 = MIN(x1, r->x1); if (x0 >= x1) return;
    if (r->rop == 13) { u32 *p = r->px + y * r->w + x0; for (int x = x0; x < x1; x++) *p++ = c; } else for (int x = x0; x < x1; x++) rpx(r, x, y, c);
}
static void rfill(rc_t *r, int x0, int y0, int x1, int y1, u32 c) { for (int y = MAX(y0, r->y0); y < MIN(y1, r->y1); y++) rhl(r, x0, x1, y, c); }
static nx_go *cur_pen(nx_dc *d) { return go_get(d->s.pen, GO_PEN); }
static nx_go *cur_brush(nx_dc *d) { return go_get(d->s.brush, GO_BRUSH); }
static u32 pen_col(nx_dc *d, nx_go *p) { return p->stock == 19 + 1 ? rgb(d->s.dcp) : rgb(p->pcol); }
static u32 brush_col(nx_dc *d, nx_go *b) { return b->stock == 18 + 1 ? rgb(d->s.dcb) : rgb(b->bcol); }
static void line_dev(rc_t *r, int x0, int y0, int x1, int y1, u32 c, int w, int style, int last) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = -(y1 > y0 ? y1 - y0 : y0 - y1), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy, k = 0;
    for (;;) {
        if (!last && x0 == x1 && y0 == y1) break;
        int on = style == 1 ? (k % 12) < 8 : style == 2 ? (k % 4) < 2 : style == 3 ? (k % 16) < 8 || (k % 16 >= 11 && k % 16 < 13) : 1; k++;
        if (on) { if (w <= 1) rpx(r, x0, y0, c); else for (int j = -w / 2; j < w - w / 2; j++) for (int i = -w / 2; i < w - w / 2; i++) rpx(r, x0 + i, y0 + j, c); }
        if (x0 == x1 && y0 == y1) break; int e2 = 2 * e; if (e2 >= dy) { e += dy; x0 += sx; } if (e2 <= dx) { e += dx; y0 += sy; }
    }
}
#define LX(v) ((v) + r.ox)
#define LY(v) ((v) + r.oy)

/* ---------- creacion de objetos ---------- */
static u64 mk_pen(int style, int w, u32 c) { u64 h = go_new(GO_PEN); nx_go *o = go_get(h, 0); o->pstyle = style & 15; o->pwidth = w < 1 ? 1 : w; o->pcol = c; return h; }
static u64 mk_brush(int style, u32 c) { u64 h = go_new(GO_BRUSH); nx_go *o = go_get(h, 0); o->bstyle = style; o->bcol = c; return h; }
static u64 mk_font(const u8 *lf, int wide) {
    u64 h = go_new(GO_FONT); nx_go *o = go_get(h, 0); int ht = *(const i32 *)lf; if (ht < 0) ht = -ht * 4 / 3; o->fh = ht ? ht : 16;
    o->fweight = *(const i32 *)(lf + 16); o->fital = lf[20]; o->funder = lf[21]; o->fstrike = lf[22]; o->fscale = MAX(1, (o->fh + 8) / 24 + (o->fh >= 28 ? 0 : 0));
    if (o->fh < 24) o->fscale = 1; else o->fscale = (o->fh + 6) / 16;
    if (wide) nx_w2u((const WCHAR *)(lf + 28), 32, o->fface, 32); else nx_a2u((const char *)(lf + 28), 32, o->fface, 32);
    memcpy(o->lf, lf, 28); return h;
}
void gdi_init(void) {
    static const u32 bc[5] = {0xFFFFFF, 0xC0C0C0, 0x808080, 0x404040, 0x000000};
    for (int i = 0; i < 5; i++) stock[i] = mk_brush(0, bc[i]); stock[5] = mk_brush(1, 0);
    stock[6] = mk_pen(0, 1, 0xFFFFFF); stock[7] = mk_pen(0, 1, 0); stock[8] = mk_pen(5, 1, 0);
    u8 lf[92] = {0}; *(i32 *)lf = 16; *(i32 *)(lf + 16) = 400; for (int i = 10; i <= 17; i++) if (i != 15) stock[i] = mk_font(lf, 0);
    stock[15] = go_new(GO_PAL); stock[18] = mk_brush(0, 0xFFFFFF); stock[19] = mk_pen(0, 1, 0);
    for (int i = 0; i < 20; i++) { nx_go *o = go_get(stock[i], 0); if (o) o->stock = i + 1; }
}
static u64 WINAPI gd_GetStockObject(int i) { return i >= 0 && i < 20 ? stock[i] : 0; }
static u64 WINAPI gd_CreatePen(int st, int w, u32 c) { return st == 5 ? stock[8] : mk_pen(st, w, c); }
static u64 WINAPI gd_CreatePenIndirect(const u32 *lp) { return gd_CreatePen(lp[0], lp[1], lp[nx_is32 ? 3 : 3]); }
static u64 WINAPI gd_ExtCreatePen(u32 st, u32 w, const u32 *lb, u32 n, void *s) { return gd_CreatePen(st & 15, w, lb[1]); }
static u64 WINAPI gd_CreateSolidBrush(u32 c) { return mk_brush(0, c); }
static u64 WINAPI gd_CreateHatchBrush(int h, u32 c) { return mk_brush(0, c); }
static u64 WINAPI gd_CreatePatternBrush(u64 bm) { return mk_brush(0, 0xC0C0C0); }
static u64 WINAPI gd_CreateBrushIndirect(const u32 *lb) { return lb[0] == 1 ? stock[5] : mk_brush(0, lb[1]); }
u64 gdi_sysbrush(int i) { static u64 sb[31]; if (i < 0 || i >= 31) return stock[0]; if (!sb[i]) { sb[i] = mk_brush(0, SYSC[i]); go_get(sb[i], 0)->stock = 100; } return sb[i]; }
static u64 WINAPI gd_GetSysColorBrush(int i) { return gdi_sysbrush(i); }
static u64 WINAPI gd_CreateFontIndirectA(const u8 *lf) { return mk_font(lf, 0); }
static u64 WINAPI gd_CreateFontIndirectW(const u8 *lf) { return mk_font(lf, 1); }
static u64 font_args(int h, int w, int esc, int ori, int wt, u32 it, u32 un, u32 so, const void *face, int wide) {
    u8 lf[92] = {0}; *(i32 *)lf = h; *(i32 *)(lf + 4) = w; *(i32 *)(lf + 16) = wt; lf[20] = it; lf[21] = un; lf[22] = so;
    if (face) { if (wide) { for (int i = 0; i < 31 && ((const WCHAR *)face)[i]; i++) ((WCHAR *)(lf + 28))[i] = ((const WCHAR *)face)[i]; } else strncpy0((char *)lf + 28, face, 32); }
    return mk_font(lf, wide);
}
static u64 WINAPI gd_CreateFontA(int h, int w, int e, int o, int wt, u32 it, u32 un, u32 so, u32 cs, u32 op, u32 cp, u32 q, u32 pf, const char *f) { return font_args(h, w, e, o, wt, it, un, so, f, 0); }
static u64 WINAPI gd_CreateFontW(int h, int w, int e, int o, int wt, u32 it, u32 un, u32 so, u32 cs, u32 op, u32 cp, u32 q, u32 pf, const WCHAR *f) { return font_args(h, w, e, o, wt, it, un, so, f, 1); }
static u64 bmp_new(int w, int h, int bpp) {
    if (w <= 0) w = 1; if (h <= 0) h = 1; if ((u64)w * h > (64UL << 20)) return 0;
    u64 hb = go_new(GO_BITMAP); nx_go *o = go_get(hb, 0); o->bw = w; o->bh = h; o->bpp = bpp; o->px = nx_calloc((u64)w * h * 4); if (!o->px) { go_free(hb); return 0; } return hb;
}
static u64 WINAPI gd_CreateCompatibleBitmap(u64 dc, int w, int h) { return bmp_new(w, h, 32); }
static u64 WINAPI gd_CreateDiscardableBitmap(u64 dc, int w, int h) { return bmp_new(w, h, 32); }
/* lee pixeles en formato de Windows (1, 4, 8, 16, 24, 32 bits; filas alineadas a 4 bytes, abajo-arriba si h > 0) */
static void conv_in(u32 *dst, int w, int h, const u8 *src, int bpp, int bottomup, const u32 *pal, const u32 *masks, int stride) {
    if (!stride) stride = ((w * bpp + 31) / 32) * 4;
    for (int y = 0; y < h; y++) { const u8 *s = src + (u64)(bottomup ? h - 1 - y : y) * stride; u32 *d = dst + (u64)y * w;
        for (int x = 0; x < w; x++) { u32 c;
            switch (bpp) {
            case 1: c = pal[(s[x >> 3] >> (7 - (x & 7))) & 1]; break; case 4: c = pal[(s[x >> 1] >> ((x & 1) ? 0 : 4)) & 15]; break; case 8: c = pal[s[x]]; break;
            case 16: { u16 v = ((const u16 *)s)[x]; if (masks && masks[1] == 0x7E0) c = ((v >> 11) * 255 / 31) << 16 | ((v >> 5 & 63) * 255 / 63) << 8 | (v & 31) * 255 / 31; else c = ((v >> 10 & 31) * 255 / 31) << 16 | ((v >> 5 & 31) * 255 / 31) << 8 | (v & 31) * 255 / 31; break; }
            case 24: c = s[x * 3 + 2] << 16 | s[x * 3 + 1] << 8 | s[x * 3]; break;
            default: c = ((const u32 *)s)[x] & 0xFFFFFF; }
            d[x] = c; } }
}
static void conv_out(const u32 *src, int w, int h, u8 *dst, int bpp, int bottomup, const u32 *pal, int npal) {
    int stride = ((w * bpp + 31) / 32) * 4;
    for (int y = 0; y < h; y++) { u8 *d = dst + (u64)(bottomup ? h - 1 - y : y) * stride; const u32 *s = src + (u64)y * w;
        for (int x = 0; x < w; x++) { u32 c = s[x];
            switch (bpp) {
            case 32: ((u32 *)d)[x] = c; break; case 24: d[x * 3] = c; d[x * 3 + 1] = c >> 8; d[x * 3 + 2] = c >> 16; break;
            case 16: ((u16 *)d)[x] = (c >> 19 & 31) << 10 | (c >> 11 & 31) << 5 | (c >> 3 & 31); break;
            case 8: case 4: case 1: { int best = 0, bd = 1 << 30; for (int i = 0; i < npal; i++) { int dr = (int)(pal[i] >> 16 & 255) - (int)(c >> 16 & 255), dg = (int)(pal[i] >> 8 & 255) - (int)(c >> 8 & 255), db = (int)(pal[i] & 255) - (int)(c & 255), dd = dr * dr + dg * dg + db * db; if (dd < bd) { bd = dd; best = i; } }
                if (bpp == 8) d[x] = best; else if (bpp == 4) d[x >> 1] = (d[x >> 1] & ((x & 1) ? 0xF0 : 0x0F)) | best << ((x & 1) ? 0 : 4); else d[x >> 3] = (d[x >> 3] & ~(0x80 >> (x & 7))) | (best ? 0x80 >> (x & 7) : 0); break; } } } }
}
/* BITMAPINFOHEADER: tamano, ancho, alto, planos, bpp, compresion, ..., colores usados; despues la paleta o las mascaras */
static int bmi_info(const u8 *bmi, int *w, int *h, int *bpp, u32 *pal, u32 *masks) {
    u32 hs = *(const u32 *)bmi; int bw, bh, bp, comp = 0, used = 0;
    if (hs == 12) { bw = *(const u16 *)(bmi + 4); bh = *(const i16 *)(bmi + 6); bp = *(const u16 *)(bmi + 10); }
    else { bw = *(const i32 *)(bmi + 4); bh = *(const i32 *)(bmi + 8); bp = *(const u16 *)(bmi + 14); comp = *(const u32 *)(bmi + 16); used = *(const u32 *)(bmi + 32); }
    *w = bw; *h = bh; *bpp = bp;
    if (masks) { masks[0] = 0x7C00; masks[1] = 0x3E0; masks[2] = 0x1F; if (comp == 3) { const u32 *m = (const u32 *)(bmi + hs); if (hs == 40) { masks[0] = m[0]; masks[1] = m[1]; masks[2] = m[2]; } else { masks[0] = *(const u32 *)(bmi + 40); masks[1] = *(const u32 *)(bmi + 44); masks[2] = *(const u32 *)(bmi + 48); } } }
    if (bp <= 8) { int n = used ? used : 1 << bp; const u8 *p = bmi + hs; for (int i = 0; i < n && i < 256; i++) pal[i] = hs == 12 ? (u32)(p[i * 3 + 2] << 16 | p[i * 3 + 1] << 8 | p[i * 3]) : (*(const u32 *)(p + i * 4) & 0xFFFFFF); return n; }
    return 0;
}
static u64 WINAPI gd_CreateBitmap(int w, int h, u32 planes, u32 bpp, const void *bits) {
    u64 hb = bmp_new(w, h, bpp == 1 ? 1 : 32); nx_go *o = go_get(hb, GO_BITMAP); if (!o) return 0;
    if (bits) { u32 pal[2] = {0, 0xFFFFFF}; int stride = ((w * bpp + 15) / 16) * 2; conv_in(o->px, w, h, bits, bpp, 0, pal, 0, stride); }
    return hb;
}
static u64 WINAPI gd_CreateBitmapIndirect(const u8 *bm) { return gd_CreateBitmap(*(const i32 *)(bm + 4), *(const i32 *)(bm + 8), *(const u16 *)(bm + 16), *(const u16 *)(bm + 18), (void *)nx_getp(bm + (nx_is32 ? 20 : 24))); }
static void dib_sync_in(nx_go *o) { if (o->dib && o->bits && (u8 *)o->px != o->bits) conv_in(o->px, o->bw, o->bh, o->bits, o->bpp, !o->topdown, o->pal, 0, 0); }
static void dib_sync_out(nx_go *o) { if (o->dib && o->bits && (u8 *)o->px != o->bits) conv_out(o->px, o->bw, o->bh, o->bits, o->bpp, !o->topdown, o->pal, o->npal); }
static u64 WINAPI gd_CreateDIBSection(u64 dc, const u8 *bmi, u32 usage, u64 *pbits, u64 sec, u32 off) {
    int w, h, bpp; u32 pal[256] = {0}, m[3]; int np = bmi_info(bmi, &w, &h, &bpp, pal, m); int td = h < 0; if (td) h = -h;
    if (w <= 0 || h <= 0 || (u64)w * h > (64UL << 20)) return 0;
    u64 hb = go_new(GO_BITMAP); nx_go *o = go_get(hb, 0); o->bw = w; o->bh = h; o->bpp = bpp; o->topdown = td; o->dib = 1; memcpy(o->pal, pal, sizeof pal); o->npal = np;
    int stride = ((w * bpp + 31) / 32) * 4; o->bits = nx_calloc((u64)stride * h);
    if (bpp == 32 && td) o->px = (u32 *)o->bits; else o->px = nx_calloc((u64)w * h * 4);
    if (pbits) nx_putp(pbits, (u64)o->bits);
    return hb;
}
static u64 WINAPI gd_CreateDIBitmap(u64 dc, const u8 *bih, u32 init, const u8 *bits, const u8 *bmi, u32 usage) {
    int w, h, bpp; u32 pal[256] = {0}, m[3]; bmi_info(bih, &w, &h, &bpp, pal, m); int td = h < 0; if (td) h = -h;
    u64 hb = bmp_new(w, h, 32); nx_go *o = go_get(hb, GO_BITMAP); if (!o) return 0;
    if ((init & 4) && bits && bmi) { int w2, h2, b2; bmi_info(bmi, &w2, &h2, &b2, pal, m); conv_in(o->px, w, h, bits, b2, h2 > 0, pal, m, 0); }
    return hb;
}
static int WINAPI gd_SetDIBits(u64 dc, u64 hb, u32 start, u32 n, const u8 *bits, const u8 *bmi, u32 usage) {
    nx_go *o = go_get(hb, GO_BITMAP); if (!o) return 0; int w, h, bpp; u32 pal[256] = {0}, m[3]; bmi_info(bmi, &w, &h, &bpp, pal, m); int bu = h > 0; if (h < 0) h = -h;
    u32 *t = nx_alloc((u64)w * n * 4); conv_in(t, w, n, bits, bpp, bu, pal, m, 0);
    for (u32 y = 0; y < n; y++) { int dy = bu ? (int)(h - 1 - (start + n - 1 - y)) : (int)(start + y); if (dy >= 0 && dy < o->bh) memcpy(o->px + (u64)dy * o->bw, t + (u64)y * w, MIN(w, o->bw) * 4); }
    nx_free(t); dib_sync_out(o); return n;
}
static int WINAPI gd_GetDIBits(u64 dc, u64 hb, u32 start, u32 n, u8 *bits, u8 *bmi, u32 usage) {
    nx_go *o = go_get(hb, GO_BITMAP); if (!o) return 0; dib_sync_in(o);
    if (!bits) { if (*(u32 *)(bmi + 4) == 0 || 1) { *(i32 *)(bmi + 4) = o->bw; *(i32 *)(bmi + 8) = o->bh; *(u16 *)(bmi + 12) = 1; if (!*(u16 *)(bmi + 14)) *(u16 *)(bmi + 14) = 32; *(u32 *)(bmi + 16) = 0; *(u32 *)(bmi + 20) = ((o->bw * *(u16 *)(bmi + 14) + 31) / 32) * 4 * o->bh; } return o->bh; }
    int w, h, bpp; u32 pal[256] = {0}; bmi_info(bmi, &w, &h, &bpp, pal, 0); int bu = h > 0; if (bpp <= 8) { for (int i = 0; i < (1 << bpp); i++) pal[i] = (i * 255 / ((1 << bpp) - 1)) * 0x010101; memcpy(bmi + 40, pal, 4 << bpp); }
    if (n > (u32)o->bh - start) n = o->bh - start; int stride = ((o->bw * bpp + 31) / 32) * 4;
    for (u32 y = 0; y < n; y++) { int sy = bu ? o->bh - 1 - (start + y) : start + y; conv_out(o->px + (u64)sy * o->bw, o->bw, 1, bits + (u64)y * stride, bpp, 0, pal, 1 << (bpp <= 8 ? bpp : 0)); }
    return n;
}
static u64 WINAPI gd_CreateRectRgn(int a, int b, int c, int d) { u64 h = go_new(GO_RGN); nx_go *o = go_get(h, 0); o->r0 = a; o->r1 = b; o->r2 = c; o->r3 = d; return h; }
static u64 WINAPI gd_CreateRectRgnIndirect(const i32 *r) { return gd_CreateRectRgn(r[0], r[1], r[2], r[3]); }
static u64 WINAPI gd_CreateEllipticRgn(int a, int b, int c, int d) { return gd_CreateRectRgn(a, b, c, d); }
static u64 WINAPI gd_CreateRoundRectRgn(int a, int b, int c, int d, int e, int f) { return gd_CreateRectRgn(a, b, c, d); }
static int WINAPI gd_CombineRgn(u64 dst, u64 a, u64 b, int mode) {
    nx_go *d = go_get(dst, GO_RGN), *x = go_get(a, GO_RGN), *y = go_get(b, GO_RGN); if (!d || !x) return 0;
    if (mode == 5 || !y) { d->r0 = x->r0; d->r1 = x->r1; d->r2 = x->r2; d->r3 = x->r3; }
    else if (mode == 1) { d->r0 = MAX(x->r0, y->r0); d->r1 = MAX(x->r1, y->r1); d->r2 = MIN(x->r2, y->r2); d->r3 = MIN(x->r3, y->r3); }
    else { d->r0 = MIN(x->r0, y->r0); d->r1 = MIN(x->r1, y->r1); d->r2 = MAX(x->r2, y->r2); d->r3 = MAX(x->r3, y->r3); }
    return d->r2 > d->r0 && d->r3 > d->r1 ? 2 : 1;
}
static int WINAPI gd_GetRgnBox(u64 h, i32 *r) { nx_go *o = go_get(h, GO_RGN); if (!o) return 0; r[0] = o->r0; r[1] = o->r1; r[2] = o->r2; r[3] = o->r3; return 2; }
static BOOL WINAPI gd_PtInRegion(u64 h, int x, int y) { nx_go *o = go_get(h, GO_RGN); return o && x >= o->r0 && x < o->r2 && y >= o->r1 && y < o->r3; }
static BOOL WINAPI gd_SetRectRgn(u64 h, int a, int b, int c, int d) { nx_go *o = go_get(h, GO_RGN); if (!o) return 0; o->r0 = a; o->r1 = b; o->r2 = c; o->r3 = d; return 1; }
static int WINAPI gd_OffsetRgn(u64 h, int x, int y) { nx_go *o = go_get(h, GO_RGN); if (!o) return 0; o->r0 += x; o->r2 += x; o->r1 += y; o->r3 += y; return 2; }
static u64 WINAPI gd_CreatePalette(const void *p) { return go_new(GO_PAL); }
static u64 WINAPI gd_SelectPalette(u64 dc, u64 p, BOOL bg) { return stock[15]; }
static u32 WINAPI gd_RealizePalette(u64 dc) { return 0; }
static BOOL WINAPI gd_DeleteObject(u64 h) { return go_free(h); }

/* ---------- HDC ---------- */
static u64 WINAPI gd_CreateCompatibleDC(u64 ref) {
    u64 h = gdi_dc_new(0, 0); nx_dc *d = dc_get(h); d->mem = 1;
    static u64 mono; if (!mono) { mono = bmp_new(1, 1, 1); go_get(mono, 0)->stock = 99; } d->s.bmp = mono; return h;
}
static u64 WINAPI gd_CreateDCA(const char *drv, const char *dev, const char *o, void *dm) { return gdi_dc_new(0, 0); }
static BOOL WINAPI gd_DeleteDC(u64 h) { nx_dc *d = dc_get(h); if (!d) return 0; nx_go *b = go_get(d->s.bmp, GO_BITMAP); if (b) { if (b->sel & 2) dib_sync_out(b); b->sel = 0; } nx_free(d); go_get(h, 0)->dc = 0; u32 i = ((u32)h & 0xFFFFFF) >> 2; nx_free(GO[i]); GO[i] = 0; return 1; }
static u64 WINAPI gd_SelectObject(u64 hdc, u64 h) {
    nx_dc *d = dc_get(hdc); nx_go *o = go_get(h, 0); if (!d || !o) return 0; u64 old = 0;
    switch (o->type) {
    case GO_PEN: old = d->s.pen; d->s.pen = h; break; case GO_BRUSH: old = d->s.brush; d->s.brush = h; break; case GO_FONT: old = d->s.font; d->s.font = h; break;
    case GO_BITMAP: { if (!d->mem) return 0; nx_go *ob = go_get(d->s.bmp, GO_BITMAP); if (ob) { if (ob->sel & 2) dib_sync_out(ob); ob->sel = 0; } old = d->s.bmp; d->s.bmp = h; o->sel = 1; dib_sync_in(o); break; }
    case GO_RGN: d->s.crgn = 1; d->s.c0 = o->r0; d->s.c1 = o->r1; d->s.c2 = o->r2; d->s.c3 = o->r3; return 2;
    case GO_PAL: return stock[15];
    }
    return old;
}
static u64 WINAPI gd_GetCurrentObject(u64 hdc, u32 t) { nx_dc *d = dc_get(hdc); if (!d) return 0; return t == 1 ? d->s.pen : t == 2 ? d->s.brush : t == 6 ? d->s.font : t == 7 ? d->s.bmp : t == 5 ? stock[15] : 0; }
static int WINAPI gd_GetObjectA(u64 h, int n, u8 *o) {
    nx_go *g = go_get(h, 0); if (!g) return 0;
    if (g->type == GO_BITMAP) { int sz = nx_is32 ? 24 : 32; if (!o) return sz; memset(o, 0, MIN(n, sz)); if (n < sz) return 0; *(i32 *)(o + 4) = g->bw; *(i32 *)(o + 8) = g->bh; int bp = g->dib ? g->bpp : 32;
        *(i32 *)(o + 12) = ((g->bw * bp + 15) / 16) * 2; *(u16 *)(o + 16) = 1; *(u16 *)(o + 18) = bp; nx_putp(o + (nx_is32 ? 20 : 24), g->dib ? (u64)g->bits : 0);
        if (g->dib && n >= (nx_is32 ? 84 : 104)) { u8 *ds = o + sz; *(u32 *)ds = 40; *(i32 *)(ds + 4) = g->bw; *(i32 *)(ds + 8) = g->topdown ? -g->bh : g->bh; *(u16 *)(ds + 12) = 1; *(u16 *)(ds + 14) = g->bpp; return nx_is32 ? 84 : 104; }
        return sz; }
    if (g->type == GO_FONT) { if (!o) return 60; memset(o, 0, MIN(n, 60)); memcpy(o, g->lf, MIN(n, 28)); if (n > 28) strncpy0((char *)o + 28, g->fface, MIN(32, n - 28)); return MIN(n, 60); }
    if (g->type == GO_PEN) { if (!o) return 16; if (n >= 16) { ((u32 *)o)[0] = g->pstyle; ((u32 *)o)[1] = g->pwidth; ((u32 *)o)[2] = 0; ((u32 *)o)[3] = g->pcol; } return 16; }
    if (g->type == GO_BRUSH) { if (!o) return nx_is32 ? 12 : 16; ((u32 *)o)[0] = g->bstyle; ((u32 *)o)[1] = g->bcol; return nx_is32 ? 12 : 16; }
    return 0;
}
static int WINAPI gd_GetObjectW(u64 h, int n, u8 *o) {
    nx_go *g = go_get(h, 0); if (g && g->type == GO_FONT) { if (!o) return 92; memset(o, 0, MIN(n, 92)); memcpy(o, g->lf, MIN(n, 28)); if (n >= 92) nx_u2w(g->fface, (WCHAR *)(o + 28), 32); return MIN(n, 92); }
    return gd_GetObjectA(h, n, o);
}
static u32 WINAPI gd_GetObjectType(u64 h) { nx_go *g = go_get(h, 0); if (!g) return 0; static const u8 T[] = {0, 1, 2, 6, 7, 8, 3, 5}; return T[g->type]; }
static u32 WINAPI gd_SetTextColor(u64 h, u32 c) { nx_dc *d = dc_get(h); if (!d) return 0xFFFFFFFF; u32 o = d->s.tcol; d->s.tcol = c; return o; }
static u32 WINAPI gd_GetTextColor(u64 h) { nx_dc *d = dc_get(h); return d ? d->s.tcol : 0; }
static u32 WINAPI gd_SetBkColor(u64 h, u32 c) { nx_dc *d = dc_get(h); if (!d) return 0xFFFFFFFF; u32 o = d->s.bkcol; d->s.bkcol = c; return o; }
static u32 WINAPI gd_GetBkColor(u64 h) { nx_dc *d = dc_get(h); return d ? d->s.bkcol : 0; }
static int WINAPI gd_SetBkMode(u64 h, int m) { nx_dc *d = dc_get(h); if (!d) return 0; int o = d->s.bkmode; d->s.bkmode = m; return o; }
static int WINAPI gd_GetBkMode(u64 h) { nx_dc *d = dc_get(h); return d ? d->s.bkmode : 0; }
static int WINAPI gd_SetROP2(u64 h, int m) { nx_dc *d = dc_get(h); if (!d) return 0; int o = d->s.rop2; d->s.rop2 = m; return o; }
static int WINAPI gd_GetROP2(u64 h) { nx_dc *d = dc_get(h); return d ? d->s.rop2 : 0; }
static u32 WINAPI gd_SetTextAlign(u64 h, u32 a) { nx_dc *d = dc_get(h); if (!d) return 0xFFFFFFFF; u32 o = d->s.align; d->s.align = a; return o; }
static u32 WINAPI gd_GetTextAlign(u64 h) { nx_dc *d = dc_get(h); return d ? d->s.align : 0; }
static u32 WINAPI gd_SetDCBrushColor(u64 h, u32 c) { nx_dc *d = dc_get(h); if (!d) return 0; u32 o = d->s.dcb; d->s.dcb = c; return o; }
static u32 WINAPI gd_SetDCPenColor(u64 h, u32 c) { nx_dc *d = dc_get(h); if (!d) return 0; u32 o = d->s.dcp; d->s.dcp = c; return o; }
static int WINAPI gd_SetMapMode(u64 h, int m) { return 1; }
static int WINAPI gd_GetMapMode(u64 h) { return 1; }
static int WINAPI gd_SetStretchBltMode(u64 h, int m) { return 3; }
static int WINAPI gd_SetPolyFillMode(u64 h, int m) { return 1; }
static int WINAPI gd_SetGraphicsMode(u64 h, int m) { return 1; }
static BOOL WINAPI gd_SetBrushOrgEx(u64 h, int x, int y, i32 *o) { if (o) { o[0] = 0; o[1] = 0; } return 1; }
static BOOL WINAPI gd_SetViewportOrgEx(u64 h, int x, int y, i32 *o) { nx_dc *d = dc_get(h); if (!d) return 0; if (o) { o[0] = d->s.vox; o[1] = d->s.voy; } d->s.vox = x; d->s.voy = y; return 1; }
static BOOL WINAPI gd_SetWindowOrgEx(u64 h, int x, int y, i32 *o) { nx_dc *d = dc_get(h); if (!d) return 0; if (o) { o[0] = d->s.wox; o[1] = d->s.woy; } d->s.wox = x; d->s.woy = y; return 1; }
static BOOL WINAPI gd_OffsetViewportOrgEx(u64 h, int x, int y, i32 *o) { nx_dc *d = dc_get(h); if (!d) return 0; if (o) { o[0] = d->s.vox; o[1] = d->s.voy; } d->s.vox += x; d->s.voy += y; return 1; }
static BOOL WINAPI gd_GetViewportOrgEx(u64 h, i32 *o) { nx_dc *d = dc_get(h); if (!d) return 0; o[0] = d->s.vox; o[1] = d->s.voy; return 1; }
static BOOL WINAPI gd_GetWindowOrgEx(u64 h, i32 *o) { nx_dc *d = dc_get(h); if (!d) return 0; o[0] = d->s.wox; o[1] = d->s.woy; return 1; }
static BOOL WINAPI gd_GetCurrentPositionEx(u64 h, i32 *o) { nx_dc *d = dc_get(h); if (!d) return 0; o[0] = d->s.cx; o[1] = d->s.cy; return 1; }
static int WINAPI gd_SaveDC(u64 h) { nx_dc *d = dc_get(h); if (!d || d->nst >= 16) return 0; d->stack[d->nst++] = d->s; return d->nst; }
static BOOL WINAPI gd_RestoreDC(u64 h, int n) { nx_dc *d = dc_get(h); if (!d) return 0; int k = n < 0 ? d->nst + n : n - 1; if (k < 0 || k >= d->nst) return 0; u64 bm = d->s.bmp; d->s = d->stack[k]; d->nst = k; if (d->mem && bm != d->s.bmp) { nx_go *o = go_get(d->s.bmp, GO_BITMAP); if (o) o->sel = 1; } return 1; }
static int WINAPI gd_SelectClipRgn(u64 h, u64 r) { nx_dc *d = dc_get(h); if (!d) return 0; nx_go *o = go_get(r, GO_RGN); if (!o) { d->s.crgn = 0; return 1; } d->s.crgn = 1; d->s.c0 = o->r0; d->s.c1 = o->r1; d->s.c2 = o->r2; d->s.c3 = o->r3; return 2; }
static int WINAPI gd_IntersectClipRect(u64 h, int a, int b, int c, int e) {
    nx_dc *d = dc_get(h); if (!d) return 0; a -= d->s.wox - d->s.vox; c -= d->s.wox - d->s.vox; b -= d->s.woy - d->s.voy; e -= d->s.woy - d->s.voy;
    if (!d->s.crgn) { d->s.crgn = 1; d->s.c0 = a; d->s.c1 = b; d->s.c2 = c; d->s.c3 = e; } else { d->s.c0 = MAX(d->s.c0, a); d->s.c1 = MAX(d->s.c1, b); d->s.c2 = MIN(d->s.c2, c); d->s.c3 = MIN(d->s.c3, e); } return 2;
}
static int WINAPI gd_ExcludeClipRect(u64 h, int a, int b, int c, int e) { return 2; }
static int WINAPI gd_GetClipBox(u64 h, i32 *r) { nx_dc *d = dc_get(h); rc_t x; if (!d || !rc_get(d, &x)) { if (r) { r[0] = r[1] = r[2] = r[3] = 0; } return 1; } r[0] = x.x0 - x.ox; r[1] = x.y0 - x.oy; r[2] = x.x1 - x.ox; r[3] = x.y1 - x.oy; return 2; }
static int WINAPI gd_GetDeviceCaps(u64 h, int i) {
    zsys s; z_sysinfo(&s);
    switch (i) { case 2: return 1; case 4: return s.scr_w * 254 / 960; case 6: return s.scr_h * 254 / 960; case 8: return s.scr_w; case 10: return s.scr_h; case 12: return 32; case 14: return 1;
        case 24: return -1; case 38: return 0x7E99; case 88: case 90: return 96; case 104: return 0; case 108: return 24; case 116: return 60; case 117: case 118: return s.scr_w; }
    return 0;
}

/* ---------- dibujo ---------- */
static BOOL WINAPI gd_MoveToEx(u64 h, int x, int y, i32 *o) { nx_dc *d = dc_get(h); if (!d) return 0; if (o) { o[0] = d->s.cx; o[1] = d->s.cy; } d->s.cx = x; d->s.cy = y; return 1; }
static BOOL WINAPI gd_LineTo(u64 h, int x, int y) {
    nx_dc *d = dc_get(h); if (!d) return 0; rc_t r; nx_go *p = cur_pen(d);
    if (rc_get(d, &r) && p && p->pstyle != 5) line_dev(&r, LX(d->s.cx), LY(d->s.cy), LX(x), LY(y), pen_col(d, p), p->pwidth, p->pwidth > 1 ? 0 : p->pstyle, 0);
    d->s.cx = x; d->s.cy = y; return 1;
}
static BOOL WINAPI gd_Polyline(u64 h, const i32 *pt, int n) { nx_dc *d = dc_get(h); if (!d || n < 2) return 0; int ox = d->s.cx, oy = d->s.cy; gd_MoveToEx(h, pt[0], pt[1], 0); for (int i = 1; i < n; i++) gd_LineTo(h, pt[i * 2], pt[i * 2 + 1]); d->s.cx = ox; d->s.cy = oy; return 1; }
static BOOL WINAPI gd_PolylineTo(u64 h, const i32 *pt, u32 n) { for (u32 i = 0; i < n; i++) gd_LineTo(h, pt[i * 2], pt[i * 2 + 1]); return 1; }
static void poly_fill(rc_t *r, const i32 *pt, int n, u32 c, int winding) {
    int ymin = 1 << 30, ymax = -(1 << 30); for (int i = 0; i < n; i++) { ymin = MIN(ymin, pt[i * 2 + 1] + r->oy); ymax = MAX(ymax, pt[i * 2 + 1] + r->oy); }
    ymin = MAX(ymin, r->y0); ymax = MIN(ymax, r->y1 - 1); int xs[256];
    for (int y = ymin; y <= ymax; y++) { int k = 0; double yc = y + 0.5;
        for (int i = 0; i < n && k < 254; i++) { int j = (i + 1) % n; double y0 = pt[i * 2 + 1] + r->oy, y1 = pt[j * 2 + 1] + r->oy, x0 = pt[i * 2] + r->ox, x1 = pt[j * 2] + r->ox;
            if ((y0 <= yc && y1 > yc) || (y1 <= yc && y0 > yc)) xs[k++] = (int)(x0 + (yc - y0) * (x1 - x0) / (y1 - y0) + 0.5); }
        for (int i = 1; i < k; i++) for (int j = i; j > 0 && xs[j - 1] > xs[j]; j--) { int t = xs[j]; xs[j] = xs[j - 1]; xs[j - 1] = t; }
        for (int i = 0; i + 1 < k; i += 2) rhl(r, xs[i], xs[i + 1], y, c); }
    (void)winding;
}
static void outline(rc_t *r, nx_dc *d, const i32 *pt, int n, int close) {
    nx_go *p = cur_pen(d); if (!p || p->pstyle == 5) return; u32 c = pen_col(d, p);
    for (int i = 0; i + 1 < n + (close ? 1 : 0); i++) { int j = (i + 1) % n; line_dev(r, pt[i * 2] + r->ox, pt[i * 2 + 1] + r->oy, pt[j * 2] + r->ox, pt[j * 2 + 1] + r->oy, c, p->pwidth, p->pwidth > 1 ? 0 : p->pstyle, 1); }
}
static BOOL WINAPI gd_Polygon(u64 h, const i32 *pt, int n) {
    nx_dc *d = dc_get(h); rc_t r; if (!d || n < 2 || !rc_get(d, &r)) return d != 0; nx_go *b = cur_brush(d);
    if (b && b->bstyle != 1) poly_fill(&r, pt, n, brush_col(d, b), 0); outline(&r, d, pt, n, 1); return 1;
}
static BOOL WINAPI gd_PolyPolygon(u64 h, const i32 *pt, const i32 *cnt, int n) { for (int i = 0; i < n; i++) { gd_Polygon(h, pt, cnt[i]); pt += cnt[i] * 2; } return 1; }
static BOOL WINAPI gd_Rectangle(u64 h, int a, int b, int c, int e) {
    nx_dc *d = dc_get(h); rc_t r; if (!d || !rc_get(d, &r)) return d != 0; if (c < a) { int t = a; a = c; c = t; } if (e < b) { int t = b; b = e; e = t; }
    nx_go *br = cur_brush(d), *p = cur_pen(d); int pw = p && p->pstyle != 5 ? p->pwidth : 0;
    if (br && br->bstyle != 1) rfill(&r, LX(a + (pw ? 1 : 0)), LY(b + (pw ? 1 : 0)), LX(c - (pw ? 1 : 0)), LY(e - (pw ? 1 : 0)), brush_col(d, br));
    if (pw) { i32 q[8] = {a, b, c - 1, b, c - 1, e - 1, a, e - 1}; outline(&r, d, q, 4, 1); }
    return 1;
}
static void ellipse_dev(rc_t *r, int x0, int y0, int x1, int y1, int fill, u32 fc, int line, u32 lc, int lw) {
    double cx = (x0 + x1 - 1) / 2.0, cy = (y0 + y1 - 1) / 2.0, a = (x1 - x0) / 2.0, b = (y1 - y0) / 2.0; if (a <= 0 || b <= 0) return;
    for (int y = y0; y < y1; y++) { double dy = (y + 0.5 - (y0 + y1) / 2.0) / b; double t = 1 - dy * dy; if (t < 0) continue; double hw = a * nx_sqrt(t);
        int xa = (int)(cx - hw + 0.5), xb = (int)(cx + hw + 0.5);
        if (fill) rhl(r, xa, xb + 1, y, fc);
        if (line) { double in = a - lw > 0 && b - lw > 0 ? 1 : 0; double dyi = in ? (y + 0.5 - (y0 + y1) / 2.0) / (b - lw) : 2, ti = 1 - dyi * dyi; int ia = ti > 0 ? (int)(cx - (a - lw) * nx_sqrt(ti) + 0.5) : xb + 1, ib = ti > 0 ? (int)(cx + (a - lw) * nx_sqrt(ti) + 0.5) : xb;
            if (ia > xb) { rhl(r, xa, xb + 1, y, lc); } else { rhl(r, xa, ia, y, lc); rhl(r, ib + 1, xb + 1, y, lc); } } }
    (void)cy;
}
static BOOL WINAPI gd_Ellipse(u64 h, int a, int b, int c, int e) {
    nx_dc *d = dc_get(h); rc_t r; if (!d || !rc_get(d, &r)) return d != 0; nx_go *br = cur_brush(d), *p = cur_pen(d);
    ellipse_dev(&r, LX(a), LY(b), LX(c), LY(e), br && br->bstyle != 1, br ? brush_col(d, br) : 0, p && p->pstyle != 5, p ? pen_col(d, p) : 0, p ? p->pwidth : 1); return 1;
}
static BOOL WINAPI gd_RoundRect(u64 h, int a, int b, int c, int e, int w, int ht) {
    nx_dc *d = dc_get(h); rc_t r; if (!d || !rc_get(d, &r)) return d != 0; nx_go *br = cur_brush(d), *p = cur_pen(d);
    int rw = MIN(w / 2, (c - a) / 2), rh = MIN(ht / 2, (e - b) / 2); i32 q[64]; int n = 0;
    for (int k = 0; k < 4; k++) for (int i = 0; i <= 7; i++) { double an = (k * 90 + i * 90.0 / 7) * 3.14159265358979 / 180; double co = m_cos(an), si = m_sin(an);
        int ccx = k == 0 || k == 3 ? c - 1 - rw : a + rw, ccy = k < 2 ? e - 1 - rh : b + rh; q[n++] = ccx + (int)(co * rw + (co < 0 ? -0.5 : 0.5)); q[n++] = ccy + (int)(si * rh + (si < 0 ? -0.5 : 0.5)); }
    if (br && br->bstyle != 1) poly_fill(&r, q, n / 2, brush_col(d, br), 0); if (p && p->pstyle != 5) outline(&r, d, q, n / 2, 1); return 1;
}
static void arc_pts(int a, int b, int c, int e, int xs, int ys, int xe, int ye, i32 *q, int *n, int center) {
    double cx = (a + c) / 2.0, cy = (b + e) / 2.0, rx = (c - a) / 2.0, ry = (e - b) / 2.0; double t0 = x_atan2(-(ys - cy), xs - cx), t1 = x_atan2(-(ye - cy), xe - cx); if (t1 <= t0) t1 += 2 * 3.14159265358979;
    int k = 0; if (center) { q[k++] = (int)cx; q[k++] = (int)cy; } for (int i = 0; i <= 40; i++) { double t = t0 + (t1 - t0) * i / 40; q[k++] = (int)(cx + rx * m_cos(t) + 0.5); q[k++] = (int)(cy - ry * m_sin(t) + 0.5); } *n = k / 2;
}
static BOOL WINAPI gd_Arc(u64 h, int a, int b, int c, int e, int xs, int ys, int xe, int ye) { i32 q[90]; int n; arc_pts(a, b, c, e, xs, ys, xe, ye, q, &n, 0); nx_dc *d = dc_get(h); rc_t r; if (d && rc_get(d, &r)) outline(&r, d, q, n, 0); return 1; }
static BOOL WINAPI gd_Pie(u64 h, int a, int b, int c, int e, int xs, int ys, int xe, int ye) { i32 q[90]; int n; arc_pts(a, b, c, e, xs, ys, xe, ye, q, &n, 1); return gd_Polygon(h, q, n); }
static BOOL WINAPI gd_Chord(u64 h, int a, int b, int c, int e, int xs, int ys, int xe, int ye) { i32 q[90]; int n; arc_pts(a, b, c, e, xs, ys, xe, ye, q, &n, 0); return gd_Polygon(h, q, n); }
static u32 WINAPI gd_SetPixel(u64 h, int x, int y, u32 c) { nx_dc *d = dc_get(h); rc_t r; if (!d || !rc_get(d, &r)) return 0xFFFFFFFF; int sv = r.rop; r.rop = 13; rpx(&r, LX(x), LY(y), rgb(c)); r.rop = sv; return c; }
static BOOL WINAPI gd_SetPixelV(u64 h, int x, int y, u32 c) { return gd_SetPixel(h, x, y, c) != 0xFFFFFFFF; }
static u32 WINAPI gd_GetPixel(u64 h, int x, int y) { nx_dc *d = dc_get(h); rc_t r; if (!d || !rc_get(d, &r)) return 0xFFFFFFFF; int X = LX(x), Y = LY(y); if (X < 0 || Y < 0 || X >= r.w || Y >= r.h) return 0xFFFFFFFF; return cref(r.px[Y * r.w + X]); }
int gdi_fill_rect(u64 h, const i32 *rc, u64 brush) {
    nx_dc *d = dc_get(h); rc_t r; if (!d || !rc_get(d, &r)) return 0; nx_go *b = (u64)brush <= 31 && brush ? go_get(gdi_sysbrush((int)brush - 1), GO_BRUSH) : go_get(brush, GO_BRUSH);
    if (!b || b->bstyle == 1) return 1; int sv = r.rop; r.rop = 13; rfill(&r, LX(rc[0]), LY(rc[1]), LX(rc[2]), LY(rc[3]), brush_col(d, b)); r.rop = sv; return 1;
}
static BOOL WINAPI gd_PatBlt(u64 h, int x, int y, int w, int ht, u32 rop) {
    nx_dc *d = dc_get(h); rc_t r; if (!d || !rc_get(d, &r)) return d != 0; if (w < 0) { x += w; w = -w; } if (ht < 0) { y += ht; ht = -ht; }
    nx_go *b = cur_brush(d); u32 c = b && b->bstyle != 1 ? brush_col(d, b) : 0;
    r.rop = rop == 0x42 ? 1 : rop == 0xFF0062 ? 16 : rop == 0x550009 ? 6 : rop == 0x5A0049 ? 7 : 13; if (rop == 0x42) c = 0; if (rop == 0xFF0062) c = 0xFFFFFF;
    rfill(&r, LX(x), LY(y), LX(x + w), LY(y + ht), c); return 1;
}
/* ---------- texto ---------- */
static nx_go *cur_font(nx_dc *d) { nx_go *f = go_get(d->s.font, GO_FONT); return f ? f : go_get(stock[13], GO_FONT); }
int gdi_font_scale(u64 hf) { nx_go *f = go_get(hf, GO_FONT); return f ? f->fscale : 1; }
static void glyph_dev(rc_t *r, int x, int y, u32 ch, u32 c, int s, nx_go *f) {
    const u8 *g = z_glyph(ch < 32 ? '?' : (int)ch); int bold = f && f->fweight >= 600;
    for (int j = 0; j < 16; j++) { u8 b = g[j]; int sh = f && f->fital ? (15 - j) / 4 : 0; if (!b) continue;
        for (int i = 0; i < 8; i++) if (b & (0x80 >> i)) for (int yy = 0; yy < s; yy++) for (int xx = 0; xx < s + bold; xx++) rpx(r, x + (i + sh) * s + xx, y + j * s + yy, c); }
}
static int text_w(const u32 *t, int n, int s) { (void)t; return n * 8 * s; }
/* dibuja n caracteres (unicode) en x, y logicos respetando alineacion, fondo y modo; devuelve el ancho */
int gdi_text(u64 h, int x, int y, const u32 *t, int n, const i32 *opaque_rc, int clip_rc) {
    nx_dc *d = dc_get(h); rc_t r; if (!d || !rc_get(d, &r)) return 0; nx_go *f = cur_font(d); int s = f->fscale, tw = text_w(t, n, s), th = 16 * s;
    if (d->s.align & 1) { x = d->s.cx; y = d->s.cy; }
    int ha = d->s.align & 6, va = d->s.align & 24; if (ha == 6) x -= tw / 2; else if (ha == 2) x -= tw; if (va == 8) y -= th; else if (va == 24) y -= 12 * s;
    int sv = r.rop; r.rop = 13;
    if (opaque_rc) rfill(&r, LX(opaque_rc[0]), LY(opaque_rc[1]), LX(opaque_rc[2]), LY(opaque_rc[3]), rgb(d->s.bkcol));
    if (clip_rc && opaque_rc) { r.x0 = MAX(r.x0, LX(opaque_rc[0])); r.y0 = MAX(r.y0, LY(opaque_rc[1])); r.x1 = MIN(r.x1, LX(opaque_rc[2])); r.y1 = MIN(r.y1, LY(opaque_rc[3])); }
    if (d->s.bkmode == 2 && !opaque_rc) rfill(&r, LX(x), LY(y), LX(x + tw), LY(y + th), rgb(d->s.bkcol));
    u32 c = rgb(d->s.tcol);
    for (int i = 0; i < n; i++) glyph_dev(&r, LX(x + i * 8 * s), LY(y), t[i], c, s, f);
    if (f->funder) rfill(&r, LX(x), LY(y + 15 * s), LX(x + tw), LY(y + 15 * s + s), c);
    if (f->fstrike) rfill(&r, LX(x), LY(y + 8 * s), LX(x + tw), LY(y + 8 * s + s), c);
    r.rop = sv; if (d->s.align & 1) d->s.cx += tw; return tw;
}
static int a2u32(const char *s, int n, u32 *o, int cap) { int k = 0; for (int i = 0; (n < 0 ? s[i] : i < n) && k < cap; i++) o[k++] = cp_to_uni(nx_acp, s[i]); return k; }
static int w2u32(const WCHAR *s, int n, u32 *o, int cap) { int k = 0; for (int i = 0; (n < 0 ? s[i] : i < n) && k < cap; i++) o[k++] = s[i]; return k; }
static BOOL WINAPI gd_TextOutA(u64 h, int x, int y, const char *s, int n) { u32 t[1024]; int k = a2u32(s, n, t, 1024); gdi_text(h, x, y, t, k, 0, 0); return 1; }
static BOOL WINAPI gd_TextOutW(u64 h, int x, int y, const WCHAR *s, int n) { u32 t[1024]; int k = w2u32(s, n, t, 1024); gdi_text(h, x, y, t, k, 0, 0); return 1; }
static BOOL WINAPI gd_ExtTextOutA(u64 h, int x, int y, u32 o, const i32 *rc, const char *s, u32 n, const i32 *dx) { u32 t[1024]; int k = s ? a2u32(s, n, t, 1024) : 0; gdi_text(h, x, y, t, k, (o & 2) && rc ? rc : 0, (o & 4) && rc); return 1; }
static BOOL WINAPI gd_ExtTextOutW(u64 h, int x, int y, u32 o, const i32 *rc, const WCHAR *s, u32 n, const i32 *dx) { u32 t[1024]; int k = s ? ((o & 16) ? 0 : w2u32(s, n, t, 1024)) : 0; gdi_text(h, x, y, t, k, (o & 2) && rc ? rc : 0, (o & 4) && rc); return 1; }
static BOOL WINAPI gd_GetTextExtentPoint32A(u64 h, const char *s, int n, i32 *sz) { nx_dc *d = dc_get(h); int sc = d ? cur_font(d)->fscale : 1; sz[0] = n * 8 * sc; sz[1] = 16 * sc; return 1; }
static BOOL WINAPI gd_GetTextExtentPoint32W(u64 h, const WCHAR *s, int n, i32 *sz) { return gd_GetTextExtentPoint32A(h, 0, n, sz); }
static BOOL WINAPI gd_GetTextExtentExPointW(u64 h, const WCHAR *s, int n, int max, int *fit, i32 *dx, i32 *sz) { nx_dc *d = dc_get(h); int sc = d ? cur_font(d)->fscale : 1; if (fit) *fit = max / (8 * sc) < n ? max / (8 * sc) : n; if (dx) for (int i = 0; i < n; i++) dx[i] = (i + 1) * 8 * sc; sz[0] = n * 8 * sc; sz[1] = 16 * sc; return 1; }
static BOOL text_metrics(u64 h, u8 *tm, int wide) {
    nx_dc *d = dc_get(h); int s = d ? cur_font(d)->fscale : 1; nx_go *f = d ? cur_font(d) : 0; memset(tm, 0, wide ? 60 : 56); i32 *q = (i32 *)tm;
    q[0] = 16 * s; q[1] = 12 * s; q[2] = 4 * s; q[3] = 0; q[4] = 0; q[5] = 8 * s; q[6] = 8 * s; q[7] = f ? MAX(f->fweight, 400) : 400; q[8] = 0; q[9] = 96; q[10] = 96;
    u8 *c = tm + 44; if (wide) { ((u16 *)c)[0] = 32; ((u16 *)c)[1] = 0xFFFD; ((u16 *)c)[2] = '?'; ((u16 *)c)[3] = ' '; c += 8; } else { c[0] = 32; c[1] = 255; c[2] = '?'; c[3] = ' '; c += 4; }
    c[0] = f ? f->fital : 0; c[1] = f ? f->funder : 0; c[2] = f ? f->fstrike : 0; c[3] = 0x30; c[4] = 0; return 1;
}
static BOOL WINAPI gd_GetTextMetricsA(u64 h, u8 *tm) { return text_metrics(h, tm, 0); }
static BOOL WINAPI gd_GetTextMetricsW(u64 h, u8 *tm) { return text_metrics(h, tm, 1); }
static BOOL WINAPI gd_GetCharWidth32A(u64 h, u32 a, u32 b, i32 *o) { nx_dc *d = dc_get(h); int s = d ? cur_font(d)->fscale : 1; for (u32 i = a; i <= b; i++) o[i - a] = 8 * s; return 1; }
static int WINAPI gd_GetTextFaceA(u64 h, int n, char *b) { const char *f = "Fixedsys"; if (b && n) strncpy0(b, f, n); return strlen(f) + 1; }
static int WINAPI gd_GetTextFaceW(u64 h, int n, WCHAR *b) { if (b && n) nx_u2w("Fixedsys", b, n); return 9; }
static int WINAPI gd_SetTextCharacterExtra(u64 h, int e) { return 0; }
static int WINAPI gd_AddFontResourceA(const char *f) { return 1; }
static int WINAPI gd_EnumFontFamiliesExA(u64 h, void *lf, u64 cb, u64 lp, u32 f) { return 1; }
/* ---------- copias de bloques ---------- */
static u32 rop3(u32 rop, u32 s, u32 d, u32 p) {
    switch (rop) { case 0xCC0020: return s; case 0xEE0086: return s | d; case 0x8800C6: return s & d; case 0x660046: return s ^ d; case 0x330008: return ~s & 0xFFFFFF; case 0x440328: return s & ~d & 0xFFFFFF;
        case 0x1100A6: return ~(s | d) & 0xFFFFFF; case 0xBB0226: return (~s & 0xFFFFFF) | d; case 0x42: return 0; case 0xFF0062: return 0xFFFFFF; case 0x550009: return ~d & 0xFFFFFF; case 0xF00021: return p;
        case 0x5A0049: return p ^ d; case 0xC000CA: return s & p; case 0xFB0A09: return p | (~s & 0xFFFFFF) | d; case 0xAA0029: return d; }
    return s;
}
static int src_surface(u64 hdc, u32 **px, int *w, int *h, int *ox, int *oy) {
    nx_dc *d = dc_get(hdc); if (!d) return 0;
    if (d->mem) { nx_go *b = go_get(d->s.bmp, GO_BITMAP); if (!b || !b->px) return 0; if (b->dib && (u8 *)b->px != b->bits) dib_sync_in(b); *px = b->px; *w = b->bw; *h = b->bh; *ox = d->s.vox - d->s.wox; *oy = d->s.voy - d->s.woy; return 1; }
    int x0, y0, x1, y1; if (!u32_dc_target(d->hwnd, d->client, px, w, h, ox, oy, &x0, &y0, &x1, &y1)) return 0; *ox += d->s.vox - d->s.wox; *oy += d->s.voy - d->s.woy; return 1;
}
static BOOL stretch(u64 dst, int xd, int yd, int wd, int hd, u64 srcdc, int xs, int ys, int ws, int hs, u32 rop) {
    nx_dc *d = dc_get(dst); rc_t r; if (!d || !rc_get(d, &r)) return d != 0;
    nx_go *br = cur_brush(d); u32 pat = br && br->bstyle != 1 ? brush_col(d, br) : 0;
    u32 *sp = 0; int sw = 0, sh = 0, sox = 0, soy = 0; int need = ((rop >> 2) ^ rop) & 0x330000; (void)need;
    if (srcdc && !src_surface(srcdc, &sp, &sw, &sh, &sox, &soy)) return 0;
    if (!wd || !hd) return 1; int fx = wd < 0, fy = hd < 0; if (fx) { xd += wd; wd = -wd; } if (fy) { yd += hd; hd = -hd; }
    u32 *copy = 0; if (sp == r.px && srcdc) { copy = nx_alloc((u64)sw * sh * 4); memcpy(copy, sp, (u64)sw * sh * 4); sp = copy; }
    for (int y = 0; y < hd; y++) { int DY = LY(yd + y); if (DY < r.y0 || DY >= r.y1) continue;
        int sy = ys + (int)((i64)(fy ? hd - 1 - y : y) * hs / hd) + soy;
        for (int x = 0; x < wd; x++) { int DX = LX(xd + x); if (DX < r.x0 || DX >= r.x1) continue;
            u32 s = 0; if (sp) { int sx = xs + (int)((i64)(fx ? wd - 1 - x : x) * ws / wd) + sox; if (sx < 0 || sy < 0 || sx >= sw || sy >= sh) continue; s = sp[sy * sw + sx]; }
            u32 *dp = r.px + DY * r.w + DX; *dp = rop3(rop, s, *dp, pat); } }
    if (copy) nx_free(copy); return 1;
}
static BOOL WINAPI gd_BitBlt(u64 d, int x, int y, int w, int h, u64 s, int xs, int ys, u32 rop) { return stretch(d, x, y, w, h, s, xs, ys, w, h, rop); }
static BOOL WINAPI gd_StretchBlt(u64 d, int x, int y, int w, int h, u64 s, int xs, int ys, int ws, int hs, u32 rop) { return stretch(d, x, y, w, h, s, xs, ys, ws, hs, rop); }
static BOOL WINAPI gd_TransparentBlt(u64 d, int x, int y, int w, int h, u64 s, int xs, int ys, int ws, int hs, u32 key) {
    nx_dc *dd = dc_get(d); rc_t r; if (!dd || !rc_get(dd, &r)) return 0; u32 *sp; int sw, sh, sox, soy; if (!src_surface(s, &sp, &sw, &sh, &sox, &soy)) return 0; u32 k = rgb(key);
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) { int sx = xs + i * ws / w + sox, sy = ys + j * hs / h + soy; if (sx < 0 || sy < 0 || sx >= sw || sy >= sh) continue; u32 c = sp[sy * sw + sx]; if (c != k) rpx(&r, LX(x + i), LY(y + j), c); }
    return 1;
}
static BOOL WINAPI gd_MaskBlt(u64 d, int x, int y, int w, int h, u64 s, int xs, int ys, u64 m, int xm, int ym, u32 rop) { return stretch(d, x, y, w, h, s, xs, ys, w, h, 0xCC0020); }
static int dib_blit(u64 hdc, int xd, int yd, int wd, int hd, int xs, int ys, int ws, int hs, const u8 *bits, const u8 *bmi, u32 rop) {
    nx_dc *d = dc_get(hdc); rc_t r; if (!d || !bits || !bmi || !rc_get(d, &r)) return 0;
    int w, h, bpp; u32 pal[256] = {0}, m[3]; bmi_info(bmi, &w, &h, &bpp, pal, m); int bu = h > 0; if (h < 0) h = -h; if (w <= 0 || h <= 0) return 0;
    u32 *t = nx_alloc((u64)w * h * 4); conv_in(t, w, h, bits, bpp, bu, pal, m, 0);
    if (!wd || !hd || !ws || !hs) { nx_free(t); return 0; } int fx = wd < 0, fy = hd < 0; if (fx) { xd += wd; wd = -wd; } if (fy) { yd += hd; hd = -hd; }
    for (int y = 0; y < hd; y++) { int DY = LY(yd + y); if (DY < r.y0 || DY >= r.y1) continue; int sy = ys + (int)((i64)(fy ? hd - 1 - y : y) * hs / hd); if (sy < 0 || sy >= h) continue;
        u32 *drow = r.px + DY * r.w, *srow = t + (u64)sy * w;
        for (int x = 0; x < wd; x++) { int DX = LX(xd + x); if (DX < r.x0 || DX >= r.x1) continue; int sx = xs + (int)((i64)(fx ? wd - 1 - x : x) * ws / wd); if (sx < 0 || sx >= w) continue;
            drow[DX] = rop == 0xCC0020 ? srow[sx] : rop3(rop, srow[sx], drow[DX], 0); } }
    nx_free(t); return hd;
}
static int WINAPI gd_StretchDIBits(u64 h, int xd, int yd, int wd, int hd, int xs, int ys, int ws, int hs, const u8 *bits, const u8 *bmi, u32 u, u32 rop) {
    int w, hh, b; u32 p[256], m[3]; bmi_info(bmi, &w, &hh, &b, p, m); return dib_blit(h, xd, yd, wd, hd, xs, hh > 0 ? (hh - ys - hs) : ys, ws, hs, bits, bmi, rop);
}
static int WINAPI gd_SetDIBitsToDevice(u64 h, int xd, int yd, u32 w, u32 ht, int xs, int ys, u32 start, u32 n, const u8 *bits, const u8 *bmi, u32 u) {
    int bw, bh, b; u32 p[256], m[3]; bmi_info(bmi, &bw, &bh, &b, p, m); return dib_blit(h, xd, yd, w, ht, xs, bh > 0 ? (bh - ys - (int)ht) : ys, w, ht, bits, bmi, 0xCC0020);
}
static BOOL WINAPI gd_GdiFlush(void) { return 1; }
static BOOL WINAPI gd_InvertRect(u64 h, const i32 *rc) { nx_dc *d = dc_get(h); rc_t r; if (!d || !rc_get(d, &r)) return 0; r.rop = 6; rfill(&r, LX(rc[0]), LY(rc[1]), LX(rc[2]), LY(rc[3]), 0); return 1; }
static BOOL WINAPI gd_FrameRect(u64 h, const i32 *rc, u64 br) { i32 t[4] = {rc[0], rc[1], rc[2], rc[1] + 1}; gdi_fill_rect(h, t, br); t[1] = rc[3] - 1; t[3] = rc[3]; gdi_fill_rect(h, t, br); i32 l[4] = {rc[0], rc[1], rc[0] + 1, rc[3]}; gdi_fill_rect(h, l, br); l[0] = rc[2] - 1; l[2] = rc[2]; gdi_fill_rect(h, l, br); return 1; }
static BOOL WINAPI gd_FillRgn(u64 h, u64 rg, u64 br) { nx_go *o = go_get(rg, GO_RGN); if (!o) return 0; i32 t[4] = {o->r0, o->r1, o->r2, o->r3}; return gdi_fill_rect(h, t, br); }
static BOOL WINAPI gd_PaintRgn(u64 h, u64 rg) { nx_dc *d = dc_get(h); return d ? gd_FillRgn(h, rg, d->s.brush) : 0; }
static BOOL WINAPI gd_GradientFill(u64 h, u8 *v, u32 nv, void *m, u32 nm, u32 mode) {
    if (nv < 2) return 0; i32 x0 = *(i32 *)v, y0 = *(i32 *)(v + 4), x1 = *(i32 *)(v + 16), y1 = *(i32 *)(v + 20); u16 *c0 = (u16 *)(v + 8), *c1 = (u16 *)(v + 24);
    nx_dc *d = dc_get(h); rc_t r; if (!d || !rc_get(d, &r)) return 0; int horiz = mode == 0, n = horiz ? x1 - x0 : y1 - y0; if (n <= 0) return 1;
    for (int i = 0; i < n; i++) { u32 cr = (c0[0] + (c1[0] - c0[0]) * i / n) >> 8, cg = (c0[1] + (c1[1] - c0[1]) * i / n) >> 8, cb = (c0[2] + (c1[2] - c0[2]) * i / n) >> 8; u32 c = cr << 16 | cg << 8 | cb;
        if (horiz) rfill(&r, LX(x0 + i), LY(y0), LX(x0 + i + 1), LY(y1), c); else rfill(&r, LX(x0), LY(y0 + i), LX(x1), LY(y0 + i + 1), c); }
    return 1;
}
