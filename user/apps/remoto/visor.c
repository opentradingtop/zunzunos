/* Escritorio remoto: el visor ("remoto --ver NUMERO o DIRECCION"), la ventana con la pantalla del otro equipo.
   Un hilo conecta y luego recibe (cuadros, puntero, sonido, portapapeles y archivos); otro manda lo que cambie en el
   portapapeles local y los archivos que pida el otro; el hilo principal pinta y pasa el teclado y el raton. */
#define TBH 30
static zwin *VW; static conn_t VC; static volatile int v_phase;   /* 0 conectando, 1 contrasena, 2 esperando permiso, 3 sesion, 4 acabado */
static char v_dest[120], v_msg[1200], v_pass[40], v_title[120]; static int v_pcur, v_remember = 1, v_close_y = 140; static u32 v_id; static int v_byid;
static volatile int v_auth_req; static u8 v_auth_key[32];        /* 1 contrasena (clave en v_auth_key), 2 pedir permiso */
static u32 *rfb; static int rw, rh; static volatile int fblk, v_resize; static int dx0 = 1 << 30, dy0 = 1 << 30, dx1, dy1;
static int ox, oy, dw, dh, full, fit = 1, tb_show; static int *xmap, *ymap;
static u32 cur_px[64 * 64]; static int cur_w, cur_h, cur_hx, cur_hy; static volatile int cur_dirty; static int lmx = -1, lmy = -1, cdx = -1, cdy = -1, cdw, cdh;
static i32 rcx, rcy; static volatile int rc_moved;
static int quality = 1, audio_on = 1, v_btn; static u8 v_keys[256]; static volatile long v_rtt = -1; static u64 v_stat_t; static long v_stat_b, v_rate; static volatile int v_frames; static int v_fps; static long v_frames_all;
static volatile int v_bigclip; static volatile u64 v_bigtotal; static zb_t v_bigkeep; static volatile int v_bigcopy; static u64 v_bigcopy_total;
static zmp3d *v_mp3; static u8 *v_ab; static long v_abn;
static const char *QN[] = {"Calidad: máxima", "Calidad: equilibrada", "Calidad: rápida"};

static void v_fail_s(const char *m) { strncpy0(v_msg, m, sizeof v_msg); v_phase = 4; char lg[300]; snprintf(lg, 300, "[prueba] remoto visor: %.200s", m); z_log(lg); }
static void v_fail(const char *m) { v_fail_s(tr(m)); }
/* anade una frase traducida (con un %s opcional) al mensaje */
static void msg_add(char *m, int cap, const char *fmt, const char *arg) { int l = strlen(m); if (l && l < cap - 2) { m[l++] = ' '; m[l] = 0; } snprintf(m + l, cap - l, tr(fmt), arg ? arg : ""); }
static void v_title_set(void) { if (VW) zw_title(VW->id, v_title); }
/* ---------- hilo de conexion y recepcion ---------- */
static void v_audio(const u8 *d, long n) {
    if (!audio_on) return; if (!v_mp3) { v_mp3 = mp3d_new(); v_ab = malloc(65536); v_abn = 0; } if (!v_ab) return;
    if (v_abn + n > 65536) v_abn = 0; memcpy(v_ab + v_abn, d, n); v_abn += n; long i = 0;
    for (;;) { static short pcm[1152 * 2]; int used = 0, hz = 0, ch = 0; int k = mp3d_frame(v_mp3, v_ab + i, v_abn - i, pcm, &used, &hz, &ch); if (!used) break; i += used;
        if (k > 0 && ch == 2 && hz == 48000) { int space = z_audio_space(); if (space > (1 << 19) - 48000 * 4 * 2 / 5) z_audio(pcm, k * 4); } }   /* mas de 0,4 s en cola: se salta (menos retraso) */
    memmove(v_ab, v_ab + i, v_abn - i); v_abn -= i; }
static void v_pump_thread(void *a) {
    conn_t *c = &VC; u64 lp = 0, lc = 0; clip_init();
    while (!c->dead && v_phase == 3) { u64 now = z_ms(); int busy = 0;
        if (now - lc > 300) { lc = now; int big = 0; u64 tot = 0; clip_poll(c, &big, &tot); if (big) { v_bigcopy_total = tot; v_bigcopy = 1; } }
        if (c_flush(c)) busy = 1;
        for (int k = 0; k < 4 && file_pump(c); k++) busy = 1;
        if (now - lp > 2000) { lp = now; u8 m[8]; zp64(m, now); c_send(c, M_PING, m, 8); }
        if ((long)(z_ms() - c->last_rx) > 30000) { c->why = "sin noticias en 30 s"; c->dead = 1; break; }
        if (!busy) z_sleep(3); }
    th_end(); }
