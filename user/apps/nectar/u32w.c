/* Nectar: user32 (2): ventanas, mensajes, pintado, teclado y raton, temporizadores, menus, controles y dialogos.
   Cada ventana de primer nivel es una ventana de ZunzunOS; su lienzo = barra de menu + area de cliente. Las ventanas
   hijas (controles) se dibujan dentro del lienzo de su ventana de primer nivel. */
#include "nx.h"

u64 gdi_dc_new(u32 hwnd, int client); int gdi_fill_rect(u64 h, const i32 *rc, u64 brush); u64 gdi_sysbrush(int i); void gdi_init(void);
int gdi_text(u64 h, int x, int y, const u32 *t, int n, const i32 *opaque_rc, int clip_rc); int gdi_font_scale(u64 hf);
u16 nx_vk_of(u32 k); u16 nx_sc_of(u16 vk);

/* ---------- estructuras ---------- */
typedef struct { char name[80]; int wide; u32 style; u64 proc; int cbw, cbc; u64 inst, icon, cursor, brush, menu; u64 cx[8]; u16 atom; int used; } nx_cls;
#define MAXC 160
static nx_cls CL[MAXC]; static u16 next_atom = 0xC100;
typedef struct { char *t; u64 data; } lbitem;
typedef struct nx_w {
    int used; u32 h; nx_cls *cls; u64 proc; int wide; u32 style, ex; u64 id; u32 parent, owner;
    int x, y, w, ht, bx, by, cw, ch;
    zwin *zw; int menuh, dirty, act; u64 menu; int menu_open;
    char *text; u64 user; u8 *extra; int nextra;
    int visible, enabled, destroying;
    int inv, i0, i1, i2, i3, erase;
    u64 font; u32 tid; u64 props[8][2];
    int kind, check, press, hot, capd;                                 /* controles */
    u32 *et; int en, ecap, ecur, esel, escroll, elimit, emod, etop;  /* edit */
    lbitem *it; int ni, capi, sel, top; int drop;                     /* listbox y combobox */
    int pmin, pmax, ppos, pstep;                                      /* progreso */
    u64 image;
    int dlg, dlgend; u64 dlgproc, msgres, dlguser; i64 dlgres; int defid; u32 lastfocus;
    int sb[2][4];                                                     /* barras de desplazamiento: min, max, pos, page */
} nx_w;
#define MAXWN 600
static nx_w WN[MAXWN];
#define HWBASE 0x10000u
static nx_w *wnd(u64 h) { u32 v = (u32)h; if (v < HWBASE || (v & 3)) return 0; u32 i = (v - HWBASE) >> 2; return i < MAXWN && WN[i].used ? &WN[i] : 0; }
static u32 focus, active, capture, lastdown_h; static int mouse_x, mouse_y, mbtn; static u8 keys[256]; static u64 lastdown_t; static int lastdown_x, lastdown_y, lastdown_b;
enum { K_NONE, K_BUTTON, K_STATIC, K_EDIT, K_LIST, K_COMBO, K_PROGRESS, K_STATUS, K_DIALOG, K_GENERIC, K_SCROLL };
static nx_w *top_of(nx_w *w) { while (w && w->parent) w = wnd(w->parent); return w; }
static int is_child_of(nx_w *w, u32 anc) { while (w && w->parent) { if (w->parent == anc) return 1; w = wnd(w->parent); } return 0; }
static void dirty_top(nx_w *w) { nx_w *t = top_of(w); if (t) t->dirty = 1; }
void u32_dirty(u32 h) { nx_w *w = wnd(h); if (w) dirty_top(w); }
int u32_windows(void) { int n = 0; for (int i = 0; i < MAXWN; i++) if (WN[i].used && !WN[i].parent && WN[i].visible) n++; return n; }

/* ---------- geometria ---------- */
#define WS_CHILD 0x40000000u
#define WS_VISIBLE 0x10000000u
#define WS_DISABLED 0x08000000u
#define WS_CAPTION 0x00C00000u
#define WS_BORDER 0x00800000u
#define WS_DLGFRAME 0x00400000u
#define WS_THICKFRAME 0x00040000u
#define WS_TABSTOP 0x00010000u
#define WS_GROUP 0x00020000u
static void layout(nx_w *w) {
    if (!w->parent) { int fr = (w->style & WS_THICKFRAME) ? 8 : (w->style & (WS_DLGFRAME | WS_BORDER)) || (w->ex & 1) ? 3 : 0, cp = (w->style & WS_CAPTION) == WS_CAPTION ? 23 : 0;
        w->menuh = w->menu ? 20 : 0; w->bx = fr; w->by = fr + cp + w->menuh; w->cw = MAX(1, w->w - 2 * fr); w->ch = MAX(1, w->ht - cp - 2 * fr - w->menuh); }
    else { int b = (w->ex & 0x200) ? 2 : (w->style & WS_BORDER) || (w->ex & 0x20000) ? 1 : 0; w->bx = w->by = b; w->cw = MAX(0, w->w - 2 * b); w->ch = MAX(0, w->ht - 2 * b); }
}
/* origen del area de cliente en el lienzo, y recorte (interseccion con los padres) */
static int client_org(nx_w *w, int *x, int *y, int *c0, int *c1, int *c2, int *c3) {
    if (!w->parent) { if (!w->zw) return 0; *x = 0; *y = w->menuh; *c0 = 0; *c1 = w->menuh; *c2 = w->cw; *c3 = w->menuh + w->ch; return w->visible; }
    nx_w *p = wnd(w->parent); if (!p || !w->visible) return 0; int px, py, a0, a1, a2, a3; if (!client_org(p, &px, &py, &a0, &a1, &a2, &a3)) return 0;
    *x = px + w->x + w->bx; *y = py + w->y + w->by;
    *c0 = MAX(a0, *x); *c1 = MAX(a1, *y); *c2 = MIN(a2, *x + w->cw); *c3 = MIN(a3, *y + w->ch); return 1;
}
int u32_dc_target(u32 h, int client, u32 **px, int *pw, int *ph, int *ox, int *oy, int *x0, int *y0, int *x1, int *y1) {
    nx_w *w = wnd(h); if (!w) return 0; nx_w *t = top_of(w); if (!t || !t->zw) return 0;
    if (!client_org(w, ox, oy, x0, y0, x1, y1)) return 0;
    if (!client) { *ox -= w->bx; *oy -= w->by; if (w->parent) { *x0 = *ox; *y0 = *oy; *x1 = *ox + w->w; *y1 = *oy + w->ht; } else { *ox = 0; *oy = 0; *x0 = 0; *y0 = 0; *x1 = t->zw->w; *y1 = t->zw->h; } }
    *px = t->zw->px; *pw = t->zw->w; *ph = t->zw->h; return 1;
}
static void inval(nx_w *w, int a, int b, int c, int d, int erase) {
    if (!w || !w->visible) return; a = MAX(a, 0); b = MAX(b, 0); c = MIN(c, w->cw); d = MIN(d, w->ch); if (c <= a || d <= b) return;
    if (!w->inv) { w->i0 = a; w->i1 = b; w->i2 = c; w->i3 = d; } else { w->i0 = MIN(w->i0, a); w->i1 = MIN(w->i1, b); w->i2 = MAX(w->i2, c); w->i3 = MAX(w->i3, d); }
    w->inv = 1; w->erase |= erase;
    for (int i = 0; i < MAXWN; i++) { nx_w *k = &WN[i]; if (k->used && k->parent == w->h && k->visible && k->x < c && k->x + k->w > a && k->y < d && k->y + k->ht > b) inval(k, 0, 0, k->cw, k->ch, 1); }
}
static void inval_all(nx_w *w) { inval(w, 0, 0, w->cw, w->ch, 1); if (!w->parent) w->dirty = 1; }

/* ---------- mensajes ---------- */
typedef struct { u32 hwnd, msg; u64 wp, lp; u32 time; i32 x, y; } qmsg;
#define QN 2048
static qmsg Q[QN]; static int qh, qt; static volatile int ql; static int quit_posted, quit_code; static u32 msg_time;
static u32 key_t[16]; static u16 key_vk[16]; static u32 key_ch[16]; static int key_n;
static int post(u32 h, u32 m, u64 wp, u64 lp) {
    nx_lock(&ql); int n = (qt + 1) % QN; if (n == qh) { nx_unlock(&ql); return 0; }
    msg_time = MAX(msg_time + 1, (u32)z_ms()); Q[qt] = (qmsg){h, m, wp, lp, msg_time, mouse_x, mouse_y}; qt = n; nx_unlock(&ql); return 1;
}
static void put_msg(u8 *m, const qmsg *q) {
    if (nx_is32) { u32 *p = (u32 *)m; p[0] = q->hwnd; p[1] = q->msg; p[2] = (u32)q->wp; p[3] = (u32)q->lp; p[4] = q->time; p[5] = q->x; p[6] = q->y; }
    else { *(u64 *)m = q->hwnd; *(u32 *)(m + 8) = q->msg; *(u32 *)(m + 12) = 0; *(u64 *)(m + 16) = q->wp; *(u64 *)(m + 24) = q->lp; *(u32 *)(m + 32) = q->time; *(i32 *)(m + 36) = q->x; *(i32 *)(m + 40) = q->y; *(u32 *)(m + 44) = 0; }
}
static void get_msg(const u8 *m, qmsg *q) {
    if (nx_is32) { const u32 *p = (const u32 *)m; q->hwnd = p[0]; q->msg = p[1]; q->wp = p[2]; q->lp = (u64)(i64)(i32)p[3]; q->time = p[4]; q->x = p[5]; q->y = p[6]; }
    else { q->hwnd = (u32)*(const u64 *)m; q->msg = *(const u32 *)(m + 8); q->wp = *(const u64 *)(m + 16); q->lp = *(const u64 *)(m + 24); q->time = *(const u32 *)(m + 32); q->x = *(const i32 *)(m + 36); q->y = *(const i32 *)(m + 40); }
}
static int filt(const qmsg *q, u32 h, u32 a, u32 b) { if (h && h != (u32)-1 && q->hwnd != h && !is_child_of(wnd(q->hwnd), h)) return 0; if (h == (u32)-1 && q->hwnd) return 0; if ((a || b) && (q->msg < a || q->msg > b)) return 0; return 1; }
static int take(qmsg *o, u32 h, u32 a, u32 b, int remove) {
    nx_lock(&ql); for (int i = qh; i != qt; i = (i + 1) % QN) if (filt(&Q[i], h, a, b)) { *o = Q[i];
            if (remove) { for (int j = i; j != qh; j = (j + QN - 1) % QN) Q[j] = Q[(j + QN - 1) % QN]; qh = (qh + 1) % QN; }
            nx_unlock(&ql); return 1; }
    nx_unlock(&ql); return 0;
}
int u32_has_input(u32 m) { return qh != qt; }
static u64 call_wp(nx_w *w, u32 m, u64 wp, u64 lp) { if (!w || !w->proc) return 0; if (nx_is32) { wp = (u32)wp; lp = (u32)lp; } return nx_call(w->proc, 4, (u64)w->h, (u64)m, wp, lp); }
static u64 send(u32 h, u32 m, u64 wp, u64 lp) { return call_wp(wnd(h), m, wp, lp); }

