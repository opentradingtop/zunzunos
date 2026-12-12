/* Polen: servidor Wayland propio. Cada ventana de un programa de Linux es una ventana normal de ZunzunOS.
   Protocolos: wl_compositor, wl_subcompositor, wl_shm, wl_seat (raton y teclado), wl_output, wl_data_device (portapapeles y
   arrastrar), xdg_shell, wp_viewporter y la decoracion de KDE (para que GTK deje el marco a ZunzunOS).
   Los programas pintan en memoria compartida (wl_shm); aqui se juntan las capas de cada ventana y se copian a su lienzo. */
enum { T_NONE, T_DISPLAY, T_REGISTRY, T_CALLBACK, T_COMP, T_SHM, T_POOL, T_BUFFER, T_SURF, T_REGION, T_SEAT, T_POINTER, T_KEYB, T_TOUCH, T_OUTPUT, T_SUBCOMP, T_SUBSURF, T_WMBASE, T_POSIT, T_XSURF, T_TOP, T_POPUP, T_DDM, T_DSRC, T_DDEV, T_DOFFER, T_KDM, T_KDEC, T_VPORTER, T_VPORT };
static const struct { const char *n; int t, v; } GLOB[] = {{"wl_compositor", T_COMP, 4}, {"wl_subcompositor", T_SUBCOMP, 1}, {"wl_shm", T_SHM, 1}, {"wl_seat", T_SEAT, 5}, {"wl_output", T_OUTPUT, 2}, {"xdg_wm_base", T_WMBASE, 3}, {"wl_data_device_manager", T_DDM, 3}, {"wp_viewporter", T_VPORTER, 1}, {"org_kde_kwin_server_decoration_manager", T_KDM, 1}};
#define NGLOB (int)(sizeof GLOB / sizeof GLOB[0])
typedef struct cl cl_t; typedef struct surf surf_t; typedef struct xs xs_t;
typedef struct { int type, ver; void *p; } obj_t;
typedef struct { u8 *p; long n; int refs, fd; } pool_t;
typedef struct { pool_t *pl; int off, w, h, stride, fmt, refs, dead; cl_t *c; u32 id; } buf_t;
typedef struct { int n, refs; struct { int x, y, w, h, sub; } r[32]; } region_t;
typedef struct { int x0, y0, x1, y1; } box_t;
#define NDMG 12
typedef struct { int has, bufd, newbuf, dx, dy, nd, setin, setop, vp; buf_t *buf; box_t d[NDMG]; region_t *in, *op; u32 cb[16]; int ncb; int sx, sy, sw, sh, dw, dh; } state_t;   /* lo que se prepara hasta el commit */
struct surf { cl_t *c; u32 id; surf_t *next; buf_t *buf; int w, h; region_t *in, *op; int role; state_t p, k; int scale, ident; int vsx, vsy, vsw, vsh, vdw, vdh;
    surf_t *par; int x, y, nx, ny, npos, sync; surf_t *kid[24]; int nkid; int self;   /* subcapas en orden; las de indice < self van debajo */
    u32 cb[32]; int ncb; xs_t *xs; int out; };
enum { R_NONE, R_TOP, R_POPUP, R_SUB, R_CURSOR, R_ICON };
typedef struct { int w, h, ax, ay, aw, ah, anchor, grav, adj, ox, oy; } posit_t;
struct xs { surf_t *s; u32 id, rid; xs_t *par, *next; int top, geo, nx, ny, nw, nh, gx, gy, gw, gh, mapped, conf; zwin *w; int px, py, pw, ph, grab; char title[200]; int wantmax, full, active, nocur, minw, minh; box_t d[NDMG]; int nd; };
typedef struct { cl_t *c; u32 id; char *mime[24]; int nm, acts, act; } src_t;
typedef struct { cl_t *c; u32 id; src_t *src; int dnd, acts, pref, act, acc; } offer_t;
struct cl { int fd, pid, dead; cl_t *next; obj_t *ob, *so; int nob, nso; u8 *in; int nin; int ifd[64], nifd; u8 *out; int nout, cout; int ofd[64], nofd; u32 ptr[8], kbd[8], dev[8]; int nptr, nkbd, ndev; u32 outp[8]; int noutp; };
static cl_t *cls; static surf_t *surfs; static xs_t *xss; static int lfd = -1, evfd = -1, scrw, scrh; static u32 serial = 1;
static surf_t *pf, *kf; static int pbtn, pwin, pmx, pmy;   /* foco del raton y del teclado */
static int mdep = -1, mlock; static u8 kdown[256]; static int layout = -1;
static surf_t *cur_s; static int cur_hx, cur_hy, cur_hide, cur_set;
static src_t *sel; static i64 sel_gen = -1; static xs_t *kwin, *mvx; static int mvox, mvoy;
static struct { int on; src_t *src; surf_t *org, *icon, *over; cl_t *c; offer_t *of; int ax, ay; } dnd;
static struct { int fd; char *b; long n, o; } wr[16]; static int nwr; static struct { int fd; char *b; long n, cap; } rd1 = {-1};
static u64 tfire; static int nmapped, everm;
static char *wclip; static long nclip;
static int wltr;
#define WLOG(...) plog("polen wl: " __VA_ARGS__)

/* ---------- mensajes ---------- */
static int wlive(cl_t *c) { return c && !c->dead; }
static void wflush(cl_t *c) {
    while (c->nout && !c->dead) { struct { void *p; long n; } iov = {c->out, c->nout}; struct { long len; int lev, type; int fd[64]; } cm; struct { void *name; u32 nl, pad; void *iov; long niov; void *ctl; long nctl; int fl, pad2; } m = {0, 0, 0, &iov, 1, 0, 0, 0, 0};
        if (c->nofd) { cm.len = 16 + 4 * c->nofd; cm.lev = 1; cm.type = 1; memcpy(cm.fd, c->ofd, 4 * c->nofd); m.ctl = &cm; m.nctl = cm.len; }
        long r = L3(46, c->fd, &m, 0x4040); if (r == -11) return; if (r == -4) continue; if (r <= 0) { c->dead = 1; return; }
        for (int i = 0; i < c->nofd; i++) l_close(c->ofd[i]); c->nofd = 0; memmove(c->out, c->out + r, c->nout - r); c->nout -= r; }
}
/* ev(cliente, objeto, suceso, formato, ...): u entero, f coma fija (ya x256), s texto, a lista (puntero, bytes), h descriptor (lo cierra el envio) */
static void ev(cl_t *c, u32 id, int op, const char *f, ...) {
    if (!wlive(c) || !id) return; u32 m[1100]; int n = 2; va_list a; va_start(a, f);
    for (; *f; f++) { if (*f == 'u' || *f == 'f') m[n++] = va_arg(a, int); else if (*f == 's') { const char *s = va_arg(a, const char *); int l = strlen(s) + 1; if (l > 4000) l = 4000; m[n] = l; m[n + (l + 3) / 4] = 0; memcpy(m + n + 1, s, l); n += 1 + (l + 3) / 4; } else if (*f == 'a') { void *p = va_arg(a, void *); int l = va_arg(a, int); m[n] = l; memcpy(m + n + 1, p, l); n += 1 + (l + 3) / 4; } else if (*f == 'h') { if (c->nofd == 60) wflush(c); c->ofd[c->nofd++] = va_arg(a, int); } }
    va_end(a); m[0] = id; m[1] = (u32)n * 4 << 16 | op; if (c->nout + n * 4 > c->cout) { if (c->cout > 4 << 20) { c->dead = 1; return; } c->cout = c->cout * 2 + 8192; c->out = realloc(c->out, c->cout); } memcpy(c->out + c->nout, m, n * 4); c->nout += n * 4;
}
static void werr(cl_t *c, u32 id, int code, const char *t) { WLOG("error del programa %d, objeto %u: %s", c->pid, id, t); ev(c, 1, 0, "uus", id, code, t); wflush(c); c->dead = 1; }
static obj_t *obj(cl_t *c, u32 id) { if (id >= 0xFF000000) { id -= 0xFF000000; return id < (u32)c->nso && c->so[id].type ? &c->so[id] : 0; } return id < (u32)c->nob && c->ob[id].type ? &c->ob[id] : 0; }
static void *objp(cl_t *c, u32 id, int t) { obj_t *o = id ? obj(c, id) : 0; return o && o->type == t ? o->p : 0; }
static int mk(cl_t *c, u32 id, int t, int ver, void *p) { if (!id || id >= 0x100000) { werr(c, 1, 0, "numero de objeto"); return 0; } if (id >= (u32)c->nob) { int n = id + 256; c->ob = realloc(c->ob, n * sizeof(obj_t)); memset(c->ob + c->nob, 0, (n - c->nob) * sizeof(obj_t)); c->nob = n; } if (c->ob[id].type) { werr(c, 1, 0, "objeto repetido"); return 0; } c->ob[id] = (obj_t){t, ver, p}; return 1; }
static u32 mks(cl_t *c, int t, int ver, void *p) { int i = 0; while (i < c->nso && c->so[i].type) i++; if (i == c->nso) { c->so = realloc(c->so, (c->nso + 16) * sizeof(obj_t)); memset(c->so + c->nso, 0, 16 * sizeof(obj_t)); c->nso += 16; } c->so[i] = (obj_t){t, ver, p}; return 0xFF000000 + i; }
static void rmo(cl_t *c, u32 id) { obj_t *o = obj(c, id); if (!o) return; *o = (obj_t){0}; if (id < 0xFF000000) ev(c, 1, 1, "u", id); }
static u32 nser(void) { return ++serial; }
static u32 wms(void) { return (u32)z_ms(); }

