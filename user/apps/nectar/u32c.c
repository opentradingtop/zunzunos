/* Nectar: user32 (3): controles (BUTTON, STATIC, EDIT, LISTBOX, COMBOBOX, barra de progreso y de estado), menus,
   aceleradores, dialogos, recursos, portapapeles, metricas y el resto. Se incluye desde u32w.c. */

/* ---------- utilidades de los controles ---------- */
static void notify(nx_w *w, u32 code) { nx_w *p = wnd(w->parent); if (p) call_wp(p, 0x111, (w->id & 0xFFFF) | (u64)code << 16, w->h); }
static u64 ctl_color(nx_w *w, u64 dc, u32 msg) { nx_w *p = wnd(w->parent); u64 br = p ? call_wp(p, msg, dc, w->h) : 0; if (nx_is32) br = (u32)br; if (!br) br = def_proc(w->h, msg, dc, w->h, 0); return br; }
static void text32(const char *u, u32 *o, int *n, int cap) { *n = u8_to32(u ? u : "", o, cap); }
static int ctl_text(nx_w *w, u64 dc, int x0, int y0, int x1, int y1, u32 f) { u32 t[1024]; int n; text32(w->text, t, &n, 1024); i32 r[4] = {x0, y0, x1, y1}; gd_SelectObject(dc, ctl_font(w)); return draw_text32(dc, t, n, r, f); }
static void child_border(nx_w *w) {
    if (!w->parent || !w->bx) return; u64 dc = gdi_dc_new(w->h, 0);
    if (w->ex & 0x200) edge3d(dc, 0, 0, w->w, w->ht, 1); else { i32 r[4] = {0, 0, w->w, w->ht}; u64 b = mk_brush(0, 0x646464); gd_FrameRect(dc, r, b); gd_DeleteObject(b); }
    gd_DeleteDC(dc);
}
static u64 ctl_begin(nx_w *w, u8 *ps) { u64 dc = u_BeginPaint(w->h, ps); child_border(w); gd_SelectObject(dc, ctl_font(w)); return dc; }
static void fillc(u64 dc, int x0, int y0, int x1, int y1, u32 cref) { i32 r[4] = {x0, y0, x1, y1}; u64 b = mk_brush(0, cref); gdi_fill_rect(dc, r, b); gd_DeleteObject(b); }
static int str_arg(nx_w *w, u64 p, char *o, int cap) { if (!p) { o[0] = 0; return 0; } return w->wide ? nx_w2u((const WCHAR *)p, -1, o, cap) : nx_a2u((const char *)p, -1, o, cap); }
static int str_out(nx_w *w, const char *u, u64 p, int cap) { if (!p) return 0; return w->wide ? nx_u2w(u, (WCHAR *)p, cap) : nx_u2a(u, (char *)p, cap); }
static int str_len(nx_w *w, const char *u) { WCHAR t[4096]; return w->wide ? nx_u2w(u, t, 4096) : nx_u2a(u, (char *)t, 8192); }

/* ---------- BUTTON ---------- */
static int btype(nx_w *w) { return w->style & 15; }
static void btn_click(nx_w *w) {
    int t = btype(w);
    if (t == 3) w->check = !w->check; else if (t == 6) w->check = (w->check + 1) % 3;
    else if (t == 9) { int first = 0; for (int i = 1; i < MAXWN; i++) { nx_w *k = &WN[i]; if (!k->used || k->parent != w->parent) continue; if (k->style & WS_GROUP) first = i; if (k == w) break; }
        for (int i = first ? first : 1; i < MAXWN; i++) { nx_w *k = &WN[i]; if (!k->used || k->parent != w->parent) continue; if (i > first && (k->style & WS_GROUP) && k != w && i > (int)((w->h - HWBASE) / 4)) break; if (k->kind == K_BUTTON && btype(k) == 9 && k != w && k->check) { k->check = 0; inval_all(k); } }
        w->check = 1; }
    inval_all(w); notify(w, 0);
}
static u64 WINAPI ctl_button(u64 h, u32 m, u64 wp, u64 lp) {
    nx_w *w = wnd(h); if (!w) return 0; int t = btype(w);
    switch (m) {
    case 0xF: { u8 ps[80]; u64 dc = ctl_begin(w, ps); u64 br = ctl_color(w, dc, 0x135); i32 r[4] = {0, 0, w->cw, w->ch}; int dis = !w->enabled;
        if (t == 7) { gdi_fill_rect(dc, r, br); edge3d(dc, 0, 8, w->cw, w->ch - 8, 1); gd_SetBkMode(dc, 2); gd_SetBkColor(dc, 0xF0F0F0); u32 tt[256]; int n; text32(w->text, tt, &n, 256); i32 rr[4] = {8, 0, 8 + n * 8 + 4, 16}; fillc(dc, 6, 0, 8 + n * 8 + 6, 16, 0xF0F0F0); gd_SetBkMode(dc, 1); draw_text32(dc, tt, n, rr, 0x20); }
        else if (t == 2 || t == 3 || t == 5 || t == 6 || t == 4 || t == 9) {
            gdi_fill_rect(dc, r, br); gd_SetBkMode(dc, 1); int by = (w->ch - 13) / 2;
            if (t == 4 || t == 9) { u64 b = mk_brush(0, dis ? 0xF0F0F0 : 0xFFFFFF), p = mk_pen(0, 1, 0x333333); u64 ob = gd_SelectObject(dc, b), op = gd_SelectObject(dc, p); gd_Ellipse(dc, 0, by, 13, by + 13); gd_SelectObject(dc, ob); gd_SelectObject(dc, op); gd_DeleteObject(b); gd_DeleteObject(p);
                if (w->check) { u64 b2 = mk_brush(0, 0x202020), p2 = gd_GetStockObject(8); ob = gd_SelectObject(dc, b2); op = gd_SelectObject(dc, p2); gd_Ellipse(dc, 3, by + 3, 10, by + 10); gd_SelectObject(dc, ob); gd_SelectObject(dc, op); gd_DeleteObject(b2); } }
            else { fillc(dc, 0, by, 13, by + 13, 0x333333); fillc(dc, 1, by + 1, 12, by + 12, dis ? 0xF0F0F0 : 0xFFFFFF);
                if (w->check == 1) { u64 p = mk_pen(0, 2, 0x202020), op = gd_SelectObject(dc, p); gd_MoveToEx(dc, 3, by + 6, 0); gd_LineTo(dc, 5, by + 9); gd_LineTo(dc, 10, by + 3); gd_SelectObject(dc, op); gd_DeleteObject(p); }
                else if (w->check == 2) fillc(dc, 3, by + 3, 10, by + 10, 0x808080); }
            if (dis) gd_SetTextColor(dc, 0x6D6D6D);
            ctl_text(w, dc, 18, 0, w->cw, w->ch, 0x24); if (focus == w->h) { i32 fr[4] = {16, (w->ch - 16) / 2, MIN(w->cw, 18 + 8 * str_len(w, w->text) + 2), (w->ch + 16) / 2}; u_DrawFocusRect(dc, fr); } }
        else { /* pulsador */
            int pr = w->press && w->capd; fillc(dc, 0, 0, w->cw, w->ch, pr ? 0xE5CCB4 : w->hot ? 0xF7E4CC : 0xE1E1E1);
            u32 bc = (t == 1 || focus == w->h) ? 0xD77800 : 0xADADAD; fillc(dc, 0, 0, w->cw, 1, bc); fillc(dc, 0, w->ch - 1, w->cw, w->ch, bc); fillc(dc, 0, 0, 1, w->ch, bc); fillc(dc, w->cw - 1, 0, w->cw, w->ch, bc);
            if (t == 1 || focus == w->h) { fillc(dc, 1, 1, w->cw - 1, 2, bc); fillc(dc, 1, w->ch - 2, w->cw - 1, w->ch - 1, bc); fillc(dc, 1, 1, 2, w->ch - 1, bc); fillc(dc, w->cw - 2, 1, w->cw - 1, w->ch - 1, bc); }
            gd_SetBkMode(dc, 1); gd_SetTextColor(dc, dis ? 0x838383 : 0); if (w->image) { u64 mdc = gd_CreateCompatibleDC(0); u64 ob = gd_SelectObject(mdc, w->image); nx_go *bm = go_get(w->image, GO_BITMAP); if (bm) gd_BitBlt(dc, (w->cw - bm->bw) / 2, (w->ch - bm->bh) / 2, bm->bw, bm->bh, mdc, 0, 0, 0xCC0020); gd_SelectObject(mdc, ob); gd_DeleteDC(mdc); }
            else ctl_text(w, dc, pr, pr, w->cw + pr, w->ch + pr, 0x25); }
        u_EndPaint(h, ps); return 0; }
    case 0x201: case 0x203: if (t == 7) return 0; u_SetFocus(h); u_SetCapture(h); w->press = w->capd = 1; inval_all(w); return 0;
    case 0x200: if (w->capd) { int in = (i16)lp >= 0 && (i16)(lp >> 16) >= 0 && (i16)lp < w->cw && (i16)(lp >> 16) < w->ch; if (in != w->press) { w->press = in; inval_all(w); } } return 0;
    case 0x202: if (w->capd) { int was = w->press; w->press = w->capd = 0; u_ReleaseCapture(); inval_all(w); if (was) btn_click(w); } return 0;
    case 0x100: if (wp == ' ') { w->press = w->capd = 1; inval_all(w); } return 0;
    case 0x101: if (wp == ' ' && w->capd) { w->press = w->capd = 0; inval_all(w); btn_click(w); } return 0;
    case 7: case 8: inval_all(w); return 0;
    case 0x87: return 0x2000 | (t == 1 ? 0x10 : t == 0 ? 0x20 : 0) | (t == 4 || t == 9 ? 0x40 : 0);
    case 0xF0: return w->check;
    case 0xF1: if (w->check != (int)wp) { w->check = (int)wp; inval_all(w); } return 0;
    case 0xF2: return w->check | (w->press ? 4 : 0) | (focus == w->h ? 8 : 0);
    case 0xF3: w->press = (int)wp; inval_all(w); return 0;
    case 0xF4: w->style = (w->style & 0xFFFF0000) | (u32)(wp & 0xFFFF); inval_all(w); return 0;
    case 0xF5: btn_click(w); return 0;
    case 0xF7: { u64 o = w->image; w->image = lp; inval_all(w); return o; }
    case 0xF6: return w->image;
    case 0xC: def_proc(h, m, wp, lp, w->wide); inval_all(w); return 1;
    }
    return def_proc(h, m, wp, lp, w->wide);
}
/* ---------- STATIC ---------- */
static u64 WINAPI ctl_static(u64 h, u32 m, u64 wp, u64 lp) {
    nx_w *w = wnd(h); if (!w) return 0; int t = w->style & 0x1F;
    switch (m) {
    case 0xF: { u8 ps[80]; u64 dc = ctl_begin(w, ps); i32 r[4] = {0, 0, w->cw, w->ch};
        if (t >= 4 && t <= 9) { static const u32 C[6] = {0, 0x808080, 0xFFFFFF, 0, 0x808080, 0xFFFFFF}; if (t <= 6) fillc(dc, 0, 0, w->cw, w->ch, C[t - 4]); else { u64 b = mk_brush(0, C[t - 4]); gd_FrameRect(dc, r, b); gd_DeleteObject(b); } }
        else if (t == 0x10) { fillc(dc, 0, 0, w->cw, 1, 0xA0A0A0); fillc(dc, 0, 1, w->cw, 2, 0xFFFFFF); }
        else if (t == 0x11) { fillc(dc, 0, 0, 1, w->ch, 0xA0A0A0); fillc(dc, 1, 0, 2, w->ch, 0xFFFFFF); }
        else if (t == 0x12) edge3d(dc, 0, 0, w->cw, w->ch, 1);
        else { u64 br = ctl_color(w, dc, 0x138); gdi_fill_rect(dc, r, br);
            if (t == 0xE && w->image) { u64 mdc = gd_CreateCompatibleDC(0); u64 ob = gd_SelectObject(mdc, w->image); nx_go *bm = go_get(w->image, GO_BITMAP); if (bm) gd_BitBlt(dc, 0, 0, bm->bw, bm->bh, mdc, 0, 0, 0xCC0020); gd_SelectObject(mdc, ob); gd_DeleteDC(mdc); }
            else if (t != 3 && t != 0xE) { gd_SetBkMode(dc, 1); if (!w->enabled) gd_SetTextColor(dc, 0x6D6D6D); u32 f = (t == 1 ? 1 : t == 2 ? 2 : 0) | ((w->style & 0x80) ? 0x800 : 0) | (t == 0xB || t == 0xC ? 0x20 : 0x10) | ((w->style & 0x200) ? 0x24 : 0); ctl_text(w, dc, 0, 0, w->cw, w->ch, f); } }
        if (w->style & 0x1000) edge3d(dc, 0, 0, w->cw, w->ch, 1);
        u_EndPaint(h, ps); return 0; }
    case 0x172: { u64 o = w->image; w->image = lp; inval_all(w); return o; }
    case 0x173: return w->image;
    case 0x170: case 0x171: return 0;
    case 0xC: def_proc(h, m, wp, lp, w->wide); inval_all(w); return 1;
    case 0x84: return (w->style & 0x100) ? 1 : (u64)-1;
    case 0x201: case 0x203: if (w->style & 0x100) notify(w, m == 0x203 ? 1 : 0); return 0;
    }
    return def_proc(h, m, wp, lp, w->wide);
}
/* ---------- EDIT ---------- */
static int ml(nx_w *w) { return (w->style & 4) != 0; }
static void e_set(nx_w *w, const char *u) { u32 t[8192]; int n = u8_to32(u ? u : "", t, 8192); int k = 0; for (int i = 0; i < n; i++) if (t[i] != '\r') t[k++] = t[i]; if (k + 1 > w->ecap) { w->ecap = k + 256; w->et = nx_realloc(w->et, w->ecap * 4); } memcpy(w->et, t, k * 4); w->en = k; w->ecur = w->esel = 0; w->escroll = w->etop = 0; }
static char *e_get(nx_w *w, int crlf) { char *o = nx_alloc(w->en * 5 + 2); int k = 0; for (int i = 0; i < w->en; i++) { if (w->et[i] == '\n' && crlf) o[k++] = '\r'; k += utf8_put(w->et[i], o + k); } o[k] = 0; return o; }
static int e_line_of(nx_w *w, int pos, int *col) { int l = 0, s = 0; for (int i = 0; i < pos && i < w->en; i++) if (w->et[i] == '\n') { l++; s = i + 1; } if (col) *col = pos - s; return l; }
static int e_line_start(nx_w *w, int line) { int l = 0; if (!line) return 0; for (int i = 0; i < w->en; i++) if (w->et[i] == '\n' && ++l == line) return i + 1; return w->en; }
static int e_line_len(nx_w *w, int s) { int i = s; while (i < w->en && w->et[i] != '\n') i++; return i - s; }
static int e_lines(nx_w *w) { int n = 1; for (int i = 0; i < w->en; i++) if (w->et[i] == '\n') n++; return n; }
static void e_sel(nx_w *w, int *a, int *b) { *a = MIN(w->ecur, w->esel); *b = MAX(w->ecur, w->esel); }
static void e_replace(nx_w *w, const u32 *t, int n, int notif) {
    int a, b; e_sel(w, &a, &b); if (w->elimit && w->en - (b - a) + n > w->elimit) n = MAX(0, w->elimit - (w->en - (b - a)));
    if (w->en - (b - a) + n + 1 > w->ecap) { w->ecap = w->en + n + 256; w->et = nx_realloc(w->et, w->ecap * 4); }
    memmove(w->et + a + n, w->et + b, (w->en - b) * 4); memcpy(w->et + a, t, n * 4); w->en += n - (b - a); w->ecur = w->esel = a + n; w->emod = 1;
    inval_all(w); if (notif) { notify(w, 0x400); notify(w, 0x300); }
}
static void e_scroll(nx_w *w) {
    int col, line = e_line_of(w, w->ecur, &col), vis = MAX(1, (w->ch - 4) / 16), cols = MAX(1, (w->cw - 6) / 8);
    if (col < w->escroll) w->escroll = col; if (col >= w->escroll + cols) w->escroll = col - cols + 1;
    if (ml(w)) { if (line < w->etop) w->etop = line; if (line >= w->etop + vis) w->etop = line - vis + 1; }
}
static void e_copy(nx_w *w) { int a, b; e_sel(w, &a, &b); if (a == b || (w->style & 0x20)) return; char *s = e_get(w, 1); char *o = nx_alloc((b - a) * 5 + 2); int k = 0; for (int i = a; i < b; i++) { if (w->et[i] == '\n') o[k++] = '\r'; k += utf8_put(w->et[i], o + k); } o[k] = 0; z_clip_set(o, k); nx_free(o); nx_free(s); }
static void e_paste(nx_w *w) { char b[16384]; int n = z_clip_get(b, sizeof b - 1); if (n <= 0) return; b[n] = 0; if (!memcmp(b, "ZIMG", 4) || !memcmp(b, "ZFILES1", 7)) return; u32 t[16384]; int k = 0; const char *p = b;
    while (*p && k < 16380) { u32 c = utf8_next(&p); if (c == '\r') continue; if (c == '\n' && !ml(w)) break; t[k++] = c; } e_replace(w, t, k, 1); }