static void v_conn_thread(void *a) {
    conn_t *c = &VC; memset(c, 0, sizeof *c); c->s = -1; known_t kn[64]; int nk = known_load(kn, 64), ki = -1; char lg[300];
    /* 1) donde esta */
    snprintf(lg, 300, "[prueba] remoto visor: conectar con %s", v_dest); z_log(lg);
    if (v_byid) {
        if (v_id == my_id) { v_fail_s(tr("Ese número es el de este mismo equipo. Escribe el del equipo que quieres controlar (sale en su ventana, en «Su número»).")); th_end(); }
        found_t f; int lan = 0, rr = -5; char ips[24] = "", r[120]; rele_cfg(r, 120);
        strcpy(v_msg, tr("Buscando el equipo en la red local...")); if (!lan_find(v_id, &f, 1500)) { lan = 1; char a2[40]; z_fmt_ip(f.ip, ips); snprintf(a2, 40, "%s:%d", ips, f.port); c->s = dial(a2, ZZR_PORT, 5000, &c->ip); if (c->s >= 0) { snprintf(lg, 300, "[prueba] remoto visor: %u en la red local (%s)", v_id, a2); z_log(lg); } else c->s = -1; }
        if (c->s < 0 && (ki = known_find(kn, nk, v_id)) >= 0 && kn[ki].addr[0]) { strcpy(v_msg, tr("Probando la última dirección conocida...")); c->s = dial(kn[ki].addr, ZZR_PORT, 4000, &c->ip); if (c->s < 0) c->s = -1; }
        if (c->s < 0 && r[0]) { strcpy(v_msg, tr("Llamando a través del relé...")); rr = rele_call(v_id); if (rr >= 0) { c->s = rr; c->relay = 1; z_log("[prueba] remoto visor: por el rele"); } else { c->s = -1; snprintf(lg, 300, "[prueba] remoto visor: rele %s: %d", r, rr); z_log(lg); } }
        if (c->s < 0) { char m[1200] = "", idt[16]; zzr_fmt_id(v_id, idt);
            if (lan) msg_add(m, sizeof m, "El equipo %s contestó en la red local, pero no deja conectar (su puerto TCP 7143 está cerrado: un cortafuegos o el servicio se acaba de parar).", ips);
            else { msg_add(m, sizeof m, "Ningún equipo de la red local contesta con el número %s.", idt);
                msg_add(m, sizeof m, "En ese equipo tiene que estar marcado «Dejar que otros controlen este equipo» y el número tiene que ser el que sale en su ventana. Si tiene cortafuegos, debe dejar pasar el puerto 7143 (en Debian: sudo ufw allow 7143).", 0);
                msg_add(m, sizeof m, "También puedes escribir su dirección local, que sale en su ventana debajo del número.", 0); }
            if (rr == -5) msg_add(m, sizeof m, "Si está en otra red (por Internet), pon un relé en los dos equipos (botón «Relé...») o escribe su dirección.", 0);
            else if (rr == -1) msg_add(m, sizeof m, "El relé (%s) no contesta: tiene que estar en marcha zzremoto-rele en esa máquina, con su puerto (7142) abierto.", r);
            else if (rr == -2) msg_add(m, sizeof m, "No se encuentra el relé «%s»: revisa la dirección.", r);
            else if (rr == -3) msg_add(m, sizeof m, "El relé (%s) funciona, pero ese equipo no está esperando en él: pon el mismo relé en ese equipo y deja marcado «Dejar que otros controlen este equipo».", r);
            else if (rr == -4) msg_add(m, sizeof m, "El relé (%s) no acepta la clave (lo que va tras la barra /).", r);
            v_fail_s(m); th_end(); } }
    else { strcpy(v_msg, tr("Conectando...")); c->s = dial(v_dest, ZZR_PORT, 8000, &c->ip);
        if (c->s < 0) { char m[1200] = ""; if (c->s == -2) msg_add(m, sizeof m, "No se encuentra el nombre «%s».", v_dest);
            else { msg_add(m, sizeof m, "No contesta %s (puerto TCP 7143).", v_dest);
                msg_add(m, sizeof m, "En ese equipo tiene que estar marcado «Dejar que otros controlen este equipo»; si tiene cortafuegos, debe dejar pasar el puerto 7143.", 0);
                msg_add(m, sizeof m, "Si es una dirección pública de Internet, el router de esa casa tiene que reenviar el puerto TCP 7143 a ese equipo; y desde dentro de la misma casa no sirve: usa su dirección local (empieza casi siempre por 192.168.).", 0); }
            v_fail_s(m); th_end(); } }
    /* 2) saludo cifrado y quien es */
    strcpy(v_msg, tr("Saludo cifrado...")); char info[300]; snprintf(info, 300, "nombre=%s\nsistema=%s\nversion=1\n", my_name, my_os);
    if (hs_client(c, info)) { v_fail("El otro equipo no contesta como un escritorio remoto de ZunzunOS."); c_close(c); th_end(); }
    u32 pid = zzr_id_of(c->peer); if (v_byid && pid != v_id) { v_fail("El equipo que ha contestado no es el que buscas (su clave no corresponde al número)."); c_close(c); th_end(); }
    v_id = pid; ki = known_find(kn, nk, pid);
    if (ki >= 0 && memcmp(kn[ki].pub, c->peer, 32)) { v_fail("¡Atención! La clave de ese equipo ha cambiado desde la última vez: podría ser un impostor. No se conecta."); c_close(c); th_end(); }
    char pn[64], ps[80]; kv(c->pinfo, "nombre", pn, 64); kv(c->pinfo, "sistema", ps, 80); char idt[16]; zzr_fmt_id(pid, idt); snprintf(v_title, sizeof v_title, "%s (%s) - %s", pn, idt, ps);
    snprintf(lg, 300, "[prueba] remoto visor: saludo con %s %s", idt, pn); z_log(lg);
    /* 3) contrasena (la guardada, o la que escriba el usuario) o permiso */
    int saved = ki >= 0 && kn[ki].has_key; if (saved) { memcpy(v_auth_key, kn[ki].key, 32); v_auth_req = 1; } else { v_msg[0] = 0; v_phase = 1; }
    for (;;) {
        while (!v_auth_req && !c->dead && v_phase != 4) z_sleep(30); if (c->dead || v_phase == 4) { c_close(c); th_end(); }
        u8 m[34]; int mode = v_auth_req == 2; m[0] = mode; if (!mode) zzr_proof(v_auth_key, c->hash, m + 1); v_auth_req = 0; c_send(c, M_AUTH, m, mode ? 1 : 33);
        if (mode) { v_phase = 2; strcpy(v_msg, tr("Esperando a que acepten en el otro equipo...")); }
        int r; for (;;) { r = c_recv(c, 1000); if (r < 0 || (r && c->in.p[0] == M_AUTHOK)) break; }
        if (r < 0) { v_fail("Se cortó la conexión."); th_end(); }
        int res = c->in.n > 1 ? c->in.p[1] : -1;
        if (res == A_WAIT) { for (;;) { r = c_recv(c, 1000); if (r < 0 || (r && c->in.p[0] == M_AUTHOK)) break; } if (r < 0) { v_fail("Se cortó la conexión."); th_end(); } res = c->in.p[1]; }
        if (res == A_OK) break;
        if (res == A_BADPASS) { saved = 0; strcpy(v_msg, tr("Contraseña incorrecta.")); v_pass[0] = 0; v_pcur = 0; v_phase = 1; z_log("[prueba] remoto visor: contrasena incorrecta"); continue; }
        v_fail(res == A_REJECTED ? "En el otro equipo han rechazado la conexión." : res == A_BUSY ? "El otro equipo ya está controlado por alguien." : res == A_BLOCKED ? "Demasiados intentos fallidos: el otro equipo no acepta más durante 10 minutos." : res == A_DISABLED ? "El otro equipo no admite pedir permiso: hace falta su contraseña." : "El otro equipo ha cortado la conexión.");
        c_close(c); th_end(); }
    /* recordar el equipo (y la contrasena si se pidio) */
    { known_t *k; if (ki < 0 && nk < 64) { ki = nk++; memset(&kn[ki], 0, sizeof kn[ki]); } if (ki >= 0) { k = &kn[ki]; k->id = pid; memcpy(k->pub, c->peer, 32); strncpy0(k->name, pn, 64);
        if (!c->relay && c->ip) { z_fmt_ip(c->ip, k->addr); } if (v_remember && !saved) { memcpy(k->key, v_auth_key, 32); k->has_key = 1; } known_save(kn, nk); } }
    snprintf(lg, 300, "[prueba] remoto visor: sesion con %s", pn); z_log(lg);
    v_phase = 3; v_title_set(); z_thread(v_pump_thread, 0, 131072);
    { u8 m[5]; m[0] = C_QUALITY; zp32(m + 1, quality); c_post(c, M_CONTROL, m, 5); m[0] = C_AUDIO; zp32(m + 1, audio_on); c_post(c, M_CONTROL, m, 5); }
    char cdir[300], rdir[300]; clip_files_dir(cdir); recv_dir(rdir);
    while (!c->dead) {
        int r = c_recv(c, 1000); if (r < 0) break; if (!r) continue; u8 *p = c->in.p; long n = c->in.n - 1; int t = p[0]; p++;
        if (t == M_SCREEN && n >= 4) { int w = zg16(p), h = zg16(p + 2); if (w > 0 && h > 0 && w <= 8192 && h <= 8192) { lk(&fblk); free(rfb); rfb = calloc((long)w * h, 4); rw = rfb ? w : 0; rh = rfb ? h : 0; dx0 = dy0 = 0; dx1 = rw; dy1 = rh; ulk(&fblk); v_resize = 1; } }
        else if (t == M_FRAME) { lk(&fblk); int d[4]; long fr = rfb ? zdec_frame(p, n, rfb, rw, rh, d) : -1; if (fr >= 0) { dx0 = MIN(dx0, d[0]); dy0 = MIN(dy0, d[1]); dx1 = MAX(dx1, d[2]); dy1 = MAX(dy1, d[3]); } ulk(&fblk);
            if (fr >= 0) { u8 m[4]; zp32(m, (u32)fr); c_post(c, M_ACK, m, 4); if (!v_frames_all++) { snprintf(lg, 300, "[prueba] remoto visor: primer cuadro %dx%d, %ld bytes", rw, rh, n); z_log(lg); } v_frames++; } else z_log("[prueba] remoto visor: cuadro roto"); }
        else if (t == M_CURSOR && n >= 12) { int w = zg16(p + 4), h = zg16(p + 6); if (w > 0 && h > 0 && w <= 64 && h <= 64 && n >= 12 + w * h * 4) { lk(&fblk); cur_w = w; cur_h = h; cur_hx = zg16(p + 8); cur_hy = zg16(p + 10); for (int i = 0; i < w * h; i++) cur_px[i] = zg32(p + 12 + i * 4); ulk(&fblk); cur_dirty = 1; } }
        else if (t == M_CURPOS && n >= 8) { rcx = (i32)zg32(p); rcy = (i32)zg32(p + 4); rc_moved = 1; }
        else if (t == M_AUDIO) v_audio(p, n);
        else if (t == M_PING && n >= 8) c_post(c, M_PONG, p, 8);
        else if (t == M_PONG && n >= 8) v_rtt = (long)(z_ms() - zg64(p));
        else if (t == M_CLIPTXT) clip_set_text(p, n);
        else if (t == M_CLIPIMG) clip_set_img(p, n);
        else if (t == M_CLIPFILES) { u64 tot = n >= 16 ? zg64(p + 8) : 0;
            if (tot > CLIP_AUTO) { if (!v_bigclip) { v_bigtotal = tot; zb_free(&v_bigkeep); zb_put(&v_bigkeep, p, n); v_bigclip = 1; } }   /* lo pregunta el hilo de la ventana */
            else { lot_t *l = files_incoming(p, n, 0, cdir, 0); if (l) { lk(&lotlk); int fin = lot_next(c, l); ulk(&lotlk); if (fin) clip_set_files(l); } } }
        else if (t == M_FILEREQ) file_req(c, p, n);
        else if (t == M_FILEDATA) { lot_t *l = file_data(c, p, n); if (l) { if (!l->kind) clip_set_files(l); snprintf(lg, 300, "[prueba] remoto visor: recibidos %d archivos (%lu bytes)", l->n, (unsigned long)l->got); z_log(lg); } }
        else if (t == M_NOTE) { char m[200]; int k = MIN(n, 199); memcpy(m, p, k); m[k] = 0; strncpy0(v_msg, m, sizeof v_msg); }
        else if (t == M_BYE) { c->why = "el otro se despidio"; break; }
    }
    { char lg2[120]; snprintf(lg2, 120, "[prueba] remoto visor: fin (%s)", c->why ? c->why : "?"); z_log(lg2); } v_fail("Conexión terminada."); c->dead = 1; th_end(); }

