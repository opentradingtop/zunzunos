/* Codec de pantalla del escritorio remoto: la pantalla se parte en mosaicos de 64x64; solo se mandan los que
   cambiaron, juntando los seguidos de una misma fila que se codifican igual. Cada rectangulo va:
     0 liso      un color
     1 paleta    hasta 256 colores + indices de 1, 2, 4 u 8 bits comprimidos con LZ (texto, ventanas, iconos)
     2 color     sin perdida: los tres planos (R, G, B) como diferencia con el pixel de la izquierda, con LZ
     3 JPEG      con perdida, para fotos y video (calidad 1 y 2); cuando la zona se queda quieta se vuelve a
                 mandar sin perdida, para que el texto no quede borroso
   Cuadro: u32 numero, u16 rectangulos, y por cada uno u16 x, y, an, al, u8 tipo, u32 largo, datos. */
#define CT_SOLID 0
#define CT_PAL 1
#define CT_RGB 2
#define CT_JPEG 3
#define REFINE_AFTER 6        /* llamadas sin cambios antes de repasar sin perdida un mosaico mandado con JPEG */

int zenc_init(zenc_t *e, int w, int h) {
    memset(e, 0, sizeof *e); e->w = w; e->h = h; e->tw = (w + ZZR_TILE - 1) / ZZR_TILE; e->th = (h + ZZR_TILE - 1) / ZZR_TILE;
    e->prev = calloc((long)w * h, 4); e->lossy = calloc(e->tw * e->th, 1); e->still = calloc(e->tw * e->th, 1);
    if (!e->prev || !e->lossy || !e->still) { zenc_free(e); return -1; }
    e->frame = 0; zenc_reset(e); return 0; }
void zenc_free(zenc_t *e) { free(e->prev); free(e->lossy); free(e->still); e->prev = 0; e->lossy = e->still = 0; }
void zenc_reset(zenc_t *e) { e->frame |= 0x80000000u; }   /* marca: el proximo cuadro va entero */

/* colores distintos de una zona (hasta 257: mas ya no importa) */
typedef struct { u32 k[512]; u8 u[512]; int n; u32 list[257]; } cset_t;
static void cs_clear(cset_t *c) { memset(c->u, 0, sizeof c->u); c->n = 0; }
static int cs_add(cset_t *c, u32 v) {
    u32 h = (v * 2654435761u) >> 23;
    for (;;) { if (!c->u[h]) { if (c->n >= 257) return 257; c->u[h] = 1; c->k[h] = v; c->list[c->n++] = v; return c->n; } if (c->k[h] == v) return c->n; h = (h + 1) & 511; } }
static int cs_index(const cset_t *c, u32 v) { u32 h = (v * 2654435761u) >> 23; for (;;) { if (c->k[h] == v) return h; h = (h + 1) & 511; } }
static int tile_colors(const u32 *s, int stride, int w, int h, cset_t *c) {
    cs_clear(c); u32 last = s[0] ^ 1;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { u32 v = s[y * stride + x] & 0xFFFFFF; if (v == last) continue; last = v; if (cs_add(c, v) > 256) return 257; }
    return c->n; }

static void rect_head(zb_t *o, int x, int y, int w, int h, int t, long len) { zb_u16(o, x); zb_u16(o, y); zb_u16(o, w); zb_u16(o, h); zb_u8(o, t); zb_u32(o, (u32)len); }
static void put_lz(zb_t *o, const u8 *raw, long n) { if (zb_need(o, zlz_bound(n))) return; o->n += zlz_pack(raw, n, o->p + o->n); }

static void enc_pal(zb_t *o, const u32 *s, int stride, int x, int y, int w, int h, cset_t *c) {
    int n = c->n, bits = n <= 2 ? 1 : n <= 4 ? 2 : n <= 16 ? 4 : 8, rowb = (w * bits + 7) / 8;
    u8 *raw = calloc((long)rowb * h, 1); if (!raw) return;
    static u8 idx[512]; for (int i = 0; i < n; i++) idx[cs_index(c, c->list[i])] = i;
    for (int j = 0; j < h; j++) { u8 *r = raw + (long)j * rowb; const u32 *p = s + (long)(y + j) * stride + x;
        for (int i = 0; i < w; i++) { int k = idx[cs_index(c, p[i] & 0xFFFFFF)]; r[i * bits / 8] |= k << (8 - bits - (i * bits) % 8); } }
    long at = o->n; rect_head(o, x, y, w, h, CT_PAL, 0); long st = o->n;
    zb_u16(o, n); for (int i = 0; i < n; i++) { u32 v = c->list[i]; zb_u8(o, v >> 16); zb_u8(o, v >> 8); zb_u8(o, v); }
    put_lz(o, raw, (long)rowb * h); free(raw); zp32(o->p + at + 9, (u32)(o->n - st)); }
