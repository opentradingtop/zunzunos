/* Nectar: la consola de los programas de Windows (80 x 25, 16 colores, historial con la rueda del raton).
   Los programas de consola la abren al empezar; los de ventanas solo si llaman a AllocConsole. */
#include "nx.h"

#define CW 80
#define CH 25
#define HL 400
static u32 cc[CH][CW]; static u16 ca[CH][CW];
static u32 hc[HL][CW]; static u16 ha[HL][CW]; static int nh, view;
static int cx, cy, cvis = 1, con_on, con_ever, dirty; static u16 attr = 7; static zwin *cw; static u64 last_present;
int con_gui;   /* el programa es de ventanas: escribir no abre la consola */
u32 con_mode_in = 0x1F7, con_mode_out = 3; int con_cp_in = 850, con_cp_out = 850;
static char con_name[80] = "Néctar";
static con_key kq[256]; static int kqh, kqt;
static char logline[400]; static int logn;
static const u32 PAL[16] = {0x000000, 0x000080, 0x008000, 0x008080, 0x800000, 0x800080, 0x808000, 0xC0C0C0, 0x808080, 0x0000FF, 0x00FF00, 0x00FFFF, 0xFF0000, 0xFF00FF, 0xFFFF00, 0xFFFFFF};

/* ---------- teclas: HID de ZunzunOS -> teclas virtuales y codigos de exploracion de Windows ---------- */
u16 nx_vk_of(u32 k) {
    if (k >= 4 && k <= 29) return 'A' + k - 4;
    if (k >= 30 && k <= 38) return '1' + k - 30; if (k == 39) return '0';
    if (k >= 0x3A && k <= 0x45) return 0x70 + k - 0x3A;
    if (k >= 0x59 && k <= 0x61) return 0x61 + k - 0x59; if (k == 0x62) return 0x60;
    switch (k) {
    case 0x28: case 0x58: return 0x0D; case 0x29: return 0x1B; case 0x2A: return 0x08; case 0x2B: return 0x09; case 0x2C: return 0x20;
    case 0x2D: return 0xBD; case 0x2E: return 0xBB; case 0x2F: return 0xDB; case 0x30: return 0xDD; case 0x31: case 0x32: return 0xDC;
    case 0x33: return 0xBA; case 0x34: return 0xDE; case 0x35: return 0xC0; case 0x36: return 0xBC; case 0x37: return 0xBE; case 0x38: return 0xBF;
    case 0x39: return 0x14; case 0x46: return 0x2C; case 0x47: return 0x91; case 0x48: return 0x13;
    case 0x49: return 0x2D; case 0x4A: return 0x24; case 0x4B: return 0x21; case 0x4C: return 0x2E; case 0x4D: return 0x23; case 0x4E: return 0x22;
    case 0x4F: return 0x27; case 0x50: return 0x25; case 0x51: return 0x28; case 0x52: return 0x26; case 0x53: return 0x90;
    case 0x54: return 0x6F; case 0x55: return 0x6A; case 0x56: return 0x6D; case 0x57: return 0x6B; case 0x63: return 0x6E; case 0x64: return 0xE2;
    case 0xE0: case 0xE4: return 0x11; case 0xE1: case 0xE5: return 0x10; case 0xE2: case 0xE6: return 0x12; case 0xE3: case 0xE7: return 0x5B;
    }
    return 0;
}
u16 nx_sc_of(u16 vk) {
    static const u8 L[26] = {0x1E,0x30,0x2E,0x20,0x12,0x21,0x22,0x23,0x17,0x24,0x25,0x26,0x32,0x31,0x18,0x19,0x10,0x13,0x1F,0x14,0x16,0x2F,0x11,0x2D,0x15,0x2C};
    if (vk >= 'A' && vk <= 'Z') return L[vk - 'A']; if (vk >= '1' && vk <= '9') return 2 + vk - '1'; if (vk == '0') return 0x0B;
    if (vk >= 0x70 && vk <= 0x79) return 0x3B + vk - 0x70; if (vk == 0x7A) return 0x57; if (vk == 0x7B) return 0x58;
    switch (vk) { case 0x0D: return 0x1C; case 0x1B: return 1; case 8: return 0x0E; case 9: return 0x0F; case 0x20: return 0x39;
    case 0x26: return 0x48; case 0x28: return 0x50; case 0x25: return 0x4B; case 0x27: return 0x4D; case 0x24: return 0x47; case 0x23: return 0x4F;
    case 0x21: return 0x49; case 0x22: return 0x51; case 0x2D: return 0x52; case 0x2E: return 0x53; case 0x10: return 0x2A; case 0x11: return 0x1D; case 0x12: return 0x38; }
    return 0;
}