/* ---------- pintar ---------- */
static int v_top(void) { return full ? 0 : TBH; }
static void v_layout(void) {
    int aw = VW->w, ah = VW->h - v_top(); if (aw < 1 || ah < 1 || !rw || !rh) { dw = dh = 0; return; }
    if (fit) { dw = aw; dh = (int)((long)rh * aw / rw); if (dh > ah) { dh = ah; dw = (int)((long)rw * ah / rh); } if (dw > rw && dh > rh) { dw = rw; dh = rh; } } else { dw = rw; dh = rh; }
    ox = (aw - dw) / 2; oy = v_top() + (ah - dh) / 2; if (!fit) { if (ox < 0) ox = 0; if (oy < v_top()) oy = v_top(); }
    free(xmap); free(ymap); xmap = malloc(dw * sizeof *xmap); ymap = malloc(dh * sizeof *ymap); for (int i = 0; i < dw; i++) xmap[i] = (int)((long)i * rw / dw); for (int j = 0; j < dh; j++) ymap[j] = (int)((long)j * rh / dh); }
/* copia a la ventana la zona de destino (x0..x1, y0..y1 en la ventana) desde rfb */
static void v_blit(int x0, int y0, int x1, int y1) {
    x0 = MAX(x0, MAX(ox, 0)); y0 = MAX(y0, MAX(oy, v_top())); x1 = MIN(x1, MIN(ox + dw, VW->w)); y1 = MIN(y1, MIN(oy + dh, VW->h)); if (x0 >= x1 || y0 >= y1 || !rfb) return;
    for (int y = y0; y < y1; y++) { const u32 *s = rfb + (long)ymap[y - oy] * rw; u32 *d = VW->px + (long)y * VW->w;
        if (dw == rw) memcpy(d + x0, s + (x0 - ox), (x1 - x0) * 4); else for (int x = x0; x < x1; x++) d[x] = s[xmap[x - ox]]; } }