static int e_pos_at(nx_w *w, int x, int y) { int line = ml(w) ? w->etop + MAX(0, y - 2) / 16 : 0, nl = e_lines(w); if (line >= nl) line = nl - 1; int s = e_line_start(w, line), len = e_line_len(w, s), col = w->escroll + (x - 3 + 4) / 8; return s + MAX(0, MIN(col, len)); }
static u64 WINAPI ctl_edit(u64 h, u32 m, u64 wp, u64 lp) {
    nx_w *w = wnd(h); if (!w) return 0; int ro = (w->style & 0x800) != 0;
    switch (m) {
    case 0xF: { u8 ps[80]; u64 dc = ctl_begin(w, ps); u64 br = ctl_color(w, dc, ro || !w->enabled ? 0x138 : 0x133); i32 r[4] = {0, 0, w->cw, w->ch}; gdi_fill_rect(dc, r, br);
        int a, b; e_sel(w, &a, &b); int vis = ml(w) ? MAX(1, (w->ch - 2) / 16 + 1) : 1, y0 = ml(w) ? 2 : (w->ch - 16) / 2; u32 pc = (w->style & 0x20) ? (w->props[7][1] ? (u32)w->props[7][1] : '*') : 0;
        int nl = e_lines(w); gd_SetBkMode(dc, 1); if (!w->enabled) gd_SetTextColor(dc, 0x6D6D6D);
        for (int l = 0; l < vis && (ml(w) ? w->etop : 0) + l < nl; l++) { int line = (ml(w) ? w->etop : 0) + l, s = e_line_start(w, line), len = e_line_len(w, s); u32 t[1024]; int n = 0;
            for (int i = w->escroll; i < len && n < 1000; i++) t[n++] = pc ? pc : w->et[s + i];
            int x0 = 3; if (!ml(w) && (w->style & 3)) { int tw = len * 8; x0 = (w->style & 1) ? (w->cw - tw) / 2 : w->cw - tw - 3; }
            for (int i = 0; i < n; i++) { int pos = s + w->escroll + i, sel = pos >= a && pos < b && focus == w->h; if (sel) { fillc(dc, x0 + i * 8, y0 + l * 16, x0 + i * 8 + 8, y0 + l * 16 + 16, 0xD77800); gd_SetTextColor(dc, 0xFFFFFF); } else gd_SetTextColor(dc, w->enabled ? 0 : 0x6D6D6D); gdi_text(dc, x0 + i * 8, y0 + l * 16, &t[i], 1, 0, 0); }
            if (focus == w->h && w->ecur >= s && w->ecur <= s + len) { int c = w->ecur - s - w->escroll; if (c >= 0) fillc(dc, x0 + c * 8, y0 + l * 16, x0 + c * 8 + 1, y0 + l * 16 + 16, 0); } }
        u_EndPaint(h, ps); return 0; }
    case 0xC: { char u[16384] = ""; str_arg(w, lp, u, 16384); e_set(w, u); inval_all(w); notify(w, 0x400); notify(w, 0x300); return 1; }
    case 0xD: { char *s = e_get(w, 1); int r = str_out(w, s, lp, (int)wp); nx_free(s); return r; }
    case 0xE: { char *s = e_get(w, 1); int r = str_len(w, s); nx_free(s); return r; }
    case 7: inval_all(w); notify(w, 0x100); return 0;
    case 8: inval_all(w); notify(w, 0x200); return 0;
    case 0x87: return 0x80 | 8 | 1 | (ml(w) ? 4 : 0);
    case 0x201: case 0x203: { u_SetFocus(h); u_SetCapture(h); w->capd = 1; int p = e_pos_at(w, (i16)lp, (i16)(lp >> 16)); w->ecur = p; if (!(keys[0x10] & 0x80)) w->esel = p;
        if (m == 0x203) { int a = p, b = p; while (a > 0 && w->et[a - 1] > ' ') a--; while (b < w->en && w->et[b] > ' ') b++; w->esel = a; w->ecur = b; } inval_all(w); return 0; }
    case 0x200: if (w->capd) { w->ecur = e_pos_at(w, (i16)lp, (i16)(lp >> 16)); e_scroll(w); inval_all(w); } return 0;
    case 0x202: if (w->capd) { w->capd = 0; u_ReleaseCapture(); } return 0;
    case 0x20A: if (ml(w)) { w->etop = MAX(0, w->etop - (i16)(wp >> 16) / 40); inval_all(w); } return 0;
    case 0x100: { int sh = keys[0x10] & 0x80, ct = keys[0x11] & 0x80, col, line = e_line_of(w, w->ecur, &col), p = w->ecur;
        switch (wp) { case 0x25: if (p > 0) p--; break; case 0x27: if (p < w->en) p++; break;
            case 0x24: p = ct ? 0 : e_line_start(w, line); break; case 0x23: p = ct ? w->en : e_line_start(w, line) + e_line_len(w, e_line_start(w, line)); break;
            case 0x26: if (ml(w) && line > 0) { int s = e_line_start(w, line - 1); p = s + MIN(col, e_line_len(w, s)); } break;
            case 0x28: if (ml(w) && line + 1 < e_lines(w)) { int s = e_line_start(w, line + 1); p = s + MIN(col, e_line_len(w, s)); } break;
            case 0x2E: if (!ro) { if (w->ecur == w->esel && w->ecur < w->en) w->esel = w->ecur + 1; e_replace(w, 0, 0, 1); } return 0;
            default: return 0; }
        w->ecur = p; if (!sh) w->esel = p; e_scroll(w); inval_all(w); return 0; }
    case 0x102: { u32 c = w->wide ? (u32)(u16)wp : cp_to_uni(nx_acp, (u8)wp);
        if (c == 1) { w->esel = 0; w->ecur = w->en; inval_all(w); return 0; } if (c == 3) { e_copy(w); return 0; }
        if (ro) return 0; if (c == 0x18) { e_copy(w); e_replace(w, 0, 0, 1); return 0; } if (c == 0x16) { e_paste(w); e_scroll(w); return 0; }
        if (c == 8) { if (w->ecur == w->esel && w->ecur > 0) w->esel = w->ecur - 1; e_replace(w, 0, 0, 1); e_scroll(w); return 0; }
        if (c == '\r') { if (!ml(w)) return 0; c = '\n'; } if (c < 32 && c != '\n' && c != '\t') return 0;
        if ((w->style & 0x2000) && (c < '0' || c > '9')) return 0; if (w->style & 8) c = nx_wupper(c); if (w->style & 0x10) c = nx_wlower(c);
        e_replace(w, &c, 1, 1); e_scroll(w); return 0; }
    case 0xB0: { int a, b; e_sel(w, &a, &b); if (wp) *(u32 *)wp = a; if (lp) *(u32 *)lp = b; return (u32)(a & 0xFFFF) | (u32)(b & 0xFFFF) << 16; }
    case 0xB1: { i32 a = (i32)wp, b = (i32)lp; if (a == -1) { w->esel = w->ecur; } else { if (b < 0 || b > w->en) b = w->en; if (a > w->en) a = w->en; w->esel = a; w->ecur = b; } inval_all(w); return 0; }
    case 0xC2: { char u[16384]; str_arg(w, lp, u, 16384); u32 t[16384]; int n = 0; const char *p = u; while (*p && n < 16380) { u32 c = utf8_next(&p); if (c != '\r') t[n++] = c; } e_replace(w, t, n, 1); e_scroll(w); return 0; }
    case 0xC5: w->elimit = (int)wp; return 0;
    case 0xD5: return w->elimit ? w->elimit : 30000;
    case 0xBA: return e_lines(w);
    case 0xBB: { i32 l = (i32)wp; if (l < 0) { int c; l = e_line_of(w, w->ecur, &c); } return l < e_lines(w) ? (u64)e_line_start(w, l) : (u64)-1; }
    case 0xC1: { int c; int l = e_line_of(w, (i32)wp < 0 ? w->ecur : (int)wp, &c); return e_line_len(w, e_line_start(w, l)); }
    case 0xC9: { int c; return e_line_of(w, (i32)wp < 0 ? w->ecur : (int)wp, &c); }
    case 0xC4: { int s = e_line_start(w, (int)wp), len = e_line_len(w, s); u16 cap = *(u16 *)lp; int k = 0; for (int i = 0; i < len && k < cap; i++) { if (w->wide) ((WCHAR *)lp)[k++] = w->et[s + i]; else ((char *)lp)[k++] = uni_to_cp(nx_acp, w->et[s + i]); } return k; }
    case 0xCF: if (wp) w->style |= 0x800; else w->style &= ~0x800; inval_all(w); return 1;
    case 0xB8: return w->emod; case 0xB9: w->emod = (int)wp; return 0;
    case 0xB7: e_scroll(w); inval_all(w); return 1;
    case 0xCE: return w->etop;
    case 0xB6: w->etop = MAX(0, w->etop + (i32)lp); inval_all(w); return 1;
    case 0xCC: w->props[7][1] = wp; inval_all(w); return 0;
    case 0xC6: case 0xC7: return 0;
    case 0x300: e_copy(w); if (!ro) e_replace(w, 0, 0, 1); return 0;
    case 0x301: e_copy(w); return 0;
    case 0x302: if (!ro) e_paste(w); return 0;
    case 0x303: if (!ro) e_replace(w, 0, 0, 1); return 0;
    case 0xD3: case 0x30: def_proc(h, m, wp, lp, w->wide); return 0;
    }
    return def_proc(h, m, wp, lp, w->wide);
}
/* ---------- LISTBOX y COMBOBOX ---------- */
static int lb_add(nx_w *w, int at, const char *u, int sorted) {
    if (w->ni == w->capi) { w->capi = w->capi ? w->capi * 2 : 32; lbitem *n = nx_alloc(w->capi * sizeof *n); if (w->it) { memcpy(n, w->it, w->ni * sizeof *n); nx_free(w->it); } w->it = n; }
    if (sorted) { at = 0; while (at < w->ni && strcasecmp(w->it[at].t, u) <= 0) at++; } else if (at < 0 || at > w->ni) at = w->ni;
    memmove(w->it + at + 1, w->it + at, (w->ni - at) * sizeof *w->it); w->it[at].t = nx_strdup(u); w->it[at].data = 0; w->ni++; if (w->sel >= at && w->sel >= 0) w->sel++; inval_all(w); return at;
}
static void lb_clear(nx_w *w) { for (int i = 0; i < w->ni; i++) nx_free(w->it[i].t); w->ni = 0; w->sel = -1; w->top = 0; inval_all(w); }
static int lb_find(nx_w *w, int start, const char *u, int exact) { int l = strlen(u); for (int k = 0; k < w->ni; k++) { int i = (start + 1 + k) % w->ni; if (exact ? !strcasecmp(w->it[i].t, u) : !strncasecmp(w->it[i].t, u, l)) return i; } return -1; }
#define LBH 18
static u64 lb_common(nx_w *w, u32 m, u64 wp, u64 lp, int cb) {   /* mensajes LB_* (cb = 0) o sus equivalentes CB_* ya traducidos */
    char u[2048];
    switch (m) {
    case 0x180: str_arg(w, lp, u, 2048); return lb_add(w, -1, u, !cb && (w->style & 2));
    case 0x181: str_arg(w, lp, u, 2048); return lb_add(w, (i32)wp, u, 0);
    case 0x182: { int i = (int)wp; if (i < 0 || i >= w->ni) return (u64)-1; nx_free(w->it[i].t); memmove(w->it + i, w->it + i + 1, (w->ni - i - 1) * sizeof *w->it); w->ni--; if (w->sel == i) w->sel = -1; else if (w->sel > i) w->sel--; inval_all(w); return w->ni; }
    case 0x184: lb_clear(w); return 0;
    case 0x18B: return w->ni;
    case 0x188: return (u64)(i64)w->sel;
    case 0x186: { i32 i = (i32)wp; w->sel = i >= 0 && i < w->ni ? i : -1; if (w->sel >= 0 && (w->sel < w->top || w->sel >= w->top + MAX(1, w->ch / LBH))) w->top = MAX(0, w->sel - MAX(1, w->ch / LBH) + 1); inval_all(w); return i < 0 || i >= w->ni ? (u64)-1 : (u64)i; }
    case 0x189: { int i = (int)wp; if (i < 0 || i >= w->ni) return (u64)-1; return str_out(w, w->it[i].t, lp, 4096); }
    case 0x18A: { int i = (int)wp; if (i < 0 || i >= w->ni) return (u64)-1; return str_len(w, w->it[i].t); }
    case 0x199: { int i = (int)wp; return i >= 0 && i < w->ni ? w->it[i].data : (u64)-1; }
    case 0x19A: { int i = (int)wp; if (i < 0 || i >= w->ni) return (u64)-1; w->it[i].data = lp; return 0; }
    case 0x18F: str_arg(w, lp, u, 2048); return (u64)(i64)lb_find(w, (i32)wp, u, 0);
    case 0x1A2: str_arg(w, lp, u, 2048); return (u64)(i64)lb_find(w, (i32)wp, u, 1);
    case 0x18C: { str_arg(w, lp, u, 2048); int i = lb_find(w, (i32)wp, u, 0); if (i >= 0) { w->sel = i; inval_all(w); } return (u64)(i64)i; }
    case 0x18E: return w->top;
    case 0x197: w->top = MAX(0, MIN((int)wp, w->ni - 1)); inval_all(w); return 0;
    case 0x1A1: return LBH;
    case 0x187: return (int)wp == w->sel;
    case 0x185: if ((i32)lp >= 0) w->sel = wp ? (int)lp : -1; inval_all(w); return 0;
    case 0x190: return w->sel >= 0;
    case 0x198: { int i = (int)wp; i32 *r = (i32 *)lp; r[0] = 0; r[1] = (i - w->top) * LBH; r[2] = w->cw; r[3] = r[1] + LBH; return 0; }
    }
    return (u64)-2;
}
static u64 WINAPI ctl_list(u64 h, u32 m, u64 wp, u64 lp) {
    nx_w *w = wnd(h); if (!w) return 0; int vis = MAX(1, w->ch / LBH);
    u64 r = lb_common(w, m, wp, lp, 0); if (r != (u64)-2) return r;
    switch (m) {
    case 0xF: { u8 ps[80]; u64 dc = ctl_begin(w, ps); u64 br = ctl_color(w, dc, 0x134); i32 rr[4] = {0, 0, w->cw, w->ch}; gdi_fill_rect(dc, rr, br); gd_SetBkMode(dc, 1);
        for (int i = w->top; i < w->ni && i < w->top + vis + 1; i++) { int y = (i - w->top) * LBH; if (i == w->sel) { fillc(dc, 0, y, w->cw, y + LBH, focus == w->h ? 0xD77800 : 0xD9D9D9); gd_SetTextColor(dc, focus == w->h ? 0xFFFFFF : 0); } else gd_SetTextColor(dc, 0);
            u32 t[512]; int n = u8_to32(w->it[i].t, t, 512); gdi_text(dc, 3, y + 1, t, n, 0, 0); }
        u_EndPaint(h, ps); return 0; }
    case 0x201: case 0x203: { u_SetFocus(h); int i = w->top + (i16)(lp >> 16) / LBH; if (i >= 0 && i < w->ni) { int ch = i != w->sel; w->sel = i; inval_all(w); if (w->style & 1) { if (ch) notify(w, 1); if (m == 0x203) notify(w, 2); } } return 0; }
    case 0x20A: w->top = MAX(0, MIN(w->ni - vis, w->top - (i16)(wp >> 16) / 40)); if (w->top < 0) w->top = 0; inval_all(w); return 0;
    case 0x100: { int i = w->sel; if (wp == 0x26) i--; else if (wp == 0x28) i++; else if (wp == 0x21) i -= vis; else if (wp == 0x22) i += vis; else if (wp == 0x24) i = 0; else if (wp == 0x23) i = w->ni - 1; else return 0;
        i = MAX(0, MIN(i, w->ni - 1)); if (w->ni && i != w->sel) { w->sel = i; if (i < w->top) w->top = i; if (i >= w->top + vis) w->top = i - vis + 1; inval_all(w); if (w->style & 1) notify(w, 1); } return 0; }
    case 7: case 8: inval_all(w); return 0;
    case 0x87: return 1 | 0x80;
    }
    return def_proc(h, m, wp, lp, w->wide);
}
static u32 popup_list(nx_w *owner, int sx, int sy, int minw, const char **items, int n, int cur);
static u64 WINAPI ctl_combo(u64 h, u32 m, u64 wp, u64 lp) {
    nx_w *w = wnd(h); if (!w) return 0;
    static const u16 MAP[][2] = {{0x143, 0x180}, {0x14A, 0x181}, {0x144, 0x182}, {0x14B, 0x184}, {0x146, 0x18B}, {0x147, 0x188}, {0x14E, 0x186}, {0x148, 0x189}, {0x149, 0x18A}, {0x150, 0x199}, {0x151, 0x19A}, {0x14C, 0x18F}, {0x158, 0x1A2}, {0x14D, 0x18C}};
    for (unsigned i = 0; i < sizeof MAP / sizeof MAP[0]; i++) if (m == MAP[i][0]) { u64 r = lb_common(w, MAP[i][1], wp, lp, 1); if ((m == 0x14E || m == 0x14D) && w->sel >= 0) set_text(w, w->it[w->sel].t); if (m == 0x143 && (w->style & 0x100)) {} inval_all(w); return r; }
    switch (m) {
    case 0xF: { u8 ps[80]; u64 dc = ctl_begin(w, ps); int hh = MIN(w->ch, 24); fillc(dc, 0, 0, w->cw, hh, w->enabled ? 0xFFFFFF : 0xF0F0F0); edge3d(dc, 0, 0, w->cw, hh, 1);
        fillc(dc, w->cw - 20, 2, w->cw - 2, hh - 2, 0xE1E1E1); u64 p = mk_pen(0, 1, 0x333333), op = gd_SelectObject(dc, p); for (int k = 0; k < 4; k++) { gd_MoveToEx(dc, w->cw - 15 + k, hh / 2 - 2 + k, 0); gd_LineTo(dc, w->cw - 7 - k, hh / 2 - 2 + k); } gd_SelectObject(dc, op); gd_DeleteObject(p);
        gd_SetBkMode(dc, 1); if (focus == w->h) { fillc(dc, 3, 3, w->cw - 22, hh - 3, 0xD77800); gd_SetTextColor(dc, 0xFFFFFF); } u32 t[512]; int n = u8_to32(w->text ? w->text : "", t, 512); gdi_text(dc, 5, (hh - 16) / 2, t, MIN(n, (w->cw - 28) / 8), 0, 0);
        u_EndPaint(h, ps); return 0; }
    case 0x201: case 0x203: { u_SetFocus(h); if (!w->ni) return 0; const char **it = nx_alloc(w->ni * sizeof(char *)); for (int i = 0; i < w->ni; i++) it[i] = w->it[i].t; int sx, sy; scr_org(w, &sx, &sy);
        notify(w, 7); u32 r = popup_list(w, sx, sy + MIN(w->ch, 24), w->cw, it, w->ni, w->sel); nx_free(it); w = wnd(h); if (!w) return 0; notify(w, 8);
        if (r) { w->sel = r - 1; set_text(w, w->it[w->sel].t); inval_all(w); notify(w, 1); notify(w, 9); } return 0; }
    case 0x100: { int i = w->sel; if (wp == 0x26) i--; else if (wp == 0x28) i++; else return 0; i = MAX(0, MIN(i, w->ni - 1)); if (w->ni && i != w->sel) { w->sel = i; set_text(w, w->it[i].t); inval_all(w); notify(w, 1); } return 0; }
    case 0xC: def_proc(h, m, wp, lp, w->wide); { int i = lb_find(w, -1, w->text, 1); if (i >= 0) w->sel = i; } inval_all(w); return 1;
    case 0x14F: return 1; case 0x157: return 0; case 0x15B: case 0x155: case 0x154: return 0;
    case 0x153: return 24; case 0x161: case 0x160: return 0;
    case 7: case 8: inval_all(w); notify(w, m == 7 ? 3 : 4); return 0;
    case 0x87: return 1 | 0x80;
    }
    return def_proc(h, m, wp, lp, w->wide);
}
/* ---------- barra de progreso, barra de estado y controles genericos ---------- */
static u64 WINAPI ctl_progress(u64 h, u32 m, u64 wp, u64 lp) {
    nx_w *w = wnd(h); if (!w) return 0; int o = w->ppos;
    switch (m) {
    case 0xF: { u8 ps[80]; u64 dc = ctl_begin(w, ps); fillc(dc, 0, 0, w->cw, w->ch, 0xE6E6E6); edge3d(dc, 0, 0, w->cw, w->ch, 1); int span = MAX(1, w->pmax - w->pmin), fw = (int)((i64)(w->ppos - w->pmin) * (w->cw - 4) / span);
        fillc(dc, 2, 2, 2 + MAX(0, fw), w->ch - 2, (u32)w->props[6][1] ? (u32)w->props[6][1] : 0x25B006); u_EndPaint(h, ps); return 0; }
    case 0x401: w->pmin = (u16)lp; w->pmax = (u16)(lp >> 16); inval_all(w); return 0;
    case 0x406: w->pmin = (i32)wp; w->pmax = (i32)lp; inval_all(w); return 0;
    case 0x402: w->ppos = MAX(w->pmin, MIN((i32)wp, w->pmax)); inval_all(w); return o;
    case 0x403: w->ppos = MAX(w->pmin, MIN(w->ppos + (i32)wp, w->pmax)); inval_all(w); return o;
    case 0x404: { int s = w->pstep; w->pstep = (int)wp; return s; }
    case 0x405: w->ppos += w->pstep; if (w->ppos > w->pmax) w->ppos = w->pmin + (w->ppos - w->pmax); inval_all(w); return o;
    case 0x407: if (lp) { ((i32 *)lp)[0] = w->pmin; ((i32 *)lp)[1] = w->pmax; } return wp ? w->pmin : w->pmax;
    case 0x408: return w->ppos;
    case 0x409: w->props[6][1] = rgb((u32)lp) ? cref(rgb((u32)lp)) : 0; inval_all(w); return 0;
    }
    return def_proc(h, m, wp, lp, w->wide);
}
static void status_fit(nx_w *w) { nx_w *p = wnd(w->parent); if (p) { w->x = 0; w->y = p->ch - 22; w->w = p->cw; w->ht = 22; layout(w); inval_all(w); } }
static u64 WINAPI ctl_status(u64 h, u32 m, u64 wp, u64 lp) {
    nx_w *w = wnd(h); if (!w) return 0;
    switch (m) {
    case 1: status_fit(w); return 0;
    case 5: status_fit(w); return 0;
    case 0xF: { u8 ps[80]; u64 dc = ctl_begin(w, ps); fillc(dc, 0, 0, w->cw, w->ch, 0xF0F0F0); fillc(dc, 0, 0, w->cw, 1, 0xA0A0A0); gd_SetBkMode(dc, 1); u32 t[512]; int n = u8_to32(w->text ? w->text : "", t, 512);
        int x = 6; for (int i = 0; i < n; i++) { if (t[i] == '\t') { x += 24; continue; } gdi_text(dc, x, 3, &t[i], 1, 0, 0); x += 8; } u_EndPaint(h, ps); return 0; }
    case 0x401: case 0x40B: { char u[1024]; if (wp & 0xFF) { char old[1024]; strncpy0(old, w->text ? w->text : "", 1024); char *tab = strchr(old, '\t'); if (tab) *tab = 0; if (m == 0x40B) nx_w2u((WCHAR *)lp, -1, u, 1024); else nx_a2u((char *)lp, -1, u, 1024); char t[2100]; snprintf(t, 2100, "%s\t%s", old, u); set_text(w, t); }
        else { if (m == 0x40B) nx_w2u((WCHAR *)lp, -1, u, 1024); else nx_a2u((char *)lp, -1, u, 1024); char *tab = w->text ? strchr(w->text, '\t') : 0; char t[2100]; snprintf(t, 2100, "%s%s", u, tab ? tab : ""); set_text(w, t); } inval_all(w); return 1; }
    case 0x404: case 0x40C: case 0x40F: return 1;
    case 0x406: if (lp) { i32 *r = (i32 *)lp; r[0] = 0; r[1] = 0; r[2] = w->cw; r[3] = w->ch; } return 1;
    }
    return def_proc(h, m, wp, lp, w->wide);
}
static u64 WINAPI ctl_generic(u64 h, u32 m, u64 wp, u64 lp) { nx_w *w = wnd(h); if (!w) return 0; if (m == 0xF) { u8 ps[80]; u64 dc = ctl_begin(w, ps); (void)dc; u_EndPaint(h, ps); return 0; } return def_proc(h, m, wp, lp, w->wide); }