/* ---------- memoria, regiones ---------- */
static void pool_put(pool_t *p) { if (--p->refs) return; if (p->p) l_munmap(p->p, p->n); l_close(p->fd); free(p); }
static void buf_free(buf_t *b) { pool_put(b->pl); free(b); }
static void buf_put(buf_t *b) { if (!b || --b->refs) return; if (b->dead) buf_free(b); else ev(b->c, b->id, 0, ""); }
static void reg_put(region_t *r) { if (r && !--r->refs) free(r); }
static int reg_in(region_t *r, int x, int y) { int in = 0; if (r->n > 32) return 1; for (int i = 0; i < r->n; i++) if (x >= r->r[i].x && y >= r->r[i].y && x < r->r[i].x + r->r[i].w && y < r->r[i].y + r->r[i].h) in = !r->r[i].sub; return in; }
static void dmg(box_t *d, int *n, int x0, int y0, int x1, int y1) {
    if (x0 >= x1 || y0 >= y1) return; for (int i = 0; i < *n; i++) { box_t *b = &d[i]; if (x0 >= b->x0 && y0 >= b->y0 && x1 <= b->x1 && y1 <= b->y1) return; if (x0 <= b->x1 && x1 >= b->x0 && y0 <= b->y1 && y1 >= b->y0) { i64 u = (i64)(MAX(x1, b->x1) - MIN(x0, b->x0)) * (MAX(y1, b->y1) - MIN(y0, b->y0)), s = (i64)(x1 - x0) * (y1 - y0) + (i64)(b->x1 - b->x0) * (b->y1 - b->y0); if (u <= s + s / 4) { b->x0 = MIN(x0, b->x0); b->y0 = MIN(y0, b->y0); b->x1 = MAX(x1, b->x1); b->y1 = MAX(y1, b->y1); return; } } }
    if (*n == NDMG) { box_t u = d[0]; for (int i = 1; i < NDMG; i++) { u.x0 = MIN(u.x0, d[i].x0); u.y0 = MIN(u.y0, d[i].y0); u.x1 = MAX(u.x1, d[i].x1); u.y1 = MAX(u.y1, d[i].y1); } d[0] = u; *n = 1; dmg(d, n, x0, y0, x1, y1); return; }
    d[(*n)++] = (box_t){x0, y0, x1, y1};
}

/* ---------- composicion ---------- */
typedef struct { surf_t *s; int x, y; } lyr_t;
static int layers(surf_t *s, int x, int y, lyr_t *o, int n) { if (!s->buf) return n; for (int i = 0; i < s->self; i++) n = layers(s->kid[i], x + s->kid[i]->x, y + s->kid[i]->y, o, n); if (n < 48) o[n++] = (lyr_t){s, x, y}; for (int i = s->self; i < s->nkid; i++) n = layers(s->kid[i], x + s->kid[i]->x, y + s->kid[i]->y, o, n); return n; }
static xs_t *xs_of(surf_t *s, int *ox, int *oy) { int x = 0, y = 0; while (s && s->par) { x += s->x; y += s->y; s = s->par; } if (!s || !s->xs) return 0; *ox = x - s->xs->gx; *oy = y - s->xs->gy; return s->xs; }
static u64 st_px, st_n, st_ms, st_bl;   /* medidas para la traza */
typedef u32 v4_t __attribute__((vector_size(16), aligned(4)));
static void cp32(u32 *d, const u32 *s, long n) { for (; n >= 16; n -= 16, d += 16, s += 16) { v4_t a = *(v4_t *)s, b = *(v4_t *)(s + 4), c = *(v4_t *)(s + 8), e = *(v4_t *)(s + 12); *(v4_t *)d = a; *(v4_t *)(d + 4) = b; *(v4_t *)(d + 8) = c; *(v4_t *)(d + 12) = e; } while (n-- > 0) *d++ = *s++; }
static void blend(u32 *d, const u32 *s, int n) { st_bl += n; int i = 0; while (i < n) { if (i + 8 <= n) { const u32 *q = s + i; u32 a = q[0] & q[1] & q[2] & q[3] & q[4] & q[5] & q[6] & q[7]; if (a >= 0xFF000000) { *(v4_t *)(d + i) = *(v4_t *)q; *(v4_t *)(d + i + 4) = *(v4_t *)(q + 4); i += 8; continue; } if (!(q[0] | q[1] | q[2] | q[3] | q[4] | q[5] | q[6] | q[7])) { i += 8; continue; } } u32 c = s[i], a = c >> 24; if (a == 255) d[i] = c; else if (c) { u32 k = 256 - a, v = d[i]; d[i] = c + (((v & 0xFF00FF) * k >> 8) & 0xFF00FF) + (((v & 0xFF00) * k >> 8) & 0xFF00); } i++; } }
static int opaque(surf_t *s) { if (s->buf->fmt == 1) return 1; region_t *r = s->op; if (r && r->n == 1 && !r->r[0].sub && r->r[0].x <= 0 && r->r[0].y <= 0 && r->r[0].x + r->r[0].w >= s->w && r->r[0].y + r->r[0].h >= s->h) return 1; return 0; }
static u32 line[8192], tmpl[8192];
static void lay_row(lyr_t *L, int y, int x0, int x1) {   /* una capa en la linea y, columnas x0..x1 */
    surf_t *s = L->s; buf_t *b = s->buf; int sy = y - L->y; if (sy < 0 || sy >= s->h || !b->pl->p) return; int a = MAX(x0, L->x), e = MIN(x1, L->x + s->w); if (a >= e) return; int op = opaque(s);
    if (s->ident) { if (sy >= b->h) return; e = MIN(e, L->x + b->w); if (a >= e) return; long o = b->off + (long)sy * b->stride + (long)(a - L->x) * 4; if (o < 0 || o + (e - a) * 4 > b->pl->n) return; const u32 *q = (const u32 *)(b->pl->p + o); if (op) cp32(line + a - x0, q, e - a); else blend(line + a - x0, q, e - a); return; }
    int sx0 = s->vsx, sy0 = s->vsy, sw = s->vsw ? s->vsw : b->w << 8, sh = s->vsh ? s->vsh : b->h << 8; int by = (int)(((i64)sy0 + (i64)sh * sy / s->h) >> 8); if (by < 0 || by >= b->h) return; long o = b->off + (long)by * b->stride; if (o < 0 || o + b->w * 4L > b->pl->n) return; const u32 *q = (const u32 *)(b->pl->p + o);
    i64 st = ((i64)sw << 16) / s->w, p = ((i64)sx0 << 16) + st * (a - L->x); for (int x = a; x < e; x++, p += st) { int bx = (int)(p >> 24); tmpl[x - a] = q[MAX(0, MIN(bx, b->w - 1))] | (op ? 0xFF000000 : 0); } blend(line + a - x0, tmpl, e - a);
}
static void comp(xs_t *x, box_t b) {
    st_n++; st_px += (u64)MAX(0, b.x1 - b.x0) * MAX(0, b.y1 - b.y0);
    zwin *w = x->w; b.x0 = MAX(b.x0, 0); b.y0 = MAX(b.y0, 0); b.x1 = MIN(b.x1, w->w); b.y1 = MIN(b.y1, w->h); if (b.x0 >= b.x1 || b.y0 >= b.y1) return; lyr_t L[50]; int n = layers(x->s, -x->gx, -x->gy, L, 0);
    if (cur_s && cur_s->buf && x->nocur && pwin == w->id) L[n++] = (lyr_t){cur_s, pmx - cur_hx, pmy - cur_hy};
    int first = 0, solid = 0; for (int i = n - 1; i >= 0; i--) if (opaque(L[i].s) && L[i].x <= b.x0 && L[i].y <= b.y0 && L[i].x + L[i].s->w >= b.x1 && L[i].y + L[i].s->h >= b.y1) { first = i; solid = 1; break; }
    xs_t *pa = x->top ? 0 : x->par; zwin *pw = pa ? pa->w : 0; int dx = 0, dy = 0; if (pw) { zwininfo a, c; zw_info(w->id, &a); zw_info(pw->id, &c); dx = a.x - c.x; dy = a.y - c.y; }   /* esquinas transparentes de un menu: lo que hay debajo en su ventana */
    for (int y = b.y0; y < b.y1; y++) { int m = b.x1 - b.x0; if (!solid) for (int i = 0; i < m; i++) line[i] = 0xFFF3F4F6; if (!solid && pw && y + dy >= 0 && y + dy < pw->h) { int a = MAX(b.x0, -dx), e = MIN(b.x1, pw->w - dx); if (a < e) cp32(line + a - b.x0, pw->px + (long)(y + dy) * pw->w + a + dx, e - a); }
        for (int i = first; i < n; i++) lay_row(&L[i], y, b.x0, b.x1); cp32(w->px + (long)y * w->w + b.x0, line, m); }
    zw_present_rect(w, b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0);
}
static void paint(void) { u64 t0 = z_cycles(); for (xs_t *x = xss; x; x = x->next) if (x->w && x->nd) { for (int i = 0; i < x->nd; i++) comp(x, x->d[i]); x->nd = 0; } st_ms += z_cycles() - t0; }
static void dall(xs_t *x) { if (x && x->w) { x->nd = 0; dmg(x->d, &x->nd, 0, 0, x->w->w, x->w->h); } }
static void dsurf(surf_t *s) { int ox, oy; xs_t *x = xs_of(s, &ox, &oy); if (x && x->w) dmg(x->d, &x->nd, ox, oy, ox + s->w, oy + s->h); }
static void dcur(void) { if (!cur_s || !cur_s->buf) return; for (xs_t *x = xss; x; x = x->next) if (x->w && x->w->id == pwin && x->nocur) dmg(x->d, &x->nd, pmx - cur_hx, pmy - cur_hy, pmx - cur_hx + cur_s->w, pmy - cur_hy + cur_s->h); }