/* ---------- temporizadores ---------- */
typedef struct { int used; u32 h; u64 id, proc; u32 ms; u64 next; int pending; } nx_tm;
static nx_tm TM[96];
static u64 WINAPI u_SetTimer(u64 hw, u64 id, u32 ms, u64 proc) {
    u32 h = (u32)hw; if (ms < 10) ms = 10; if (nx_is32) { id = (u32)id; proc = (u32)proc; }
    for (int i = 0; i < 96; i++) if (TM[i].used && h && TM[i].h == h && TM[i].id == id) { TM[i].ms = ms; TM[i].next = z_ms() + ms; TM[i].proc = proc; return id; }
    for (int i = 0; i < 96; i++) if (!TM[i].used) { TM[i] = (nx_tm){1, h, h ? id : (u64)(0x7F00 + i), proc, ms, z_ms() + ms, 0}; return TM[i].id ? TM[i].id : 1; }
    return 0;
}
static BOOL WINAPI u_KillTimer(u64 hw, u64 id) { for (int i = 0; i < 96; i++) if (TM[i].used && TM[i].h == (u32)hw && TM[i].id == (nx_is32 ? (u32)id : id)) { TM[i].used = 0; return 1; } return 0; }
static long timer_wait(void) { u64 now = z_ms(); long best = -1; for (int i = 0; i < 96; i++) if (TM[i].used && !TM[i].pending) { long d = TM[i].next > now ? (long)(TM[i].next - now) : 0; if (best < 0 || d < best) best = d; } return best; }
static int timer_msg(qmsg *o, u32 h, u32 a, u32 b) {
    u64 now = z_ms();
    for (int i = 0; i < 96; i++) if (TM[i].used && now >= TM[i].next) { qmsg q = {TM[i].h, 0x113, TM[i].id, TM[i].proc, (u32)now, mouse_x, mouse_y}; if (!filt(&q, h, a, b)) continue; TM[i].next = now + TM[i].ms; *o = q; return 1; }
    return 0;
}

/* ---------- pintado ---------- */
static int paint_msg(qmsg *o, u32 h, u32 a, u32 b) {
    if ((a || b) && (0xF < a || 0xF > b)) return 0;
    for (int i = 0; i < MAXWN; i++) { nx_w *w = &WN[i]; if (!w->used || !w->inv || !w->visible) continue; nx_w *t = top_of(w); if (!t || !t->zw || !t->visible) continue;
        if (h && w->h != h && !is_child_of(w, h)) continue;
        nx_w *p = w; int ok = 1; while (p->parent) { nx_w *q = wnd(p->parent); if (!q) break; if (q->inv) { ok = 0; break; } p = q; } if (!ok) continue;   /* primero el padre */
        *o = (qmsg){w->h, 0xF, 0, 0, (u32)z_ms(), mouse_x, mouse_y}; return 1; }
    return 0;
}
static void draw_menubar(nx_w *w);
void u32_present_all(void) {
    for (int i = 0; i < MAXWN; i++) { nx_w *w = &WN[i]; if (w->used && !w->parent && w->zw && w->dirty) { if (w->menuh) draw_menubar(w); w->dirty = 0; zw_present(w->zw); } }
}
static u64 WINAPI u_BeginPaint(u64 hw, u8 *ps) {
    nx_w *w = wnd(hw); if (!w) return 0; u64 dc = gdi_dc_new(w->h, 1);
    int a = w->inv ? w->i0 : 0, b = w->inv ? w->i1 : 0, c = w->inv ? w->i2 : 0, d = w->inv ? w->i3 : 0; int er = w->erase; w->inv = 0; w->erase = 0;
    nx_dc *x = dc_get(dc); if (x) { x->paint = 1; x->p0 = a; x->p1 = b; x->p2 = c; x->p3 = d; }
    int fe = 0; if (er) fe = !(u32)call_wp(w, 0x14, dc, 0);
    if (nx_is32) { *(u32 *)ps = (u32)dc; *(u32 *)(ps + 4) = fe; i32 *r = (i32 *)(ps + 8); r[0] = a; r[1] = b; r[2] = c; r[3] = d; memset(ps + 24, 0, 40); }
    else { *(u64 *)ps = dc; *(u32 *)(ps + 8) = fe; i32 *r = (i32 *)(ps + 12); r[0] = a; r[1] = b; r[2] = c; r[3] = d; memset(ps + 28, 0, 44); }
    dirty_top(w); return dc;
}
static BOOL WINAPI u_EndPaint(u64 hw, const u8 *ps) { u64 dc = nx_getp(ps); gd_DeleteDC(dc); u32_dirty((u32)hw); return 1; }
static u64 WINAPI u_GetDC(u64 hw) { return gdi_dc_new((u32)hw, 1); }
static u64 WINAPI u_GetWindowDC(u64 hw) { return gdi_dc_new((u32)hw, 0); }
static u64 WINAPI u_GetDCEx(u64 hw, u64 r, u32 f) { return gdi_dc_new((u32)hw, 1); }
static int WINAPI u_ReleaseDC(u64 hw, u64 dc) { gd_DeleteDC(dc); u32_dirty((u32)hw); return 1; }
static BOOL WINAPI u_InvalidateRect(u64 hw, const i32 *r, BOOL er) {
    nx_w *w = wnd(hw); if (!w) { if (!hw) for (int i = 0; i < MAXWN; i++) if (WN[i].used && !WN[i].parent) inval_all(&WN[i]); return !hw; }
    if (r) inval(w, r[0], r[1], r[2], r[3], er); else inval(w, 0, 0, w->cw, w->ch, er); return 1;
}
static BOOL WINAPI u_InvalidateRgn(u64 hw, u64 rg, BOOL er) { return u_InvalidateRect(hw, 0, er); }
static BOOL WINAPI u_ValidateRect(u64 hw, const i32 *r) { nx_w *w = wnd(hw); if (w) w->inv = 0; return 1; }
static BOOL WINAPI u_GetUpdateRect(u64 hw, i32 *r, BOOL er) { nx_w *w = wnd(hw); if (!w || !w->inv) { if (r) r[0] = r[1] = r[2] = r[3] = 0; return 0; } if (r) { r[0] = w->i0; r[1] = w->i1; r[2] = w->i2; r[3] = w->i3; } return 1; }
static BOOL WINAPI u_UpdateWindow(u64 hw) { nx_w *w = wnd(hw); if (w && w->inv && w->visible) { call_wp(w, 0xF, 0, 0); for (int i = 0; i < MAXWN; i++) if (WN[i].used && WN[i].parent == w->h) u_UpdateWindow(WN[i].h); } return 1; }
static BOOL WINAPI u_RedrawWindow(u64 hw, const i32 *r, u64 rg, u32 f) { nx_w *w = wnd(hw); if (!w) return 0; if (f & 1) u_InvalidateRect(hw, r, (f & 4) != 0); if (f & 0x100) u_UpdateWindow(hw); return 1; }

/* ---------- clases ---------- */
static nx_cls *find_cls(const char *n, u64 atom) {
    for (int i = 0; i < MAXC; i++) if (CL[i].used && (atom ? CL[i].atom == atom : !strcasecmp(CL[i].name, n))) return &CL[i];
    return 0;
}
static nx_cls *add_cls(const char *n, int wide, u32 st, u64 proc, int cbw, u64 inst, u64 brush) {
    nx_cls *c = find_cls(n, 0); if (!c) for (int i = 0; i < MAXC; i++) if (!CL[i].used) { c = &CL[i]; memset(c, 0, sizeof *c); c->used = 1; c->atom = next_atom++; break; }
    if (!c) return 0; strncpy0(c->name, n, 80); c->wide = wide; c->style = st; c->proc = proc; c->cbw = cbw; c->inst = inst; c->brush = brush; return c;
}
static u16 reg_class(const u8 *wc, int ex, int wide) {
    u32 st = *(const u32 *)(wc + (ex ? 4 : 0)); const u8 *p = wc + (ex || !nx_is32 ? 8 : 4); int ps = PSZ;   /* en 64 bits hay hueco tras style */
    u64 proc = nx_getp(p); p += ps; int cbc = *(const i32 *)p, cbw = *(const i32 *)(p + 4); p += 8; u64 inst = nx_getp(p); p += ps; u64 icon = nx_getp(p); p += ps; u64 cur = nx_getp(p); p += ps;
    u64 br = nx_getp(p); p += ps; u64 menu = nx_getp(p); p += ps; u64 name = nx_getp(p);
    char n[80]; if (name < 0x10000) snprintf(n, 80, "#%u", (u32)name); else if (wide) nx_w2u((const WCHAR *)name, -1, n, 80); else nx_a2u((const char *)name, -1, n, 80);
    nx_cls *c = add_cls(n, wide, st, proc, cbw, inst, br); if (!c) return 0; c->icon = icon; c->cursor = cur; c->cbc = cbc;
    c->menu = menu < 0x10000 ? menu : (u64)nx_strdup(wide ? (nx_w2u((const WCHAR *)menu, -1, n, 80), n) : (nx_a2u((const char *)menu, -1, n, 80), n)) | (1ULL << 62);
    nx_log("RegisterClass %s", c->name); return c->atom;
}
static u16 WINAPI u_RegisterClassA(const u8 *wc) { return reg_class(wc, 0, 0); }
static u16 WINAPI u_RegisterClassW(const u8 *wc) { return reg_class(wc, 0, 1); }
static u16 WINAPI u_RegisterClassExA(const u8 *wc) { return reg_class(wc, 1, 0); }
static u16 WINAPI u_RegisterClassExW(const u8 *wc) { return reg_class(wc, 1, 1); }
static BOOL WINAPI u_UnregisterClassA(const char *n, u64 i) { return 1; }
static nx_cls *cls_arg(const void *n, int wide) { if ((u64)n < 0x10000) return find_cls(0, (u64)n); char u[80]; if (wide) nx_w2u(n, -1, u, 80); else nx_a2u(n, -1, u, 80); return find_cls(u, 0); }
static BOOL cls_info(u64 inst, const void *n, u8 *wc, int ex, int wide) {
    nx_cls *c = cls_arg(n, wide); if (!c) { nx_setlast(1411); return 0; } u8 *p = wc + (ex ? 4 : 0); *(u32 *)p = c->style; p = wc + (ex || !nx_is32 ? 8 : 4); nx_putp(p, c->proc); p += PSZ;
    *(i32 *)p = c->cbc; *(i32 *)(p + 4) = c->cbw; p += 8; nx_putp(p, c->inst); p += PSZ; nx_putp(p, c->icon); p += PSZ; nx_putp(p, c->cursor); p += PSZ; nx_putp(p, c->brush); p += PSZ; nx_putp(p, 0); p += PSZ; nx_putp(p, (u64)n); return 1;
}
static BOOL WINAPI u_GetClassInfoA(u64 i, const char *n, u8 *wc) { return cls_info(i, n, wc, 0, 0); }
static BOOL WINAPI u_GetClassInfoW(u64 i, const WCHAR *n, u8 *wc) { return cls_info(i, n, wc, 0, 1); }
static BOOL WINAPI u_GetClassInfoExA(u64 i, const char *n, u8 *wc) { return cls_info(i, n, wc, 1, 0); }
static BOOL WINAPI u_GetClassInfoExW(u64 i, const WCHAR *n, u8 *wc) { return cls_info(i, n, wc, 1, 1); }