/* ---------- dialogos ---------- */
static u64 WINAPI dlg_defproc(u64 h, u32 m, u64 wp, u64 lp) {
    nx_w *w = wnd(h); if (!w) return 0;
    if (w->dlgproc) { w->msgres = 0; u64 r = nx_call(w->dlgproc, 4, h, (u64)m, nx_is32 ? (u32)wp : wp, nx_is32 ? (u32)lp : lp); w = wnd(h); if (!w) return r;
        if ((u32)r) { if (m == 0x110 || (m >= 0x132 && m <= 0x138) || m == 0x37 || m == 0x39 || m == 0x2E || m == 0x2F) return r; return w->msgres; } }
    switch (m) {
    case 0x10: call_wp(w, 0x111, 2, u_GetDlgItem(h, 2)); return 0;
    case 0x14: { i32 r[4] = {0, 0, w->cw, w->ch}; gdi_fill_rect(wp, r, gdi_sysbrush(15)); return 1; }
    case 0x110: return 1;
    case 0x400: return w->defid ? (u32)(w->defid | 0x534B << 16) : 0;
    case 0x401: w->defid = (int)wp; return 1;
    case 0x28: { u32 t = lp & 0xFFFF ? (u32)wp : 0; extern u64 WINAPI u_GetNextDlgTabItem(u64, u64, BOOL); if (!t) t = (u32)u_GetNextDlgTabItem(h, focus, wp != 0); if (t) u_SetFocus(t); return 0; }
    case 0x111: return 0;
    }
    return def_proc(h, m, wp, lp, w->wide);
}
static const u8 *sz_or_ord(const u8 *p, char *o, int cap, u32 *ord) {
    const u16 *w = (const u16 *)p; if (ord) *ord = 0; if (o) o[0] = 0;
    if (w[0] == 0xFFFF) { if (ord) *ord = w[1]; return p + 4; }
    int n = 0; while (w[n]) n++; if (o) nx_w2u(w, n, o, cap); return p + (n + 1) * 2;
}
static u64 tabstop_first(u32 h) { for (int i = 1; i < MAXWN; i++) if (WN[i].used && WN[i].parent == h && (WN[i].style & WS_TABSTOP) && WN[i].visible && WN[i].enabled) return WN[i].h; return 0; }
u64 WINAPI u_GetNextDlgTabItem(u64 hd, u64 hc, BOOL prev) {
    u32 list[MAXWN]; int n = 0, cur = -1; for (int i = 1; i < MAXWN; i++) if (WN[i].used && WN[i].parent == (u32)hd && (WN[i].style & WS_TABSTOP) && WN[i].visible && WN[i].enabled) { if (WN[i].h == (u32)hc) cur = n; list[n++] = WN[i].h; }
    if (!n) return 0; if (cur < 0) return list[prev ? n - 1 : 0]; return list[(cur + (prev ? n - 1 : 1)) % n];
}
static u32 dlg_create(u64 inst, const u8 *t, u32 parent, u64 proc, u64 param, int wide) {
    int ex = *(const u16 *)(t + 2) == 0xFFFF; u32 style, exs; u16 n; i16 x, y, cx, cy; const u8 *p;
    if (ex) { exs = *(const u32 *)(t + 8); style = *(const u32 *)(t + 12); n = *(const u16 *)(t + 16); x = *(const i16 *)(t + 18); y = *(const i16 *)(t + 20); cx = *(const i16 *)(t + 22); cy = *(const i16 *)(t + 24); p = t + 26; }
    else { style = *(const u32 *)t; exs = *(const u32 *)(t + 4); n = *(const u16 *)(t + 8); x = *(const i16 *)(t + 10); y = *(const i16 *)(t + 12); cx = *(const i16 *)(t + 14); cy = *(const i16 *)(t + 16); p = t + 18; }
    char menu[80], cls[80], title[256]; u32 mo, co; p = sz_or_ord(p, menu, 80, &mo); p = sz_or_ord(p, cls, 80, &co); p = sz_or_ord(p, title, 256, 0);
    if (style & 0x40) { p += ex ? 6 : 2; p = sz_or_ord(p, 0, 0, 0); }
    int cw = cx * 2, ch = cy * 2; i32 r[4] = {0, 0, cw, ch}; u_AdjustWindowRectEx(r, style & ~WS_CHILD, (mo || menu[0]) != 0, exs);
    int ww = r[2] - r[0], wh = r[3] - r[1], wx, wy; zsys s; z_sysinfo(&s);
    nx_w *pw = wnd(parent); if ((style & 0x800) || !pw || 1) { wx = ((int)s.scr_w - ww) / 2; wy = ((int)s.scr_h - wh) / 2 - 20; } if (style & WS_CHILD) { wx = x * 2; wy = y * 2; ww = cw; wh = ch; }
    if (wy < 0) wy = 0;
    WCHAR tw[256], cn[80]; nx_u2w(title, tw, 256); nx_u2w(cls[0] ? cls : "#32770", cn, 80);
    u64 hm = mo ? load_menu(inst, mo) : menu[0] ? load_menu(inst, (u64)menu) : 0;
    u32 h = create_win(exs, cn, tw, style & ~WS_VISIBLE, wx, wy, ww, wh, parent, (style & WS_CHILD) ? 0 : hm, inst, param, 1);
    nx_w *w = wnd(h); if (!w) return 0; w->wide = wide; w->dlg = 1; w->dlgproc = nx_is32 ? (u32)proc : proc; set_text(w, title);
    for (int i = 0; i < n; i++) {
        p = (const u8 *)ALIGN((u64)p, 4); u32 is, ie, id; i16 ix, iy, icx, icy;
        if (ex) { ie = *(const u32 *)(p + 4); is = *(const u32 *)(p + 8); ix = *(const i16 *)(p + 12); iy = *(const i16 *)(p + 14); icx = *(const i16 *)(p + 16); icy = *(const i16 *)(p + 18); id = *(const u32 *)(p + 20); p += 24; }
        else { is = *(const u32 *)p; ie = *(const u32 *)(p + 4); ix = *(const i16 *)(p + 8); iy = *(const i16 *)(p + 10); icx = *(const i16 *)(p + 12); icy = *(const i16 *)(p + 14); id = *(const u16 *)(p + 16); p += 18; }
        char ic[80], it[512]; u32 io, to; p = sz_or_ord(p, ic, 80, &io); p = sz_or_ord(p, it, 512, &to); u16 extra = *(const u16 *)p; p += 2 + extra;
        static const char *AT[] = {"BUTTON", "EDIT", "STATIC", "LISTBOX", "SCROLLBAR", "COMBOBOX"}; if (io >= 0x80 && io <= 0x85) strcpy(ic, AT[io - 0x80]);
        WCHAR wc[80], wt[512]; nx_u2w(ic, wc, 80); nx_u2w(it, wt, 512);
        int hh = icy * 2; if (!strcasecmp(ic, "COMBOBOX")) hh = MIN(hh, 24);
        create_win(ie, wc, wt, is | WS_CHILD, ix * 2, iy * 2, icx * 2, hh, h, id, inst, 0, 1);
        nx_w *k = wnd(u_GetDlgItem(h, id)); if (k) k->wide = wide;
    }
    for (int i = 1; i < MAXWN; i++) if (WN[i].used && WN[i].parent == h && WN[i].kind == K_BUTTON && (WN[i].style & 15) == 1) { w->defid = (int)WN[i].id; break; }
    u64 first = tabstop_first(h);
    w = wnd(h); if (!w) return 0;
    if ((u32)call_wp(w, 0x110, first, param) && first) u_SetFocus(first);
    w = wnd(h); if (!w) return 0;
    if (style & WS_VISIBLE) u_ShowWindow(h, 5);
    nx_log("dialogo creado: %s (%d controles)", title, n); return h;
}
static const u8 *dlg_res(u64 inst, const void *name, int wide) { char b[256]; u64 id = (u64)name < 0x10000 ? (u64)name : (u64)(wide ? (nx_w2u(name, -1, b, 256), b) : (nx_a2u(name, -1, b, 256), b)); return (const u8 *)nx_res_find(mod_of(inst), 5, id, 0); }
BOOL WINAPI u_IsDialogMessageA(u64 hd, u8 *m);
static i64 dlg_modal(u32 h, u32 parent) {
    nx_w *pw = wnd(parent); nx_w *pt = top_of(pw); if (pt) u_EnableWindow(pt->h, 0);
    u_ShowWindow(h, 5); u64 f = focus; (void)f;
    while (wnd(h) && !wnd(h)->dlgend) {
        qmsg q; fetch(&q, 0, 0, 0, 1, 1); if (q.msg == 0x12) { quit_posted = 1; quit_code = (int)q.wp; break; }
        u8 m[48]; put_msg(m, &q); if (!u_IsDialogMessageA(h, m)) { u_TranslateMessage(m); u_DispatchMessageA(m); }
    }
    nx_w *w = wnd(h); i64 r = w ? w->dlgres : -1; if (pt) u_EnableWindow(pt->h, 1); u_DestroyWindow(h); if (pt && wnd(pt->h)) { active = pt->h; u_SetFocus(pt->h); u_SetForegroundWindow(pt->h); }
    nx_log("dialogo cerrado: %ld", (long)r); return r;
}
static i64 WINAPI u_DialogBoxParamA(u64 inst, const char *n, u64 par, u64 proc, u64 prm) { const u8 *t = dlg_res(inst, n, 0); if (!t) { nx_note("nectar: no esta el dialogo"); return -1; } u32 h = dlg_create(inst, t, (u32)par, proc, prm, 0); return h ? dlg_modal(h, (u32)par) : -1; }
static i64 WINAPI u_DialogBoxParamW(u64 inst, const WCHAR *n, u64 par, u64 proc, u64 prm) { const u8 *t = dlg_res(inst, n, 1); if (!t) return -1; u32 h = dlg_create(inst, t, (u32)par, proc, prm, 1); return h ? dlg_modal(h, (u32)par) : -1; }
static i64 WINAPI u_DialogBoxIndirectParamA(u64 inst, const u8 *t, u64 par, u64 proc, u64 prm) { u32 h = dlg_create(inst, t, (u32)par, proc, prm, 0); return h ? dlg_modal(h, (u32)par) : -1; }
static i64 WINAPI u_DialogBoxIndirectParamW(u64 inst, const u8 *t, u64 par, u64 proc, u64 prm) { u32 h = dlg_create(inst, t, (u32)par, proc, prm, 1); return h ? dlg_modal(h, (u32)par) : -1; }
static u64 WINAPI u_CreateDialogParamA(u64 inst, const char *n, u64 par, u64 proc, u64 prm) { const u8 *t = dlg_res(inst, n, 0); return t ? dlg_create(inst, t, (u32)par, proc, prm, 0) : 0; }
static u64 WINAPI u_CreateDialogParamW(u64 inst, const WCHAR *n, u64 par, u64 proc, u64 prm) { const u8 *t = dlg_res(inst, n, 1); return t ? dlg_create(inst, t, (u32)par, proc, prm, 1) : 0; }
static u64 WINAPI u_CreateDialogIndirectParamA(u64 inst, const u8 *t, u64 par, u64 proc, u64 prm) { return dlg_create(inst, t, (u32)par, proc, prm, 0); }
static u64 WINAPI u_CreateDialogIndirectParamW(u64 inst, const u8 *t, u64 par, u64 proc, u64 prm) { return dlg_create(inst, t, (u32)par, proc, prm, 1); }
static BOOL WINAPI u_EndDialog(u64 h, i64 r) { nx_w *w = wnd(h); if (!w) return 0; w->dlgend = 1; w->dlgres = nx_is32 ? (i32)r : r; return 1; }
static u64 WINAPI u_DefDlgProcA(u64 h, u32 m, u64 wp, u64 lp) { nx_w *w = wnd(h); u64 sv = w ? w->dlgproc : 0; if (w) w->dlgproc = 0; u64 r = dlg_defproc(h, m, wp, lp); w = wnd(h); if (w) w->dlgproc = sv; return r; }
BOOL WINAPI u_IsDialogMessageA(u64 hd, u8 *m) {
    qmsg q; get_msg(m, &q); nx_w *d = wnd(hd), *t = wnd(q.hwnd); if (!d || !t || (t != d && !is_child_of(t, d->h))) return 0;
    if (q.msg == 0x100) {
        u32 code = (u32)call_wp(t, 0x87, q.wp, (u64)m);
        if (q.wp == 9 && !(code & 6)) { u64 n = u_GetNextDlgTabItem(hd, t->h == d->h ? 0 : t->h, (keys[0x10] & 0x80) != 0); if (n) { u_SetFocus(n); nx_w *k = wnd(n); if (k && k->kind == K_EDIT) ctl_edit(n, 0xB1, 0, (u64)-1); } return 1; }
        if (q.wp == 0x0D && !(code & 4)) { int id = t->kind == K_BUTTON && (btype(t) == 0 || btype(t) == 1) ? (int)t->id : d->defid ? d->defid : 1; u64 bh = u_GetDlgItem(hd, id); nx_w *b = wnd(bh); if (!b || b->enabled) call_wp(d, 0x111, (u64)(id & 0xFFFF), bh); return 1; }
        if (q.wp == 0x1B) { call_wp(d, 0x111, 2, u_GetDlgItem(hd, 2)); return 1; }
    }
    if (q.msg == 0x102 && (q.wp == 13 || q.wp == 27 || q.wp == 9)) { u32 code = (u32)call_wp(t, 0x87, q.wp, (u64)m); if (!(code & 4) && !(q.wp == 9 && (code & 2))) return 1; }
    u_TranslateMessage(m); u_DispatchMessageA(m); return 1;
}
static BOOL WINAPI u_MapDialogRect(u64 h, i32 *r) { r[0] *= 2; r[1] *= 2; r[2] *= 2; r[3] *= 2; return 1; }
static LONG WINAPI u_GetDialogBaseUnits(void) { return 8 | 16 << 16; }