/* ---------- ventanas ---------- */
static xs_t *xs_win(u32 id) { for (xs_t *x = xss; x; x = x->next) if (x->w && x->w->id == (int)id) return x; return 0; }
static void conf_top(xs_t *x, int w, int h) { u32 st[4]; int n = 0; zwininfo i = {0}; if (x->w) zw_info(x->w->id, &i); if (i.state & 2) st[n++] = 1; if (x->full) st[n++] = 2; if (x->active) st[n++] = 4; ev(x->s->c, x->rid, 0, "uua", w, h, st, n * 4); ev(x->s->c, x->id, 0, "u", nser()); x->conf = 1; }
static void conf_pop(xs_t *x) { ev(x->s->c, x->rid, 0, "uuuu", x->px, x->py, x->pw, x->ph); ev(x->s->c, x->id, 0, "u", nser()); x->conf = 1; }
static void winpos(xs_t *x, int *wx, int *wy) { zwininfo i = {0}; if (x && x->w) zw_info(x->w->id, &i); *wx = i.x; *wy = i.y; }
static void place(xs_t *x, posit_t *p) {   /* xdg_positioner: ancla, gravedad y, si no cabe en la pantalla, voltear, correr o encoger */
    int bx, by; winpos(x->par, &bx, &by); int r[2], an = p->anchor, gr = p->grav, sz[2] = {p->w, p->h}, a0[2] = {p->ax, p->ay}, al[2] = {p->aw, p->ah}, of[2] = {p->ox, p->oy}, b[2] = {bx, by}, scr[2] = {scrw, scrh};
    for (int k = 0; k < 2; k++) { static const u8 LO[9] = {0, 0, 0, 1, 0, 1, 1, 0, 0}, HI[9] = {0, 0, 0, 0, 1, 0, 0, 1, 1}, TP[9] = {0, 1, 0, 0, 0, 1, 0, 1, 0}, BT[9] = {0, 0, 1, 0, 0, 0, 1, 0, 1}; an = MIN(MAX(an, 0), 8); gr = MIN(MAX(gr, 0), 8);
        int alo = k ? TP[an] : LO[an], ahi = k ? BT[an] : HI[an], glo = k ? TP[gr] : LO[gr], ghi = k ? BT[gr] : HI[gr];
        #define POS(AL, AH, GL, GH, OF) (a0[k] + ((AL) ? 0 : (AH) ? al[k] : al[k] / 2) + (OF) - ((GL) ? sz[k] : (GH) ? 0 : sz[k] / 2))
        int v = POS(alo, ahi, glo, ghi, of[k]); if ((b[k] + v < 0 || b[k] + v + sz[k] > scr[k]) && (p->adj & (4 << k))) { int f = POS(ahi, alo, ghi, glo, -of[k]); if (b[k] + f >= 0 && b[k] + f + sz[k] <= scr[k]) v = f; }
        if (p->adj & (1 << k)) { if (b[k] + v + sz[k] > scr[k]) v = scr[k] - sz[k] - b[k]; if (b[k] + v < 0) v = -b[k]; }
        if (p->adj & (16 << k)) { if (b[k] + v < 0) { sz[k] += b[k] + v; v = -b[k]; } if (b[k] + v + sz[k] > scr[k]) sz[k] = scr[k] - b[k] - v; if (sz[k] < 1) sz[k] = 1; } r[k] = v; }
    x->px = r[0]; x->py = r[1]; x->pw = sz[0]; x->ph = sz[1];
}
static void kb_focus(surf_t *s); static void ptr_focus(surf_t *s, int x, int y);
static void utf8cut(char *d, const char *s, int cap) {   /* copia un titulo; los signos que no tiene la letra del sistema (rayas, comillas tipograficas, puntos suspensivos) se cambian por los sencillos */
    int n = 0; while (*s) { const u8 *u = (const u8 *)s; char t[5]; int k = 1, l = *u < 0x80 ? 1 : *u < 0xE0 ? 2 : *u < 0xF0 ? 3 : 4; for (int i = 1; i < l; i++) if ((u[i] & 0xC0) != 0x80) l = i; t[0] = 0; if (l == 3 && u[0] == 0xE2 && u[1] == 0x80) { if (u[2] >= 0x90 && u[2] <= 0x95) t[0] = '-'; else if (u[2] == 0x98 || u[2] == 0x99) t[0] = 39; else if (u[2] == 0x9C || u[2] == 0x9D) t[0] = '"'; else if (u[2] == 0xA2) t[0] = '*'; else if (u[2] == 0xA6) memcpy(t, "...", k = 3); } if (!t[0]) memcpy(t, s, k = l); if (n + k >= cap) break; memcpy(d + n, t, k); n += k; s += l; } d[n] = 0;
}
static surf_t *kbtarget(void) { if (!kwin) return 0; xs_t *t = kwin; for (xs_t *x = xss; x; x = x->next) if (!x->top && x->grab && x->w && x->s->c == kwin->s->c) { t = x; break; } return t->s; }   /* la lista empieza por el menu mas reciente */
static void unmap(xs_t *x) {
    if (!x->w) return; if (pf && pwin == x->w->id) ptr_focus(0, 0, 0); if (mvx == x) mvx = 0; int wasg = x->grab; zw_close(x->w); x->w = 0; x->mapped = 0; x->conf = 0; x->nd = 0; nmapped--; if (kwin == x) kwin = 0; if (!x->top && x->par) x->par->nocur = x->par->nocur; if (kf == x->s || wasg) { x->grab = 0; kb_focus(kbtarget()); }
}
static void map(xs_t *x) {
    surf_t *s = x->s; char t[64]; utf8cut(t, x->title[0] ? x->title : "Linux", 64); if (x->top) { int X = -1, Y = -1; if (x->par && x->par->w) { zwininfo i; zw_info(x->par->w->id, &i); X = MAX(2, i.x + (i.w - x->gw) / 2); Y = MAX(28, i.y + (i.h - x->gh) / 2); } x->w = zw_new(t, X, Y, MIN(x->gw, scrw - 2), MIN(x->gh, scrh - 64), WF_DECOR | WF_RESIZE); }
    else { int bx, by; winpos(x->par, &bx, &by); x->w = zw_new("", bx + x->px, by + x->py, MIN(x->gw, scrw), MIN(x->gh, scrh), WF_POPUP | 64); }
    if (!x->w) { WLOG("no se pudo abrir la ventana de %dx%d", x->gw, x->gh); return; } x->mapped = 1; nmapped++; zw_op(x->w->id, 8, 1, 0); if (x->top) { everm = 1; if (x->full) zw_op(x->w->id, 9, 1, 0); else if (x->wantmax || x->gw > scrw - 2 || x->gh > scrh - 64) zw_op(x->w->id, 4, 0, 0); }
    if (!s->out) { s->out = 1; for (int i = 0; i < s->c->noutp; i++) ev(s->c, s->id, 0, "u", s->c->outp[i]); } if (x->grab) kb_focus(kbtarget()); dall(x);
}
static void xs_commit(xs_t *x) {   /* tras aplicar el commit de su superficie */
    surf_t *s = x->s; if (!s->buf) { if (x->w) { unmap(x); return; } if (!x->conf && x->rid) { if (x->top) conf_top(x, 0, 0); else conf_pop(x); } return; }
    if (!x->rid || !x->conf) return; int gx = x->geo ? x->nx : 0, gy = x->geo ? x->ny : 0, gw = x->geo ? x->nw : s->w, gh = x->geo ? x->nh : s->h; if (gw < 1 || gh < 1) { gx = gy = 0; gw = s->w; gh = s->h; }
    int chg = gx != x->gx || gy != x->gy || gw != x->gw || gh != x->gh; x->gx = gx; x->gy = gy; x->gw = gw; x->gh = gh; if (!x->w) { map(x); return; }
    if (chg) { int a = MIN(gw, scrw), b = MIN(gh, scrh); if (a != x->w->w || b != x->w->h) { dcur(); zw_resized(x->w, a, b); } dall(x); }
}
static void dismiss(cl_t *c, int other) { for (xs_t *x = xss; x; x = x->next) if (!x->top && x->grab && x->rid && (other ? x->s->c != c : x->s->c == c || !c)) ev(x->s->c, x->rid, 1, ""); }   /* cerrar menus al pulsar fuera */

