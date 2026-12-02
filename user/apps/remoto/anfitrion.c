/* Escritorio remoto: el servicio del equipo que se deja controlar ("remoto --servicio"). Lo arranca el escritorio
   al entrar el administrador si esta activado. Atiende el descubrimiento en la red local (UDP 7143), las conexiones
   (TCP 7143) y, si hay rele, espera en su buzon. Una sola sesion a la vez. Mientras dura, una ventanita arriba a la
   derecha dice quien controla el equipo y deja cortar. */
#define ESTADO "/rd/tmp/remoto-estado.txt"
#define ORDEN "/rd/tmp/remoto-orden.txt"
static char srv_pass[12]; static u8 pass_key[32]; static int pass_key_ok; static volatile int srv_busy, srv_quit, srv_relay_on, srv_relay_err;
static char srv_peer[160]; static volatile int ask_state; static char ask_who[160]; static u64 ask_t0;   /* 1 preguntando, 2 si, 3 no */
static conn_t *srv_conn; static volatile int srv_kick, srv_nconn;
static int ts_sock = -1, us_sock = -1;
typedef struct { u32 ip; int n; u64 first, until; } fail_t; static fail_t fails[16]; static volatile int faillk;
static int blocked(u32 ip) { lk(&faillk); int b = 0; for (int i = 0; i < 16; i++) if (fails[i].ip == ip && fails[i].until > z_ms()) b = 1; ulk(&faillk); return b; }
static void fail_add(u32 ip) { lk(&faillk); u64 now = z_ms(); int k = -1; for (int i = 0; i < 16; i++) if (fails[i].ip == ip) k = i; if (k < 0) { k = 0; for (int i = 1; i < 16; i++) if (fails[i].first < fails[k].first) k = i; fails[k] = (fail_t){ip, 0, now, 0}; }
    if (now - fails[k].first > 600000) { fails[k].n = 0; fails[k].first = now; } if (++fails[k].n >= 5) { fails[k].until = now + 600000; fails[k].n = 0; } ulk(&faillk); }
static void srv_state(const char *st) {
    char b[700]; char id[16]; zzr_fmt_id(my_id, id); char rl[120]; rele_cfg(rl, 120);
    char ip[20]; local_ip(ip);
    int n = snprintf(b, 700, "id=%s\nclave=%s\nfija=%d\nestado=%s\npar=%s\nrele=%s\nrele_error=%d\nip=%s\nlatido=%lu\nnombre=%s\n", id, srv_pass, has_fixed, st, srv_busy ? srv_peer : "", rl[0] ? (srv_relay_on ? "1" : "0") : "-", srv_relay_err, ip, (unsigned long)z_ms(), my_name);
    z_mkdir("/rd/tmp"); z_writefile(ESTADO, b, n); }
static void srv_newpass(void) { new_password(srv_pass); pass_key_ok = 0; }