/* ---------- crear y destruir ---------- */
static u64 WINAPI u_DefWindowProcA(u64 h, u32 m, u64 wp, u64 lp);
static void set_text(nx_w *w, const char *u) { if (w->text) nx_free(w->text); w->text = nx_strdup(u ? u : ""); if (!w->parent && w->zw) zw_title(w->zw->id, w->text); }
static void ctl_init(nx_w *w);
static u64 load_menu(u64 inst, u64 name);
static int casc;
static u32 create_win(u32 ex, const void *cname, const void *title, u32 style, int x, int y, int wd, int ht, u32 parent, u64 menu, u64 inst, u64 param, int wide) {
    nx_cls *c = cls_arg(cname, wide); char tu[512] = ""; if (title && (u64)title >= 0x10000) { if (wide) nx_w2u(title, -1, tu, 512); else nx_a2u(title, -1, tu, 512); }
    if (!c) { char n[80] = "?"; if ((u64)cname >= 0x10000) { if (wide) nx_w2u(cname, -1, n, 80); else nx_a2u(cname, -1, n, 80); } nx_note("nectar: CreateWindow con una clase desconocida: %s", n); nx_setlast(1407); return 0; }
    int i = 0; for (i = 1; i < MAXWN; i++) if (!WN[i].used) break; if (i >= MAXWN) return 0;
    nx_w *w = &WN[i]; memset(w, 0, sizeof *w); w->used = 1; w->h = HWBASE + i * 4; w->cls = c; w->proc = c->proc; w->wide = wide; w->style = style; w->ex = ex; w->tid = nx_tid(); w->enabled = !(style & WS_DISABLED);
    if (style & WS_CHILD) { w->parent = parent; w->id = nx_is32 ? (u32)menu : menu; } else { w->owner = parent; if (menu) w->menu = menu; else if (c->menu) w->menu = load_menu(inst ? inst : c->inst, c->menu & ~(1ULL << 62)); }
    w->text = nx_strdup(tu); if (c->cbw > 0) { w->extra = nx_calloc(c->cbw + 8); w->nextra = c->cbw; }
    zsys s; z_sysinfo(&s);
    if (!(style & WS_CHILD)) {
        if (x == (int)0x80000000) { x = 60 + (casc % 8) * 28; y = 40 + (casc % 8) * 24; casc++; } if (wd == (int)0x80000000) { wd = MIN(800, (int)s.scr_w - 120); ht = MIN(560, (int)s.scr_h - 140); }
        if (y == (int)0x80000000) y = 40;
    } else { if (x == (int)0x80000000) x = y = 0; if (wd == (int)0x80000000) wd = ht = 0; }
    w->x = x; w->y = y; w->w = wd; w->ht = ht; layout(w); ctl_init(w);
    u8 cs[96] = {0}; u64 cn = (u64)cname, tn = (u64)title;
    if (nx_is32) { u32 *q = (u32 *)cs; q[0] = param; q[1] = inst; q[2] = menu; q[3] = parent; q[4] = ht; q[5] = wd; q[6] = y; q[7] = x; q[8] = style; q[9] = tn; q[10] = cn; q[11] = ex; }
    else { u64 *q = (u64 *)cs; q[0] = param; q[1] = inst; q[2] = menu; q[3] = parent; i32 *r = (i32 *)(cs + 32); r[0] = ht; r[1] = wd; r[2] = y; r[3] = x; r[4] = style; q[6] = tn; q[7] = cn; *(u32 *)(cs + 72) = ex; }
    u32 h = w->h;
    if (!(u32)call_wp(w, 0x81, 0, (u64)cs)) { nx_log("WM_NCCREATE devolvio FALSE"); memset(w, 0, sizeof *w); return 0; }
    if ((i32)call_wp(w, 1, 0, (u64)cs) == -1) { nx_log("WM_CREATE devolvio -1"); extern BOOL WINAPI u_DestroyWindow(u64); u_DestroyWindow(h); return 0; }
    if (!wnd(h)) return 0;
    call_wp(w, 5, 0, (u64)(w->cw & 0xFFFF) | (u64)(w->ch & 0xFFFF) << 16); call_wp(w, 3, 0, (u64)(x & 0xFFFF) | (u64)(y & 0xFFFF) << 16);
    if (w->parent && (style & WS_CHILD) && !(ex & 4)) { nx_w *p = wnd(w->parent); if (p) call_wp(p, 0x210, 1 | (u64)(w->id & 0xFFFF) << 16, h); }
    nx_log("CreateWindow %s \"%s\" %dx%d%s", c->name, w->text, wd, ht, style & WS_CHILD ? " (hija)" : "");
    if (style & WS_VISIBLE) { extern BOOL WINAPI u_ShowWindow(u64, int); w->style &= ~WS_VISIBLE; u_ShowWindow(h, 5); }
    return h;
}
static u64 WINAPI u_CreateWindowExA(u32 ex, const char *c, const char *t, u32 st, int x, int y, int w, int h, u64 p, u64 m, u64 i, u64 prm) { return create_win(ex, c, t, st, x, y, w, h, (u32)p, m, i, prm, 0); }
static u64 WINAPI u_CreateWindowExW(u32 ex, const WCHAR *c, const WCHAR *t, u32 st, int x, int y, int w, int h, u64 p, u64 m, u64 i, u64 prm) { return create_win(ex, c, t, st, x, y, w, h, (u32)p, m, i, prm, 1); }
static void free_win(nx_w *w) {
    if (w->text) nx_free(w->text); if (w->extra) nx_free(w->extra); if (w->et) nx_free(w->et); for (int i = 0; i < w->ni; i++) nx_free(w->it[i].t); if (w->it) nx_free(w->it);
    for (int i = 0; i < 96; i++) if (TM[i].used && TM[i].h == w->h) TM[i].used = 0;
    if (focus == w->h) focus = 0; if (capture == w->h) capture = 0; if (active == w->h) active = 0;
    if (w->zw) zw_close(w->zw); memset(w, 0, sizeof *w);
}
BOOL WINAPI u_DestroyWindow(u64 hw) {
    nx_w *w = wnd(hw); if (!w || w->destroying) return w != 0; w->destroying = 1; u32 h = w->h, par = w->parent;
    if (!w->parent && w->visible) call_wp(w, 0x18, 0, 0);
    call_wp(w, 2, 0, 0);
    for (int i = 0; i < MAXWN; i++) if (WN[i].used && (WN[i].parent == h || (WN[i].owner == h && !WN[i].parent))) u_DestroyWindow(WN[i].h);
    w = wnd(h); if (!w) return 1; call_wp(w, 0x82, 0, 0); w = wnd(h); if (!w) return 1;
    nx_log("DestroyWindow %s", w->cls ? w->cls->name : "?");
    nx_w *p = wnd(par); free_win(w); if (p) inval_all(p);
    return 1;
}