/* ---------- superficies ---------- */
static void cbs_move(u32 *d, int *nd, int cap, u32 *s, int *ns) { for (int i = 0; i < *ns && *nd < cap; i++) d[(*nd)++] = s[i]; *ns = 0; }
static void merge(state_t *k, state_t *p) {   /* subcapa sincronizada: se guarda hasta el commit de su ventana */
    if (p->newbuf) { if (k->newbuf) buf_put(k->buf); k->newbuf = 1; k->buf = p->buf; p->newbuf = 0; p->buf = 0; } for (int i = 0; i < p->nd; i++) dmg(k->d, &k->nd, p->d[i].x0, p->d[i].y0, p->d[i].x1, p->d[i].y1); p->nd = 0; if (p->bufd) k->bufd = 1; p->bufd = 0; if (p->setin) { if (k->setin) reg_put(k->in); k->in = p->in; k->setin = 1; p->setin = 0; p->in = 0; } if (p->setop) { if (k->setop) reg_put(k->op); k->op = p->op; k->setop = 1; p->setop = 0; p->op = 0; }
    if (p->vp) { k->vp = 1; k->sx = p->sx; k->sy = p->sy; k->sw = p->sw; k->sh = p->sh; k->dw = p->dw; k->dh = p->dh; } cbs_move(k->cb, &k->ncb, 16, p->cb, &p->ncb); k->has = 1;
}
static int synced(surf_t *s) { for (; s && s->par; s = s->par) if (s->sync) return 1; return 0; }
static void apply(surf_t *s, state_t *p) {
    int ow = s->w, oh = s->h, had = !!s->buf, full = 0; int cov = s == cur_s; if (cov) dcur();
    if (p->newbuf) { buf_t *o = s->buf; s->buf = p->buf; p->buf = 0; p->newbuf = 0; buf_put(o); }
    if (p->vp) { if (s->vsx == p->sx && s->vsy == p->sy && s->vsw == p->sw && s->vsh == p->sh && s->vdw == p->dw && s->vdh == p->dh) p->vp = 0; } if (p->vp) { s->vsx = p->sx; s->vsy = p->sy; s->vsw = p->sw; s->vsh = p->sh; s->vdw = p->dw; s->vdh = p->dh; full = 1; p->vp = 0; }
    if (p->setin) { reg_put(s->in); s->in = p->in; p->in = 0; p->setin = 0; } if (p->setop) { reg_put(s->op); s->op = p->op; p->op = 0; p->setop = 0; }
    if (s->buf) { s->w = s->vdw ? s->vdw : s->vsw ? s->vsw >> 8 : s->buf->w / s->scale; s->h = s->vdh ? s->vdh : s->vsh ? s->vsh >> 8 : s->buf->h / s->scale; s->ident = s->scale == 1 && !s->vsx && !s->vsy && s->w == s->buf->w && s->h == s->buf->h && (!s->vsw || (s->vsw >> 8 == s->buf->w && s->vsh >> 8 == s->buf->h)); }
    cbs_move(s->cb, &s->ncb, 32, p->cb, &p->ncb); int ox, oy; xs_t *x = xs_of(s, &ox, &oy);
    if (!!s->buf != had || s->w != ow || s->h != oh || full) { if (x && x->w) { dmg(x->d, &x->nd, ox, oy, ox + MAX(s->w, ow), oy + MAX(s->h, oh)); if (s->nkid) dall(x); } }
    else if (p->bufd && !s->ident && p->nd) { if (x && x->w) dmg(x->d, &x->nd, ox, oy, ox + s->w, oy + s->h); }   /* dano en pixeles del bufer y capa escalada */
    else if (x && x->w) for (int i = 0; i < p->nd; i++) dmg(x->d, &x->nd, ox + MAX(p->d[i].x0, 0), oy + MAX(p->d[i].y0, 0), ox + MIN(p->d[i].x1, s->w), oy + MIN(p->d[i].y1, s->h));
    p->nd = 0; p->has = p->bufd = 0; if (cov) dcur();
    for (int i = 0; i < s->nkid; i++) { surf_t *k = s->kid[i]; if (k->npos) { k->npos = 0; if (k->x != k->nx || k->y != k->ny) { dsurf(k); k->x = k->nx; k->y = k->ny; dsurf(k); } } if (k->k.has) apply(k, &k->k); }
    if (s->xs && s->role != R_SUB) xs_commit(s->xs);
}
static void st_free(state_t *p) { if (p->newbuf) buf_put(p->buf); if (p->setin) reg_put(p->in); if (p->setop) reg_put(p->op); memset(p, 0, sizeof *p); }
static void kid_del(surf_t *s) { surf_t *p = s->par; if (!p) return; dsurf(s); for (int i = 0; i < p->nkid; i++) if (p->kid[i] == s) { memmove(&p->kid[i], &p->kid[i + 1], (p->nkid - i - 1) * sizeof *p->kid); p->nkid--; if (i < p->self) p->self--; break; } s->par = 0; }
static void kid_put(surf_t *s, surf_t *ref, int above) { surf_t *p = s->par; if (!p) return; for (int i = 0; i < p->nkid; i++) if (p->kid[i] == s) { memmove(&p->kid[i], &p->kid[i + 1], (p->nkid - i - 1) * sizeof *p->kid); p->nkid--; if (i < p->self) p->self--; break; } int at; if (ref == p) { at = p->self; if (!above) p->self++; } else { at = 0; while (at < p->nkid && p->kid[at] != ref) at++; int below = at < p->self; if (above) at++; if (below) p->self++; } memmove(&p->kid[at + 1], &p->kid[at], (p->nkid - at) * sizeof *p->kid); p->kid[at] = s; p->nkid++; dsurf(s); }
static void xs_free(xs_t *x) { unmap(x); for (xs_t *y = xss; y; y = y->next) if (y->par == x) y->par = 0; for (xs_t **p = &xss; *p; p = &(*p)->next) if (*p == x) { *p = x->next; break; } if (x->s) x->s->xs = 0; free(x); }
static void surf_free(surf_t *s) {
    if (s->xs) { xs_t *x = s->xs; cl_t *c = s->c; if (x->rid && obj(c, x->rid)) obj(c, x->rid)->p = 0; if (obj(c, x->id)) obj(c, x->id)->p = 0; xs_free(x); }
    if (pf == s) { pf = 0; } if (kf == s) kf = 0; if (cur_s == s) { dcur(); cur_s = 0; } if (dnd.over == s) dnd.over = 0; if (dnd.org == s) dnd.org = 0; if (dnd.icon == s) dnd.icon = 0; kid_del(s); while (s->nkid) kid_del(s->kid[0]); buf_put(s->buf); st_free(&s->p); st_free(&s->k); reg_put(s->in); reg_put(s->op);
    for (surf_t **p = &surfs; *p; p = &(*p)->next) if (*p == s) { *p = s->next; break; } for (int i = 1; i < s->c->nob; i++) { obj_t *o = &s->c->ob[i]; if ((o->type == T_SUBSURF || o->type == T_VPORT || o->type == T_KDEC) && o->p == s) o->p = 0; } free(s);
}

/* ---------- portapapeles ---------- */
static const char *TXT[] = {"text/plain;charset=utf-8", "UTF8_STRING", "text/plain", "STRING", "TEXT"};
static void wr_add(int fd, const char *b, long n) { if (nwr == 16 || n <= 0) { l_close(fd); return; } int fl = L3(72, fd, 3, 0); L3(72, fd, 4, fl | 0x800); wr[nwr].fd = fd; wr[nwr].b = malloc(n); memcpy(wr[nwr].b, b, n); wr[nwr].n = n; wr[nwr].o = 0; nwr++; }
static int wr_go(int i) { long r = l_write(wr[i].fd, wr[i].b + wr[i].o, wr[i].n - wr[i].o); if (r == -11 || r == -4) return 1; if (r > 0) { wr[i].o += r; if (wr[i].o < wr[i].n) return 1; } l_close(wr[i].fd); free(wr[i].b); wr[i] = wr[--nwr]; return 0; }
static void src_free(src_t *s) { for (int i = 0; i < s->nm; i++) free(s->mime[i]); for (cl_t *c = cls; c; c = c->next) for (int i = 0; i < c->nso; i++) if (c->so[i].type == T_DOFFER && ((offer_t *)c->so[i].p)->src == s) ((offer_t *)c->so[i].p)->src = 0; if (sel == s) sel = 0; if (dnd.src == s) dnd.src = 0; free(s); }
static void clip_load(void) { free(wclip); wclip = 0; nclip = 0; long n = z_clip_get(0, 0); if (n <= 0 || n > 16 << 20) return; wclip = malloc(n + 1); if (!wclip) return; z_clip_get(wclip, n); wclip[n] = 0; nclip = n; if (n >= 4 && !memcmp(wclip, "ZIMG", 4)) { free(wclip); wclip = 0; nclip = 0; } }
static offer_t *mk_offer(cl_t *c, u32 dev, src_t *s, int isd) { offer_t *o = calloc(1, sizeof *o); o->c = c; o->src = s; o->dnd = isd; obj_t *d = obj(c, dev); o->id = mks(c, T_DOFFER, d ? d->ver : 3, o); ev(c, dev, 0, "u", o->id); if (s) for (int i = 0; i < s->nm; i++) ev(c, o->id, 0, "s", s->mime[i]); else for (int i = 0; i < 5; i++) ev(c, o->id, 0, "s", TXT[i]); return o; }
static void send_sel(cl_t *c) { i64 g = z_remote(5, 0, 0, 0, 0); if (g != sel_gen && rd1.fd < 0) { sel_gen = g; if (sel) { ev(sel->c, sel->id, 2, ""); sel = 0; } clip_load(); } for (int i = 0; i < c->ndev; i++) { if (sel || wclip) { offer_t *o = mk_offer(c, c->dev[i], sel, 0); ev(c, c->dev[i], 5, "u", o->id); } else ev(c, c->dev[i], 5, "u", 0); } }
static void set_sel(src_t *s) {   /* un programa de Linux ha copiado: su texto pasa al portapapeles de ZunzunOS */
    if (sel && sel != s) ev(sel->c, sel->id, 2, ""); sel = s; free(wclip); wclip = 0; nclip = 0; if (rd1.fd >= 0) { l_close(rd1.fd); rd1.fd = -1; free(rd1.b); rd1.b = 0; } if (!s) return;
    for (int t = 0; t < 5; t++) for (int i = 0; i < s->nm; i++) if (!strcmp(s->mime[i], TXT[t])) { int p[2]; if (L2(293, p, 0x80000)) return; L3(72, p[0], 4, 0x800); ev(s->c, s->id, 1, "sh", TXT[t], p[1]); rd1.fd = p[0]; rd1.b = 0; rd1.n = rd1.cap = 0; return; }
}
static void rd_go(void) { for (;;) { if (rd1.cap - rd1.n < 4096) { rd1.cap = rd1.cap * 2 + 65536; if (rd1.cap > 32 << 20) break; rd1.b = realloc(rd1.b, rd1.cap); } long r = l_read(rd1.fd, rd1.b + rd1.n, rd1.cap - rd1.n - 1); if (r == -11 || r == -4) return; if (r <= 0) break; rd1.n += r; } l_close(rd1.fd); rd1.fd = -1; if (rd1.n > 0) z_clip_set(rd1.b, rd1.n); sel_gen = z_remote(5, 0, 0, 0, 0); free(rd1.b); rd1.b = 0; }