/* ---------- sesion ---------- */
typedef struct { conn_t c; int w, h, quality, audio, clip, alive_tx; volatile int want_reset; volatile u32 sent, acked; i32 inj_x, inj_y; u32 btn; u8 keys[256]; volatile int tx_done; } hsess_t;
static void host_release(hsess_t *s) { for (int k = 0; k < 256; k++) if (s->keys[k]) { z_remote(1, k, 0, 0, 0); s->keys[k] = 0; } if (s->btn) { z_remote(2, s->inj_x, s->inj_y, 0, 0); s->btn = 0; } }
static void host_sender(void *a) {
    hsess_t *s = a; conn_t *c = &s->c; zenc_t enc; zsys si; z_sysinfo(&si); s->w = si.scr_w; s->h = si.scr_h;
    u32 *scr = malloc((long)s->w * s->h * 4); zb_t fr = {0}; int ok = scr && !zenc_init(&enc, s->w, s->h);
    u64 last_cap = 0, last_ping = 0, last_clip = 0, idle_since = z_ms(); i32 cur[8] = {0}; int last_kind = -1; i32 lx = -1, ly = -1; static u32 cpx[64 * 64];
    zmp3 *mp3 = 0; int mon = 0; short pcm[4800 * 2]; u8 *mb = malloc(32768); long fps_ms = 33;
    clip_init();
    while (ok && !c->dead && !srv_kick) {
        u64 now = z_ms(); int busy = 0;
        /* pantalla */
        if (s->want_reset) { s->want_reset = 0; zenc_reset(&enc); s->acked = s->sent; }
        if (s->sent - s->acked < 2 && now - last_cap >= (u64)(now - idle_since > 3000 ? 100 : fps_ms)) {
            last_cap = now; long r = z_capture(scr, (long)s->w * s->h);
            if (r > 0 && ((r >> 16) != s->w || (r & 0xFFFF) != s->h)) {   /* cambio de resolucion */
                s->w = r >> 16; s->h = r & 0xFFFF; zenc_free(&enc); free(scr); scr = malloc((long)s->w * s->h * 4); if (!scr || zenc_init(&enc, s->w, s->h)) break;
                u8 m[4]; zp16(m, s->w); zp16(m + 2, s->h); c_send(c, M_SCREEN, m, 4); continue; }
            if (r > 0) { fr.n = 0; u64 t0 = z_ms(); int nr = zenc_frame(&enc, scr, s->quality, &fr, 0);
                if (nr > 0) { s->sent = enc.frame; c_send(c, M_FRAME, fr.p, fr.n); idle_since = now; busy = 1; long dt = (long)(z_ms() - t0); fps_ms = MAX(33, MIN(200, dt * 2)); } } }
        /* puntero */
        { int img = (int)z_remote(0, (long)cur, (long)cpx, 0, 0); int kind = cur[2];
          if (kind != last_kind || img == 2) { last_kind = kind; u8 h[12]; int w, hh, hx, hy; static u32 px[64 * 64];
              if (img >= 1) { w = cur[3]; hh = cur[4]; hx = cur[5]; hy = cur[6]; memcpy(px, cpx, (long)w * hh * 4); } else cursor_img(kind, px, &w, &hh, &hx, &hy);
              if (w > 0 && hh > 0 && w <= 64 && hh <= 64) { zp32(h, kind + 1); zp16(h + 4, w); zp16(h + 6, hh); zp16(h + 8, hx); zp16(h + 10, hy); u8 *b = malloc((long)w * hh * 4); for (int i = 0; i < w * hh; i++) zp32(b + i * 4, px[i]); c_send2(c, M_CURSOR, h, 12, b, (long)w * hh * 4); free(b); } }
          if ((cur[0] != lx || cur[1] != ly) && (cur[0] != s->inj_x || cur[1] != s->inj_y)) { u8 m[8]; zp32(m, cur[0]); zp32(m + 4, cur[1]); c_send(c, M_CURPOS, m, 8); }
          lx = cur[0]; ly = cur[1]; }
        /* sonido */
        if (s->audio && !mon) { mon = !z_remote(3, 1, 0, 0, 0); if (mon && !mp3) mp3 = mp3e_new(48000, 2, 128); if (mon) { u8 f[7]; zp32(f, 48000); f[4] = 2; zp16(f + 5, 128); c_send(c, M_AUDIOFMT, f, 7); } }
        if (!s->audio && mon) { z_remote(3, 0, 0, 0, 0); mon = 0; }
        if (mon && mp3 && mb) { long n = z_remote(4, (long)pcm, sizeof pcm, 0, 0); if (n >= 4) { long w = mp3e_put(mp3, pcm, n / 4, mb); if (w > 0) c_send(c, M_AUDIO, mb, w); busy = 1; } }
        /* portapapeles y archivos */
        if (s->clip && now - last_clip > 300) { last_clip = now; clip_poll(c, 0, 0); }
        if (c_flush(c)) busy = 1;
        for (int k = 0; k < 4 && file_pump(c); k++) busy = 1;
        if (now - last_ping > 2000) { last_ping = now; u8 m[8]; zp64(m, now); c_send(c, M_PING, m, 8); }
        if ((long)(z_ms() - c->last_rx) > 30000) { c->why = "sin noticias en 30 s"; c->dead = 1; break; }   /* last_rx lo pone el otro hilo: puede ser posterior a now */
        if (!busy) z_sleep(4);
    }
    if (mon) z_remote(3, 0, 0, 0, 0); free(scr); free(mb); zb_free(&fr); if (ok) zenc_free(&enc); if (mp3) mp3e_free(mp3);
    c->dead = 1; s->tx_done = 1; th_end(); }