static void v_draw_cursor(int x, int y) {
    cdx = x - cur_hx; cdy = y - cur_hy; cdw = cur_w; cdh = cur_h; if (!cur_w) return;
    for (int j = 0; j < cur_h; j++) { int yy = cdy + j; if (yy < MAX(oy, v_top()) || yy >= MIN(oy + dh, VW->h)) continue; for (int i = 0; i < cur_w; i++) { int xx = cdx + i; if (xx < ox || xx >= ox + dw) continue; u32 c = cur_px[j * cur_w + i], a = c >> 24; if (!a) continue; u32 *d = &VW->px[(long)yy * VW->w + xx];
        if (a == 255) *d = c & 0xFFFFFF; else { u32 b = *d; *d = ((((c & 0xFF00FF) * a + (b & 0xFF00FF) * (255 - a)) >> 8) & 0xFF00FF) | ((((c & 0xFF00) * a + (b & 0xFF00) * (255 - a)) >> 8) & 0xFF00); } } } }
static const char *TB_L[] = {"Ajustar", "Pantalla completa", "", "", "Enviar archivos...", "Actualizar", "Desconectar"};
static int tb_x(int i) { static const int X[] = {6, 84, 230, 400, 520, 670, 0}; return i == 6 ? VW->w - 116 : X[i]; }
static int tb_w(int i) { static const int W[] = {74, 142, 166, 116, 146, 94, 110}; return W[i]; }
static void v_toolbar(void) {
    if (!full || tb_show) { g_rect(VW, 0, 0, VW->w, TBH, UI_PANEL); g_rect(VW, 0, TBH - 1, VW->w, 1, UI_LINE);
        for (int i = 0; i < 7; i++) { const char *l = i == 2 ? QN[quality] : i == 3 ? (audio_on ? "Sonido: sí" : "Sonido: no") : i == 1 && full ? "Ventana" : TB_L[i]; if (tb_x(i) + tb_w(i) > VW->w - 120 && i != 6) continue; ui_button(VW, tb_x(i), 3, tb_w(i), 24, l, i == 0 && fit ? 2 : 0); }
        char s[120]; if (v_rtt >= 0) snprintf(s, 120, "%d c/s  %ld KB/s  %ld ms", v_fps, v_rate / 1024, v_rtt); else snprintf(s, 120, "%d c/s  %ld KB/s", v_fps, v_rate / 1024); int sw = g_textw(s); if (VW->w - 126 - sw > 820) g_text(VW, VW->w - 126 - sw, 7, s, UI_MUTED); } }