/* ---------- menus ---------- */
typedef struct { u32 fl; u64 id; char *t; u64 sub; } mitem;
typedef struct { int used; mitem *it; int n, cap; } nx_menu;
#define MAXM 256
#define MBASE 0x30000u
static nx_menu MN[MAXM];
static nx_menu *menu(u64 h) { u32 v = (u32)h; if (v < MBASE || (v & 3)) return 0; u32 i = (v - MBASE) >> 2; return i < MAXM && MN[i].used ? &MN[i] : 0; }
static u64 WINAPI u_CreateMenu(void) { for (int i = 1; i < MAXM; i++) if (!MN[i].used) { memset(&MN[i], 0, sizeof MN[i]); MN[i].used = 1; return MBASE + i * 4; } return 0; }
static u64 WINAPI u_CreatePopupMenu(void) { return u_CreateMenu(); }
static int m_ins(nx_menu *m, int at, u32 fl, u64 id, const char *t) {
    if (m->n == m->cap) { m->cap = m->cap ? m->cap * 2 : 16; mitem *n = nx_alloc(m->cap * sizeof *n); if (m->it) { memcpy(n, m->it, m->n * sizeof *n); nx_free(m->it); } m->it = n; }
    if (at < 0 || at > m->n) at = m->n; memmove(m->it + at + 1, m->it + at, (m->n - at) * sizeof *m->it);
    m->it[at].fl = fl; m->it[at].id = (fl & 0x10) ? 0 : id; m->it[at].sub = (fl & 0x10) ? id : 0; m->it[at].t = nx_strdup(t ? t : ""); m->n++; return 1;
}
static int m_find(nx_menu *m, u64 id, u32 fl, nx_menu **owner) {   /* posicion (MF_BYPOSITION 0x400) o por orden (busca tambien en submenus) */
    if (fl & 0x400) { *owner = m; return (int)id < m->n ? (int)id : -1; }
    for (int i = 0; i < m->n; i++) { if (!(m->it[i].fl & 0x10) && m->it[i].id == (id & 0xFFFF)) { *owner = m; return i; } if (m->it[i].sub) { nx_menu *s = menu(m->it[i].sub); if (s) { int r = m_find(s, id, fl, owner); if (r >= 0) return r; } } }
    return -1;
}
static void dirty_menus(void) { for (int i = 1; i < MAXWN; i++) if (WN[i].used && WN[i].menu) WN[i].dirty = 1; }
static const char *mtext(u32 fl, u64 p, int wide, char *b, int cap) { if (fl & (0x800 | 4 | 0x100) || !p) return ""; if (wide) nx_w2u((const WCHAR *)p, -1, b, cap); else nx_a2u((const char *)p, -1, b, cap); return b; }
static BOOL WINAPI u_AppendMenuA(u64 h, u32 fl, u64 id, const char *t) { nx_menu *m = menu(h); if (!m) return 0; char b[256]; m_ins(m, -1, fl, nx_is32 ? (u32)id : id, mtext(fl, (u64)t, 0, b, 256)); dirty_menus(); return 1; }
static BOOL WINAPI u_AppendMenuW(u64 h, u32 fl, u64 id, const WCHAR *t) { nx_menu *m = menu(h); if (!m) return 0; char b[256]; m_ins(m, -1, fl, nx_is32 ? (u32)id : id, mtext(fl, (u64)t, 1, b, 256)); dirty_menus(); return 1; }
static BOOL ins_menu(u64 h, u32 pos, u32 fl, u64 id, u64 t, int wide) { nx_menu *m = menu(h), *o; if (!m) return 0; int at = (fl & 0x400) ? (int)pos : m_find(m, pos, 0, &o); if (at < 0 || (!(fl & 0x400) && o != m)) at = -1; char b[256]; m_ins(m, (i32)pos == -1 ? -1 : at, fl & ~0x400, nx_is32 ? (u32)id : id, mtext(fl, t, wide, b, 256)); dirty_menus(); return 1; }
static BOOL WINAPI u_InsertMenuA(u64 h, u32 p, u32 f, u64 id, const char *t) { return ins_menu(h, p, f, id, (u64)t, 0); }
static BOOL WINAPI u_InsertMenuW(u64 h, u32 p, u32 f, u64 id, const WCHAR *t) { return ins_menu(h, p, f, id, (u64)t, 1); }
static BOOL mod_menu(u64 h, u32 pos, u32 fl, u64 id, u64 t, int wide) { nx_menu *m = menu(h), *o; if (!m) return 0; int i = m_find(m, pos, fl, &o); if (i < 0) return 0; char b[256]; mitem *it = &o->it[i]; nx_free(it->t); it->t = nx_strdup(mtext(fl, t, wide, b, 256)); it->fl = fl & ~0x400; if (fl & 0x10) { it->sub = id; it->id = 0; } else it->id = id; dirty_menus(); return 1; }
static BOOL WINAPI u_ModifyMenuA(u64 h, u32 p, u32 f, u64 id, const char *t) { return mod_menu(h, p, f, id, (u64)t, 0); }
static BOOL WINAPI u_ModifyMenuW(u64 h, u32 p, u32 f, u64 id, const WCHAR *t) { return mod_menu(h, p, f, id, (u64)t, 1); }
static BOOL WINAPI u_RemoveMenu(u64 h, u32 p, u32 f) { nx_menu *m = menu(h), *o; if (!m) return 0; int i = m_find(m, p, f, &o); if (i < 0) return 0; nx_free(o->it[i].t); memmove(o->it + i, o->it + i + 1, (o->n - i - 1) * sizeof *o->it); o->n--; dirty_menus(); return 1; }
static BOOL WINAPI u_DeleteMenu(u64 h, u32 p, u32 f) { return u_RemoveMenu(h, p, f); }
static BOOL WINAPI u_DestroyMenu(u64 h) { nx_menu *m = menu(h); if (!m) return 0; for (int i = 0; i < m->n; i++) { if (m->it[i].sub) u_DestroyMenu(m->it[i].sub); nx_free(m->it[i].t); } if (m->it) nx_free(m->it); m->used = 0; return 1; }
static u64 WINAPI u_GetSubMenu(u64 h, int p) { nx_menu *m = menu(h); return m && p >= 0 && p < m->n ? m->it[p].sub : 0; }
static int WINAPI u_GetMenuItemCount(u64 h) { nx_menu *m = menu(h); return m ? m->n : -1; }
static u32 WINAPI u_GetMenuItemID(u64 h, int p) { nx_menu *m = menu(h); if (!m || p < 0 || p >= m->n) return 0xFFFFFFFF; return m->it[p].sub ? 0xFFFFFFFF : (u32)m->it[p].id; }
static u32 WINAPI u_GetMenuState(u64 h, u32 id, u32 f) { nx_menu *m = menu(h), *o; if (!m) return 0xFFFFFFFF; int i = m_find(m, id, f, &o); if (i < 0) return 0xFFFFFFFF; nx_menu *s = menu(o->it[i].sub); return (o->it[i].fl & 0xFFFF & ~0x400) | (s ? (u32)s->n << 8 : 0); }
static u32 WINAPI u_CheckMenuItem(u64 h, u32 id, u32 f) { nx_menu *m = menu(h), *o; if (!m) return 0xFFFFFFFF; int i = m_find(m, id, f, &o); if (i < 0) return 0xFFFFFFFF; u32 old = o->it[i].fl & 8; o->it[i].fl = (o->it[i].fl & ~8) | (f & 8); return old; }
static BOOL WINAPI u_EnableMenuItem(u64 h, u32 id, u32 f) { nx_menu *m = menu(h), *o; if (!m) return -1; int i = m_find(m, id, f, &o); if (i < 0) return -1; u32 old = o->it[i].fl & 3; o->it[i].fl = (o->it[i].fl & ~3) | (f & 3); dirty_menus(); return old; }
static BOOL WINAPI u_CheckMenuRadioItem(u64 h, u32 a, u32 b, u32 c, u32 f) { for (u32 i = a; i <= b; i++) u_CheckMenuItem(h, i, (f & 0x400) | (i == c ? 8 : 0)); return 1; }
static int WINAPI u_GetMenuStringA(u64 h, u32 id, char *b, int n, u32 f) { nx_menu *m = menu(h), *o; if (!m) return 0; int i = m_find(m, id, f, &o); if (i < 0) return 0; if (!b || !n) return strlen(o->it[i].t); return nx_u2a(o->it[i].t, b, n); }
static int WINAPI u_GetMenuStringW(u64 h, u32 id, WCHAR *b, int n, u32 f) { nx_menu *m = menu(h), *o; if (!m) return 0; int i = m_find(m, id, f, &o); if (i < 0) return 0; WCHAR t[256]; if (!b || !n) return nx_u2w(o->it[i].t, t, 256); return nx_u2w(o->it[i].t, b, n); }
static BOOL menu_info(u64 h, u32 id, BOOL byp, u8 *mi, int set, int wide, int insert) {   /* MENUITEMINFO */
    nx_menu *m = menu(h), *o = m; if (!m) return 0; int ps = PSZ; u32 mask = *(u32 *)(mi + 4); int i;
    u8 *p = mi + 8; u32 *ftype = (u32 *)p, *fstate = (u32 *)(p + 4), *wid = (u32 *)(p + 8); u8 *hsub = mi + (nx_is32 ? 20 : 24), *tdata = hsub + 3 * ps + ps, *cch = tdata + ps;
    if (insert) { m_ins(m, byp ? (int)id : -1, 0, 0, ""); i = byp ? (int)id : m->n - 1; if (i >= m->n) i = m->n - 1; o = m; } else { i = m_find(m, id, byp ? 0x400 : 0, &o); if (i < 0) return 0; }
    mitem *it = &o->it[i];
    if (set) { if (mask & 0x100) it->fl = (it->fl & ~0x900) | (*ftype & 0x900); if (mask & 1) it->fl = (it->fl & ~0x8B) | (*fstate & 0x8B); if (mask & 2) it->id = *wid; if (mask & 4) { it->sub = nx_getp(hsub); if (it->sub) it->fl |= 0x10; }
        if ((mask & 0x40) || ((mask & 0x10) && !(*ftype & 0x804))) { u64 t = nx_getp(tdata); char b[256]; nx_free(it->t); it->t = nx_strdup(t ? (wide ? (nx_w2u((WCHAR *)t, -1, b, 256), b) : (nx_a2u((char *)t, -1, b, 256), b)) : ""); }
        dirty_menus(); return 1; }
    if (mask & 0x100 || mask & 0x10) *ftype = it->fl & 0x900; if (mask & 1) *fstate = it->fl & 0x8B; if (mask & 2) *wid = (u32)it->id; if (mask & 4) nx_putp(hsub, it->sub);
    if (mask & 0x40 || mask & 0x10) { u64 t = nx_getp(tdata); u32 n = *(u32 *)cch; if (t && n) { if (wide) nx_u2w(it->t, (WCHAR *)t, n); else nx_u2a(it->t, (char *)t, n); } *(u32 *)cch = strlen(it->t); }
    return 1;
}
static BOOL WINAPI u_GetMenuItemInfoA(u64 h, u32 id, BOOL p, u8 *mi) { return menu_info(h, id, p, mi, 0, 0, 0); }
static BOOL WINAPI u_GetMenuItemInfoW(u64 h, u32 id, BOOL p, u8 *mi) { return menu_info(h, id, p, mi, 0, 1, 0); }
static BOOL WINAPI u_SetMenuItemInfoA(u64 h, u32 id, BOOL p, u8 *mi) { return menu_info(h, id, p, mi, 1, 0, 0); }
static BOOL WINAPI u_SetMenuItemInfoW(u64 h, u32 id, BOOL p, u8 *mi) { return menu_info(h, id, p, mi, 1, 1, 0); }
static BOOL WINAPI u_InsertMenuItemA(u64 h, u32 id, BOOL p, u8 *mi) { return menu_info(h, id, p, mi, 1, 0, 1); }
static BOOL WINAPI u_InsertMenuItemW(u64 h, u32 id, BOOL p, u8 *mi) { return menu_info(h, id, p, mi, 1, 1, 1); }
static BOOL WINAPI u_SetMenu(u64 hw, u64 hm) { nx_w *w = wnd(hw); if (!w || w->parent) return 0; int oh = w->menuh; w->menu = hm; layout(w); w->menuh = hm ? 20 : 0;
    if (w->zw && oh != w->menuh) { zw_resized(w->zw, w->cw, w->ch + w->menuh); } w->dirty = 1; inval_all(w); return 1; }