/* ---------- mostrar, mover y tamanos ---------- */
static void ensure_zw(nx_w *w) {
    if (w->zw) return; u32 fl = WF_DECOR | ((w->style & WS_THICKFRAME) ? WF_RESIZE : 0);
    w->zw = zw_new(w->text && w->text[0] ? w->text : " ", w->x, w->y, w->cw, w->ch + w->menuh, fl);
    if (w->zw && (w->zw->w != w->cw || w->zw->h != w->ch + w->menuh)) { w->cw = w->zw->w; w->ch = w->zw->h - w->menuh; }
    if (w->zw) g_clear(w->zw, 0xF0F0F0);
}
BOOL WINAPI u_ShowWindow(u64 hw, int cmd) {
    nx_w *w = wnd(hw); if (!w) return 0; int was = w->visible;
    if (cmd == 0) { if (!was) return 0; w->visible = 0; w->style &= ~WS_VISIBLE; call_wp(w, 0x18, 0, 0); if (!w->parent && w->zw) { zw_close(w->zw); w->zw = 0; } else { nx_w *p = wnd(w->parent); if (p) inval_all(p); } return 1; }
    if (!was) { w->visible = 1; w->style |= WS_VISIBLE; if (!w->parent) ensure_zw(w); call_wp(w, 0x18, 1, 0); inval_all(w);
        if (!w->parent) { u32 old = active; active = w->h; call_wp(w, 0x1C, 1, 0); call_wp(w, 0x86, 1, 0); call_wp(w, 6, 1, old); } }
    if (!w->parent && w->zw) { if (cmd == 2 || cmd == 6 || cmd == 7) zw_op(w->zw->id, 2, 0, 0); else if (cmd == 3) zw_op(w->zw->id, 4, 0, 0); else if (cmd == 9 || cmd == 1) zw_op(w->zw->id, 1, 0, 0); }
    return was;
}
static BOOL WINAPI u_ShowWindowAsync(u64 h, int c) { return u_ShowWindow(h, c); }
static void move_win(nx_w *w, int x, int y, int wd, int ht, int moveit, int sizeit, int repaint) {
    int ow = w->w, oh = w->ht;
    if (moveit) { w->x = x; w->y = y; } if (sizeit) { w->w = MAX(0, wd); w->ht = MAX(0, ht); }
    layout(w);
    if (!w->parent && w->zw) { if (sizeit && (w->zw->w != w->cw || w->zw->h != w->ch + w->menuh)) zw_resized(w->zw, w->cw, w->ch + w->menuh); if (moveit) zw_op(w->zw->id, 3, w->x, w->y); w->cw = w->zw->w; w->ch = w->zw->h - w->menuh; }
    if (sizeit && (ow != w->w || oh != w->ht)) call_wp(w, 5, 0, (u64)(w->cw & 0xFFFF) | (u64)(w->ch & 0xFFFF) << 16);
    if (moveit) call_wp(w, 3, 0, (u64)(w->x & 0xFFFF) | (u64)(w->y & 0xFFFF) << 16);
    if (repaint) { inval_all(w); nx_w *p = wnd(w->parent); if (p) inval_all(p); }
}
static BOOL WINAPI u_MoveWindow(u64 hw, int x, int y, int wd, int ht, BOOL rp) { nx_w *w = wnd(hw); if (!w) return 0; move_win(w, x, y, wd, ht, 1, 1, 1); return 1; }
static BOOL WINAPI u_SetWindowPos(u64 hw, u64 after, int x, int y, int cx, int cy, u32 fl) {
    nx_w *w = wnd(hw); if (!w) return 0; move_win(w, x, y, cx, cy, !(fl & 2), !(fl & 1), 1);
    if (fl & 0x40) u_ShowWindow(hw, 5); if (fl & 0x80) u_ShowWindow(hw, 0); return 1;
}
static u64 WINAPI u_BeginDeferWindowPos(int n) { return 0x5D5D; }
static u64 WINAPI u_DeferWindowPos(u64 d, u64 hw, u64 a, int x, int y, int cx, int cy, u32 f) { u_SetWindowPos(hw, a, x, y, cx, cy, f); return d; }
static BOOL WINAPI u_EndDeferWindowPos(u64 d) { return 1; }
static void scr_org(nx_w *w, int *x, int *y) {   /* posicion en pantalla del area de cliente */
    nx_w *t = top_of(w); int ox = 0, oy = 0, a, b, c, d; if (!t) { *x = *y = 0; return; } client_org(w, &ox, &oy, &a, &b, &c, &d);
    if (t->zw) { int sx, sy; zw_screen(t->zw, ox, oy, &sx, &sy); *x = sx; *y = sy; } else { *x = t->x + t->bx + ox; *y = t->y + t->by - t->menuh + oy; }
}
static BOOL WINAPI u_GetClientRect(u64 hw, i32 *r) { nx_w *w = wnd(hw); if (!w) { zsys s; z_sysinfo(&s); r[0] = r[1] = 0; r[2] = s.scr_w; r[3] = s.scr_h; return hw == 0x10010; } r[0] = r[1] = 0; r[2] = w->cw; r[3] = w->ch; return 1; }
static BOOL WINAPI u_GetWindowRect(u64 hw, i32 *r) {
    nx_w *w = wnd(hw); if (!w) { zsys s; z_sysinfo(&s); r[0] = r[1] = 0; r[2] = s.scr_w; r[3] = s.scr_h; return hw == 0x10010; }
    int x, y; scr_org(w, &x, &y); r[0] = x - w->bx; r[1] = y - w->by; r[2] = r[0] + w->w; r[3] = r[1] + w->ht; return 1;
}
static BOOL WINAPI u_ClientToScreen(u64 hw, i32 *p) { nx_w *w = wnd(hw); if (!w) return 0; int x, y; scr_org(w, &x, &y); p[0] += x; p[1] += y; return 1; }
static BOOL WINAPI u_ScreenToClient(u64 hw, i32 *p) { nx_w *w = wnd(hw); if (!w) return 0; int x, y; scr_org(w, &x, &y); p[0] -= x; p[1] -= y; return 1; }
static int WINAPI u_MapWindowPoints(u64 a, u64 b, i32 *p, u32 n) { int ax = 0, ay = 0, bx = 0, by = 0; nx_w *wa = wnd(a), *wb = wnd(b); if (wa) scr_org(wa, &ax, &ay); if (wb) scr_org(wb, &bx, &by); for (u32 i = 0; i < n; i++) { p[i * 2] += ax - bx; p[i * 2 + 1] += ay - by; } return (ax - bx) & 0xFFFF | (ay - by) << 16; }
static BOOL WINAPI u_AdjustWindowRectEx(i32 *r, u32 st, BOOL menu, u32 ex) {
    int fr = (st & WS_THICKFRAME) ? 8 : (st & (WS_DLGFRAME | WS_BORDER)) || (ex & 1) ? 3 : 0, cp = (st & WS_CAPTION) == WS_CAPTION ? 23 : 0;
    if (st & WS_CHILD) { fr = (ex & 0x200) ? 2 : (st & WS_BORDER) ? 1 : 0; cp = 0; }
    r[0] -= fr; r[2] += fr; r[1] -= fr + cp + (menu ? 20 : 0); r[3] += fr; return 1;
}
static BOOL WINAPI u_AdjustWindowRect(i32 *r, u32 st, BOOL m) { return u_AdjustWindowRectEx(r, st, m, 0); }
static BOOL WINAPI u_AdjustWindowRectExForDpi(i32 *r, u32 st, BOOL m, u32 ex, u32 dpi) { return u_AdjustWindowRectEx(r, st, m, ex); }
static BOOL WINAPI u_IsWindow(u64 h) { return wnd(h) != 0; }
static BOOL WINAPI u_IsWindowVisible(u64 h) { nx_w *w = wnd(h); while (w) { if (!w->visible) return 0; w = wnd(w->parent); } return 1; }
static BOOL WINAPI u_IsWindowEnabled(u64 h) { nx_w *w = wnd(h); return w && w->enabled; }
static BOOL WINAPI u_EnableWindow(u64 h, BOOL e) { nx_w *w = wnd(h); if (!w) return 0; int was = !w->enabled; if (w->enabled != !!e) { w->enabled = !!e; if (e) w->style &= ~WS_DISABLED; else w->style |= WS_DISABLED; call_wp(w, 0xA, e, 0); inval_all(w); } return was; }
static BOOL WINAPI u_IsIconic(u64 h) { return 0; }
static BOOL WINAPI u_IsZoomed(u64 h) { return 0; }
static BOOL WINAPI u_IsChild(u64 p, u64 c) { return is_child_of(wnd(c), (u32)p); }
static u64 WINAPI u_GetParent(u64 h) { nx_w *w = wnd(h); return w ? (w->parent ? w->parent : w->owner) : 0; }
static u64 WINAPI u_GetAncestor(u64 h, u32 f) { nx_w *w = wnd(h); if (!w) return 0; if (f == 1) return w->parent; nx_w *t = top_of(w); return t ? t->h : 0; }
static u64 WINAPI u_SetParent(u64 h, u64 p) { nx_w *w = wnd(h); if (!w) return 0; u32 o = w->parent; w->parent = (u32)p; if (p) w->style |= WS_CHILD; inval_all(w); return o; }
static u64 WINAPI u_GetDesktopWindow(void) { return 0x10010; }
static u64 WINAPI u_GetForegroundWindow(void) { return active; }
static u64 WINAPI u_GetActiveWindow(void) { return active; }
static BOOL WINAPI u_SetForegroundWindow(u64 h) { nx_w *w = wnd(h); if (w && w->zw) zw_op(w->zw->id, 1, 0, 0); if (w) active = w->h; return w != 0; }
static u64 WINAPI u_SetActiveWindow(u64 h) { u32 o = active; u_SetForegroundWindow(h); return o; }
static BOOL WINAPI u_BringWindowToTop(u64 h) { return u_SetForegroundWindow(h); }
static u64 WINAPI u_GetWindow(u64 h, u32 c) {
    nx_w *w = wnd(h); if (!w) return 0; u32 p = w->parent;
    if (c == 5) { for (int i = 0; i < MAXWN; i++) if (WN[i].used && WN[i].parent == w->h) return WN[i].h; return 0; }
    if (c == 4) return w->owner;
    if (c == 2) { int me = (w->h - HWBASE) / 4; for (int i = me + 1; i < MAXWN; i++) if (WN[i].used && WN[i].parent == p) return WN[i].h; return 0; }
    if (c == 3) { int me = (w->h - HWBASE) / 4; for (int i = me - 1; i > 0; i--) if (WN[i].used && WN[i].parent == p) return WN[i].h; return 0; }
    if (c == 0) { for (int i = 1; i < MAXWN; i++) if (WN[i].used && WN[i].parent == p) return WN[i].h; return 0; }
    if (c == 1) { for (int i = MAXWN - 1; i > 0; i--) if (WN[i].used && WN[i].parent == p) return WN[i].h; return 0; }
    return 0;
}
static u64 WINAPI u_GetTopWindow(u64 h) { if (!h) { for (int i = 1; i < MAXWN; i++) if (WN[i].used && !WN[i].parent) return WN[i].h; return 0; } return u_GetWindow(h, 5); }
static u64 WINAPI u_GetDlgItem(u64 h, int id) { for (int i = 0; i < MAXWN; i++) if (WN[i].used && WN[i].parent == (u32)h && (i32)WN[i].id == id) return WN[i].h; return 0; }
static int WINAPI u_GetDlgCtrlID(u64 h) { nx_w *w = wnd(h); return w ? (int)w->id : 0; }
static BOOL enum_win(u32 parent, u64 cb, u64 lp, int deep) {
    u32 list[MAXWN]; int n = 0; for (int i = 1; i < MAXWN; i++) if (WN[i].used && WN[i].parent == parent && (parent || !WN[i].parent)) list[n++] = WN[i].h;
    for (int i = 0; i < n; i++) { if (!wnd(list[i])) continue; if (!(u32)nx_call(cb, 2, (u64)list[i], lp)) return 0; if (deep && !enum_win(list[i], cb, lp, 1)) return 0; }
    return 1;
}
static BOOL WINAPI u_EnumWindows(u64 cb, u64 lp) { enum_win(0, nx_is32 ? (u32)cb : cb, lp, 0); return 1; }
static BOOL WINAPI u_EnumChildWindows(u64 h, u64 cb, u64 lp) { enum_win((u32)h, nx_is32 ? (u32)cb : cb, lp, 1); return 1; }
static BOOL WINAPI u_EnumThreadWindows(u32 t, u64 cb, u64 lp) { return u_EnumWindows(cb, lp); }
static u64 find_win(const void *c, const void *t, int wide) {
    nx_cls *cl = c ? cls_arg(c, wide) : 0; if (c && !cl) return 0; char tu[300] = ""; if (t) { if (wide) nx_w2u(t, -1, tu, 300); else nx_a2u(t, -1, tu, 300); }
    for (int i = 1; i < MAXWN; i++) if (WN[i].used && !WN[i].parent && (!cl || WN[i].cls == cl) && (!t || !strcmp(WN[i].text ? WN[i].text : "", tu))) return WN[i].h;
    return 0;
}
static u64 WINAPI u_FindWindowA(const char *c, const char *t) { return find_win(c, t, 0); }
static u64 WINAPI u_FindWindowW(const WCHAR *c, const WCHAR *t) { return find_win(c, t, 1); }
static u64 WINAPI u_FindWindowExA(u64 p, u64 a, const char *c, const char *t) { return p ? 0 : find_win(c, t, 0); }
static u64 WINAPI u_FindWindowExW(u64 p, u64 a, const WCHAR *c, const WCHAR *t) { return p ? 0 : find_win(c, t, 1); }
static int WINAPI u_GetClassNameA(u64 h, char *b, int n) { nx_w *w = wnd(h); if (!w || n <= 0) return 0; return nx_u2a(w->cls->name, b, n); }
static int WINAPI u_GetClassNameW(u64 h, WCHAR *b, int n) { nx_w *w = wnd(h); if (!w || n <= 0) return 0; return nx_u2w(w->cls->name, b, n); }
static u32 WINAPI u_GetWindowThreadProcessId(u64 h, u32 *pid) { if (pid) *pid = 0x40; nx_w *w = wnd(h); return w ? w->tid : 0; }
/* GetWindowLong / SetWindowLong */
static u64 wlong(nx_w *w, int i, u64 v, int set, int wide) {
    u64 o = 0;
    if (i >= 0) { if (!w->extra || i + (set == 2 ? 8 : 4) > w->nextra + 4) { nx_setlast(1413); return 0; } if (set == 2 || (!set && 0)) { memcpy(&o, w->extra + i, 8); if (set) memcpy(w->extra + i, &v, 8); } else { u32 t; memcpy(&t, w->extra + i, 4); o = t; if (set) { t = (u32)v; memcpy(w->extra + i, &t, 4); } } return o; }
    if (w->dlg && i >= -12 && 0) {}
    switch (i) {
    case -4: o = w->proc; if (set) w->proc = nx_is32 ? (u32)v : v; break;
    case -6: o = w->cls->inst; break;
    case -8: o = w->parent ? w->parent : w->owner; break;
    case -12: o = w->id; if (set) w->id = v; break;
    case -16: o = w->style; if (set) { w->style = (u32)v; layout(w); inval_all(w); } break;
    case -20: o = w->ex; if (set) w->ex = (u32)v; break;
    case -21: o = w->user; if (set) w->user = nx_is32 ? (u32)v : v; break;
    }
    return o;
}
static u64 dlg_long(nx_w *w, int i, u64 v, int set) {   /* DWLP_MSGRESULT 0, DWLP_DLGPROC 4/8, DWLP_USER 8/16 */
    u64 o = 0; int p = PSZ;
    if (i == 0) { o = w->msgres; if (set) w->msgres = v; } else if (i == p) { o = w->dlgproc; if (set) w->dlgproc = nx_is32 ? (u32)v : v; } else if (i == 2 * p) { o = w->dlguser; if (set) w->dlguser = v; } else return wlong(w, i - 3 * p, v, set, 0);
    return o;
}
static u64 get_long(u64 h, int i, u64 v, int set, int wide) { nx_w *w = wnd(h); if (!w) { nx_setlast(1400); return 0; } if (w->dlg && i >= 0) return dlg_long(w, i, v, set); return wlong(w, i, v, set, wide); }
static LONG WINAPI u_GetWindowLongA(u64 h, int i) { return (LONG)get_long(h, i, 0, 0, 0); }
static LONG WINAPI u_GetWindowLongW(u64 h, int i) { return (LONG)get_long(h, i, 0, 0, 1); }
static LONG WINAPI u_SetWindowLongA(u64 h, int i, LONG v) { return (LONG)get_long(h, i, (u64)(i64)v, 1, 0); }
static LONG WINAPI u_SetWindowLongW(u64 h, int i, LONG v) { return (LONG)get_long(h, i, (u64)(i64)v, 1, 1); }
static u64 WINAPI u_GetWindowLongPtrA(u64 h, int i) { return get_long(h, i, 0, 0, 0); }
static u64 WINAPI u_SetWindowLongPtrA(u64 h, int i, u64 v) { return get_long(h, i, v, nx_is32 ? 1 : 2, 0); }
static u32 WINAPI u_GetClassLongA(u64 h, int i) { nx_w *w = wnd(h); if (!w) return 0; nx_cls *c = w->cls; return i == -10 ? (u32)c->brush : i == -12 ? (u32)c->cursor : i == -14 ? (u32)c->icon : i == -24 ? (u32)c->proc : i == -26 ? c->style : i == -32 ? c->atom : 0; }
static u64 WINAPI u_GetClassLongPtrA(u64 h, int i) { nx_w *w = wnd(h); if (!w) return 0; nx_cls *c = w->cls; return i == -10 ? c->brush : i == -12 ? c->cursor : i == -14 ? c->icon : i == -24 ? c->proc : i == -26 ? c->style : i == -16 ? c->inst : 0; }
static u64 WINAPI u_SetClassLongPtrA(u64 h, int i, u64 v) { nx_w *w = wnd(h); if (!w) return 0; nx_cls *c = w->cls; u64 o = u_GetClassLongPtrA(h, i); if (i == -10) c->brush = v; else if (i == -12) c->cursor = v; else if (i == -14) c->icon = v; else if (i == -26) c->style = (u32)v; return o; }
static BOOL WINAPI u_SetPropA(u64 h, const char *n, u64 v) { nx_w *w = wnd(h); if (!w) return 0; u64 k = (u64)n < 0x10000 ? (u64)n : (u64)z_crc32((const u8 *)n, strlen(n)); for (int i = 0; i < 8; i++) if (!w->props[i][0] || w->props[i][0] == k) { w->props[i][0] = k; w->props[i][1] = v; return 1; } return 0; }
static u64 WINAPI u_GetPropA(u64 h, const char *n) { nx_w *w = wnd(h); if (!w) return 0; u64 k = (u64)n < 0x10000 ? (u64)n : (u64)z_crc32((const u8 *)n, strlen(n)); for (int i = 0; i < 8; i++) if (w->props[i][0] == k) return w->props[i][1]; return 0; }
static u64 WINAPI u_RemovePropA(u64 h, const char *n) { nx_w *w = wnd(h); if (!w) return 0; u64 k = (u64)n < 0x10000 ? (u64)n : (u64)z_crc32((const u8 *)n, strlen(n)); for (int i = 0; i < 8; i++) if (w->props[i][0] == k) { u64 v = w->props[i][1]; w->props[i][0] = 0; return v; } return 0; }
static BOOL WINAPI u_SetPropW(u64 h, const WCHAR *n, u64 v) { char u[100]; if ((u64)n < 0x10000) return u_SetPropA(h, (const char *)n, v); nx_w2u(n, -1, u, 100); return u_SetPropA(h, u, v); }
static u64 WINAPI u_GetPropW(u64 h, const WCHAR *n) { char u[100]; if ((u64)n < 0x10000) return u_GetPropA(h, (const char *)n); nx_w2u(n, -1, u, 100); return u_GetPropA(h, u); }
static u64 WINAPI u_RemovePropW(u64 h, const WCHAR *n) { char u[100]; if ((u64)n < 0x10000) return u_RemovePropA(h, (const char *)n); nx_w2u(n, -1, u, 100); return u_RemovePropA(h, u); }