static void enc_rgb(zb_t *o, const u32 *s, int stride, int x, int y, int w, int h) {
    long np = (long)w * h; u8 *raw = malloc(np * 3); if (!raw) return;
    for (int j = 0; j < h; j++) { const u32 *p = s + (long)(y + j) * stride + x; u32 l = 0;
        for (int i = 0; i < w; i++) { u32 v = p[i]; long k = (long)j * w + i;
            raw[k] = (u8)((v >> 16) - (l >> 16)); raw[np + k] = (u8)((v >> 8) - (l >> 8)); raw[2 * np + k] = (u8)(v - l); l = v; } }
    long at = o->n; rect_head(o, x, y, w, h, CT_RGB, 0); long st = o->n; put_lz(o, raw, np * 3); free(raw); zp32(o->p + at + 9, (u32)(o->n - st)); }
static int enc_jpeg(zb_t *o, const u32 *s, int stride, int x, int y, int w, int h, int q) {
    u32 *tmp = malloc((long)w * h * 4); if (!tmp) return -1;
    for (int j = 0; j < h; j++) memcpy(tmp + (long)j * w, s + (long)(y + j) * stride + x, w * 4);
    u8 *jp = 0; long n = zzr_jpeg_enc(tmp, w, h, q, &jp); free(tmp); if (n <= 0) { free(jp); return -1; }
    rect_head(o, x, y, w, h, CT_JPEG, n); zb_put(o, jp, n); free(jp); return 0; }

int zenc_frame(zenc_t *e, const u32 *scr, int quality, zb_t *out, zstat_t *st) {
    int full = (e->frame & 0x80000000u) != 0; e->frame = (e->frame & 0x7FFFFFFF) + 1;
    int nt = e->tw * e->th; u8 *cls = malloc(nt); u32 *solid = malloc(nt * 4); if (!cls || !solid) { free(cls); free(solid); return -1; }
    static cset_t cs, cs2;
    /* 1) que mosaicos cambiaron y de que clase son: 0 nada, 1 liso, 2 paleta, 3 foto, 4 foto que se repasa sin perdida */
    for (int ty = 0; ty < e->th; ty++) for (int tx = 0; tx < e->tw; tx++) {
        int t = ty * e->tw + tx, x0 = tx * ZZR_TILE, y0 = ty * ZZR_TILE, w = MIN(ZZR_TILE, e->w - x0), h = MIN(ZZR_TILE, e->h - y0), ch = full;
        for (int j = 0; j < h && !ch; j++) ch = memcmp(scr + (long)(y0 + j) * e->w + x0, e->prev + (long)(y0 + j) * e->w + x0, w * 4) != 0;
        int refine = 0; if (!ch) { if (e->still[t] < 255) e->still[t]++; if (e->lossy[t] && e->still[t] >= REFINE_AFTER) refine = 1; else { cls[t] = 0; continue; } }
        else e->still[t] = 0;
        int nc = tile_colors(scr + (long)y0 * e->w + x0, e->w, w, h, &cs);
        cls[t] = nc == 1 ? 1 : nc <= 256 ? 2 : quality && !refine ? 3 : 4; if (nc == 1) solid[t] = cs.list[0];
    }
    /* 2) rectangulos: mosaicos seguidos de una fila con la misma clase (y el mismo color o una paleta comun) */
    long at = out->n; zb_u32(out, e->frame); zb_u16(out, 0); int nr = 0;
    for (int ty = 0; ty < e->th; ty++) for (int tx = 0; tx < e->tw; ) {
        int t = ty * e->tw + tx, c = cls[t]; if (!c) { tx++; continue; }
        int x0 = tx * ZZR_TILE, y0 = ty * ZZR_TILE, h = MIN(ZZR_TILE, e->h - y0), tx1 = tx + 1;
        if (c == 2) { tile_colors(scr + (long)y0 * e->w + x0, e->w, MIN(ZZR_TILE, e->w - x0), h, &cs); }
        while (tx1 < e->tw && cls[ty * e->tw + tx1] == c) {
            int t1 = ty * e->tw + tx1;
            if (c == 1 && solid[t1] != solid[t]) break;
            if (c == 2) { int xx = tx1 * ZZR_TILE; cs2 = cs; int nc = 0; for (int j = 0; j < h && nc <= 256; j++) for (int i = 0; i < MIN(ZZR_TILE, e->w - xx) && nc <= 256; i++) nc = cs_add(&cs2, scr[(long)(y0 + j) * e->w + xx + i] & 0xFFFFFF); if (nc > 256) break; cs = cs2; }
            tx1++; }
        int w = MIN(tx1 * ZZR_TILE, e->w) - x0;
        if (c == 1) { rect_head(out, x0, y0, w, h, CT_SOLID, 4); zb_u32(out, solid[t]); if (st) st->solid++; }
        else if (c == 2) { enc_pal(out, scr, e->w, x0, y0, w, h, &cs); if (st) st->pal++; }
        else if (c == 3 && !enc_jpeg(out, scr, e->w, x0, y0, w, h, quality == 1 ? 80 : 55)) { if (st) st->jpeg++; }
        else { enc_rgb(out, scr, e->w, x0, y0, w, h); if (st) st->rgb++; c = 4; }
        for (int k = tx; k < tx1; k++) e->lossy[ty * e->tw + k] = c == 3;
        for (int j = 0; j < h; j++) memcpy(e->prev + (long)(y0 + j) * e->w + x0, scr + (long)(y0 + j) * e->w + x0, w * 4);
        nr++; tx = tx1;
    }
    free(cls); free(solid);
    if (nr > 65535) return -1; zp16(out->p + at + 4, nr);
    if (!nr) out->n = at;
    if (st) { st->rects = nr; st->bytes_in += (long)e->w * e->h * 4; st->bytes_out += out->n - at; }
    return nr; }