static u64 WINAPI u_GetMenu(u64 hw) { nx_w *w = wnd(hw); return w ? w->menu : 0; }
static BOOL WINAPI u_DrawMenuBar(u64 hw) { nx_w *w = wnd(hw); if (w) w->dirty = 1; return 1; }
static u64 WINAPI u_GetSystemMenu(u64 hw, BOOL r) { return 0; }
static void strip_amp(const char *s, char *o, int cap, int *ul) { int k = 0; *ul = -1; for (; *s && k < cap - 1; s++) { if (*s == '&') { if (s[1] == '&') { o[k++] = '&'; s++; } else *ul = k; continue; } if (*s == '\t') break; o[k++] = *s; } o[k] = 0; }
static void draw_menubar(nx_w *w) {
    nx_menu *m = menu(w->menu); if (!m || !w->zw) return; zwin *z = w->zw; g_rect(z, 0, 0, z->w, w->menuh, 0xF0F0F0); g_rect(z, 0, w->menuh - 1, z->w, 1, 0xDADADA);
    int x = 4; for (int i = 0; i < m->n; i++) { char t[128]; int ul; strip_amp(m->it[i].t, t, 128, &ul); int tw = g_textw(t) + 16; if (i == w->menu_open - 1) g_rect(z, x, 1, tw, w->menuh - 2, 0xCCE8FF);
        u32 c = (m->it[i].fl & 3) ? 0x6D6D6D : 0x000000; zwin tmp = *z; tmp.zs = 0; int px = x + 8; const char *p = t; int k = 0; while (*p) { int cp = utf8_next(&p); g_glyph(&tmp, px, 2, cp < 256 ? cp : '?', c); if (k == ul) g_rect(z, px, 17, 8, 1, c); px += 8; k++; }
        x += tw; }
}
static int menubar_at(nx_w *w, int x, int *ix) { nx_menu *m = menu(w->menu); if (!m) return -1; int px = 4; for (int i = 0; i < m->n; i++) { char t[128]; int ul; strip_amp(m->it[i].t, t, 128, &ul); int tw = g_textw(t) + 16; if (x >= px && x < px + tw) { *ix = px; return i; } px += tw; } return -1; }
/* menu emergente propio: separadores, marcas, elementos grises y submenus. Devuelve el identificador o 0 */
static u32 popup_run(nx_w *owner, u64 hm, int sx, int sy);
static u32 popup_run(nx_w *owner, u64 hm, int sx, int sy) {
    nx_menu *m = menu(hm); if (!m || !m->n) return 0; if (owner) call_wp(owner, 0x117, hm, 0); m = menu(hm); if (!m) return 0;
    int w = 120, h = 4; for (int i = 0; i < m->n; i++) { char t[128]; int ul; strip_amp(m->it[i].t, t, 128, &ul); const char *tab = strchr(m->it[i].t, '\t'); w = MAX(w, g_textw(t) + 56 + (tab ? g_textw(tab + 1) + 24 : 0)); h += (m->it[i].fl & 0x800) ? 9 : 24; }
    zsys s; z_sysinfo(&s); if (sx + w > (int)s.scr_w) sx = s.scr_w - w - 2; if (sy + h > (int)s.scr_h) sy = MAX(0, (int)s.scr_h - h - 2);
    zwin *z = zw_new("menu", sx, sy, w, h, WF_POPUP); if (!z) return 0; int hv = -1; u32 res = 0; int go = 1; zevent e;
    while (go) {
        g_clear(z, 0xF2F2F2); g_frame(z, 0, 0, w, h, 0xA0A0A0); int y = 2;
        for (int i = 0; i < m->n; i++) { mitem *it = &m->it[i]; if (it->fl & 0x800) { g_rect(z, 28, y + 4, w - 32, 1, 0xD7D7D7); y += 9; continue; }
            int dis = (it->fl & 3) != 0; if (i == hv && !dis) g_rect(z, 2, y, w - 4, 24, 0xCCE8FF); u32 c = dis ? 0x8D8D8D : 0x000000;
            if (it->fl & 8) { if (it->fl & 0x200) g_circle(z, 14, y + 12, 3, c, 1); else { g_line(z, 9, y + 12, 12, y + 15, c); g_line(z, 12, y + 15, 18, y + 8, c); g_line(z, 9, y + 13, 12, y + 16, c); g_line(z, 12, y + 16, 18, y + 9, c); } }
            char t[128]; int ul; strip_amp(it->t, t, 128, &ul); zwin tmp = *z; tmp.zs = 0; int px = 30; const char *p = t; int k = 0; while (*p) { int cp = utf8_next(&p); g_glyph(&tmp, px, y + 4, cp < 256 ? cp : '?', c); if (k == ul) g_rect(z, px, y + 19, 8, 1, c); px += 8; k++; }
            const char *tab = strchr(it->t, '\t'); if (tab) g_text(z, w - g_textw(tab + 1) - 16, y + 4, tab + 1, c);
            if (it->sub) { g_line(z, w - 14, y + 8, w - 10, y + 12, c); g_line(z, w - 10, y + 12, w - 14, y + 16, c); }
            y += 24; }
        zw_present(z);
        if (!z_event(&e, -1)) continue;
        if (e.win != (u32)z->id) { if (e.type == EV_DOWN) go = 0; else if (!con_event(&e)) u32_win_event(&e); continue; }
        int at = -1; { int yy = 2; for (int i = 0; i < m->n; i++) { int ih = (m->it[i].fl & 0x800) ? 9 : 24; if (e.y >= yy && e.y < yy + ih && !(m->it[i].fl & 0x800)) at = i; yy += ih; } }
        if (e.type == EV_MOVE) hv = at;
        else if (e.type == EV_DOWN || (e.type == EV_KEY && (e.ch == '\n' || e.key == 0x4F) && hv >= 0)) { int i = e.type == EV_DOWN ? at : hv; if (i < 0) continue; mitem *it = &m->it[i]; if (it->fl & 3) continue;
            if (it->sub) { int yy = 2; for (int k = 0; k < i; k++) yy += (m->it[k].fl & 0x800) ? 9 : 24; int px, py; zw_screen(z, w - 4, yy, &px, &py); u32 r = popup_run(owner, it->sub, px, py); if (r) { res = r; go = 0; } m = menu(hm); if (!m) go = 0; }
            else { res = (u32)it->id; go = 0; } }
        else if (e.type == EV_BLUR || (e.type == EV_KEY && (e.ch == 27 || e.key == 0x50))) go = 0;
        else if (e.type == EV_KEY && (e.key == 0x51 || e.key == 0x52)) { int d = e.key == 0x51 ? 1 : -1; for (int k = 0; k < m->n; k++) { hv = (hv + d + m->n) % m->n; if (hv < 0) hv = 0; if (!(m->it[hv].fl & 0x803)) break; } }
        else if (e.type == EV_KEY && e.ch > 32) { for (int i = 0; i < m->n; i++) { int ul; char t[128]; strip_amp(m->it[i].t, t, 128, &ul); if (ul >= 0 && tolower(t[ul]) == tolower((int)e.ch) && !(m->it[i].fl & 3)) { if (m->it[i].sub) { hv = i; } else { res = (u32)m->it[i].id; go = 0; } break; } } }
    }
    zw_close(z); return res;
}
static u32 popup_list(nx_w *owner, int sx, int sy, int minw, const char **items, int n, int cur) {
    u64 hm = u_CreatePopupMenu(); nx_menu *m = menu(hm); for (int i = 0; i < n; i++) m_ins(m, -1, cur == i ? 8 : 0, i + 1, items[i]); u32 r = popup_run(0, hm, sx, sy); u_DestroyMenu(hm); return r;
}
static void menu_bar_click(nx_w *w, int x) {
    int ix, i = menubar_at(w, x, &ix); nx_menu *m = menu(w->menu); if (i < 0 || !m || (m->it[i].fl & 3)) return; u32 h = w->h;
    if (!m->it[i].sub) { call_wp(w, 0x111, m->it[i].id & 0xFFFF, 0); return; }
    call_wp(w, 0x116, w->menu, 0); w = wnd(h); if (!w) return; w->menu_open = i + 1; w->dirty = 1; u32_present_all();
    int sx, sy; zw_screen(w->zw, ix, w->menuh, &sx, &sy); u64 sub = m->it[i].sub;
    u32 r = popup_run(w, sub, sx, sy); w = wnd(h); if (!w) return; w->menu_open = 0; w->dirty = 1;
    if (r) { nx_log("menu: orden %u", r); call_wp(w, 0x111, r & 0xFFFF, 0); }
}
static BOOL WINAPI u_TrackPopupMenuEx(u64 hm, u32 fl, int x, int y, u64 hw, void *p) {
    nx_w *w = wnd(hw); u32 r = popup_run(w, hm, x, y); if (fl & 0x100) return r; if (r && w) post(w->h, 0x111, r & 0xFFFF, 0); return 1;
}
static BOOL WINAPI u_TrackPopupMenu(u64 hm, u32 fl, int x, int y, int rs, u64 hw, const void *r) { return u_TrackPopupMenuEx(hm, fl, x, y, hw, 0); }
static const u8 *parse_menu(const u8 *p, u64 hm, int ext) {
    for (;;) {
        if (ext) { p = (const u8 *)ALIGN((u64)p, 4); u32 type = *(const u32 *)p, state = *(const u32 *)(p + 4), id = *(const u32 *)(p + 8); u16 fl = *(const u16 *)(p + 12); p += 14; char t[256]; p = sz_or_ord(p, t, 256, 0);
            if (fl & 1) { p = (const u8 *)ALIGN((u64)p, 4) + 4; u64 sub = u_CreatePopupMenu(); p = parse_menu(p, sub, 1); m_ins(menu(hm), -1, 0x10 | (state & 0x8B), sub, t); }
            else m_ins(menu(hm), -1, (type & 0x900) | (state & 0x8B), id, t);
            if (fl & 0x80) return p; }
        else { u16 fl = *(const u16 *)p; p += 2; u16 id = 0; if (!(fl & 0x10)) { id = *(const u16 *)p; p += 2; } char t[256]; p = sz_or_ord(p, t, 256, 0);
            if (fl & 0x10) { u64 sub = u_CreatePopupMenu(); p = parse_menu(p, sub, 0); m_ins(menu(hm), -1, (fl & 0x8B) | 0x10, sub, t); }
            else m_ins(menu(hm), -1, (fl & 0x8B) | (!t[0] && !id ? 0x800 : 0), id, t);
            if (fl & 0x80) return p; }
    }
}
static u64 load_menu(u64 inst, u64 name) {
    const u8 *d = (const u8 *)nx_res_find(mod_of(inst), 4, name, 0); if (!d) return 0; u64 hm = u_CreateMenu(); u16 ver = *(const u16 *)d, off = *(const u16 *)(d + 2);
    if (ver == 1) parse_menu(d + 4 + off, hm, 1); else parse_menu(d + 4, hm, 0); return hm;
}
static u64 WINAPI u_LoadMenuA(u64 i, const char *n) { char b[256]; return load_menu(i, (u64)n < 0x10000 ? (u64)n : (nx_a2u(n, -1, b, 256), (u64)b)); }
static u64 WINAPI u_LoadMenuW(u64 i, const WCHAR *n) { char b[256]; return load_menu(i, (u64)n < 0x10000 ? (u64)n : (nx_w2u(n, -1, b, 256), (u64)b)); }
static u64 WINAPI u_LoadMenuIndirectA(const u8 *t) { u64 hm = u_CreateMenu(); u16 ver = *(const u16 *)t, off = *(const u16 *)(t + 2); if (ver == 1) parse_menu(t + 4 + off, hm, 1); else parse_menu(t + 4, hm, 0); return hm; }
/* aceleradores */
typedef struct { int used, n; u16 fv[128], key[128], cmd[128]; } nx_acc;
static nx_acc AC[32];
#define ABASE 0x38000u
static u64 acc_new(void) { for (int i = 1; i < 32; i++) if (!AC[i].used) { memset(&AC[i], 0, sizeof AC[i]); AC[i].used = 1; return ABASE + i * 4; } return 0; }
static nx_acc *acc(u64 h) { u32 v = (u32)h; if (v < ABASE || (v & 3)) return 0; u32 i = (v - ABASE) >> 2; return i < 32 && AC[i].used ? &AC[i] : 0; }
static u64 load_acc(u64 inst, u64 name) {
    u32 sz; const u8 *d = (const u8 *)nx_res_find(mod_of(inst), 9, name, &sz); if (!d) return 0; u64 h = acc_new(); nx_acc *a = acc(h); if (!a) return 0;
    for (u32 o = 0; o + 8 <= sz && a->n < 128; o += 8) { a->fv[a->n] = *(const u16 *)(d + o); a->key[a->n] = *(const u16 *)(d + o + 2); a->cmd[a->n] = *(const u16 *)(d + o + 4); a->n++; if (*(const u16 *)(d + o) & 0x80) break; }
    return h;
}
static u64 WINAPI u_LoadAcceleratorsA(u64 i, const char *n) { char b[256]; return load_acc(i, (u64)n < 0x10000 ? (u64)n : (nx_a2u(n, -1, b, 256), (u64)b)); }
static u64 WINAPI u_LoadAcceleratorsW(u64 i, const WCHAR *n) { char b[256]; return load_acc(i, (u64)n < 0x10000 ? (u64)n : (nx_w2u(n, -1, b, 256), (u64)b)); }
static u64 WINAPI u_CreateAcceleratorTableA(const u8 *t, int n) { u64 h = acc_new(); nx_acc *a = acc(h); if (!a) return 0; for (int i = 0; i < n && i < 128; i++) { a->fv[i] = t[i * 6]; a->key[i] = *(const u16 *)(t + i * 6 + 2); a->cmd[i] = *(const u16 *)(t + i * 6 + 4); } a->n = MIN(n, 128); return h; }
static BOOL WINAPI u_DestroyAcceleratorTable(u64 h) { nx_acc *a = acc(h); if (a) a->used = 0; return 1; }
static int WINAPI u_TranslateAcceleratorA(u64 hw, u64 ha, const u8 *m) {
    nx_acc *a = acc(ha); if (!a) return 0; qmsg q; get_msg(m, &q); if (q.msg != 0x100 && q.msg != 0x104 && q.msg != 0x102) return 0;
    int sh = (keys[0x10] & 0x80) != 0, ct = (keys[0x11] & 0x80) != 0, al = (keys[0x12] & 0x80) != 0;
    for (int i = 0; i < a->n; i++) { u16 f = a->fv[i]; int virt = f & 1;
        if (virt && q.msg != 0x102 && a->key[i] == q.wp && !!(f & 4) == sh && !!(f & 8) == ct && !!(f & 0x10) == al) { nx_w *w = wnd(hw); if (w && w->enabled) call_wp(w, 0x111, a->cmd[i] | 1 << 16, 0); return 1; }
        if (!virt && q.msg == 0x102 && a->key[i] == q.wp) { nx_w *w = wnd(hw); if (w) call_wp(w, 0x111, a->cmd[i] | 1 << 16, 0); return 1; } }
    return 0;
}