static void v_full_redraw(void) {
    if (!VW) return;
    if (v_phase != 3 || !rw) {   /* pantalla de conexion */
        g_clear(VW, UI_BG); g_rect(VW, 0, 0, VW->w, 56, 0x0E7490); g_text2(VW, 20, 14, "Escritorio remoto", 0xFFFFFF, 2);
        char t[200]; snprintf(t, 200, "%s %s", tr("Conectando con"), v_dest); g_textb(VW, 20, 76, v_phase >= 1 && v_title[0] ? v_title : t, UI_TEXT);
        if (v_phase == 1) { g_text(VW, 20, 108, "Contraseña del otro equipo:", UI_TEXT); char mk[40]; int l = strlen(v_pass); for (int i = 0; i < l && i < 39; i++) mk[i] = '*'; mk[MIN(l, 39)] = 0; ui_input(VW, 20, 130, 300, 28, mk, v_pcur, 1);
            g_rect(VW, 20, 172, 16, 16, UI_WHITE); g_frame(VW, 20, 172, 16, 16, UI_LINE); if (v_remember) g_text(VW, 24, 172, "x", UI_TEXT); g_text(VW, 44, 172, "Recordar la contraseña para este equipo", UI_TEXT);
            ui_button(VW, 20, 204, 120, 30, "Conectar", 2); ui_button(VW, 150, 204, 190, 30, "Pedir permiso", 0); ui_button(VW, 350, 204, 110, 30, "Cancelar", 0); }
        int my = g_wrap(VW, 20, v_phase == 1 ? 250 : 108, VW->w - 40, v_msg, v_phase == 4 ? 0xB91C1C : UI_MUTED);
        if (v_phase == 4) { v_close_y = my + 10; ui_button(VW, 20, v_close_y, 110, 30, "Cerrar", 2); }
        zw_present(VW); return; }
    g_rect(VW, 0, 0, VW->w, VW->h, 0x101418); lk(&fblk); v_blit(0, 0, VW->w, VW->h); dx0 = dy0 = 1 << 30; dx1 = dy1 = 0; ulk(&fblk);
    if (lmx >= 0) v_draw_cursor(lmx, lmy); v_toolbar(); zw_present(VW); }