/* ---------- raton y teclado ---------- */
static void pframe(cl_t *c) { for (int i = 0; i < c->nptr; i++) if (obj(c, c->ptr[i])->ver >= 5) ev(c, c->ptr[i], 5, ""); }
static void surf_xy(surf_t *s, int wx, int wy, int *x, int *y) { int ox = 0, oy = 0; xs_of(s, &ox, &oy); *x = wx - ox; *y = wy - oy; }
static void nocur(xs_t *x, int on) { if (x && x->w && x->nocur != on) { x->nocur = on; zw_op(x->w->id, 6, on, 0); dall(x); } }
static void ptr_focus(surf_t *s, int wx, int wy) {
    if (pf == s) return; if (pf) { cl_t *c = pf->c; u32 se = nser(); for (int i = 0; i < c->nptr; i++) ev(c, c->ptr[i], 1, "uu", se, pf->id); pframe(c); if (!s || s->c != c) { dcur(); cur_s = 0; cur_hide = cur_set = 0; for (xs_t *x = xss; x; x = x->next) nocur(x, 0); } }
    pf = s; if (s) { int x, y; surf_xy(s, wx, wy, &x, &y); u32 se = nser(); for (int i = 0; i < s->c->nptr; i++) ev(s->c, s->c->ptr[i], 0, "uuff", se, s->id, x * 256, y * 256); pframe(s->c); }
}
static surf_t *under(xs_t *x, int wx, int wy) { lyr_t L[50]; int n = layers(x->s, -x->gx, -x->gy, L, 0); for (int i = n - 1; i >= 0; i--) { surf_t *s = L[i].s; int a = wx - L[i].x, b = wy - L[i].y; if (a < 0 || b < 0 || a >= s->w || b >= s->h) continue; if (s->in && !reg_in(s->in, a, b)) continue; return s; } return 0; }
static const u8 EVK[0x66] = {0, 0, 0, 0, 30, 48, 46, 32, 18, 33, 34, 35, 23, 36, 37, 38, 50, 49, 24, 25, 16, 19, 31, 20, 22, 47, 17, 45, 21, 44, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 28, 1, 14, 15, 57, 12, 13, 26, 27, 43, 43, 39, 40, 41, 51, 52, 53, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 87, 88, 99, 70, 119, 110, 102, 104, 111, 107, 109, 106, 105, 108, 103, 69, 98, 55, 74, 78, 96, 79, 80, 81, 75, 76, 77, 71, 72, 73, 82, 83, 86, 127};
static const u8 EVM[8] = {29, 42, 56, 125, 97, 54, 100, 126};
static void send_mods(cl_t *c) { u32 se = nser(); for (int i = 0; i < c->nkbd; i++) ev(c, c->kbd[i], 4, "uuuuu", se, mdep, 0, mlock, 0); }
static void mods_of(u32 m) { int d = (m & 1 ? 1 : 0) | (m & 2 ? 4 : 0) | (m & 4 ? 8 : 0) | (m & 16 ? 64 : 0) | (m & 8 ? 128 : 0), l = (m & 64 ? 2 : 0) | 16; if (d == mdep && l == mlock) return; mdep = d; mlock = l; if (kf) send_mods(kf->c); if (pf && (!kf || kf->c != pf->c)) send_mods(pf->c); }
static void keymap(cl_t *c, u32 id) {   /* las distribuciones las pone xkeyboard-config, del paquete */
    char t[512]; int n = snprintf(t, 512, "xkb_keymap {\nxkb_keycodes { include \"evdev+aliases(qwerty)\" };\nxkb_types { include \"complete\" };\nxkb_compatibility { include \"complete\" };\nxkb_symbols { include \"pc+%s+inet(evdev)\" };\n};\n", layout ? "es" : "us") + 1;
    int fd = L2(319, "teclado", 1); if (fd < 0) return; l_write(fd, t, n); ev(c, id, 0, "uhu", 1, fd, n);
}
static void kb_focus(surf_t *s) {
    if (kf == s) return; if (kf) { cl_t *c = kf->c; u32 se = nser(); for (int i = 0; i < c->nkbd; i++) ev(c, c->kbd[i], 2, "uu", se, kf->id); } memset(kdown, 0, sizeof kdown); cl_t *oc = kf ? kf->c : 0; kf = s; if (!s) return;
    cl_t *c = s->c; zsys z; z_sysinfo(&z); if (z.layout != layout) { layout = z.layout; for (cl_t *q = cls; q; q = q->next) for (int i = 0; i < q->nkbd; i++) keymap(q, q->kbd[i]); }
    if (oc != c || z_remote(5, 0, 0, 0, 0) != sel_gen) send_sel(c); u32 se = nser(); for (int i = 0; i < c->nkbd; i++) ev(c, c->kbd[i], 1, "uua", se, s->id, "", 0); send_mods(c);
}
static void key(int u, int down) { int k = u < 0x66 ? EVK[u] : u >= 0xE0 && u < 0xE8 ? EVM[u - 0xE0] : 0; if (!k || !kf || kdown[k] == down) return; kdown[k] = down; u32 se = nser(), t = wms(); for (int i = 0; i < kf->c->nkbd; i++) ev(kf->c, kf->c->kbd[i], 3, "uuuu", se, t, k, down); }

/* ---------- arrastrar y soltar (pestanas, enlaces, texto) entre ventanas de los programas de Linux ---------- */
static void dnd_leave(void) { if (dnd.over) { cl_t *c = dnd.over->c; for (int i = 0; i < c->ndev; i++) ev(c, c->dev[i], 2, ""); } dnd.over = 0; dnd.of = 0; }
static int pick_act(int have, int want, int pref) { int m = have & want; return m & pref ? pref : m & 1 ? 1 : m & 2 ? 2 : m & 4 ? 4 : 0; }
static void dnd_act(offer_t *o) { if (!o->src) return; int a = pick_act(o->src->acts, o->acts, o->pref); if (a == o->act) return; o->act = a; ev(o->c, o->id, 2, "u", a); ev(o->src->c, o->src->id, 5, "u", a); }
static void dnd_move(int ax, int ay) {
    dnd.ax = ax; dnd.ay = ay; surf_t *s = 0; int wx = 0, wy = 0; for (xs_t *x = xss; x && !s; x = x->next) if (x->w) { zwininfo i; zw_info(x->w->id, &i); if (i.state & 1 || ax < i.x || ay < i.y || ax >= i.x + i.w || ay >= i.y + i.h) continue; wx = ax - i.x; wy = ay - i.y; s = under(x, wx, wy); if (s) { while (s->par) s = s->par; } }
    if (s && !dnd.src && s->c != dnd.c) s = 0; int x = 0, y = 0; if (s) surf_xy(s, wx, wy, &x, &y);
    if (s != dnd.over) { dnd_leave(); dnd.over = s; if (s) { cl_t *c = s->c; u32 se = nser(); for (int i = 0; i < c->ndev; i++) { offer_t *o = dnd.src ? mk_offer(c, c->dev[i], dnd.src, 1) : 0; if (o) { dnd.of = o; ev(c, o->id, 1, "u", dnd.src->acts); } ev(c, c->dev[i], 1, "uuffu", se, s->id, x * 256, y * 256, o ? o->id : 0); } } }
    else if (s) for (int i = 0; i < s->c->ndev; i++) ev(s->c, s->c->dev[i], 3, "uff", wms(), x * 256, y * 256);
}
static void dnd_end(void) { if (!dnd.on) return; dnd.on = 0; offer_t *o = dnd.of; if (dnd.over && (!dnd.src || (o && o->act && o->acc))) { for (int i = 0; i < dnd.over->c->ndev; i++) ev(dnd.over->c, dnd.over->c->dev[i], 4, ""); if (dnd.src) ev(dnd.src->c, dnd.src->id, 3, ""); dnd.over = 0; } else { dnd_leave(); if (dnd.src) ev(dnd.src->c, dnd.src->id, 2, ""); } dnd.src = 0; dnd.of = 0; }