/* ---------- recursos ---------- */
static int load_string(u64 inst, u32 id, void *b, int n, int wide) {
    u32 sz; const u16 *p = (const u16 *)nx_res_find(mod_of(inst), 6, id / 16 + 1, &sz); if (!p) { if (b && n) { if (wide) *(WCHAR *)b = 0; else *(char *)b = 0; } return 0; }
    for (u32 i = 0; i < (id & 15); i++) p += 1 + p[0]; int len = p[0];
    if (wide) { if (!n) { nx_putp(b, (u64)(p + 1)); return len; } int k = MIN(len, n - 1); memcpy(b, p + 1, k * 2); ((WCHAR *)b)[k] = 0; return k; }
    char u[4096]; nx_w2u(p + 1, len, u, 4096); return nx_u2a(u, b, n);
}
static int WINAPI u_LoadStringA(u64 i, u32 id, char *b, int n) { return load_string(i, id, b, n, 0); }
static int WINAPI u_LoadStringW(u64 i, u32 id, WCHAR *b, int n) { return load_string(i, id, b, n, 1); }
static u64 bmp_from_dib(const u8 *bmi, const u8 *bits, int dibsec) {
    int w, h, bpp; u32 pal[256] = {0}, m[3]; int np = bmi_info(bmi, &w, &h, &bpp, pal, m); int bu = h > 0; if (h < 0) h = -h; if (w <= 0 || h <= 0) return 0;
    if (!bits) { u32 hs = *(const u32 *)bmi; int comp = hs >= 40 ? *(const u32 *)(bmi + 16) : 0; bits = bmi + hs + (bpp <= 8 ? (np ? np : 1 << bpp) * (hs == 12 ? 3 : 4) : 0) + (comp == 3 && hs == 40 ? 12 : 0); }
    if (dibsec) { u64 pb = 0; u8 hdr[40 + 1024]; memcpy(hdr, bmi, MIN(40 + (bpp <= 8 ? 4 << bpp : 12), (int)sizeof hdr)); u64 hb = gd_CreateDIBSection(0, hdr, 0, &pb, 0, 0); nx_go *o = go_get(hb, GO_BITMAP); if (!o) return 0;
        int stride = ((w * bpp + 31) / 32) * 4; memcpy(o->bits, bits, (u64)stride * h); dib_sync_in(o); return hb; }
    u64 hb = bmp_new(w, h, 32); nx_go *o = go_get(hb, GO_BITMAP); if (!o) return 0; conv_in(o->px, w, h, bits, bpp, bu, pal, m, 0); return hb;
}
static u64 load_bitmap(u64 inst, u64 name, int dibsec) { if (!inst) return bmp_new(16, 16, 32); const u8 *d = (const u8 *)nx_res_find(mod_of(inst), 2, name, 0); return d ? bmp_from_dib(d, 0, dibsec) : 0; }
static u64 WINAPI u_LoadBitmapA(u64 i, const char *n) { char b[256]; return load_bitmap(i, (u64)n < 0x10000 ? (u64)n : (nx_a2u(n, -1, b, 256), (u64)b), 0); }
static u64 WINAPI u_LoadBitmapW(u64 i, const WCHAR *n) { char b[256]; return load_bitmap(i, (u64)n < 0x10000 ? (u64)n : (nx_w2u(n, -1, b, 256), (u64)b), 0); }
static u64 load_image(u64 inst, const void *n, u32 type, u32 fl, int wide) {
    if (type != 0) return type == 2 ? 0x10011 : 0x10021;
    char b[300]; u64 name = (u64)n < 0x10000 ? (u64)n : (wide ? (nx_w2u(n, -1, b, 300), (u64)b) : (nx_a2u(n, -1, b, 300), (u64)b));
    if (fl & 0x10) { char z[320]; nx_path((const char *)name, z, 320); long len; u8 *f = z_readfile(z, &len); if (!f) { nx_log("LoadImage: no se puede leer %s", z); return 0; }
        u64 r = 0; if (len > 54 && f[0] == 'B' && f[1] == 'M') { u32 off = *(u32 *)(f + 10); r = bmp_from_dib(f + 14, off < (u32)len ? f + off : 0, (fl & 0x2000) != 0); } free(f); return r; }
    return load_bitmap(inst, name, (fl & 0x2000) != 0);
}
static u64 WINAPI u_LoadImageA(u64 i, const char *n, u32 t, int cx, int cy, u32 f) { return load_image(i, n, t, f, 0); }
static u64 WINAPI u_LoadImageW(u64 i, const WCHAR *n, u32 t, int cx, int cy, u32 f) { return load_image(i, n, t, f, 1); }
static u64 WINAPI u_CopyImage(u64 h, u32 t, int cx, int cy, u32 f) { return h; }