/* ---------- texto de las ventanas ---------- */
static u64 msg_aw(nx_w *w, u32 m, u64 wp, u64 lp, int wide) {   /* convierte WM_SETTEXT/WM_GETTEXT si el que envia y la ventana no coinciden */
    if (!w) return 0;
    if (w->wide == wide || w->kind) { if (w->kind && w->wide != wide && (m == 0xC || m == 0xD)) { int sv = w->wide; w->wide = wide; u64 r = call_wp(w, m, wp, lp); w = wnd(w->h); if (w) w->wide = sv; return r; } return call_wp(w, m, wp, lp); }
    if (m == 0xC && lp) { char u[2048]; if (wide) nx_w2u((const WCHAR *)lp, -1, u, 2048); else nx_a2u((const char *)lp, -1, u, 2048); u8 t[4096]; if (w->wide) nx_u2w(u, (WCHAR *)t, 2048); else nx_u2a(u, (char *)t, 4096); return call_wp(w, m, wp, (u64)t); }
    if (m == 0xD && lp && wp) { u8 t[4096]; u64 r = call_wp(w, m, MIN(wp, 2048), (u64)t); (void)r; char u[4096]; if (w->wide) nx_w2u((WCHAR *)t, -1, u, 4096); else nx_a2u((char *)t, -1, u, 4096);
        return wide ? (u64)nx_u2w(u, (WCHAR *)lp, (int)wp) : (u64)nx_u2a(u, (char *)lp, (int)wp); }
    return call_wp(w, m, wp, lp);
}
static u64 WINAPI u_SendMessageA(u64 h, u32 m, u64 wp, u64 lp) { if ((u32)h == 0xFFFF) { for (int i = 1; i < MAXWN; i++) if (WN[i].used && !WN[i].parent) call_wp(&WN[i], m, wp, lp); return 0; } return msg_aw(wnd(h), m, wp, lp, 0); }
static u64 WINAPI u_SendMessageW(u64 h, u32 m, u64 wp, u64 lp) { if ((u32)h == 0xFFFF) return u_SendMessageA(h, m, wp, lp); return msg_aw(wnd(h), m, wp, lp, 1); }
static u64 WINAPI u_SendMessageTimeoutA(u64 h, u32 m, u64 wp, u64 lp, u32 f, u32 t, u64 *r) { u64 x = u_SendMessageA(h, m, wp, lp); if (r) nx_putp(r, x); return 1; }
static u64 WINAPI u_SendDlgItemMessageA(u64 h, int id, u32 m, u64 wp, u64 lp) { return u_SendMessageA(u_GetDlgItem(h, id), m, wp, lp); }
static u64 WINAPI u_SendDlgItemMessageW(u64 h, int id, u32 m, u64 wp, u64 lp) { return u_SendMessageW(u_GetDlgItem(h, id), m, wp, lp); }
static BOOL WINAPI u_PostMessageA(u64 h, u32 m, u64 wp, u64 lp) { if (h && !wnd(h) && (u32)h != 0xFFFF) { nx_setlast(1400); return 0; } return post((u32)h, m, wp, lp); }
static BOOL WINAPI u_PostThreadMessageA(u32 t, u32 m, u64 wp, u64 lp) { return post(0, m, wp, lp); }
static void WINAPI u_PostQuitMessage(int c) { quit_posted = 1; quit_code = c; nx_log("PostQuitMessage %d", c); }
static BOOL WINAPI u_SetWindowTextA(u64 h, const char *t) { return (u32)u_SendMessageA(h, 0xC, 0, (u64)t) != 0 || 1; }
static BOOL WINAPI u_SetWindowTextW(u64 h, const WCHAR *t) { return (u32)u_SendMessageW(h, 0xC, 0, (u64)t) != 0 || 1; }
static int WINAPI u_GetWindowTextA(u64 h, char *b, int n) { if (n <= 0) return 0; b[0] = 0; return (int)u_SendMessageA(h, 0xD, n, (u64)b); }
static int WINAPI u_GetWindowTextW(u64 h, WCHAR *b, int n) { if (n <= 0) return 0; b[0] = 0; return (int)u_SendMessageW(h, 0xD, n, (u64)b); }
static int WINAPI u_GetWindowTextLengthA(u64 h) { return (int)u_SendMessageA(h, 0xE, 0, 0); }
static int WINAPI u_GetWindowTextLengthW(u64 h) { return (int)u_SendMessageW(h, 0xE, 0, 0); }
static BOOL WINAPI u_SetDlgItemTextA(u64 h, int id, const char *t) { return u_SetWindowTextA(u_GetDlgItem(h, id), t); }
static BOOL WINAPI u_SetDlgItemTextW(u64 h, int id, const WCHAR *t) { return u_SetWindowTextW(u_GetDlgItem(h, id), t); }
static u32 WINAPI u_GetDlgItemTextA(u64 h, int id, char *b, int n) { return u_GetWindowTextA(u_GetDlgItem(h, id), b, n); }
static u32 WINAPI u_GetDlgItemTextW(u64 h, int id, WCHAR *b, int n) { return u_GetWindowTextW(u_GetDlgItem(h, id), b, n); }
static BOOL WINAPI u_SetDlgItemInt(u64 h, int id, u32 v, BOOL sg) { char b[24]; snprintf(b, 24, sg ? "%d" : "%u", sg ? (int)v : v); return u_SetDlgItemTextA(h, id, b); }
static u32 WINAPI u_GetDlgItemInt(u64 h, int id, BOOL *ok, BOOL sg) { char b[32]; int n = u_GetDlgItemTextA(h, id, b, 32); char *e; i64 v = str2i(b, &e, 10, 0); int good = n > 0 && *e == 0; if (ok) *ok = good; return good ? (u32)v : 0; }
static BOOL WINAPI u_CheckDlgButton(u64 h, int id, u32 c) { u_SendMessageA(u_GetDlgItem(h, id), 0xF1, c, 0); return 1; }
static u32 WINAPI u_IsDlgButtonChecked(u64 h, int id) { return (u32)u_SendMessageA(u_GetDlgItem(h, id), 0xF0, 0, 0); }
static BOOL WINAPI u_CheckRadioButton(u64 h, int a, int b, int c) { for (int i = a; i <= b; i++) u_SendMessageA(u_GetDlgItem(h, i), 0xF1, i == c, 0); return 1; }