/* ---------- peticiones de los programas ---------- */
typedef struct { cl_t *c; u32 *p, *e; int bad; } rq_t;
static u32 U(rq_t *r) { if (r->p >= r->e) { r->bad = 1; return 0; } return *r->p++; }
static const char *S(rq_t *r) { u32 n = U(r); if (!n) return 0; u32 k = (n + 3) / 4; if (r->p + k > r->e || ((char *)r->p)[n - 1]) { r->bad = 1; return 0; } const char *s = (const char *)r->p; r->p += k; return s; }
static int F(rq_t *r) { cl_t *c = r->c; if (!c->nifd) { r->bad = 1; return -1; } int f = c->ifd[0]; memmove(c->ifd, c->ifd + 1, --c->nifd * 4); return f; }
static void rmid(u32 *a, int *n, u32 id) { for (int i = 0; i < *n; i++) if (a[i] == id) { a[i] = a[--*n]; return; } }
static void bind(cl_t *c, u32 name, int ver, u32 id) {
    int t = GLOB[name].t; if (!mk(c, id, t, MIN(ver, GLOB[name].v), 0)) return;
    if (t == T_SHM) { ev(c, id, 0, "u", 0); ev(c, id, 0, "u", 1); } else if (t == T_SEAT) { ev(c, id, 0, "u", 3); if (ver >= 2) ev(c, id, 1, "s", "seat0"); } else if (t == T_KDM) ev(c, id, 0, "u", 2);
    else if (t == T_OUTPUT) { if (c->noutp < 8) c->outp[c->noutp++] = id; ev(c, id, 0, "uuuuussu", 0, 0, scrw * 254 / 960, scrh * 254 / 960, 0, "ZunzunOS", "Pantalla", 0); ev(c, id, 1, "uuuu", 3, scrw, scrh, 60000); if (ver >= 2) { ev(c, id, 3, "u", 1); ev(c, id, 2, ""); } }
}
static region_t *reg_copy(cl_t *c, u32 id) { region_t *g = objp(c, id, T_REGION); if (!g) return 0; region_t *n = malloc(sizeof *n); *n = *g; n->refs = 1; return n; }
static void req(cl_t *c, u32 id, int op, u32 *a, u32 *e) {
    obj_t *o = obj(c, id); if (!o) return;   /* ya destruido: se ignora */
    rq_t R = {c, a, e, 0}, *r = &R; void *P = o->p; int ver = o->ver; u32 n, m;
    #define I(r) ((int)U(r))
    switch (o->type) {
    case T_DISPLAY: n = U(r); if (op == 0) { ev(c, n, 0, "u", nser()); ev(c, 1, 1, "u", n); } else if (op == 1 && mk(c, n, T_REGISTRY, 1, 0)) for (int i = 0; i < NGLOB; i++) ev(c, n, 0, "usu", i + 1, GLOB[i].n, GLOB[i].v); break;
    case T_REGISTRY: { n = U(r); const char *s = S(r); int v = I(r); m = U(r); if (r->bad || !s || n < 1 || n > (u32)NGLOB || strcmp(s, GLOB[n - 1].n)) { werr(c, id, 0, "bind"); return; } bind(c, n - 1, v, m); break; }
    case T_COMP: n = U(r); if (op == 0) { surf_t *s = calloc(1, sizeof *s); s->c = c; s->id = n; s->scale = 1; s->next = surfs; surfs = s; mk(c, n, T_SURF, ver, s); } else if (op == 1) { region_t *g = calloc(1, sizeof *g); g->refs = 1; mk(c, n, T_REGION, ver, g); } break;
    case T_REGION: { region_t *g = P; if (op == 0) { reg_put(g); rmo(c, id); } else if (g->n < 32) { int i = g->n; g->r[i].x = I(r); g->r[i].y = I(r); g->r[i].w = I(r); g->r[i].h = I(r); g->r[i].sub = op == 2; g->n++; } else g->n = 33; break; }
    case T_SHM: if (op == 0) { n = U(r); int fd = F(r), sz = I(r); if (r->bad || sz <= 0) { werr(c, id, 1, "memoria compartida"); return; } pool_t *p = calloc(1, sizeof *p); p->fd = fd; p->n = sz; p->refs = 1; long q = l_mmap(0, sz, 1, 1, fd, 0); p->p = q < 0 && q > -4096 ? 0 : (u8 *)q; if (!p->p) WLOG("mmap de %d bytes: %ld", sz, q); mk(c, n, T_POOL, ver, p); } break;
    case T_POOL: { pool_t *p = P; if (op == 1) { rmo(c, id); pool_put(p); } else if (op == 2) { int sz = I(r); if (sz > p->n) { if (p->p) l_munmap(p->p, p->n); long q = l_mmap(0, sz, 1, 1, p->fd, 0); p->p = q < 0 && q > -4096 ? 0 : (u8 *)q; p->n = sz; } } else if (op == 0) { n = U(r); buf_t *b = calloc(1, sizeof *b); b->pl = p; p->refs++; b->c = c; b->id = n; b->off = I(r); b->w = I(r); b->h = I(r); b->stride = I(r); b->fmt = I(r); if (r->bad || b->w < 1 || b->h < 1 || b->off < 0 || b->stride < b->w * 4 || b->off + (long)b->stride * b->h > p->n + b->stride) { buf_free(b); werr(c, id, 1, "bufer"); return; } mk(c, n, T_BUFFER, ver, b); } break; }
    case T_BUFFER: { buf_t *b = P; rmo(c, id); b->dead = 1; if (!b->refs) buf_free(b); break; }
    case T_SURF: { surf_t *s = P; state_t *p = &s->p;
        if (op == 0) { surf_free(s); rmo(c, id); }
        else if (op == 1) { buf_t *b = objp(c, U(r), T_BUFFER); if (p->newbuf) { buf_t *q = p->buf; if (q && !--q->refs && q->dead) buf_free(q); } p->newbuf = 1; p->buf = b; if (b) b->refs++; p->dx = I(r); p->dy = I(r); }
        else if (op == 2 || op == 9) { int x = I(r), y = I(r), w = I(r), h = I(r); if (wltr > 0) { wltr--; plog("dano %d: s%u %d,%d %dx%d", op, id, x, y, w, h); } if (w > 1 << 20) w = 1 << 20; if (h > 1 << 20) h = 1 << 20; x = MAX(x, -(1 << 20)); y = MAX(y, -(1 << 20)); if (op == 9) p->bufd = 1; dmg(p->d, &p->nd, x, y, x + w, y + h); }
        else if (op == 3) { n = U(r); if (p->ncb < 16 && mk(c, n, T_CALLBACK, 1, 0)) p->cb[p->ncb++] = n; }
        else if (op == 4) { region_t *g = reg_copy(c, U(r)); if (p->setop) reg_put(p->op); p->op = g; p->setop = 1; } else if (op == 5) { region_t *g = reg_copy(c, U(r)); if (p->setin) reg_put(p->in); p->in = g; p->setin = 1; }
        else if (op == 6) { if (s->role == R_SUB && synced(s)) merge(&s->k, p); else { if (s->k.has) { merge(&s->k, p); apply(s, &s->k); } else apply(s, p); } }
        else if (op == 8) { int k = I(r); s->scale = MAX(1, k); }
        break; }
    case T_SUBCOMP: if (op == 0) rmo(c, id); else { n = U(r); surf_t *s = objp(c, U(r), T_SURF), *p = objp(c, U(r), T_SURF); if (!s || !p || s == p || s->par || p->nkid == 24) { werr(c, id, 0, "subcapa"); return; } s->role = R_SUB; s->par = p; s->sync = 1; s->x = s->y = s->nx = s->ny = 0; p->kid[p->nkid++] = s; mk(c, n, T_SUBSURF, ver, s); } break;
    case T_SUBSURF: { surf_t *s = P; if (op == 0) { if (s) { kid_del(s); } rmo(c, id); } else if (!s) break; else if (op == 1) { s->nx = I(r); s->ny = I(r); s->npos = 1; if (!s->par || !s->par->par) { } } else if (op == 2 || op == 3) { surf_t *q = objp(c, U(r), T_SURF); if (q) kid_put(s, q, op == 2); } else if (op == 4) s->sync = 1; else if (op == 5) { s->sync = 0; if (s->k.has && !synced(s)) apply(s, &s->k); } break; }
    case T_VPORTER: if (op == 0) rmo(c, id); else { n = U(r); surf_t *s = objp(c, U(r), T_SURF); mk(c, n, T_VPORT, 1, s); } break;
    case T_VPORT: { surf_t *s = P; if (s && !s->p.vp) { s->p.sx = s->vsx; s->p.sy = s->vsy; s->p.sw = s->vsw; s->p.sh = s->vsh; s->p.dw = s->vdw; s->p.dh = s->vdh; } if (op == 0) { if (s) { s->p.vp = 1; s->p.sx = s->p.sy = s->p.sw = s->p.sh = s->p.dw = s->p.dh = 0; } rmo(c, id); } else if (s && op == 1) { s->p.vp = 1; int x = I(r), y = I(r), w = I(r), h = I(r); if (w <= 0 || h <= 0) x = y = w = h = 0; s->p.sx = x; s->p.sy = y; s->p.sw = w; s->p.sh = h; } else if (s && op == 2) { s->p.vp = 1; int w = I(r), h = I(r); s->p.dw = MAX(w, 0); s->p.dh = MAX(h, 0); } break; }
    case T_SEAT: n = op < 3 ? U(r) : 0; if (op == 0) { if (c->nptr < 8 && mk(c, n, T_POINTER, ver, 0)) { c->ptr[c->nptr++] = n; if (pf && pf->c == c) { int x, y; surf_xy(pf, pmx, pmy, &x, &y); ev(c, n, 0, "uuff", nser(), pf->id, x * 256, y * 256); pframe(c); } } }
        else if (op == 1) { if (c->nkbd < 8 && mk(c, n, T_KEYB, ver, 0)) { c->kbd[c->nkbd++] = n; keymap(c, n); if (ver >= 4) ev(c, n, 5, "uu", 30, 450); if (kf && kf->c == c) { ev(c, n, 1, "uua", nser(), kf->id, "", 0); ev(c, n, 4, "uuuuu", nser(), mdep, 0, mlock, 0); } } } else if (op == 2) mk(c, n, T_TOUCH, ver, 0); else rmo(c, id); break;
    case T_POINTER: if (op == 1) { rmid(c->ptr, &c->nptr, id); rmo(c, id); } else { U(r); surf_t *s = objp(c, U(r), T_SURF); int hx = I(r), hy = I(r); if (!pf || pf->c != c) break; dcur(); if (s) s->role = R_CURSOR; cur_s = s; cur_hx = hx; cur_hy = hy; cur_hide = !s; cur_set = 1; int x, y; nocur(xs_of(pf, &x, &y), 1); dcur(); } break;
    case T_KEYB: rmid(c->kbd, &c->nkbd, id); rmo(c, id); break;
    case T_TOUCH: rmo(c, id); break;
    case T_OUTPUT: rmid(c->outp, &c->noutp, id); rmo(c, id); break;
    case T_WMBASE: if (op == 0) rmo(c, id); else if (op == 1) mk(c, U(r), T_POSIT, ver, calloc(1, sizeof(posit_t))); else if (op == 2) { n = U(r); surf_t *s = objp(c, U(r), T_SURF); if (!s || s->xs) { werr(c, id, 0, "xdg_surface"); return; } xs_t *x = calloc(1, sizeof *x); x->s = s; x->id = n; x->next = xss; xss = x; s->xs = x; mk(c, n, T_XSURF, ver, x); } break;
    case T_POSIT: { posit_t *p = P; if (op == 0) { free(p); rmo(c, id); } else if (op == 1) { p->w = I(r); p->h = I(r); } else if (op == 2) { p->ax = I(r); p->ay = I(r); p->aw = I(r); p->ah = I(r); } else if (op == 3) p->anchor = I(r); else if (op == 4) p->grav = I(r); else if (op == 5) p->adj = I(r); else if (op == 6) { p->ox = I(r); p->oy = I(r); } break; }
    case T_XSURF: { xs_t *x = P; if (op == 0) { if (x) xs_free(x); rmo(c, id); } else if (!x) break; else if (op == 1) { n = U(r); x->top = 1; x->rid = n; x->s->role = R_TOP; mk(c, n, T_TOP, ver, x); }
        else if (op == 2) { n = U(r); x->par = objp(c, U(r), T_XSURF); posit_t *p = objp(c, U(r), T_POSIT); if (!p) { werr(c, id, 0, "popup"); return; } x->rid = n; x->s->role = R_POPUP; place(x, p); mk(c, n, T_POPUP, ver, x); } else if (op == 3) { x->geo = 1; x->nx = I(r); x->ny = I(r); x->nw = I(r); x->nh = I(r); } break; }
    case T_TOP: { xs_t *x = P; if (op == 0) { if (x) { unmap(x); x->rid = 0; } rmo(c, id); break; } if (!x) break;
        if (op == 1) x->par = objp(c, U(r), T_TOP); else if (op == 2) { const char *s = S(r); if (s) { utf8cut(x->title, s, sizeof x->title); if (x->w) { char t[64]; utf8cut(t, s, 64); zw_title(x->w->id, t); } } }
        else if (op == 5) { if (x->w && pbtn) { mvx = x; mvox = pmx; mvoy = pmy; } } else if (op == 7) { } else if (op == 8) { x->minw = I(r); x->minh = I(r); }
        else if (op == 9 || op == 10) { int on = op == 9; if (!x->w) x->wantmax = on; else { zwininfo i; zw_info(x->w->id, &i); if (!!(i.state & 2) != on && !x->full) zw_op(x->w->id, 4, 0, 0); else conf_top(x, x->gw, x->gh); } }
        else if (op == 11 || op == 12) { x->full = op == 11; if (x->w) zw_op(x->w->id, 9, x->full, 0); } else if (op == 13 && x->w) zw_op(x->w->id, 2, 0, 0); break; }
    case T_POPUP: { xs_t *x = P; if (op == 0) { if (x) { unmap(x); x->rid = 0; } rmo(c, id); break; } if (!x) break; if (op == 1) { x->grab = 1; if (x->w) kb_focus(kbtarget()); } else if (op == 2) { posit_t *p = objp(c, U(r), T_POSIT); n = U(r); if (p) { place(x, p); ev(c, id, 2, "u", n); conf_pop(x); if (x->w) { int bx, by; winpos(x->par, &bx, &by); zw_op(x->w->id, 3, bx + x->px, by + x->py); dall(x); } } } break; }
    case T_KDM: if (op == 0) { n = U(r); surf_t *s = objp(c, U(r), T_SURF); if (mk(c, n, T_KDEC, 1, s)) ev(c, n, 0, "u", 2); } break;
    case T_KDEC: if (op == 0) rmo(c, id); else ev(c, id, 0, "u", 2); break;
    case T_DDM: n = U(r); if (op == 0) { src_t *s = calloc(1, sizeof *s); s->c = c; s->id = n; mk(c, n, T_DSRC, ver, s); } else if (c->ndev < 8 && mk(c, n, T_DDEV, ver, 0)) { c->dev[c->ndev++] = n; if (kf && kf->c == c) send_sel(c); } break;
    case T_DSRC: { src_t *s = P; if (op == 0) { const char *t = S(r); if (t && s->nm < 24) s->mime[s->nm++] = strdup(t); } else if (op == 1) { if (dnd.on && dnd.src == s) { dnd.src = 0; dnd_leave(); dnd.on = 0; } src_free(s); rmo(c, id); } else s->acts = I(r); break; }
    case T_DDEV: if (op == 0) { src_t *s = objp(c, U(r), T_DSRC); surf_t *g = objp(c, U(r), T_SURF), *ic = objp(c, U(r), T_SURF); if (!pbtn || dnd.on || !g) { if (s) ev(c, s->id, 2, ""); break; } if (ic) ic->role = R_ICON; dnd.on = 1; dnd.src = s; dnd.org = g; dnd.icon = ic; dnd.c = c; dnd.over = 0; dnd.of = 0; int ax = pmx, ay = pmy; xs_t *x = xs_win(pwin); int bx, by; winpos(x, &bx, &by); ptr_focus(0, 0, 0); dnd_move(ax + bx, ay + by); }
        else if (op == 1) set_sel(objp(c, U(r), T_DSRC)); else if (op == 2) { rmid(c->dev, &c->ndev, id); rmo(c, id); } break;
    case T_DOFFER: { offer_t *f = P; if (op == 0) { U(r); const char *t = S(r); f->acc = !!t; if (f->src && f->dnd) ev(f->src->c, f->src->id, 0, t ? "s" : "u", t ? (long)t : 0L); }
        else if (op == 1) { const char *t = S(r); int fd = F(r); if (r->bad) { werr(c, id, 0, "receive"); return; } if (f->src) ev(f->src->c, f->src->id, 1, "sh", t ? t : "", fd); else if (!f->dnd && wclip) wr_add(fd, wclip, nclip); else l_close(fd); }
        else if (op == 2) { if (dnd.of == f) dnd.of = 0; free(f); rmo(c, id); } else if (op == 3) { if (f->src) ev(f->src->c, f->src->id, 4, ""); } else if (op == 4) { f->acts = I(r); f->pref = I(r); dnd_act(f); } break; }
    }
    if (r->bad) { char t[80]; snprintf(t, 80, "peticion mal formada (tipo %d, orden %d, %d)", o->type, op, (int)(e - a)); werr(c, id, 0, t); }
}
static void cl_read(cl_t *c) {
    for (;;) { struct { void *p; long n; } iov = {c->in + c->nin, 131072 - c->nin}; struct { long len; int lev, type; int fd[36]; } cm; struct { void *name; u32 nl, pad; void *iov; long niov; void *ctl; long nctl; int fl, pad2; } m = {0, 0, 0, &iov, 1, &cm, sizeof cm, 0, 0};
        long r = L3(47, c->fd, &m, 0x40000040); if (r == -11) return; if (r == -4) continue; if (r <= 0) { c->dead = 1; return; }
        if (m.nctl >= 20 && cm.lev == 1 && cm.type == 1) { int k = (cm.len - 16) / 4; for (int i = 0; i < k; i++) if (c->nifd < 64) c->ifd[c->nifd++] = cm.fd[i]; else l_close(cm.fd[i]); }
        c->nin += r; int o = 0; while (c->nin - o >= 8 && !c->dead) { u32 *h = (u32 *)(c->in + o), sz = h[1] >> 16; if (sz < 8 || sz & 3) { werr(c, h[0], 1, "tamano"); break; } if ((u32)(c->nin - o) < sz) break; req(c, h[0], h[1] & 0xFFFF, h + 2, h + sz / 4); o += sz; }
        memmove(c->in, c->in + o, c->nin - o); c->nin -= o; if (c->dead) return; }
}
static void cl_free(cl_t *c) {
    c->dead = 1; if (kf && kf->c == c) kf = 0; if (pf && pf->c == c) { pf = 0; cur_s = 0; } if (dnd.on && dnd.c == c) { dnd.src = 0; dnd.on = 0; dnd.over = 0; } if (kwin && kwin->s->c == c) kwin = 0;
    for (surf_t *s = surfs, *n; s; s = n) { n = s->next; if (s->c == c) { surf_free(s); n = surfs; } }
    for (int i = 1; i < c->nob; i++) { obj_t *o = &c->ob[i]; if (!o->p) continue; if (o->type == T_BUFFER) buf_free(o->p); else if (o->type == T_REGION) reg_put(o->p); else if (o->type == T_POSIT) free(o->p); else if (o->type == T_DSRC) src_free(o->p); }
    for (int i = 1; i < c->nob; i++) if (c->ob[i].type == T_POOL) pool_put(c->ob[i].p); for (int i = 0; i < c->nso; i++) if (c->so[i].type == T_DOFFER) free(c->so[i].p);
    for (int i = 0; i < c->nifd; i++) l_close(c->ifd[i]); for (int i = 0; i < c->nofd; i++) l_close(c->ofd[i]); l_close(c->fd); for (cl_t **p = &cls; *p; p = &(*p)->next) if (*p == c) { *p = c->next; break; } free(c->ob); free(c->so); free(c->in); free(c->out); free(c);
}