/* ---------- pantalla ---------- */
static void draw(void) {
    if (!cw) return;
    static u32 bc[CW]; static u16 ba[CW]; if (!bc[0]) for (int x = 0; x < CW; x++) { bc[x] = ' '; ba[x] = 7; }
    for (int y = 0; y < CH; y++) {
        u32 *lc = bc; u16 *la = ba;
        if (y < view) { int hy = nh - view + y; if (hy >= 0 && hy >= nh - HL) { lc = hc[hy % HL]; la = ha[hy % HL]; } }
        else { lc = cc[y - view]; la = ca[y - view]; }
        for (int x = 0; x < CW; x++) {
            u16 a = la[x]; int px = 4 + x * 8, py = 4 + y * 16;
            g_rect(cw, px, py, 8, 16, PAL[(a >> 4) & 15]);
            u32 ch = lc[x]; if (ch > 32) g_glyph(cw, px, py, ch < 128 ? (int)ch : uni_to_cp(437, ch), PAL[a & 15]);
        }
    }
    if (cvis && !view && cy < CH && cx < CW) g_rect(cw, 4 + cx * 8, 4 + cy * 16 + 13, 8, 2, PAL[ca[cy][cx] & 15] ? PAL[ca[cy][cx] & 15] : 0xC0C0C0);
    if (view) { char t[60]; snprintf(t, 60, " %s ", tr("Historial: rueda o tecla para volver")); g_rect(cw, cw->w - 8 * (int)strlen(t) - 8, 4, 8 * strlen(t), 16, 0x0E7490); g_text(cw, cw->w - 8 * strlen(t) - 8, 4, t, 0xFFFFFF); }
}
static void present(void) { if (!cw) return; draw(); zw_present(cw); dirty = 0; last_present = z_ms(); }
static int in_line;
void con_flush(void) { if (logn && !in_line) { logline[logn] = 0; nx_log("consola: %s", logline); logn = 0; } if (cw && dirty) present(); }
int con_used(void) { return con_on; }
void con_open(void) {
    if (con_on) return; con_on = con_ever = 1;
    for (int y = 0; y < CH; y++) for (int x = 0; x < CW; x++) { cc[y][x] = ' '; ca[y][x] = 7; }
    cw = zw_new(con_name, 90, 60, CW * 8 + 8, CH * 16 + 8, WF_DECOR);
    if (cw) { g_clear(cw, 0); present(); }
    nx_log("consola abierta");
}
void con_title(const char *u) { strncpy0(con_name, u, 80); if (cw) zw_title(cw->id, con_name); }
static void scroll_up(void) {
    int k = nh % HL; memcpy(hc[k], cc[0], sizeof cc[0]); memcpy(ha[k], ca[0], sizeof ca[0]); nh++;
    memmove(cc, cc[1], sizeof cc[0] * (CH - 1)); memmove(ca, ca[1], sizeof ca[0] * (CH - 1));
    for (int x = 0; x < CW; x++) { cc[CH - 1][x] = ' '; ca[CH - 1][x] = attr; }
}
static void newline(void) { cx = 0; if (++cy >= CH) { scroll_up(); cy = CH - 1; } }
static void put_ch(u32 c) {
    if (logn < (int)sizeof logline - 5 && c != '\n' && c != '\r') { if (c < 128) logline[logn++] = c >= 32 ? c : '.'; else logn += utf8_put(c, logline + logn); }
    if (c == '\n') { if (logn || 1) { logline[logn] = 0; nx_log("consola: %s", logline); logn = 0; } if (con_mode_out & 1) newline(); else { cx = 0; newline(); } return; }
    if (con_mode_out & 1) {
        if (c == '\r') { cx = 0; return; } if (c == 8) { if (cx > 0) cx--; return; } if (c == 7) return;
        if (c == '\t') { int n = 8 - cx % 8; while (n--) put_ch(' '); return; }
    }
    if (cx >= CW) newline();
    cc[cy][cx] = c; ca[cy][cx] = attr; cx++;
    if (cx >= CW && (con_mode_out & 2)) newline();
}
static u8 u8p[4]; static int u8n;
void con_write(const u8 *b, long n, int wide) {
    if (!con_on) { if (con_gui) { for (long i = 0; i < n; i++) { u32 c = wide ? ((const u16 *)b)[i] : cp_to_uni(con_cp_out, b[i]); if (c == '\n') { logline[logn] = 0; nx_log("salida: %s", logline); logn = 0; } else if (logn < 390 && c >= 32) logn += utf8_put(c, logline + logn); } return; } con_open(); }
    if (view) view = 0;
    if (wide) { const u16 *w = (const u16 *)b; for (long i = 0; i < n / 2; i++) put_ch(w[i]); }
    else if (con_cp_out == 65001) {
        for (long i = 0; i < n; i++) { u8p[u8n++] = b[i]; u8 c0 = u8p[0]; int need = c0 < 0x80 ? 1 : c0 >= 0xF0 ? 4 : c0 >= 0xE0 ? 3 : c0 >= 0xC0 ? 2 : 1;
            if (u8n >= need) { char t[5] = {0}; memcpy(t, u8p, u8n); const char *p = t; u32 c = need == 4 ? '?' : (u32)utf8_next(&p); put_ch(c); u8n = 0; } }
    } else for (long i = 0; i < n; i++) put_ch(cp_to_uni(con_cp_out, b[i]));
    dirty = 1; if (z_ms() - last_present >= 33) { present(); nx_pump(0); }
}
void con_set_attr(u16 a) { attr = a & 0xFF; }
u16 con_get_attr(void) { return attr; }
void con_goto(int x, int y) { cx = MAX(0, MIN(x, CW - 1)); cy = MAX(0, MIN(y, CH - 1)); dirty = 1; }
void con_where(int *x, int *y) { *x = MIN(cx, CW - 1); *y = cy; }
void con_size(int *w, int *h) { *w = CW; *h = CH; }
void con_cursor(int v, int s) { cvis = v; dirty = 1; }
void con_cls_rect(int x, int y, int n, u32 ch, int a, int setch, int seta) {
    for (int i = 0; i < n; i++) { if (y >= CH) break; if (x >= 0 && y >= 0 && x < CW) { if (setch) cc[y][x] = ch; if (seta) ca[y][x] = a; } if (++x >= CW) { x = 0; y++; } }
    dirty = 1;
}
void con_put_cell(int x, int y, u32 ch, int a) { if (x >= 0 && y >= 0 && x < CW && y < CH) { cc[y][x] = ch; ca[y][x] = a; dirty = 1; } }
void con_get_cell(int x, int y, u32 *ch, u16 *a) { if (x >= 0 && y >= 0 && x < CW && y < CH) { *ch = cc[y][x]; *a = ca[y][x]; } else { *ch = ' '; *a = 7; } }