/* ---------- portapapeles ---------- */
static BOOL WINAPI u_SetClipboardData(u32 f, u64 h) {
    if (!h) return 0; char u[65536]; if (f == 13) nx_w2u((const WCHAR *)h, -1, u, sizeof u); else if (f == 1 || f == 7) nx_a2u((const char *)h, -1, u, sizeof u); else return h;
    int n = strlen(u), k = 0; for (int i = 0; i < n; i++) if (u[i] != '\r') u[k++] = u[i]; u[k] = 0; z_clip_set(u, k); return h;
}
static u64 WINAPI u_GetClipboardData(u32 f) {
    char b[65536]; int n = z_clip_get(b, sizeof b - 1); if (n <= 0 || !memcmp(b, "ZIMG", 4)) return 0; b[n] = 0; char c[70000]; int k = 0; for (int i = 0; i < n && k < 69990; i++) { if (b[i] == '\n') c[k++] = '\r'; c[k++] = b[i]; } c[k] = 0;
    if (f == 13) { WCHAR *w = nx_alloc(k * 2 + 2); nx_u2w(c, w, k + 1); return (u64)w; } if (f == 1 || f == 7) { char *a = nx_alloc(k + 1); nx_u2a(c, a, k + 1); return (u64)a; } return 0;
}
static BOOL WINAPI u_IsClipboardFormatAvailable(u32 f) { if (f != 1 && f != 13 && f != 7) return 0; return z_clip_get(0, 0) > 0; }
static u32 WINAPI u_EnumClipboardFormats(u32 f) { return f == 0 ? 13 : f == 13 ? 1 : 0; }
static int WINAPI u_CountClipboardFormats(void) { return z_clip_get(0, 0) > 0 ? 2 : 0; }

/* ---------- metricas, rectangulos y texto ---------- */
static int WINAPI u_GetSystemMetrics(int i) {
    zsys s; z_sysinfo(&s);
    switch (i) { case 0: case 16: case 61: case 78: case 59: return s.scr_w; case 1: case 62: case 79: case 60: return s.scr_h; case 17: return s.scr_h - 23 - 40; case 2: case 3: case 9: case 10: case 20: case 21: return 17;
        case 4: return 23; case 5: case 6: return 1; case 7: case 8: return 3; case 11: case 12: case 13: case 14: return 32; case 15: return 20; case 19: return 1; case 28: return 136; case 29: return 39;
        case 30: return 36; case 31: return 22; case 32: case 33: return 4; case 34: return 136; case 35: return 39; case 36: case 37: return 4; case 38: return 75; case 39: return 75; case 43: return 3;
        case 45: case 46: return 2; case 49: case 50: return 16; case 51: return 17; case 52: case 53: return 22; case 55: case 56: return 17; case 57: return 160; case 58: return 24; case 75: return 1; case 80: return 1; case 92: return 4; }
    return 0;
}
static int WINAPI u_GetSystemMetricsForDpi(int i, u32 d) { return u_GetSystemMetrics(i); }
static BOOL WINAPI u_SystemParametersInfoA(u32 a, u32 ui, u8 *p, u32 f) {
    zsys s; z_sysinfo(&s);
    if (a == 0x30 && p) { i32 *r = (i32 *)p; r[0] = 0; r[1] = 0; r[2] = s.scr_w; r[3] = s.scr_h - 40; return 1; }
    if (a == 0x29 && p) { u32 sz = *(u32 *)p; memset(p + 4, 0, sz - 4); i32 *q = (i32 *)(p + 4); q[0] = 1; q[1] = 17; q[2] = 17; q[3] = 22; q[4] = 22; return 1; }
    if (a == 0x68 && p) { *(u32 *)p = 0; return 1; } if (p && (a == 0x10 || a == 0x1006 || a == 0x200C || a == 0x100A)) { *(u32 *)p = 0; return 1; }
    return 1;
}
static BOOL WINAPI u_SetRect(i32 *r, int a, int b, int c, int d) { r[0] = a; r[1] = b; r[2] = c; r[3] = d; return 1; }
static BOOL WINAPI u_SetRectEmpty(i32 *r) { r[0] = r[1] = r[2] = r[3] = 0; return 1; }
static BOOL WINAPI u_CopyRect(i32 *d, const i32 *s) { memcpy(d, s, 16); return 1; }
static BOOL WINAPI u_InflateRect(i32 *r, int x, int y) { r[0] -= x; r[1] -= y; r[2] += x; r[3] += y; return 1; }
static BOOL WINAPI u_OffsetRect(i32 *r, int x, int y) { r[0] += x; r[1] += y; r[2] += x; r[3] += y; return 1; }
static BOOL WINAPI u_IsRectEmpty(const i32 *r) { return r[2] <= r[0] || r[3] <= r[1]; }
static BOOL WINAPI u_IntersectRect(i32 *d, const i32 *a, const i32 *b) { i32 t[4] = {MAX(a[0], b[0]), MAX(a[1], b[1]), MIN(a[2], b[2]), MIN(a[3], b[3])}; if (t[2] <= t[0] || t[3] <= t[1]) { memset(d, 0, 16); return 0; } memcpy(d, t, 16); return 1; }
static BOOL WINAPI u_UnionRect(i32 *d, const i32 *a, const i32 *b) { if (u_IsRectEmpty(a)) { memcpy(d, b, 16); return !u_IsRectEmpty(b); } if (u_IsRectEmpty(b)) { memcpy(d, a, 16); return 1; } i32 t[4] = {MIN(a[0], b[0]), MIN(a[1], b[1]), MAX(a[2], b[2]), MAX(a[3], b[3])}; memcpy(d, t, 16); return 1; }
static BOOL WINAPI u_EqualRect(const i32 *a, const i32 *b) { return !memcmp(a, b, 16); }
static BOOL WINAPI u_SubtractRect(i32 *d, const i32 *a, const i32 *b) { memcpy(d, a, 16); return 1; }
static BOOL WINAPI u_PtInRect(const i32 *r, u64 pt) { i32 x = (i32)pt, y = (i32)(pt >> 32); return x >= r[0] && x < r[2] && y >= r[1] && y < r[3]; }
static u64 w_PtInRect(u32 *a) { const i32 *r = P(0); i32 x = a[1], y = a[2]; return x >= r[0] && x < r[2] && y >= r[1] && y < r[3]; }
static u64 w_WindowFromPoint(u32 *a) { return active; }
static u64 w_ChildWindowFromPoint(u32 *a) { return u_ChildWindowFromPoint(a[0], (u64)a[1] | (u64)a[2] << 32); }
static u64 WINAPI u_MonitorFromWindow(u64 h, u32 f) { return 0x4D4F4E31; }
static u64 w_MonitorFromPoint(u32 *a) { return 0x4D4F4E31; }
static BOOL WINAPI u_GetMonitorInfoA(u64 m, u8 *mi) { zsys s; z_sysinfo(&s); i32 *r = (i32 *)(mi + 4); r[0] = 0; r[1] = 0; r[2] = s.scr_w; r[3] = s.scr_h; r[4] = 0; r[5] = 0; r[6] = s.scr_w; r[7] = s.scr_h - 40; *(u32 *)(mi + 36) = 1; return 1; }
static BOOL WINAPI u_EnumDisplaySettingsA(const char *d, u32 m, u8 *dm) { zsys s; z_sysinfo(&s); if (m != 0xFFFFFFFF && m != 0xFFFFFFFE && m > 0) return 0; *(u32 *)(dm + 104) = 32; *(u32 *)(dm + 108) = s.scr_w; *(u32 *)(dm + 112) = s.scr_h; *(u32 *)(dm + 120) = 60; return 1; }
static BOOL WINAPI u_EnumDisplaySettingsW(const WCHAR *d, u32 m, u8 *dm) { zsys s; z_sysinfo(&s); if (m != 0xFFFFFFFF && m != 0xFFFFFFFE && m > 0) return 0; *(u32 *)(dm + 168) = 32; *(u32 *)(dm + 172) = s.scr_w; *(u32 *)(dm + 176) = s.scr_h; *(u32 *)(dm + 184) = 60; return 1; }
static i32 WINAPI u_ChangeDisplaySettingsA(void *dm, u32 f) { return 0; }
static u32 char_case(u32 c, int up) { return up ? nx_wupper(c) : nx_wlower(c); }
static u64 cu_a(char *s, int up) { if ((u64)s < 0x10000) return uni_to_cp(nx_acp, char_case(cp_to_uni(nx_acp, (u8)(u64)s), up)); for (char *p = s; *p; p++) *p = uni_to_cp(nx_acp, char_case(cp_to_uni(nx_acp, *p), up)); return (u64)s; }
static u64 cu_w(WCHAR *s, int up) { if ((u64)s < 0x10000) return char_case((u32)(u64)s, up); for (WCHAR *p = s; *p; p++) *p = char_case(*p, up); return (u64)s; }
static u64 WINAPI u_CharUpperA(char *s) { return cu_a(s, 1); }
static u64 WINAPI u_CharLowerA(char *s) { return cu_a(s, 0); }
static u64 WINAPI u_CharUpperW(WCHAR *s) { return cu_w(s, 1); }
static u64 WINAPI u_CharLowerW(WCHAR *s) { return cu_w(s, 0); }
static u32 WINAPI u_CharUpperBuffA(char *s, u32 n) { for (u32 i = 0; i < n; i++) s[i] = uni_to_cp(nx_acp, nx_wupper(cp_to_uni(nx_acp, s[i]))); return n; }
static u32 WINAPI u_CharLowerBuffA(char *s, u32 n) { for (u32 i = 0; i < n; i++) s[i] = uni_to_cp(nx_acp, nx_wlower(cp_to_uni(nx_acp, s[i]))); return n; }
static u32 WINAPI u_CharUpperBuffW(WCHAR *s, u32 n) { for (u32 i = 0; i < n; i++) s[i] = nx_wupper(s[i]); return n; }
static u32 WINAPI u_CharLowerBuffW(WCHAR *s, u32 n) { for (u32 i = 0; i < n; i++) s[i] = nx_wlower(s[i]); return n; }
static u64 WINAPI u_CharNextA(const char *s) { return (u64)(*s ? s + 1 : s); }
static u64 WINAPI u_CharNextW(const WCHAR *s) { return (u64)(*s ? s + 1 : s); }
static u64 WINAPI u_CharPrevA(const char *a, const char *s) { return (u64)(s > a ? s - 1 : a); }
static u64 WINAPI u_CharPrevW(const WCHAR *a, const WCHAR *s) { return (u64)(s > a ? s - 1 : a); }
static BOOL WINAPI u_IsCharAlphaA(char c) { return (ctype1(cp_to_uni(nx_acp, c)) & 0x100) != 0; }
static BOOL WINAPI u_IsCharAlphaW(WCHAR c) { return (ctype1(c) & 0x100) != 0; }
static BOOL WINAPI u_IsCharAlphaNumericA(char c) { return (ctype1(cp_to_uni(nx_acp, c)) & 0x104) != 0; }
static BOOL WINAPI u_IsCharAlphaNumericW(WCHAR c) { return (ctype1(c) & 0x104) != 0; }
static BOOL WINAPI u_IsCharUpperA(char c) { return (ctype1(cp_to_uni(nx_acp, c)) & 1) != 0; }
static BOOL WINAPI u_IsCharLowerA(char c) { return (ctype1(cp_to_uni(nx_acp, c)) & 2) != 0; }
static BOOL WINAPI u_IsCharUpperW(WCHAR c) { return (ctype1(c) & 1) != 0; }
static BOOL WINAPI u_IsCharLowerW(WCHAR c) { return (ctype1(c) & 2) != 0; }
static BOOL WINAPI u_CharToOemBuffA(const char *s, char *d, u32 n) { for (u32 i = 0; i < n; i++) d[i] = uni_to_cp(850, cp_to_uni(nx_acp, s[i])); return 1; }
static BOOL WINAPI u_OemToCharBuffA(const char *s, char *d, u32 n) { for (u32 i = 0; i < n; i++) d[i] = uni_to_cp(nx_acp, cp_to_uni(850, s[i])); return 1; }
static BOOL WINAPI u_CharToOemA(const char *s, char *d) { return u_CharToOemBuffA(s, d, strlen(s) + 1); }
static BOOL WINAPI u_OemToCharA(const char *s, char *d) { return u_OemToCharBuffA(s, d, strlen(s) + 1); }
static int WINAPI u_wsprintfA(char *b, const char *f, ...) { VA64(f); long r = to_buf(b, 1025, 1, f, 0, &A_, 1); VAEND; if (r < 0) { b[1024] = 0; r = 1024; } return r; }
static int WINAPI u_wsprintfW(WCHAR *b, const WCHAR *f, ...) { VA64(f); long r = to_buf(b, 1025, 1, f, 1, &A_, 1); VAEND; if (r < 0) { b[1024] = 0; r = 1024; } return r; }
static int WINAPI u_wvsprintfA(char *b, const char *f, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return to_buf(b, 0, 0, f, 0, &a, 1); }
static int WINAPI u_wvsprintfW(WCHAR *b, const WCHAR *f, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return to_buf(b, 0, 0, f, 1, &a, 1); }
static u64 w_wsprintfA(u32 *a) { nx_va x; va_from32(&x, a + 2); return to_buf(P(0), 0, 0, P(1), 0, &x, 1); }
static u64 w_wsprintfW(u32 *a) { nx_va x; va_from32(&x, a + 2); return to_buf(P(0), 0, 0, P(1), 1, &x, 1); }
static u64 w_wvsprintfA(u32 *a) { nx_va x; va_from32(&x, P(2)); return to_buf(P(0), 0, 0, P(1), 0, &x, 1); }
static u64 w_wvsprintfW(u32 *a) { nx_va x; va_from32(&x, P(2)); return to_buf(P(0), 0, 0, P(1), 1, &x, 1); }
/* barras de desplazamiento (guardan sus valores; todavia no se dibujan) */
static int *sbar(u64 h, int bar) { nx_w *w = wnd(h); if (!w) return 0; if (bar == 2) return w->sb[1]; return w->sb[bar & 1]; }
static int WINAPI u_SetScrollInfo(u64 h, int bar, const u32 *si, BOOL rd) { int *s = sbar(h, bar); if (!s) return 0; u32 m = si[1]; if (m & 1) { s[0] = si[2]; s[1] = si[3]; } if (m & 2) s[3] = si[4]; if (m & 4) s[2] = si[5]; return s[2]; }
static BOOL WINAPI u_GetScrollInfo(u64 h, int bar, u32 *si) { int *s = sbar(h, bar); if (!s) return 0; u32 m = si[1]; if (m & 1) { si[2] = s[0]; si[3] = s[1]; } if (m & 2) si[4] = s[3]; if (m & 4) si[5] = s[2]; if (m & 0x10) si[6] = s[2]; return 1; }
static int WINAPI u_SetScrollPos(u64 h, int bar, int p, BOOL rd) { int *s = sbar(h, bar); if (!s) return 0; int o = s[2]; s[2] = p; return o; }
static int WINAPI u_GetScrollPos(u64 h, int bar) { int *s = sbar(h, bar); return s ? s[2] : 0; }
static BOOL WINAPI u_SetScrollRange(u64 h, int bar, int a, int b, BOOL rd) { int *s = sbar(h, bar); if (!s) return 0; s[0] = a; s[1] = b; return 1; }
static BOOL WINAPI u_GetScrollRange(u64 h, int bar, int *a, int *b) { int *s = sbar(h, bar); if (!s) return 0; *a = s[0]; *b = s[1]; return 1; }
static BOOL WINAPI u_ScrollWindow(u64 h, int dx, int dy, const i32 *r, const i32 *c) { return u_InvalidateRect(h, 0, 1); }
static int WINAPI u_ScrollWindowEx(u64 h, int dx, int dy, const i32 *r, const i32 *c, u64 rg, i32 *u, u32 f) { u_InvalidateRect(h, 0, 1); return 2; }
static BOOL WINAPI u_GetWindowPlacement(u64 h, u32 *wp) { nx_w *w = wnd(h); if (!w) return 0; wp[1] = 0; wp[2] = w->visible ? 1 : 0; wp[3] = wp[4] = (u32)-1; wp[5] = wp[6] = (u32)-1; i32 r[4]; u_GetWindowRect(h, r); memcpy(wp + 7, r, 16); return 1; }
static BOOL WINAPI u_SetWindowPlacement(u64 h, const u32 *wp) { const i32 *r = (const i32 *)(wp + 7); nx_w *w = wnd(h); if (!w) return 0; move_win(w, r[0], r[1], r[2] - r[0], r[3] - r[1], 1, 1, 1); if (wp[2]) u_ShowWindow(h, wp[2]); return 1; }
static BOOL WINAPI u_IsWindowUnicode(u64 h) { nx_w *w = wnd(h); return w && w->wide; }
static BOOL WINAPI u_FlashWindow(u64 h, BOOL i) { return 1; }