static void v_open_window(void) {
    zsys si; z_sysinfo(&si); if (VW) { zw_close(VW); VW = 0; }
    if (full) VW = zw_new("Escritorio remoto", 0, 0, si.scr_w, si.scr_h, WF_POPUP);
    else { int w = 600, h = 400; if (v_phase == 3 && rw) { w = MIN(rw, (int)si.scr_w - 40); h = MIN(rh + TBH, (int)si.scr_h - 80); } VW = zw_new("Escritorio remoto", -1, 30, w, h, WF_DECOR | WF_RESIZE); }
    if (v_phase == 3) { zw_op(VW->id, 6, 1, 0); zw_op(VW->id, 7, 1, 0); zw_op(VW->id, 1, 0, 0); v_title_set(); }
    v_layout(); v_full_redraw();
    if (v_phase == 3) { zwininfo wi; zw_info(VW->id, &wi); char lg[200]; snprintf(lg, 200, "[prueba] remoto visor ventana %d,%d %dx%d %s (boton completa en %d,%d) (imagen %d,%d %dx%d de %dx%d)", wi.x, wi.y, VW->w, VW->h, full ? "completa" : "normal", wi.x + tb_x(1) + tb_w(1) / 2, wi.y + 15, wi.x + ox, wi.y + oy, dw, dh, rw, rh); z_log(lg); } }
/* ---------- enviar entrada ---------- */
static u64 v_last_move; static int v_pend_move, v_px, v_py;
static void v_send_mouse(int x, int y, int wheel) { u8 m[16]; zp32(m, x); zp32(m + 4, y); zp32(m + 8, v_btn); zp32(m + 12, wheel); c_send(&VC, M_MOUSE, m, 16); v_last_move = z_ms(); v_pend_move = 0; }
static int v_to_remote(int x, int y, int *rx, int *ry) { if (!dw || !dh) return 0; *rx = MAX(0, MIN(rw - 1, (int)((long)(x - ox) * rw / dw))); *ry = MAX(0, MIN(rh - 1, (int)((long)(y - oy) * rh / dh))); return x >= ox && x < ox + dw && y >= oy && y < oy + dh; }
static void v_release_all(void) { for (int k = 0; k < 256; k++) if (v_keys[k]) { u8 m[8] = {0}; zp16(m, k); m[2] = 0; c_send(&VC, M_KEY, m, 8); v_keys[k] = 0; } }
static void v_set(int o, u32 v) { u8 m[5]; m[0] = o; zp32(m + 1, v); c_send(&VC, M_CONTROL, m, 5); }
static void v_send_files(void) {
    char p[400]; if (!z_pick_file("Enviar al otro equipo", 0, p, 400) || !p[0]) return;   /* 1 si se eligio un archivo */ char l[402]; snprintf(l, 402, "%s\n", p);
    if (!files_announce(&VC, l, M_SENDFILES)) { snprintf(v_msg, sizeof v_msg, "%s", tr("Enviando...")); z_log("[prueba] remoto visor: archivo enviado"); } }
static void v_cursor_move(int x, int y) {   /* borra el puntero de donde estaba y lo pinta en x, y */
    int ox0 = cdx, oy0 = cdy, ow0 = cdw, oh0 = cdh; lk(&fblk); if (ow0) v_blit(ox0, oy0, ox0 + ow0, oy0 + oh0); lmx = x; lmy = y; if (x >= 0) v_draw_cursor(x, y); ulk(&fblk);
    if (full && tb_show) v_toolbar();
    if (ow0) zw_present_rect(VW, ox0, oy0, ow0, oh0); if (x >= 0 && cdw) zw_present_rect(VW, cdx, cdy, cdw, cdh); }