static void host_session(hsess_t *s) {
    conn_t *c = &s->c; s->quality = z_cfg_get("remoto_calidad", 1); s->audio = 1; s->clip = 1;
    { u8 m[4]; zsys si; z_sysinfo(&si); zp16(m, si.scr_w); zp16(m + 2, si.scr_h); c_send(c, M_SCREEN, m, 4); }
    srv_conn = c; z_thread(host_sender, s, 262144);
    char rdir[300]; recv_dir(rdir); char cdir[300]; clip_files_dir(cdir);
    while (!c->dead && !srv_kick) {
        int r = c_recv(c, 500); if (r < 0) break; if (!r) continue; u8 *p = c->in.p; long n = c->in.n - 1; int t = p[0]; p++;
        if (t == M_MOUSE && n >= 16) { i32 x = (i32)zg32(p), y = (i32)zg32(p + 4); u32 b = zg32(p + 8); i32 wh = (i32)zg32(p + 12); s->inj_x = MAX(0, MIN(x, s->w - 1)); s->inj_y = MAX(0, MIN(y, s->h - 1)); s->btn = b & 7; z_remote(2, s->inj_x, s->inj_y, s->btn, wh); }
        else if (t == M_KEY && n >= 4) { int k = zg16(p), d = p[2]; if (k >= 4 && k <= 0xE7) { s->keys[k] = d; z_remote(1, k, d, 0, 0); } }
        else if (t == M_ACK && n >= 4) s->acked = zg32(p);
        else if (t == M_PING && n >= 8) c_post(c, M_PONG, p, 8);
        else if (t == M_CONTROL && n >= 5) { int o = p[0]; u32 v = zg32(p + 1); if (o == C_QUALITY) s->quality = MIN(v, 2u); else if (o == C_AUDIO) s->audio = !!v; else if (o == C_CLIPSYNC) s->clip = !!v; else if (o == C_REFRESH) s->want_reset = 1; }
        else if (t == M_CLIPTXT && s->clip) clip_set_text(p, n);
        else if (t == M_CLIPIMG && s->clip) clip_set_img(p, n);
        else if (t == M_CLIPFILES || t == M_SENDFILES) { lot_t *l = files_incoming(p, n, t == M_SENDFILES, t == M_SENDFILES ? rdir : cdir, 0);
            if (l) { lk(&lotlk); int fin = lot_next(c, l); ulk(&lotlk); if (fin && t == M_CLIPFILES) clip_set_files(l); } }
        else if (t == M_FILEREQ) file_req(c, p, n);
        else if (t == M_FILEDATA) { lot_t *l = file_data(c, p, n); if (l) { if (!l->kind) clip_set_files(l); char lg[160]; snprintf(lg, 160, "[prueba] remoto: recibidos %d archivos (%lu bytes, %d fallos)%s", l->n, (unsigned long)l->got, l->failed, l->kind ? " en Recibidos" : " al portapapeles"); z_log(lg); } }
        else if (t == M_BYE) { c->why = "el otro se despidio"; break; }
    }
    c->dead = 1; while (!s->tx_done) z_sleep(20);
    host_release(s); srv_conn = 0;
    lk(&lotlk); for (int i = 0; i < MAXLOT; i++) if (lots[i].e) lot_free(&lots[i]); ulk(&lotlk); lk(&joblk); for (int i = 0; i < nsjob; i++) z_close(sjobs[i].fd); nsjob = 0; ulk(&joblk); }

