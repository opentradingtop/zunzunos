/* Nectar: user32 (1): reparto de eventos y MessageBox. Las ventanas estan en u32w.c. */
#include "nx.h"

void u32_win_event(zevent *e);
void u32_event(zevent *e) { u32_win_event(e); }
int nx_pump(long ms) {
    con_flush(); u32_present_all();
    zevent e; if (!z_event(&e, ms)) return 0;
    if (con_event(&e)) return 1;
    u32_event(&e); return 1;
}

/* ---------- MessageBox ---------- */
static int mb_lines(const char *t, char lines[][120], int max, int cols) {
    int n = 0; const char *p = t;
    while (*p && n < max) {
        const char *q = p; int c = 0, cut = -1; const char *cutp = 0;
        while (*q && *q != '\n' && c < cols) { if (*q == ' ') { cut = c; cutp = q; } const char *r = q; utf8_next(&r); q = r; c++; }
        const char *end = q; if (*q && *q != '\n' && cutp) end = cutp;
        int l = MIN((int)(end - p), 119); memcpy(lines[n], p, l); lines[n][l] = 0; int k = l; while (k && (lines[n][k - 1] == '\r' || lines[n][k - 1] == ' ')) lines[n][--k] = 0; n++;
        p = end; if (*p == '\n' || *p == ' ') p++;
    }
    return n;
}
int nx_msgbox(const char *text, const char *cap, u32 type) {
    static const char *L[6][3] = {{"Aceptar"}, {"Aceptar", "Cancelar"}, {"Anular", "Reintentar", "Omitir"}, {"Sí", "No", "Cancelar"}, {"Sí", "No"}, {"Reintentar", "Cancelar"}};
    static const int R[6][3] = {{1}, {1, 2}, {3, 4, 5}, {6, 7, 2}, {6, 7}, {4, 2}}, NB[6] = {1, 2, 3, 3, 2, 2};
    int k = type & 15; if (k > 5) k = 0; int nb = NB[k], icon = (type >> 4) & 7, def = ((type >> 8) & 15) % nb;
    nx_log("MessageBox [%s] %s", cap, text);
    char lines[24][120]; int n = mb_lines(text, lines, 24, 70), tw = 0; for (int i = 0; i < n; i++) tw = MAX(tw, g_textw(lines[i]));
    int ix = icon ? 56 : 0, w = MAX(MAX(tw + ix + 48, nb * 112 + 32), 300), h = 40 + n * 18 + 70; zsys s; z_sysinfo(&s);
    zwin *d = zw_new(cap && *cap ? cap : "Error", (s.scr_w - w) / 2, (s.scr_h - h) / 2, w, h, WF_DECOR); if (!d) return 1;
    int sel = def, res = -1, hover = -1; zevent e;
    while (res < 0) {
        g_clear(d, 0xFFFFFF); g_rect(d, 0, h - 56, w, 56, 0xF0F0F0); g_rect(d, 0, h - 56, w, 1, 0xDFDFDF);
        if (icon) { u32 col = icon == 1 ? 0xDC2626 : icon == 2 ? 0x2563EB : icon == 3 ? 0xEAB308 : 0x2563EB; const char *sym = icon == 1 ? "X" : icon == 2 ? "?" : icon == 3 ? "!" : "i";
            g_circle(d, 36, 40, 16, col, 1); g_text2(d, 36 - 8, 40 - 16, sym, 0xFFFFFF, 2); }
        for (int i = 0; i < n; i++) g_text(d, 24 + ix, 28 + i * 18, lines[i], 0x111111);
        for (int i = 0; i < nb; i++) { int bx = w - (nb - i) * 112 - 8, by = h - 44; ui_button(d, bx, by, 100, 30, L[k][i], i == sel ? 2 : i == hover ? 1 : 0); }
        zw_present(d);
        if (!z_event(&e, -1)) continue;
        if (e.win != (u32)d->id) { if (!con_event(&e)) u32_event(&e); continue; }
        if (e.type == EV_CLOSE) res = nb == 1 ? 1 : (R[k][nb - 1] == 2 ? 2 : -1);
        else if (e.type == EV_KEY) { if (e.ch == '\n' || e.ch == ' ') res = R[k][sel]; else if (e.ch == 27 && (R[k][nb - 1] == 2 || nb == 1)) res = R[k][nb - 1]; else if (e.ch == '\t' || e.key == 0x4F) sel = (sel + 1) % nb; else if (e.key == 0x50) sel = (sel + nb - 1) % nb; }
        else if (e.type == EV_MOVE || e.type == EV_DOWN) { hover = -1; for (int i = 0; i < nb; i++) { int bx = w - (nb - i) * 112 - 8; if (ui_in(e.x, e.y, bx, h - 44, 100, 30)) hover = i; } if (e.type == EV_DOWN && hover >= 0) res = R[k][hover]; }
    }
    zw_close(d); nx_log("MessageBox -> %d", res); return res;
}
static int WINAPI u_MessageBoxA(u64 hw, const char *t, const char *c, u32 type) { char a[2048], b[256]; nx_a2u(t, -1, a, 2048); nx_a2u(c ? c : "Error", -1, b, 256); return nx_msgbox(a, b, type); }
static int WINAPI u_MessageBoxW(u64 hw, const WCHAR *t, const WCHAR *c, u32 type) { char a[2048], b[256]; nx_w2u(t, -1, a, 2048); if (c) nx_w2u(c, -1, b, 256); else strcpy(b, "Error"); return nx_msgbox(a, b, type); }
static int WINAPI u_MessageBoxExA(u64 hw, const char *t, const char *c, u32 type, u16 l) { return u_MessageBoxA(hw, t, c, type); }
static int WINAPI u_MessageBoxExW(u64 hw, const WCHAR *t, const WCHAR *c, u32 type, u16 l) { return u_MessageBoxW(hw, t, c, type); }
static BOOL WINAPI u_MessageBeep(u32 t) { return 1; }