/* ---------- foco, captura y teclado ---------- */
static u64 WINAPI u_SetFocus(u64 hw) {
    u32 h = (u32)hw, old = focus; if (h == old) return old; nx_w *w = wnd(h); if (h && !w) return 0;
    focus = h; nx_w *o = wnd(old); if (o) { call_wp(o, 8, h, 0); if (o->kind) inval_all(o); }
    if (w) { nx_w *t = top_of(w); if (t) { active = t->h; t->lastfocus = h; } call_wp(w, 7, old, 0); w = wnd(h); if (w && w->kind) inval_all(w); }
    return old;
}
static u64 WINAPI u_GetFocus(void) { return focus; }
static u64 WINAPI u_SetCapture(u64 h) { u32 o = capture; capture = (u32)h; return o; }
static BOOL WINAPI u_ReleaseCapture(void) { u32 o = capture; capture = 0; if (o) send(o, 0x215, 0, 0); return 1; }
static u64 WINAPI u_GetCapture(void) { return capture; }
static i16 WINAPI u_GetKeyState(int vk) { vk &= 255; return keys[vk] & 0x80 ? (i16)0xFF80 : keys[vk] & 1; }
static i16 WINAPI u_GetAsyncKeyState(int vk) { if (vk == 1) return (mbtn & 1) ? (i16)0x8000 : 0; if (vk == 2) return (mbtn & 2) ? (i16)0x8000 : 0; nx_pump(0); vk &= 255; return keys[vk] & 0x80 ? (i16)0x8000 : 0; }
static BOOL WINAPI u_GetKeyboardState(u8 *k) { memcpy(k, keys, 256); return 1; }
static BOOL WINAPI u_SetKeyboardState(const u8 *k) { memcpy(keys, k, 256); return 1; }
static u32 WINAPI u_MapVirtualKeyA(u32 c, u32 t) { if (t == 0) return nx_sc_of(c); if (t == 2) return c >= 'A' && c <= 'Z' ? c : c >= 0x30 && c <= 0x39 ? c : 0; return c; }
static i16 WINAPI u_VkKeyScanA(char c) { u8 u = toupper(c); return (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') ? (i16)(u | ((c >= 'A' && c <= 'Z') ? 0x100 : 0)) : (i16)u; }
static u64 WINAPI u_GetKeyboardLayout(u32 t) { return 0x0C0A0C0A; }
static int WINAPI u_ToAscii(u32 vk, u32 sc, const u8 *ks, u16 *o, u32 f) { if (vk >= 'A' && vk <= 'Z') { *o = (ks[0x10] & 0x80) ? vk : vk + 32; return 1; } if (vk >= '0' && vk <= '9') { *o = vk; return 1; } if (vk == 0x20) { *o = ' '; return 1; } return 0; }
static void key_event(zevent *e) {
    u16 vk = nx_vk_of(e->key); int down = e->type == EV_KEY;
    keys[0x10] = (e->mods & M_SHIFT) ? 0x80 : 0; keys[0x11] = (e->mods & M_CTRL) ? 0x80 : 0; keys[0x12] = (e->mods & M_ALT) ? 0x80 : 0; keys[0xA0] = keys[0x10]; keys[0xA2] = keys[0x11];
    if (!vk) return; int was = keys[vk] & 0x80; if (down) { keys[vk] = 0x80 | (was ? keys[vk] & 1 : (keys[vk] & 1) ^ 1); } else keys[vk] &= 1;
    u32 to = focus ? focus : active; if (!to) return; int alt = (e->mods & M_ALT) != 0 && vk != 0x12;
    u32 sc = nx_sc_of(vk); u64 lp = 1 | (u64)sc << 16 | (vk >= 0x21 && vk <= 0x2E ? 1ULL << 24 : 0) | (alt ? 1ULL << 29 : 0) | (was ? 1ULL << 30 : 0) | (down ? 0 : 3ULL << 30);
    u32 m = down ? (alt ? 0x104 : 0x100) : (alt ? 0x105 : 0x101);
    post(to, m, vk, lp);
    if (down) { u32 ch = e->ch; if (ch == '\n') ch = '\r'; if (ch == 127) ch = 0; int k = key_n++ % 16; key_t[k] = Q[(qt + QN - 1) % QN].time; key_vk[k] = vk; key_ch[k] = ch; }
}
static BOOL WINAPI u_TranslateMessage(const u8 *m) {
    qmsg q; get_msg(m, &q); if (q.msg != 0x100 && q.msg != 0x104) return 0;
    for (int i = 0; i < 16; i++) if (key_t[i] == q.time && key_vk[i] == q.wp && key_ch[i]) { nx_w *w = wnd(q.hwnd); u32 ch = key_ch[i];
            if (w && !w->wide && ch >= 128) ch = (u8)uni_to_cp(nx_acp, ch); post(q.hwnd, q.msg == 0x104 ? 0x106 : 0x102, ch, q.lp & 0xFFFFFFFF); return 1; }
    return 0;
}

/* ---------- raton ---------- */
static nx_w *hit(nx_w *w, int x, int y) {   /* x, y relativos al cliente de w */
    for (int i = MAXWN - 1; i > 0; i--) { nx_w *k = &WN[i]; if (k->used && k->parent == w->h && k->visible && x >= k->x && y >= k->y && x < k->x + k->w && y < k->y + k->ht && k->kind != K_DIALOG + 100) {
            if (k->kind == K_STATIC && !(k->style & 0x100)) continue;   /* los STATIC sin SS_NOTIFY no reciben el raton */
            if (k->kind == K_BUTTON && (k->style & 15) == 7) continue;   /* marco de grupo */
            if (!k->enabled) return 0; return hit(k, x - k->x - k->bx, y - k->y - k->by); } }
    return w;
}
static void rel_pos(nx_w *w, int *x, int *y) { int ox, oy, a, b, c, d; if (client_org(w, &ox, &oy, &a, &b, &c, &d)) { *x -= ox; *y -= oy; } }
static void menu_bar_click(nx_w *w, int x);
static void mouse_event(nx_w *t, zevent *e) {
    int cx = e->x, cy = e->y; int sx, sy; zw_screen(t->zw, cx, cy, &sx, &sy); mouse_x = sx; mouse_y = sy;
    if (e->type == EV_DOWN && cy < t->menuh) { menu_bar_click(t, cx); return; }
    if (e->type == EV_DOWN) mbtn |= e->btn; if (e->type == EV_UP) mbtn &= ~e->btn;
    nx_w *target; int x = cx, y = cy;
    if (capture && wnd(capture)) { target = wnd(capture); rel_pos(target, &x, &y); }
    else { target = hit(t, cx, cy - t->menuh); if (!target) return; rel_pos(target, &x, &y); }
    if (!target->enabled || !top_of(target)->enabled) return;
    u64 keysw = (mbtn & 1 ? 1 : 0) | (mbtn & 2 ? 2 : 0) | (mbtn & 4 ? 16 : 0) | (e->mods & M_SHIFT ? 4 : 0) | (e->mods & M_CTRL ? 8 : 0);
    u64 lp = (u64)(x & 0xFFFF) | (u64)(y & 0xFFFF) << 16;
    if (e->type == EV_MOVE) { post(target->h, 0x200, keysw, lp); return; }
    if (e->type == EV_WHEEL) { u32 to = focus ? focus : target->h; i16 d = (i32)e->key > 0 ? 120 : -120; post(to, 0x20A, keysw | (u64)(u16)d << 16, (u64)(sx & 0xFFFF) | (u64)(sy & 0xFFFF) << 16); return; }
    int b = e->btn & 1 ? 0 : e->btn & 2 ? 1 : 2; u32 base = b == 0 ? 0x201 : b == 1 ? 0x204 : 0x207;
    if (e->type == EV_DOWN) {
        u64 now = z_ms(); int dbl = (target->cls->style & 8) && lastdown_h == target->h && lastdown_b == b && now - lastdown_t < 500 && MAX(x - lastdown_x, lastdown_x - x) < 5 && MAX(y - lastdown_y, lastdown_y - y) < 5;
        lastdown_h = dbl ? 0 : target->h; lastdown_t = now; lastdown_x = x; lastdown_y = y; lastdown_b = b;
        if (t->h != active) { active = t->h; }
        post(target->h, dbl ? base + 2 : base, keysw, lp);
        if (b == 1) post(target->h, 0x7B, target->h, (u64)(sx & 0xFFFF) | (u64)(sy & 0xFFFF) << 16);
    } else post(target->h, base + 1, keysw, lp);
}
static BOOL WINAPI u_GetCursorPos(i32 *p) { p[0] = mouse_x; p[1] = mouse_y; return 1; }
static BOOL WINAPI u_SetCursorPos(int x, int y) { return 1; }
static u64 WINAPI u_SetCursor(u64 c) { static u64 cur; u64 o = cur; cur = c; return o; }
static u64 WINAPI u_GetCursor(void) { return 0x10011; }
static int WINAPI u_ShowCursor(BOOL s) { static int n; n += s ? 1 : -1; return n; }
static u64 WINAPI u_LoadCursorA(u64 i, const char *n) { return 0x10011; }
static u64 WINAPI u_LoadIconA(u64 i, const char *n) { return 0x10021; }
static u32 WINAPI u_GetDoubleClickTime(void) { return 500; }
static u64 WINAPI u_WindowFromPoint(u64 pt) { return active; }
static u64 WINAPI u_ChildWindowFromPoint(u64 h, u64 pt) { nx_w *w = wnd(h); if (!w) return 0; nx_w *k = hit(w, (i32)pt, (i32)(pt >> 32)); return k ? k->h : h; }

/* ---------- eventos de ZunzunOS ---------- */
void u32_win_event(zevent *e) {
    nx_w *t = 0; for (int i = 1; i < MAXWN; i++) if (WN[i].used && WN[i].zw && (u32)WN[i].zw->id == e->win) { t = &WN[i]; break; }
    if (!t) return;
    switch (e->type) {
    case EV_CLOSE: if (t->enabled) call_wp(t, 0x112, 0xF060, 0); else { for (int i = 1; i < MAXWN; i++) if (WN[i].used && WN[i].owner == t->h && WN[i].dlg) { call_wp(&WN[i], 0x112, 0xF060, 0); break; } } break;
    case EV_RESIZE: zw_resized(t->zw, e->x, e->y); t->cw = t->zw->w; t->ch = t->zw->h - t->menuh; t->w = t->cw + 2 * t->bx; t->ht = t->ch + t->by + t->bx;
        call_wp(t, 5, 0, (u64)(t->cw & 0xFFFF) | (u64)(t->ch & 0xFFFF) << 16); g_clear(t->zw, 0xF0F0F0); inval_all(t); break;
    case EV_KEY: case EV_KEYUP: if (t->enabled || 1) key_event(e); break;
    case EV_MOVE: case EV_DOWN: case EV_UP: case EV_WHEEL: mouse_event(t, e); break;
    case EV_FOCUS:
        if (!t->enabled) { for (int i = 1; i < MAXWN; i++) if (WN[i].used && WN[i].owner == t->h && WN[i].zw && WN[i].visible) { zw_op(WN[i].zw->id, 1, 0, 0); break; } break; }   /* hay un dialogo modal encima */
        active = t->h; call_wp(t, 0x86, 1, 0); call_wp(t, 6, 1, 0);
        if (!focus || top_of(wnd(focus)) != t) { nx_w *lf = wnd(t->lastfocus); u_SetFocus(lf && top_of(lf) == t ? lf->h : t->h); }
        inval_all(t); break;
    case EV_BLUR: call_wp(t, 0x86, 0, 0); call_wp(t, 6, 0, 0); break;
    case EV_REDRAW: inval_all(t); break;
    }
}

/* ---------- bucle de mensajes ---------- */
static int fetch(qmsg *q, u32 h, u32 a, u32 b, int remove, int wait) {
    for (;;) {
        for (int k = 0; k < 64 && nx_pump(0); k++) {}
        if (take(q, h, a, b, remove)) return 1;
        if (quit_posted && !h && (!a || a <= 0x12)) { *q = (qmsg){0, 0x12, (u64)quit_code, 0, (u32)z_ms(), mouse_x, mouse_y}; if (remove) quit_posted = 0; return 1; }
        if (paint_msg(q, h, a, b)) return 1;
        if (timer_msg(q, h, a, b)) return 1;
        u32_present_all();
        if (!wait) return 0;
        long tw = timer_wait(); nx_pump(tw < 0 ? -1 : tw);
    }
}
static BOOL WINAPI u_GetMessageA(u8 *m, u64 h, u32 a, u32 b) { qmsg q; fetch(&q, (u32)h, a, b, 1, 1); put_msg(m, &q); return q.msg != 0x12; }
static BOOL WINAPI u_PeekMessageA(u8 *m, u64 h, u32 a, u32 b, u32 rm) { qmsg q; if (!fetch(&q, (u32)h, a, b, rm & 1, 0)) return 0; put_msg(m, &q); return 1; }
static BOOL WINAPI u_WaitMessage(void) { if (qh == qt) { u32_present_all(); long tw = timer_wait(); nx_pump(tw < 0 ? -1 : tw); } return 1; }
static u32 WINAPI u_MsgWaitForMultipleObjects(u32 n, const HANDLE *hs, BOOL all, u32 ms, u32 mask) { extern u32 nx_wait(u32, const HANDLE *, int, BOOL, u32, int); u32_present_all(); return nx_wait(n, hs, PSZ, all, ms, 1); }
static u32 WINAPI u_MsgWaitForMultipleObjectsEx(u32 n, const HANDLE *hs, u32 ms, u32 mask, u32 f) { return u_MsgWaitForMultipleObjects(n, hs, 0, ms, mask); }
static u64 WINAPI u_DispatchMessageA(const u8 *m) {
    qmsg q; get_msg(m, &q);
    if (q.msg == 0x113 && q.lp) return nx_call(nx_is32 ? (u32)q.lp : q.lp, 4, (u64)q.hwnd, 0x113ULL, q.wp, z_ms());
    nx_w *w = wnd(q.hwnd); if (!w) return 0;
    return call_wp(w, q.msg, q.wp, q.lp);
}
static u32 WINAPI u_GetMessageTime(void) { return (u32)z_ms(); }
static u32 WINAPI u_GetMessagePos(void) { return (mouse_x & 0xFFFF) | (u32)(mouse_y & 0xFFFF) << 16; }
static u32 WINAPI u_GetQueueStatus(u32 f) { return qh != qt ? 0x00040004 : 0; }
static BOOL WINAPI u_InSendMessage(void) { return 0; }
static u32 WINAPI u_RegisterWindowMessageA(const char *n) { static u32 next = 0xC000; return next++; }
static u64 WINAPI u_CallWindowProcA(u64 proc, u64 h, u32 m, u64 wp, u64 lp) { if (nx_is32) { proc = (u32)proc; wp = (u32)wp; lp = (u32)lp; } return nx_call(proc, 4, (u64)(u32)h, (u64)m, wp, lp); }

/* ---------- DefWindowProc ---------- */
static u64 bg_brush(nx_w *w) { u64 b = w->cls->brush; return b ? b : 0; }
static u64 def_proc(u64 hw, u32 m, u64 wp, u64 lp, int wide) {
    nx_w *w = wnd(hw); if (!w) return 0;
    switch (m) {
    case 0x81: { u64 nm = nx_getp((const u8 *)lp + (nx_is32 ? 36 : 48)); if (nm && nm >= 0x10000) { char u[512]; if (wide) nx_w2u((const WCHAR *)nm, -1, u, 512); else nx_a2u((const char *)nm, -1, u, 512); set_text(w, u); } return 1; }
    case 0xC: { char u[2048] = ""; if (lp) { if (wide) nx_w2u((const WCHAR *)lp, -1, u, 2048); else nx_a2u((const char *)lp, -1, u, 2048); } set_text(w, u); return 1; }
    case 0xD: { if (!wp) return 0; const char *t = w->text ? w->text : ""; return wide ? (u64)nx_u2w(t, (WCHAR *)lp, (int)wp) : (u64)nx_u2a(t, (char *)lp, (int)wp); }
    case 0xE: { const char *t = w->text ? w->text : ""; WCHAR tw[2048]; return wide ? (u64)nx_u2w(t, tw, 2048) : (u64)nx_u2a(t, (char *)tw, 4096); }
    case 0x10: u_DestroyWindow(hw); return 0;
    case 0x14: { u64 br = bg_brush(w); if (!br) return 0; i32 r[4] = {0, 0, w->cw, w->ch}; gdi_fill_rect(wp, r, br); return 1; }
    case 0xF: { u8 ps[80]; u_BeginPaint(hw, ps); u_EndPaint(hw, ps); return 0; }
    case 0x112: if ((wp & 0xFFF0) == 0xF060) call_wp(w, 0x10, 0, 0); return 0;
    case 0x104: if (wp == 0x73) { nx_w *t = top_of(w); if (t) call_wp(t, 0x112, 0xF060, 0); } return 0;
    case 0x84: return 1;
    case 0x21: return 1;
    case 0x20: return 0;
    case 0x86: return 1;
    case 6: if ((wp & 0xFFFF) && !w->parent && (!focus || top_of(wnd(focus)) != w)) u_SetFocus(hw); return 0;
    case 0x7B: return 0;
    case 0x133: case 0x134: { gd_SetTextColor(wp, gd_GetSysColor(8)); gd_SetBkColor(wp, gd_GetSysColor(5)); return gdi_sysbrush(5); }
    case 0x132: case 0x135: case 0x136: case 0x137: case 0x138: { gd_SetTextColor(wp, gd_GetSysColor(18)); gd_SetBkColor(wp, gd_GetSysColor(15)); return gdi_sysbrush(15); }
    case 0x24: return 0;
    case 0x31: return w->font;
    case 0x30: w->font = wp; if (lp) inval_all(w); return 0;
    case 0x87: return 0;
    }
    return 0;
}
static u64 WINAPI u_DefWindowProcA(u64 h, u32 m, u64 wp, u64 lp) { return def_proc(h, m, wp, lp, 0); }
static u64 WINAPI u_DefWindowProcW(u64 h, u32 m, u64 wp, u64 lp) { return def_proc(h, m, wp, lp, 1); }

/* ---------- dibujo de user32 ---------- */
static u64 ctl_font(nx_w *w) { return w->font ? w->font : gd_GetStockObject(13); }
static int u8_to32(const char *s, u32 *o, int cap) { int k = 0; const char *p = s; while (*p && k < cap) { u32 c = (u8)*p; if (c >= 0x80) c = utf8_next(&p), p--; o[k++] = c; p++; } return k; }
/* DrawText: lineas, alineacion, '&' de acceso; t en UTF-32 */
static int draw_text32(u64 dc, const u32 *t, int n, i32 *rc, u32 f) {
    int s = 1; { nx_dc *d = dc_get(dc); if (d) s = gdi_font_scale(d->s.font); } int cw = 8 * s, lh = 16 * s;
    u32 lines[64][256]; int ln[64], nl = 0, under[64]; for (int i = 0; i < 64; i++) under[i] = -1;
    int maxw = rc[2] - rc[0], i = 0;
    while (i < n && nl < 64) {
        int k = 0, lastsp = -1, lastsp_i = 0;
        for (; i < n && k < 255; i++) {
            u32 c = t[i];
            if (c == '\r') continue; if (c == '\n' && !(f & 0x20)) { i++; break; }
            if (c == '&' && !(f & 0x800)) { if (i + 1 < n && t[i + 1] == '&') i++; else { if (i + 1 < n) under[nl] = k; continue; } }
            if (c == '\t') c = ' ';
            if ((f & 0x10) && !(f & 0x20) && k * cw >= maxw && k) { if (lastsp >= 0) { k = lastsp; i = lastsp_i + 1; } break; }
            if (c == ' ') { lastsp = k; lastsp_i = i; }
            lines[nl][k++] = c;
        }
        ln[nl++] = k;
        if ((f & 0x10) && i < n && t[i] == ' ') i++;
    }
    int th = nl * lh, y = rc[1];
    if (f & 0x20) { if (f & 4) y = rc[1] + (rc[3] - rc[1] - lh) / 2; else if (f & 8) y = rc[3] - lh; }
    if (f & 0x400) { int mw = 0; for (int j = 0; j < nl; j++) mw = MAX(mw, ln[j] * cw); rc[2] = rc[0] + mw; rc[3] = rc[1] + th; return th; }
    for (int j = 0; j < nl; j++) { int x = rc[0], lw = ln[j] * cw; if (f & 1) x = rc[0] + (maxw - lw) / 2; else if (f & 2) x = rc[2] - lw;
        gdi_text(dc, x, y + j * lh, lines[j], ln[j], 0, 0);
        if (under[j] >= 0) { nx_dc *d = dc_get(dc); if (d) { u64 pen = mk_pen(0, s, d->s.tcol); u64 op = gd_SelectObject(dc, pen); gd_MoveToEx(dc, x + under[j] * cw, y + j * lh + 14 * s, 0); gd_LineTo(dc, x + under[j] * cw + cw, y + j * lh + 14 * s); gd_SelectObject(dc, op); gd_DeleteObject(pen); } } }
    return th;
}
static int WINAPI u_DrawTextA(u64 dc, const char *s, int n, i32 *rc, u32 f) { u32 t[2048]; int k = a2u32(s, n, t, 2048); return draw_text32(dc, t, k, rc, f); }
static int WINAPI u_DrawTextW(u64 dc, const WCHAR *s, int n, i32 *rc, u32 f) { u32 t[2048]; int k = w2u32(s, n, t, 2048); return draw_text32(dc, t, k, rc, f); }
static int WINAPI u_DrawTextExA(u64 dc, char *s, int n, i32 *rc, u32 f, void *p) { return u_DrawTextA(dc, s, n, rc, f); }
static int WINAPI u_DrawTextExW(u64 dc, WCHAR *s, int n, i32 *rc, u32 f, void *p) { return u_DrawTextW(dc, s, n, rc, f); }
static int WINAPI u_FillRect(u64 dc, const i32 *r, u64 br) { return gdi_fill_rect(dc, r, br); }
static int WINAPI u_FrameRect(u64 dc, const i32 *r, u64 br) { return gd_FrameRect(dc, r, br); }
static BOOL WINAPI u_InvertRect(u64 dc, const i32 *r) { return gd_InvertRect(dc, r); }
static void hline(u64 dc, int x0, int x1, int y, u32 c) { i32 r[4] = {x0, y, x1, y + 1}; u64 b = mk_brush(0, c); gdi_fill_rect(dc, r, b); gd_DeleteObject(b); }
static void vline(u64 dc, int x, int y0, int y1, u32 c) { i32 r[4] = {x, y0, x + 1, y1}; u64 b = mk_brush(0, c); gdi_fill_rect(dc, r, b); gd_DeleteObject(b); }
static void edge3d(u64 dc, int x, int y, int w, int h, int sunken) {
    u32 lt = sunken ? 0xA0A0A0 : 0xFFFFFF, rb = sunken ? 0xFFFFFF : 0x696969, lt2 = sunken ? 0x696969 : 0xE3E3E3, rb2 = sunken ? 0xE3E3E3 : 0xA0A0A0;   /* COLORREF gris: igual en BGR */
    hline(dc, x, x + w - 1, y, lt); vline(dc, x, y, y + h - 1, lt); hline(dc, x, x + w, y + h - 1, rb); vline(dc, x + w - 1, y, y + h, rb);
    hline(dc, x + 1, x + w - 2, y + 1, lt2); vline(dc, x + 1, y + 1, y + h - 2, lt2); hline(dc, x + 1, x + w - 1, y + h - 2, rb2); vline(dc, x + w - 2, y + 1, y + h - 1, rb2);
}
static BOOL WINAPI u_DrawEdge(u64 dc, i32 *r, u32 e, u32 f) { edge3d(dc, r[0], r[1], r[2] - r[0], r[3] - r[1], (e & 0xA) != 0 && !(e & 5)); if (f & 0x2000) { r[0] += 2; r[1] += 2; r[2] -= 2; r[3] -= 2; } return 1; }
static BOOL WINAPI u_DrawFocusRect(u64 dc, const i32 *r) { for (int x = r[0]; x < r[2]; x += 2) { gd_SetPixel(dc, x, r[1], 0); gd_SetPixel(dc, x, r[3] - 1, 0); } for (int y = r[1]; y < r[3]; y += 2) { gd_SetPixel(dc, r[0], y, 0); gd_SetPixel(dc, r[2] - 1, y, 0); } return 1; }
static BOOL WINAPI u_DrawFrameControl(u64 dc, i32 *r, u32 t, u32 s) { edge3d(dc, r[0], r[1], r[2] - r[0], r[3] - r[1], (s & 0x200) != 0); return 1; }
static BOOL WINAPI u_DrawIcon(u64 dc, int x, int y, u64 i) { return 1; }
static BOOL WINAPI u_DrawIconEx(u64 dc, int x, int y, u64 i, int w, int h, u32 st, u64 b, u32 f) { return 1; }
static LONG WINAPI u_TabbedTextOutA(u64 dc, int x, int y, const char *s, int n, int nt, const int *t, int o) { gd_TextOutA(dc, x, y, s, n); return n * 8 | 16 << 16; }
static u32 WINAPI u_GetTabbedTextExtentA(u64 dc, const char *s, int n, int nt, const int *t) { return n * 8 | 16 << 16; }

#include "u32c.c"