long zdec_frame(const u8 *d, long n, u32 *fb, int W, int H, int *dirty) {
    if (n < 6) return -1; u32 fr = zg32(d); int nr = zg16(d + 4); const u8 *p = d + 6, *e = d + n;
    int x0 = W, y0 = H, x1 = 0, y1 = 0; u8 *raw = 0; long rcap = 0;
    for (int r = 0; r < nr; r++) {
        if (e - p < 13) goto bad; int x = zg16(p), y = zg16(p + 2), w = zg16(p + 4), h = zg16(p + 6), t = p[8]; long len = zg32(p + 9); p += 13;
        if (len > e - p || !w || !h || x + w > W || y + h > H) goto bad;
        const u8 *q = p; p += len;
        if (t == CT_SOLID) { if (len < 4) goto bad; u32 v = zg32(q) & 0xFFFFFF; for (int j = 0; j < h; j++) { u32 *o = fb + (long)(y + j) * W + x; for (int i = 0; i < w; i++) o[i] = v; } }
        else if (t == CT_PAL) {
            if (len < 2) goto bad; int nc = zg16(q); if (!nc || nc > 256 || len < 2 + nc * 3) goto bad; u32 pal[256];
            for (int i = 0; i < nc; i++) pal[i] = (u32)q[2 + i * 3] << 16 | (u32)q[3 + i * 3] << 8 | q[4 + i * 3];
            int bits = nc <= 2 ? 1 : nc <= 4 ? 2 : nc <= 16 ? 4 : 8, rowb = (w * bits + 7) / 8; long need = (long)rowb * h;
            if (need > rcap) { free(raw); raw = malloc(need); rcap = need; if (!raw) goto bad; }
            if (zlz_unpack(q + 2 + nc * 3, len - 2 - nc * 3, raw, need) != need) goto bad;
            for (int j = 0; j < h; j++) { const u8 *rr = raw + (long)j * rowb; u32 *o = fb + (long)(y + j) * W + x;
                for (int i = 0; i < w; i++) { int k = rr[i * bits / 8] >> (8 - bits - (i * bits) % 8) & ((1 << bits) - 1); if (k >= nc) goto bad; o[i] = pal[k]; } } }
        else if (t == CT_RGB) {
            long np = (long)w * h, need = np * 3; if (need > rcap) { free(raw); raw = malloc(need); rcap = need; if (!raw) goto bad; }
            if (zlz_unpack(q, len, raw, need) != need) goto bad;
            for (int j = 0; j < h; j++) { u32 *o = fb + (long)(y + j) * W + x; u8 R = 0, G = 0, B = 0;
                for (int i = 0; i < w; i++) { long k = (long)j * w + i; R += raw[k]; G += raw[np + k]; B += raw[2 * np + k]; o[i] = (u32)R << 16 | (u32)G << 8 | B; } } }
        else if (t == CT_JPEG) {
            u32 *img = 0; int iw = 0, ih = 0; if (zzr_jpeg_dec(q, len, &img, &iw, &ih) || iw != w || ih != h) { free(img); goto bad; }
            for (int j = 0; j < h; j++) { u32 *o = fb + (long)(y + j) * W + x; const u32 *s = img + (long)j * w; for (int i = 0; i < w; i++) o[i] = s[i] & 0xFFFFFF; }
            free(img); }
        else goto bad;
        x0 = MIN(x0, x); y0 = MIN(y0, y); x1 = MAX(x1, x + w); y1 = MAX(y1, y + h);
    }
    free(raw);
    if (dirty) { dirty[0] = x0; dirty[1] = y0; dirty[2] = x1; dirty[3] = y1; }
    return fr;
bad: free(raw); return -1; }