/* atiende una conexion ya abierta (directa o por el rele): saludo, contrasena o permiso, y la sesion */
typedef struct { int s; u32 ip; int relay; } job_t;
static void srv_conn_thread(void *a) {
    job_t j = *(job_t *)a; free(a); hsess_t *s = calloc(1, sizeof *s); conn_t *c = &s->c; c->s = j.s; c->ip = j.ip; c->relay = j.relay;
    char info[300]; snprintf(info, 300, "nombre=%s\nsistema=%s\nversion=1\n", my_name, my_os);
    char ips[20]; z_fmt_ip(j.ip, ips); char lg[300];
    u32 fip = j.relay ? 0xFFFFFFFEu : j.ip;   /* por el rele no se ve la IP: todos los fallos cuentan juntos */
    if (blocked(fip) || hs_server(c, info)) { snprintf(lg, 300, "[prueba] remoto: saludo fallido desde %s", ips); z_log(lg); goto out; }
    char pn[64]; kv(c->pinfo, "nombre", pn, 64); snprintf(lg, 300, "[prueba] remoto: conexion de %s (%s)%s", pn, ips, j.relay ? " por el rele" : ""); z_log(lg);
    if (__sync_lock_test_and_set(&srv_busy, 1)) { u8 r = A_BUSY; c_send(c, M_AUTHOK, &r, 1); goto out; }
    snprintf(srv_peer, sizeof srv_peer, "%s (%s)", pn, j.relay ? "rele" : ips);
    int ok = 0, tries = 0;
    while (!ok && tries < 3) {
        int r = c_recv(c, 180000); if (r <= 0) break; u8 *p = c->in.p; long n = c->in.n - 1; if (p[0] != M_AUTH || n < 1) break;
        if (p[1] == 0 && n >= 33) {
            if (!pass_key_ok) { zzr_pass_key(srv_pass, my_pub, pass_key); pass_key_ok = 1; }
            u8 e1[32], e2[32]; zzr_proof(pass_key, c->hash, e1); int good = ct_eq(e1, p + 2, 32); if (has_fixed) { zzr_proof(fixed_key, c->hash, e2); good |= ct_eq(e2, p + 2, 32); }
            if (good) ok = 1; else { tries++; fail_add(fip); u8 rr = blocked(fip) ? A_BLOCKED : A_BADPASS; c_send(c, M_AUTHOK, &rr, 1); z_log("[prueba] remoto: contrasena incorrecta"); if (rr == A_BLOCKED) break; } }
        else if (p[1] == 1) {
            if (!z_cfg_get("remoto_preguntar", 1)) { u8 rr = A_DISABLED; c_send(c, M_AUTHOK, &rr, 1); break; }
            u8 rr = A_WAIT; c_send(c, M_AUTHOK, &rr, 1); strncpy0(ask_who, srv_peer, sizeof ask_who); ask_t0 = z_ms(); ask_state = 1; z_log("[prueba] remoto: pide permiso");
            while (ask_state == 1 && !c->dead && z_ms() - ask_t0 < 30000) z_sleep(50);
            int yes = ask_state == 2; ask_state = 0; if (yes) ok = 1; else { fail_add(fip); rr = A_REJECTED; c_send(c, M_AUTHOK, &rr, 1); z_log("[prueba] remoto: permiso denegado"); break; } }
        else break; }
    if (ok) { u8 rr = A_OK; c_send(c, M_AUTHOK, &rr, 1); snprintf(lg, 300, "[prueba] remoto: sesion con %s", srv_peer); z_log(lg); srv_kick = 0; host_session(s);
        snprintf(lg, 300, "[prueba] remoto: fin de la sesion con %s (%ld KB enviados, %s)", srv_peer, c->btx / 1024, c->why ? c->why : srv_kick ? "cortada aqui" : "?"); z_log(lg); srv_newpass(); }
    srv_busy = 0; srv_peer[0] = 0;
out: { u8 b = 0; if (!c->dead) c_send(c, M_BYE, &b, 1); } c_close(c); free(s); __sync_sub_and_fetch(&srv_nconn, 1); th_end(); }
static void srv_spawn(int sock, u32 ip, int relay) { if (__sync_add_and_fetch(&srv_nconn, 1) > 8) { __sync_sub_and_fetch(&srv_nconn, 1); z_close(sock); return; } job_t *j = malloc(sizeof *j); j->s = sock; j->ip = ip; j->relay = relay; z_thread(srv_conn_thread, j, 262144); }
static void srv_accept_thread(void *a) { while (!srv_quit) { int s = z_accept(ts_sock, 1000); if (s < 0) continue; u32 pr[2] = {0}; z_peer(s, pr); srv_spawn(s, pr[0], 0); } th_end(); }
static void srv_udp_thread(void *a) {
    while (!srv_quit) { char m[200]; u32 fr[2]; long n = z_recvfrom(us_sock, m, 199, 1000, fr); if (n <= 0) continue; m[n] = 0;
        { static int nb; if (nb < 3 && !strncmp(m, "ZZR1|BUSCA|", 11)) { nb++; char ips[20], lg[120]; z_fmt_ip(fr[0], ips); snprintf(lg, 120, "[prueba] remoto: busqueda de %s:%u (%s)", ips, fr[1], m + 11); z_log(lg); } }
        if (!strncmp(m, "ZZR1|BUSCA|", 11)) { u32 want = (u32)atoi(m + 11); if (m[11] != '*' && want != my_id) continue; char o[200]; int k = snprintf(o, 200, "ZZR1|AQUI|%u|%d|%s|%s", my_id, ZZR_PORT, my_name, my_os); z_sendto(us_sock, fr[0], fr[1], o, k); } }
    th_end(); }