/* ---------- comdlg32: abrir y guardar con el selector de ZunzunOS ---------- */
static BOOL file_dialog(u8 *of, int wide, int save) {
    int ps = PSZ; u64 file = nx_getp(of + (nx_is32 ? 28 : 48)); u32 max = *(u32 *)(of + (nx_is32 ? 32 : 56)); u64 title = nx_getp(of + (nx_is32 ? 48 : 88)); u64 filter = nx_getp(of + (nx_is32 ? 12 : 24)); (void)ps;
    char t[200] = ""; if (title) { if (wide) nx_w2u((WCHAR *)title, -1, t, 200); else nx_a2u((char *)title, -1, t, 200); } if (!t[0]) strcpy(t, save ? tr("Guardar como") : tr("Abrir"));
    char ext[120] = ""; if (filter) { char a[400]; int k = 0; if (wide) { const WCHAR *p = (const WCHAR *)filter; p += wlen(p) + 1; nx_w2u(p, -1, a, 400); } else { const char *p = (const char *)filter; p += strlen(p) + 1; nx_a2u(p, -1, a, 400); }
        for (char *p = a; *p && k < 110; p++) { if (*p == '*' || *p == '.') continue; if (*p == ';') { if (k && ext[k - 1] != ',') ext[k++] = ','; continue; } ext[k++] = tolower(*p); } ext[k] = 0; if (!strcmp(ext, "") || strchr(ext, '?')) ext[0] = 0; }
    char z[400] = "";
    if (save) { char name[200] = ""; char cur[400]; if (file) { if (wide) nx_w2u((WCHAR *)file, -1, cur, 400); else nx_a2u((char *)file, -1, cur, 400); const char *b = strrchr(cur, '\\'); strncpy0(name, b ? b + 1 : cur, 200); }
        char dir[400]; if (!z_pick_dir(t, dir, 400)) return 0; if (!ui_prompt(t, tr("Nombre del archivo:"), name, 200) || !name[0]) return 0; snprintf(z, 400, "%s/%s", dir, name); }
    else if (!z_pick_file(t, ext[0] ? ext : 0, z, 400)) return 0;
    char w[400]; nx_winpath(z, w, 400); nx_log("dialogo de archivo: %s", w);
    if (file && max) { if (wide) nx_u2w(w, (WCHAR *)file, max); else nx_u2a(w, (char *)file, max); }
    const char *b = strrchr(w, '\\'), *d = strrchr(w, '.'); *(u16 *)(of + (nx_is32 ? 56 : 100)) = b ? b - w + 1 : 0; *(u16 *)(of + (nx_is32 ? 58 : 102)) = d ? d - w + 1 : 0;
    u64 ft = nx_getp(of + (nx_is32 ? 36 : 64)); u32 fmax = *(u32 *)(of + (nx_is32 ? 40 : 72)); if (ft && fmax) { if (wide) nx_u2w(b ? b + 1 : w, (WCHAR *)ft, fmax); else nx_u2a(b ? b + 1 : w, (char *)ft, fmax); }
    return 1;
}
static BOOL WINAPI m_GetOpenFileNameA(u8 *o) { return file_dialog(o, 0, 0); }
static BOOL WINAPI m_GetOpenFileNameW(u8 *o) { return file_dialog(o, 1, 0); }
static BOOL WINAPI m_GetSaveFileNameA(u8 *o) { return file_dialog(o, 0, 1); }
static BOOL WINAPI m_GetSaveFileNameW(u8 *o) { return file_dialog(o, 1, 1); }
static u32 WINAPI m_CommDlgExtendedError(void) { return 0; }

/* ---------- clases propias e inicio ---------- */
static const nx_fn F_BTN = {"ButtonProc", (void *)ctl_button, 0, 4, 0, 0}, F_STC = {"StaticProc", (void *)ctl_static, 0, 4, 0, 0}, F_EDT = {"EditProc", (void *)ctl_edit, 0, 4, 0, 0},
    F_LST = {"ListProc", (void *)ctl_list, 0, 4, 0, 0}, F_CMB = {"ComboProc", (void *)ctl_combo, 0, 4, 0, 0}, F_PRG = {"ProgressProc", (void *)ctl_progress, 0, 4, 0, 0},
    F_STA = {"StatusProc", (void *)ctl_status, 0, 4, 0, 0}, F_GEN = {"GenericProc", (void *)ctl_generic, 0, 4, 0, 0}, F_DLG = {"DefDlgProc", (void *)dlg_defproc, 0, 4, 0, 0};
static nx_cls *CBTN, *CSTC, *CEDT, *CLST, *CCMB, *CPRG, *CSTA, *CDLG;
static void ctl_init(nx_w *w) {
    nx_cls *c = w->cls;
    w->kind = c == CBTN ? K_BUTTON : c == CSTC ? K_STATIC : c == CEDT ? K_EDIT : c == CLST ? K_LIST : c == CCMB ? K_COMBO : c == CPRG ? K_PROGRESS : c == CSTA ? K_STATUS : c->proc == nx_fnaddr(&F_GEN) ? K_GENERIC : 0;
    if (c == CDLG) w->dlg = 1;
    w->sel = -1; w->pmax = 100; w->pstep = 10;
    if (w->kind == K_EDIT) { w->ecap = 256; w->et = nx_alloc(w->ecap * 4); e_set(w, w->text); }
    if (w->kind == K_COMBO && w->ht > 24) w->ht = 24;
    layout(w);
}
void u32_init(void) {
    gdi_init();
    CBTN = add_cls("BUTTON", 0, 8, nx_fnaddr(&F_BTN), 0, 0, 0); CSTC = add_cls("STATIC", 0, 0, nx_fnaddr(&F_STC), 0, 0, 0); CEDT = add_cls("EDIT", 0, 8, nx_fnaddr(&F_EDT), 0, 0, 0);
    CLST = add_cls("LISTBOX", 0, 8, nx_fnaddr(&F_LST), 0, 0, 0); CCMB = add_cls("COMBOBOX", 0, 8, nx_fnaddr(&F_CMB), 0, 0, 0); CPRG = add_cls("msctls_progress32", 0, 0, nx_fnaddr(&F_PRG), 0, 0, 0);
    CSTA = add_cls("msctls_statusbar32", 0, 0, nx_fnaddr(&F_STA), 0, 0, 0); CDLG = add_cls("#32770", 0, 8, nx_fnaddr(&F_DLG), 30, 0, 16);
    add_cls("RichEdit20A", 0, 8, nx_fnaddr(&F_EDT), 0, 0, 0)->proc = nx_fnaddr(&F_EDT); add_cls("RichEdit20W", 0, 8, nx_fnaddr(&F_EDT), 0, 0, 0); add_cls("RICHEDIT50W", 0, 8, nx_fnaddr(&F_EDT), 0, 0, 0); add_cls("RichEdit", 0, 8, nx_fnaddr(&F_EDT), 0, 0, 0);
    static const char *G[] = {"SCROLLBAR", "ToolbarWindow32", "SysListView32", "SysTreeView32", "msctls_trackbar32", "msctls_updown32", "SysTabControl32", "tooltips_class32", "SysLink", "SysDateTimePick32", "ComboBoxEx32", "MDICLIENT", "SysHeader32", "ReBarWindow32", "SysAnimate32", "SysMonthCal32", "SysIPAddress32", "msctls_hotkey32", "NativeFontCtrl"};
    for (unsigned i = 0; i < sizeof G / sizeof *G; i++) add_cls(G[i], 0, 0, nx_fnaddr(&F_GEN), 0, 0, 0);
    /* las ventanas se dibujan sobre fondo gris claro (COLOR_BTNFACE + 1) si su clase no da pincel */
    CEDT->brush = 0; CDLG->brush = 16;
    CEDT->cbw = 0;
}