static int remoto_visor(const char *dest) {
    ident_load(); strncpy0(v_dest, dest, sizeof v_dest); v_byid = !parse_id(dest, &v_id); if (v_byid) zzr_fmt_id(v_id, v_dest);
    quality = z_cfg_get("remoto_calidad", 1); audio_on = z_cfg_get("remoto_sonido", 1);
    v_open_window(); z_thread(v_conn_thread, 0, 262144);
    int last_phase = -1; char last_msg[1200] = "";
    for (;;) {
        zevent e; int got = z_event(&e, v_phase == 3 ? 10 : 100); u64 now = z_ms();
        if (v_phase != last_phase) { if (v_phase == 3 || (last_phase == 3)) v_open_window(); else v_full_redraw(); last_phase = v_phase; }
        if (v_phase != 3 && strcmp(last_msg, v_msg)) { strcpy(last_msg, v_msg); v_full_redraw(); }
        if (v_phase == 3) {
            if (v_resize) { v_resize = 0; zsys si; z_sysinfo(&si); if (!full && VW) { v_open_window(); } else { v_layout(); v_full_redraw(); } }
            if (now - v_stat_t >= 1000) { v_rate = (VC.brx - v_stat_b) * 1000 / (long)MAX(1, now - v_stat_t); v_stat_b = VC.brx; v_fps = v_frames; v_frames = 0; v_stat_t = now; if (!full || tb_show) { v_toolbar(); zw_present_rect(VW, 0, 0, VW->w, TBH); } }
            lk(&fblk); int a = dx0, b = dy0, c2 = dx1, d = dy1; dx0 = dy0 = 1 << 30; dx1 = dy1 = 0;
            if (a < c2 && b < d && dw) { int X0 = ox + (int)((long)a * dw / rw), Y0 = oy + (int)((long)b * dh / rh), X1 = ox + (int)(((long)c2 * dw + rw - 1) / rw), Y1 = oy + (int)(((long)d * dh + rh - 1) / rh);
                v_blit(X0, Y0, X1, Y1); if (lmx >= 0 && cdx < X1 && cdx + cdw > X0 && cdy < Y1 && cdy + cdh > Y0) v_draw_cursor(lmx, lmy); ulk(&fblk);
                if (full && tb_show && Y0 < TBH) v_toolbar(); zw_present_rect(VW, X0, Y0, X1 - X0, Y1 - Y0); }
            else ulk(&fblk);
            if (cur_dirty) { cur_dirty = 0; if (lmx >= 0) v_cursor_move(lmx, lmy); }
            if (rc_moved) { rc_moved = 0; int x = ox + (int)((long)rcx * dw / MAX(rw, 1)), y = oy + (int)((long)rcy * dh / MAX(rh, 1)); v_cursor_move(x, y); }
            if (v_pend_move && now - v_last_move >= 8) v_send_mouse(v_px, v_py, 0);
            if (v_bigclip == 1) { char q[200]; snprintf(q, 200, tr("En el otro equipo hay %lu MB de archivos copiados. ¿Traerlos a este equipo?"), (unsigned long)(v_bigtotal >> 20));
                if (ui_confirm("Escritorio remoto", q)) { char cdir[300]; clip_files_dir(cdir); lot_t *l = files_incoming(v_bigkeep.p, v_bigkeep.n, 0, cdir, 0); if (l) { lk(&lotlk); int fin = lot_next(&VC, l); ulk(&lotlk); if (fin) clip_set_files(l); } }
                zb_free(&v_bigkeep); v_bigclip = 0; }
            if (v_bigcopy) { v_bigcopy = 0; char q[200]; snprintf(q, 200, tr("Has copiado %lu MB de archivos. ¿Pasarlos al otro equipo?"), (unsigned long)(v_bigcopy_total >> 20)); if (ui_confirm("Escritorio remoto", q)) { long n = z_clip_get(0, 0); char *t = n > 0 ? malloc(n + 1) : 0; if (t) { n = z_clip_get(t, n); t[n] = 0; char *l = strchr(t, '\n'); if (l) files_announce(&VC, l + 1, M_CLIPFILES); free(t); } } }
        }
        if (!got) continue;
        if (VW && e.win != (u32)VW->id) continue;
        if (e.type == EV_CLOSE) break;
        if (e.type == EV_REDRAW || e.type == EV_FOCUS) { v_full_redraw(); if (e.type == EV_REDRAW) continue; }
        if (e.type == EV_RESIZE) { zw_resized(VW, e.x, e.y); v_layout(); v_full_redraw(); continue; }
        if (v_phase == 4) { if ((e.type == EV_DOWN && e.y >= v_close_y && e.y < v_close_y + 30 && e.x >= 20 && e.x < 130) || (e.type == EV_KEY && (e.key == K_ENTER || e.key == K_ESC))) break; continue; }
        if (v_phase == 1) {
            int go = 0, ask = 0;
            if (e.type == EV_KEY) { if (e.key == K_ENTER || e.ch == '\n') go = 1; else if (e.key == K_ESC) break; else ui_input_key(v_pass, sizeof v_pass, &v_pcur, &e); v_full_redraw(); }
            else if (e.type == EV_DOWN) { if (e.y >= 172 && e.y < 190 && e.x >= 20 && e.x < 360) { v_remember = !v_remember; v_full_redraw(); } else if (e.y >= 204 && e.y < 234) { if (e.x >= 20 && e.x < 140) go = 1; else if (e.x >= 150 && e.x < 340) ask = 1; else if (e.x >= 350 && e.x < 460) break; } }
            if (go && v_pass[0]) { strcpy(v_msg, tr("Comprobando la contraseña...")); v_full_redraw(); char up[40]; int k = 0; for (int i = 0; v_pass[i] && k < 39; i++) if (v_pass[i] != ' ') up[k++] = toupper(v_pass[i]); up[k] = 0; zzr_pass_key(up, VC.peer, v_auth_key); v_phase = 0; v_auth_req = 1; }
            if (ask) { v_remember = 0; v_phase = 0; v_auth_req = 2; }
            continue; }
        if (v_phase != 3) { if (e.type == EV_KEY && e.key == K_ESC) break; continue; }
        /* sesion */
        if (e.type == EV_BLUR) { v_release_all(); continue; }
        if (e.type == EV_MOVE || e.type == EV_DOWN || e.type == EV_UP || e.type == EV_WHEEL) {
            int in_tb = (!full && e.y < TBH) || (full && tb_show && e.y < TBH);
            if (full) { if (e.y <= 1 && !tb_show) { tb_show = 1; v_toolbar(); zw_present_rect(VW, 0, 0, VW->w, TBH); } else if (tb_show && e.y > TBH + 20) { tb_show = 0; lk(&fblk); v_blit(0, 0, VW->w, TBH); ulk(&fblk); zw_present_rect(VW, 0, 0, VW->w, TBH); } }
            if (in_tb) { if (lmx >= 0) v_cursor_move(-1, -1);
                if (e.type == EV_DOWN) { int b = -1; for (int i = 0; i < 7; i++) if (ui_in(e.x, e.y, tb_x(i), 3, tb_w(i), 24)) b = i;
                    if (b == 0) { fit = !fit; v_layout(); v_full_redraw(); } else if (b == 1) { full = !full; tb_show = 0; v_open_window(); } else if (b == 2) { quality = (quality + 1) % 3; v_set(C_QUALITY, quality); z_cfg_set("remoto_calidad", quality); v_toolbar(); zw_present_rect(VW, 0, 0, VW->w, TBH); }
                    else if (b == 3) { audio_on = !audio_on; v_set(C_AUDIO, audio_on); z_cfg_set("remoto_sonido", audio_on); v_toolbar(); zw_present_rect(VW, 0, 0, VW->w, TBH); } else if (b == 4) v_send_files(); else if (b == 5) v_set(C_REFRESH, 1); else if (b == 6) break; }
                continue; }
            int rx, ry, in = v_to_remote(e.x, e.y, &rx, &ry); if (!in && e.type == EV_MOVE) { if (lmx >= 0) v_cursor_move(-1, -1); continue; }
            if (e.type == EV_MOVE) { v_cursor_move(e.x, e.y); v_px = rx; v_py = ry; v_pend_move = 1; if (now - v_last_move >= 8) v_send_mouse(rx, ry, 0); }
            else if (e.type == EV_DOWN) { v_btn |= e.btn & 7; v_send_mouse(rx, ry, 0); }
            else if (e.type == EV_UP) { v_btn &= ~(e.btn & 7); v_send_mouse(rx, ry, 0); }
            else if (e.type == EV_WHEEL) v_send_mouse(rx, ry, (int)e.key);
            continue; }
        if (e.type == EV_KEY || e.type == EV_KEYUP) { int k = e.key & 0xFF; if (e.key > 0xE7 || k < 4) continue; v_keys[k] = e.type == EV_KEY; u8 m[8]; zp16(m, k); m[2] = e.type == EV_KEY; m[3] = e.mods; zp32(m + 4, e.ch); c_send(&VC, M_KEY, m, 8); }
    }
    if (v_phase == 3) { v_release_all(); u8 b = 0; c_send(&VC, M_BYE, &b, 1); }
    VC.dead = 1; z_sleep(100); return 0; }