/* ---------- teclado ---------- */
static void kpush(con_key k) { int n = (kqt + 1) % 256; if (n != kqh) { kq[kqt] = k; kqt = n; } }
int con_peek_key(con_key *k, int remove) { if (kqh == kqt) return 0; if (k) *k = kq[kqh]; if (remove) kqh = (kqh + 1) % 256; int n = (kqt - kqh + 256) % 256; return remove ? 1 : n; }
int con_event(zevent *e) {
    if (!cw || e->win != (u32)cw->id) return 0;
    if (e->type == EV_KEY || e->type == EV_KEYUP) {
        u16 vk = nx_vk_of(e->key); u32 ch = e->ch; if (ch == '\n') ch = '\r'; if (ch == 127) ch = 0;
        if (e->type == EV_KEY && view) { view = 0; present(); }
        if (e->type == EV_KEY && (e->mods & M_CTRL) && vk == 'C' && (con_mode_in & 1)) { nx_log("Ctrl+C"); nx_exit(0xC000013A); }
        u32 st = ((e->mods & M_SHIFT) ? 0x10 : 0) | ((e->mods & M_CTRL) ? 0x8 : 0) | ((e->mods & M_ALT) ? 0x2 : 0);
        con_key k = {vk, nx_sc_of(vk), e->type == EV_KEY ? ch : 0, e->type == EV_KEY, st}; kpush(k);
    } else if (e->type == EV_CLOSE) { nx_log("consola cerrada"); nx_exit(0xC000013A); }
    else if (e->type == EV_WHEEL) { int d = (i32)e->key; view += d > 0 ? 3 : -3; if (view < 0) view = 0; if (view > MIN(nh, HL)) view = MIN(nh, HL); present(); }
    else if (e->type == EV_REDRAW || e->type == EV_FOCUS) present();
    return 1;
}
static u32 next_char(void) {   /* espera una pulsacion con caracter */
    for (;;) { con_key k; while (con_peek_key(&k, 1)) { if (k.down && k.ch) return k.ch; } con_flush(); nx_pump(-1); }
}
static u8 pend[2048]; static int pendn, pendp;   /* resto de la ultima linea leida */
long con_read(u8 *out, long cap, int wide) {
    con_open(); con_flush();
    if (pendp < pendn) goto give;
    if (!(con_mode_in & 2)) {   /* sin modo de linea: lo que haya, al menos un caracter */
        u32 c = next_char(); if (con_mode_in & 4) { u8 b = uni_to_cp(con_cp_out, c); con_write(&b, 1, 0); }
        if (wide) { ((u16 *)out)[0] = c; return 1; } out[0] = uni_to_cp(con_cp_in, c); return 1;
    }
    {   u32 line[1000]; int n = 0; in_line = 1; logn = 0;
        for (;;) {
            u32 c = next_char();
            if (c == '\r') { if (con_mode_in & 4) con_write((const u8 *)"\r\n", 2, 0); break; }
            if (c == 8) { if (n) { n--; if (con_mode_in & 4) con_write((const u8 *)"\b \b", 3, 0); } continue; }
            if (c == 27) { while (n) { n--; if (con_mode_in & 4) con_write((const u8 *)"\b \b", 3, 0); } continue; }
            if (c == 26 && !n) { line[n++] = 26; if (con_mode_in & 4) con_write((const u8 *)"^Z", 2, 0); continue; }
            if (c < 32 && c != '\t') continue;
            if (n < 998) { line[n++] = c; if (con_mode_in & 4) { u16 w = c; con_write((u8 *)&w, 2, 1); } }
            con_flush();
        }
        in_line = 0; logn = 0; char lg[1200]; int k = 0; for (int i = 0; i < n && k < 1190; i++) k += utf8_put(line[i] < 32 ? '.' : line[i], lg + k); lg[k] = 0; nx_log("consola> %s", lg);
        if (n == 1 && line[0] == 26) return 0;
        pendn = pendp = 0;
        if (wide) { u16 *p = (u16 *)pend; for (int i = 0; i < n; i++) p[i] = line[i]; p[n] = '\r'; p[n + 1] = '\n'; pendn = (n + 2) * 2; }
        else { for (int i = 0; i < n; i++) pend[i] = uni_to_cp(con_cp_in, line[i]); pend[n] = '\r'; pend[n + 1] = '\n'; pendn = n + 2; }
    }
give: {
        long unit = wide ? 2 : 1, avail = (pendn - pendp) / unit, k = MIN(avail, cap);
        memcpy(out, pend + pendp, k * unit); pendp += k * unit; return k;
    }
}
static int ext_pending = -1;
int con_kbhit(void) {
    con_open(); con_flush(); nx_pump(0); if (ext_pending >= 0) return 1;
    for (;;) { con_key k; if (!con_peek_key(&k, 0)) return 0; if (k.down && (k.ch || nx_sc_of(k.vk))) { if (k.ch || (k.vk >= 0x21 && k.vk <= 0x2E) || (k.vk >= 0x70 && k.vk <= 0x7B)) return 1; } con_peek_key(0, 1); }
}
int con_getch(int echo) {
    con_open(); con_flush();
    if (ext_pending >= 0) { int r = ext_pending; ext_pending = -1; return r; }
    for (;;) { con_key k; while (con_peek_key(&k, 1)) { if (!k.down) continue;
            if (k.ch) { if (echo) { u8 b = uni_to_cp(con_cp_out, k.ch); con_write(&b, 1, 0); } return uni_to_cp(con_cp_in, k.ch); }
            if ((k.vk >= 0x21 && k.vk <= 0x2E)) { ext_pending = k.sc; return 0xE0; }
            if (k.vk >= 0x70 && k.vk <= 0x7B) { ext_pending = k.sc; return 0; } }
        nx_pump(-1); }
}
void con_finish(int code) {
    con_flush(); if (!con_ever || !cw) return;
    char m[160]; snprintf(m, 160, tr("\n[Néctar] El programa ha terminado (código %d). Pulsa una tecla para cerrar."), code);
    u16 old = attr; attr = 0x0E; u16 w[200]; int n = nx_u2w(m, w, 200); con_mode_out |= 1; con_write((u8 *)w, n * 2, 1); attr = old; present();
    nx_log("esperando una tecla para cerrar la consola");
    for (;;) { zevent e; if (!z_event(&e, -1)) continue; if (e.win != (u32)cw->id) continue; if (e.type == EV_KEY || e.type == EV_CLOSE) break; if (e.type == EV_REDRAW || e.type == EV_FOCUS) present(); }
}