/* rele: una espera en el buzon de este equipo; cuando alguien llama, esa conexion es la suya */
static void srv_relay_thread(void *a) {
    u64 retry = 0;
    while (!srv_quit) {
        char r[120]; rele_cfg(r, 120); if (!r[0] || z_ms() < retry) { srv_relay_on = 0; z_sleep(1000); continue; }
        int s = rele_open("ESPERA", my_id, 6000); if (s < 0) { srv_relay_on = 0; srv_relay_err = s; retry = z_ms() + 20000; continue; }
        srv_relay_on = 1; srv_relay_err = 0; char l[100]; int got = 0;
        int bad = 0; for (;;) { int k = line_recv(s, l, 100, 60000); if (k < 0) break; if (!strcmp(l, "ZRELE1|LLAMADA")) { got = 1; break; } if (!strcmp(l, "ZRELE1|NO")) { bad = 1; break; } if (srv_quit) break; }
        if (got) srv_spawn(s, 0, 1); else { z_close(s); srv_relay_on = 0; if (bad) srv_relay_err = -4; retry = z_ms() + (bad ? 20000 : 5000); } }
    th_end(); }

/* ---------- ventanas del servicio: aviso de control y pregunta de permiso ---------- */
static zwin *bw, *aw;
static void banner_draw(void) { if (!bw) return; g_clear(bw, 0xB91C1C); g_circle(bw, 14, 15, 5, 0xFFFFFF, 1); char t[200]; snprintf(t, 200, "%s %s", tr("Controlado por"), srv_peer); zw_clip(bw, 26, 0, bw->w - 140, bw->h); g_text(bw, 26, 7, t, 0xFFFFFF); zw_noclip(bw); ui_button(bw, bw->w - 110, 3, 104, 24, "Desconectar", 0); zw_present(bw); }
static void ask_draw(void) { if (!aw) return; g_clear(aw, UI_BG); g_rect(aw, 0, 0, aw->w, 6, 0xB91C1C); g_textb(aw, 20, 22, ask_who, UI_TEXT); g_text(aw, 20, 46, "quiere ver y controlar este equipo.", UI_TEXT);
    char t[80]; snprintf(t, 80, tr("Se rechaza solo en %d s."), (int)MAX(0, 30 - (long)(z_ms() - ask_t0) / 1000)); g_text(aw, 20, 72, t, UI_MUTED);
    ui_button(aw, aw->w - 250, aw->h - 44, 110, 30, "Rechazar", 0); ui_button(aw, aw->w - 130, aw->h - 44, 110, 30, "Aceptar", 2); zw_present(aw); }