/* ---------- sucesos de ZunzunOS ---------- */
static void win_event(zevent *e) {
    xs_t *x = xs_win(e->win); if (!x) return; surf_t *s; int sx, sy; mods_of(e->mods);
    switch (e->type) {
    case EV_FOCUS: if (x->top) { kwin = x; x->active = 1; if (x->mapped) conf_top(x, x->w->w, x->w->h); kb_focus(kbtarget()); dismiss(x->s->c, 1); } break;
    case EV_BLUR: if (x->top) { x->active = 0; if (kwin == x) { kwin = 0; kb_focus(0); } dismiss(x->s->c, 0); conf_top(x, x->w->w, x->w->h); } break;
    case EV_RESIZE: conf_top(x, MAX(e->x, x->minw), MAX(e->y, x->minh)); break;
    case EV_CLOSE: if (x->top) ev(x->s->c, x->rid, 1, ""); break;
    case EV_KEY: key(e->key, 1); break; case EV_KEYUP: key(e->key, 0); break;
    case EV_LEAVE: if (!pbtn && !dnd.on) ptr_focus(0, 0, 0); break;
    case EV_MOVE: case EV_DOWN: case EV_UP: case EV_WHEEL:
        if (mvx) { if (e->type == EV_UP) mvx = 0; else if (mvx->w && mvx == x) { int bx, by; winpos(x, &bx, &by); zw_op(x->w->id, 3, bx + e->x - mvox, MAX(0, by + e->y - mvoy)); return; } }
        if (dnd.on) { int bx, by; winpos(x, &bx, &by); dnd_move(bx + e->x, by + e->y); if (e->type == EV_UP) { pbtn &= ~e->btn; if (!pbtn) { dnd_end(); pwin = x->w->id; pmx = e->x; pmy = e->y; s = under(x, pmx, pmy); ptr_focus(s, pmx, pmy); } } return; }
        dcur(); pwin = x->w->id; pmx = e->x; pmy = e->y; if (cur_set && pf) nocur(x, 1); dcur(); s = pbtn && pf ? pf : under(x, e->x, e->y); if (s != pf) { ptr_focus(s, e->x, e->y); } if (!s) break; surf_xy(s, e->x, e->y, &sx, &sy);
        { cl_t *c = s->c; u32 t = wms(); for (int i = 0; i < c->nptr; i++) ev(c, c->ptr[i], 2, "uff", t, sx * 256, sy * 256);
            if (e->type == EV_DOWN || e->type == EV_UP) { static const int BT[5] = {0x110, 0x111, 0x112, 0x113, 0x114}; int dn = e->type == EV_DOWN; if (dn) dismiss(c, 1); for (int k = 0; k < 5; k++) if (e->btn >> k & 1) { if (dn) pbtn |= 1 << k; else pbtn &= ~(1 << k); u32 se = nser(); for (int i = 0; i < c->nptr; i++) ev(c, c->ptr[i], 3, "uuuu", se, t, BT[k], dn); } }
            if (e->type == EV_WHEEL) { int d = -(int)e->key; pframe(c);   /* en un grupo aparte: GTK descarta la rueda si va junto al movimiento */
                for (int i = 0; i < c->nptr; i++) { if (obj(c, c->ptr[i])->ver >= 5) { ev(c, c->ptr[i], 6, "u", 0); ev(c, c->ptr[i], 8, "uu", 0, d); } ev(c, c->ptr[i], 4, "uuf", t, 0, d * 15 * 256); } }
            pframe(c); if (e->type == EV_UP && !pbtn) { s = under(x, e->x, e->y); if (s != pf) ptr_focus(s, e->x, e->y); } }
        break;
    }
}
static int wl_start(const char *path) {
    zsys z; z_sysinfo(&z); scrw = z.scr_w; scrh = z.scr_h; layout = z.layout; mlock = 16; mdep = 0; struct { u16 f; char p[108]; } a = {1, {0}}; strncpy0(a.p, path, 108); L1(87, path); lfd = L3(41, 1, 1 | 0x80800, 0); long r = L3(49, lfd, &a, sizeof a); if (!r) r = L2(50, lfd, 16); evfd = pl_evfd(); if (r || evfd < 0) { WLOG("no arranca: %ld %d", r, evfd); return -1; } return 0;
}
/* una vuelta: espera como mucho ms y atiende programas, ventanas y portapapeles */
static void wl_step(int ms, void (*other)(zevent *)) {
    struct { int fd; short ev, rv; } p[80]; int n = 0; p[n].fd = lfd; p[n++].ev = 1; p[n].fd = evfd; p[n++].ev = 1; int rdi = -1, wi = 0; if (rd1.fd >= 0) { rdi = n; p[n].fd = rd1.fd; p[n++].ev = 1; } wi = n; for (int i = 0; i < nwr; i++) { p[n].fd = wr[i].fd; p[n++].ev = 4; } int nw = nwr, ci = n;
    for (cl_t *c = cls; c && n < 80; c = c->next) { p[n].fd = c->fd; p[n++].ev = 1 | (c->nout ? 4 : 0); }
    int pend = 0; for (surf_t *s = surfs; s; s = s->next) if (s->ncb) pend = 1; u64 now = z_ms(); if (pend) { i64 l = (i64)(tfire + 16) - (i64)now; if (l < 0) l = 0; if (l < ms || ms < 0) ms = l; }
    for (int i = 0; i < n; i++) p[i].rv = 0; L3(7, p, n, ms);
    zevent e; for (int k = 0; k < 64 && z_event_raw(&e, 0) > 0; k++) { if (xs_win(e.win)) win_event(&e); else if (other) other(&e); }
    if (rdi >= 0 && p[rdi].rv && rd1.fd == p[rdi].fd) rd_go(); for (int i = nw - 1; i >= 0; i--) if (p[wi + i].rv) wr_go(i);
    int k = ci; for (cl_t *c = cls, *nx; c && k < n; c = nx, k++) { nx = c->next; if (p[k].rv & 1 || p[k].rv & 0x18) cl_read(c); }
    if (p[0].rv & 1) for (;;) { long f = L4(288, lfd, 0, 0, 0x80800); if (f < 0) break; cl_t *c = calloc(1, sizeof *c); c->fd = f; c->in = malloc(131072); struct { int pid, uid, gid; } cr = {0}; int l = 12; lsc(55, f, 1, 17, (long)&cr, (long)&l, 0); c->pid = cr.pid; cl_t **q = &cls; while (*q) q = &(*q)->next; *q = c; mk(c, 1, T_DISPLAY, 1, 0); }
    paint(); now = z_ms(); if (now >= tfire + 16) { int any = 0; for (surf_t *s = surfs; s; s = s->next) { for (int i = 0; i < s->ncb; i++) { any = 1; ev(s->c, s->cb[i], 0, "u", (u32)now); rmo(s->c, s->cb[i]); } s->ncb = 0; } if (any) tfire = now; }
    for (cl_t *c = cls, *nx; c; c = nx) { nx = c->next; wflush(c); if (c->dead) cl_free(c); }
}