static int remoto_servicio(void) {
    ident_load(); srv_newpass();
    { char *t = z_readfile(ESTADO, 0); if (t) { char v[40]; u64 hb = atou(kv(t, "latido", v, 40)); free(t); if (hb && z_ms() >= hb && z_ms() - hb < 3500) { z_log("[prueba] remoto: el servicio ya esta en marcha"); return 0; } } }
    ts_sock = z_socket(1); us_sock = z_socket(2); if (ts_sock < 0 || us_sock < 0 || z_bind(ts_sock, ZZR_PORT) || z_bind(us_sock, ZZR_PORT)) { z_log("[prueba] remoto: no se pudo abrir el puerto 7143"); return 1; }
    char id[16]; zzr_fmt_id(my_id, id); char lg[200]; snprintf(lg, 200, "[prueba] remoto servicio listo: %s %s", id, my_name); z_log(lg);
    z_thread(srv_accept_thread, 0, 65536); z_thread(srv_udp_thread, 0, 65536); z_thread(srv_relay_thread, 0, 65536);
    u64 last_st = 0; int was_busy = 0; zsys si; z_sysinfo(&si);
    while (!srv_quit) {
        zevent e; z_event(&e, 100); u64 now = z_ms();
        if (srv_busy && srv_conn && !bw) { char t[200]; snprintf(t, 200, "%s %s", tr("Controlado por"), srv_peer); int bwid = MIN((int)si.scr_w - 20, MAX(410, g_textw(t) + 150)); bw = zw_new("Escritorio remoto", si.scr_w - bwid - 10, 4, bwid, 30, WF_POPUP); banner_draw(); }
        if (!srv_conn && bw) { zw_close(bw); bw = 0; }
        if (ask_state == 1 && !aw) { aw = zw_new("Escritorio remoto", (si.scr_w - 460) / 2, (si.scr_h - 150) / 2, 460, 150, WF_DECOR); ask_draw(); }
        if (ask_state != 1 && aw) { zw_close(aw); aw = 0; }
        if (aw && now / 1000 != (now - 100) / 1000) ask_draw();
        if (bw && e.win == (u32)bw->id && e.type == EV_DOWN && e.x >= bw->w - 110) { srv_kick = 1; z_log("[prueba] remoto: desconectado desde este equipo"); }
        if (bw && e.win == (u32)bw->id && e.type == EV_REDRAW) banner_draw();
        if (aw && e.win == (u32)aw->id) { if (e.type == EV_DOWN && e.y >= aw->h - 44 && e.y < aw->h - 14) { if (e.x >= aw->w - 130 && e.x < aw->w - 20) ask_state = 2; else if (e.x >= aw->w - 250 && e.x < aw->w - 140) ask_state = 3; } else if (e.type == EV_CLOSE) ask_state = 3; else if (e.type == EV_KEY && e.key == K_ESC) ask_state = 3; else if (e.type == EV_REDRAW) ask_draw(); }
        if (srv_kick && !srv_busy) srv_kick = 0;
        if (now - last_st > 1000 || was_busy != srv_busy) { last_st = now; was_busy = srv_busy; srv_state(srv_busy ? "conectado" : "esperando");
            char *o = z_readfile(ORDEN, 0); if (o) { z_unlink(ORDEN); if (strstr(o, "nueva_clave")) srv_newpass(); if (strstr(o, "desconectar")) srv_kick = 1; if (strstr(o, "recargar")) ident_load(); if (strstr(o, "salir")) srv_quit = 1; free(o); srv_state(srv_busy ? "conectado" : "esperando"); } }
    }
    srv_kick = 1; z_sleep(300); z_unlink(ESTADO); return 0; }
