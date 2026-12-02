/* Escritorio remoto de ZunzunOS (docs/REMOTO.md): ver y controlar otro equipo (ZunzunOS o Linux) por la red local o por
   Internet, con su teclado y raton, el portapapeles (texto, imagenes y archivos), el sonido y el envio de archivos.
   Inspirado en RustDesk, pero con protocolo y codigo propios (Noise XX con X25519 y AES-GCM, codec de mosaicos y MP3).
     remoto               la ventana: tu numero y contrasena, y conectar con otro equipo
     remoto --servicio    deja controlar este equipo (lo arranca el escritorio si esta activado)
     remoto --ver DEST    la ventana con la pantalla del otro equipo (DEST: numero de 9 cifras o direccion[:puerto])
   El mismo codigo se compila para Linux (linux/zlinux.c pone la parte del sistema con X11 y PulseAudio). */
#include "z.h"
#include "zcrypto.h"
#include "version.h"
#include "remoto/zzr.h"
long zzr_jpeg_enc(const u32 *px, int w, int h, int q, u8 **out) { return z_jpeg_encode(px, w, h, q, out); }
int zzr_jpeg_dec(const u8 *d, long n, u32 **out, int *w, int *h) { return z_jpeg_decode(d, n, out, w, h); }
#include "remoto/lz.c"
#include "remoto/codec.c"
#include "remoto/noise.c"
#include "remoto/comun.c"
#include "remoto/anfitrion.c"
#include "remoto/visor.c"

/* ---------- ventana principal ---------- */
static zwin *W; static char dest[120], st_id[20], st_pass[16], st_state[40], st_peer[160], st_rele[8], st_ip[24]; static int st_rerr, dcur, svc_on, foc = 1; static found_t lan[16]; static int nlan; static known_t kn[64]; static int nkn;
static int lan_s = -1; static u64 lan_t, lan_t0; static char msg[200]; static int b_nueva_y = -100, b_desc_y = -100;
#ifdef Z_LINUX
int zl_wayland(void);
#else
static int zl_wayland(void) { return 0; }
#endif
static int svc_alive(void) { char *t = z_readfile(ESTADO, 0); if (!t) return 0; char v[40]; u64 hb = atou(kv(t, "latido", v, 40)); kv(t, "id", st_id, 20); kv(t, "clave", st_pass, 16); kv(t, "estado", st_state, 40); kv(t, "par", st_peer, 160); kv(t, "rele", st_rele, 8); kv(t, "ip", st_ip, 24); kv(t, "rele_error", v, 40); st_rerr = atoi(v); free(t); return hb && z_ms() >= hb && z_ms() - hb < 3500; }
static void order(const char *o) { z_mkdir("/rd/tmp"); z_writefile(ORDEN, o, strlen(o)); }
static void svc_start(void) { if (!svc_alive()) z_spawn("/rd/bin/remoto", "--servicio"); }
/* en Linux, el servicio arranca al entrar en el escritorio (como en ZunzunOS lo arranca el escritorio) */
static void autostart(int on) {
#ifdef Z_LINUX
    if (on) { const char *d = "[Desktop Entry]\nType=Application\nName=ZunzunOS remote desktop service\nName[es]=Servicio del escritorio remoto de ZunzunOS\nExec=zzremoto --servicio\nNoDisplay=true\nX-GNOME-Autostart-enabled=true\n"; z_mkdir("/autostart"); z_writefile("/autostart/zzremoto-servicio.desktop", d, strlen(d)); }
    else z_unlink("/autostart/zzremoto-servicio.desktop");
#else
    (void)on;
#endif
}
static void lan_poll(void) {
    if (lan_s < 0) lan_s = z_socket(2); if (lan_s < 0) return; u64 now = z_ms(); if (!lan_t0) lan_t0 = now;
    if (now - lan_t > 3000) { lan_t = now; z_sendto(lan_s, 0xFFFFFFFF, ZZR_PORT, "ZZR1|BUSCA|*", 12); for (int i = 0; i < nlan; ) if (now - lan[i].seen > 10000) lan[i] = lan[--nlan]; else i++; }
    char m[300]; u32 fr[2]; long k; while ((k = z_recvfrom(lan_s, m, 299, 1, fr)) > 0) { m[k] = 0; found_t f; if (!parse_aqui(m, fr[0], &f) || f.id == my_id) continue; int i = 0; while (i < nlan && lan[i].id != f.id) i++;
        if (i == nlan && nlan < 16) { nlan++; char ips[20], idt[16], lg[200]; z_fmt_ip(f.ip, ips); zzr_fmt_id(f.id, idt); snprintf(lg, 200, "[prueba] remoto: en la red local %s %s (%s)", idt, f.name, ips); z_log(lg); }
        if (i < nlan) lan[i] = f; } }
static void clipped(zwin *w, int x, int y, int maxw, const char *t, u32 c) { zw_clip(w, x, y, maxw, 20); g_text(w, x, y, t, c); zw_noclip(w); }
#define CX 20
#define RX 420
#define WH 600
static void draw(void) {
    g_clear(W, UI_BG); g_rect(W, 0, 0, W->w, 56, 0x0E7490); g_text2(W, 20, 14, "Escritorio remoto", 0xFFFFFF, 2);
    /* este equipo */
    int y = 76; g_textb(W, CX, y, "Este equipo", UI_TEXT); y += 28; b_nueva_y = b_desc_y = -100;
    g_rect(W, CX, y, 22, 22, UI_WHITE); g_frame(W, CX, y, 22, 22, UI_LINE); if (svc_on) { g_rect(W, CX + 5, y + 5, 12, 12, 0x15803D); } g_text(W, CX + 32, y + 3, "Dejar que otros controlen este equipo", UI_TEXT); y += 40;
    if (svc_on && st_id[0]) {
        g_text(W, CX, y, "Su número", UI_MUTED); g_text2(W, CX, y + 20, st_id, UI_TEXT, 2); y += 60;
        char t[240]; if (st_ip[0]) snprintf(t, 240, tr("o su dirección en la red local: %s"), st_ip); else snprintf(t, 240, "%s", tr("(sin red: no tiene dirección)")); g_text(W, CX, y, t, UI_MUTED); y += 32;
        g_text(W, CX, y, "Contraseña de un solo uso", UI_MUTED); g_text2(W, CX, y + 20, st_pass, 0x0E7490, 2); b_nueva_y = y + 22; ui_button(W, CX + 220, b_nueva_y, 90, 28, "Nueva", 0); y += 64;
        int con = !strcmp(st_state, "conectado"); snprintf(t, 240, "%s %s", tr(con ? "Controlado ahora por" : "Esperando conexiones en la red local"), con ? st_peer : ""); y = g_wrap(W, CX, y, 370, t, con ? 0xB91C1C : 0x15803D);
        char r[120]; rele_cfg(r, 120);
        if (st_rele[0] == '-' || !r[0]) y = g_wrap(W, CX, y, 370, tr("Sin relé: desde otras redes solo se le puede llamar por su dirección (puerto 7143 abierto en el router)."), UI_MUTED);
        else if (st_rele[0] == '1') { snprintf(t, 240, tr("Esperando también en el relé %s (por Internet)."), r); y = g_wrap(W, CX, y, 370, t, UI_MUTED); }
        else { const char *f = st_rerr == -2 ? "No se encuentra el relé %s: revisa la dirección (botón «Relé...»)." : st_rerr == -4 ? "El relé %s no acepta la clave (lo que va tras la barra /)." : "El relé %s no contesta: tiene que estar en marcha zzremoto-rele en esa máquina, con el puerto 7142 abierto. Mira «Relé...»."; snprintf(t, 240, tr(f), r); y = g_wrap(W, CX, y, 370, t, 0xB45309); }
        if (con) { b_desc_y = y + 6; ui_button(W, CX, b_desc_y, 130, 28, "Desconectar", 0); } }
    else if (zl_wayland()) { g_text(W, CX, y, "Sesión Wayland: para dejar controlar este", 0xB45309); g_text(W, CX, y + 20, "equipo, entra con la sesión X11 (Xorg).", 0xB45309); }
    else g_wrap(W, CX, y, 370, tr(svc_on ? "Arrancando el servicio..." : "Nadie puede conectarse a este equipo. Para que otros lo controlen, marca la casilla de arriba."), UI_MUTED);
    /* otro equipo */
    g_rect(W, RX - 20, 70, 1, W->h - 120, UI_LINE); y = 76; g_textb(W, RX, y, "Controlar otro equipo", UI_TEXT); y += 28;
    g_text(W, RX, y, "Número del equipo o dirección (IP o nombre)", UI_MUTED); y += 20; ui_input(W, RX, y, 300, 28, dest, dcur, foc == 1); ui_button(W, RX + 310, y, 110, 28, "Conectar", 2); y += 44;
    g_text(W, RX, y, "En la red local", UI_MUTED); y += 20;
    if (!nlan) { int slow = z_ms() - lan_t0 > 7000; g_text(W, RX + 8, y + 4, slow ? "(ninguno)" : "(buscando...)", UI_MUTED); y += 26;
        if (slow) { y = g_wrap(W, RX + 8, y, 412, tr("Si el equipo no sale aquí, escribe su número o su dirección local (sale en su ventana)."), UI_MUTED); y += 4; } }
    for (int i = 0; i < nlan && i < 6; i++) { char id[16], ips[20]; zzr_fmt_id(lan[i].id, id); z_fmt_ip(lan[i].ip, ips); g_rect(W, RX, y, 420, 24, i & 1 ? UI_BG : UI_PANEL);
        g_text(W, RX + 8, y + 4, id, UI_TEXT); clipped(W, RX + 104, y + 4, 116, lan[i].name, UI_TEXT); g_text(W, RX + 224, y + 4, ips, UI_MUTED);
        char os[20]; int k = 0; while (lan[i].os[k] && lan[i].os[k] != ' ' && k < 19) { os[k] = lan[i].os[k]; k++; } os[k] = 0; clipped(W, RX + 348, y + 4, 70, os, UI_MUTED); y += 26; }
    y += 10; g_text(W, RX, y, "Recientes", UI_MUTED); y += 20;
    for (int i = 0; i < nkn && i < 5; i++) { char id[16]; zzr_fmt_id(kn[i].id, id); g_rect(W, RX, y, 420, 24, i & 1 ? UI_BG : UI_PANEL); g_text(W, RX + 8, y + 4, id, UI_TEXT); clipped(W, RX + 104, y + 4, 116, kn[i].name, UI_TEXT);
        g_text(W, RX + 224, y + 4, kn[i].addr, UI_MUTED); if (kn[i].has_key) g_text(W, RX + 400, y + 4, "*", UI_MUTED); y += 26; }
    ui_button(W, CX, W->h - 44, 190, 30, "Contraseña fija...", 0); ui_button(W, CX + 200, W->h - 44, 110, 30, "Relé...", 0); ui_button(W, CX + 320, W->h - 44, 110, 30, "Nombre...", 0);
    if (msg[0]) g_text(W, RX + 40, W->h - 38, msg, UI_MUTED);
    zw_present(W); }
/* ---------- ventana del rele: que es, la direccion, probarla ---------- */
static void relay_dialog(void) {
    zsys si; z_sysinfo(&si); int w = 680, h = 470; zwin *d = zw_new("Relé", (si.scr_w - w) / 2, MAX(0, ((int)si.scr_h - h) / 2), w, h, WF_DECOR); if (!d) return;
    char r[120]; rele_cfg(r, 120); int cur = strlen(r), done = 0; char st[400] = ""; u32 stc = UI_MUTED; zevent e; int iy = 0, by = h - 46;
    for (;;) {
        g_clear(d, UI_BG); g_rect(d, 0, 0, w, 6, 0x0E7490); int y = 20;
        g_textb(d, 20, y, "Qué es el relé", UI_TEXT); y += 26;
        y = g_wrap(d, 20, y, w - 40, tr("Es un punto de encuentro para llegar a equipos que están en otras redes (por Internet). Los dos equipos se conectan a él y él los une; como los dos llaman hacia fuera, funciona aunque no se puedan abrir puertos en el router."), UI_TEXT) + 6;
        y = g_wrap(d, 20, y, w - 40, tr("Es un programa, zzremoto-rele, que tiene que estar en marcha en una máquina a la que lleguen los dos equipos: un servidor de Internet, o un equipo Debian de tu casa con el puerto TCP 7142 abierto en el router. En Debian viene con el paquete: zzremoto-rele, o para siempre: sudo systemctl enable --now zzremoto-rele"), UI_TEXT) + 6;
        y = g_wrap(d, 20, y, w - 40, tr("No es la dirección del otro equipo ni la de tu router. Pon la misma en los dos equipos. Dentro de la red local no hace falta: déjalo vacío."), 0xB45309) + 10;
        g_text(d, 20, y, "Dirección del relé (servidor:7142, o servidor:7142/clave):", UI_MUTED); y += 22; iy = y; ui_input(d, 20, y, w - 40, 28, r, cur, 1); y += 40;
        g_wrap(d, 20, y, w - 40, st, stc);
        ui_button(d, 20, by, 110, 30, "Probar", 0); ui_button(d, 140, by, 160, 30, "Quitar el relé", 0); ui_button(d, w - 250, by, 110, 30, "Cancelar", 0); ui_button(d, w - 130, by, 110, 30, "Guardar", 2); zw_present(d);
        if (!z_event(&e, -1) || e.win != (u32)d->id) continue;
        int act = 0;   /* 1 probar, 2 quitar, 3 cancelar, 4 guardar */
        if (e.type == EV_CLOSE) act = 3;
        else if (e.type == EV_KEY) { if (e.key == K_ESC) act = 3; else if (e.ch == '\n' || e.key == K_ENTER) act = 4; else { ui_input_key(r, sizeof r, &cur, &e); st[0] = 0; } }
        else if (e.type == EV_DOWN) { if (ui_in(e.x, e.y, 20, iy, w - 40, 28)) ui_input_click(d, &e, r, &cur); else if (e.y >= by && e.y < by + 30) { if (e.x >= 20 && e.x < 130) act = 1; else if (e.x >= 140 && e.x < 300) act = 2; else if (e.x >= w - 250 && e.x < w - 140) act = 3; else if (e.x >= w - 130 && e.x < w - 20) act = 4; } }
        if (act == 1) { u32 tmp; char ip[40]; int k = 0; for (int i = 0; r[i]; i++) if (r[i] != ' ') r[k++] = r[i]; r[k] = 0; cur = MIN(cur, k);
            if (!parse_id(r, &tmp)) { snprintf(st, sizeof st, "%s", tr("Eso parece el número de un equipo: aquí va la dirección de la máquina donde está en marcha el relé.")); stc = 0xB45309; }
            else if (!r[0]) { snprintf(st, sizeof st, "%s", tr("Escribe primero la dirección del relé.")); stc = 0xB45309; }
            else { snprintf(st, sizeof st, "%s", tr("Probando...")); stc = UI_MUTED; g_rect(d, 20, iy + 40, w - 40, 22, UI_BG); g_text(d, 20, iy + 40, st, stc); zw_present(d);
                int res = rele_whoami(r, ip, sizeof ip); char lg[160]; snprintf(lg, 160, "[prueba] remoto: rele probado %s: %d", r, res); z_log(lg);
                if (!res) { snprintf(st, sizeof st, tr("El relé contesta. Desde él, este equipo se ve con la IP pública %s. Pulsa Guardar y pon la misma dirección en el otro equipo."), ip); stc = 0x15803D; }
                else if (res == -2) { snprintf(st, sizeof st, "%s", tr("No se encuentra ese nombre. Revisa la dirección.")); stc = 0xB91C1C; }
                else if (res == -4) { snprintf(st, sizeof st, "%s", tr("Contesta, pero no acepta la clave (lo que va tras la barra /).")); stc = 0xB91C1C; }
                else { snprintf(st, sizeof st, "%s", tr("No contesta. En esa máquina tiene que estar en marcha zzremoto-rele y, si está detrás de un router, abierto (reenviado) el puerto TCP 7142.")); stc = 0xB91C1C; } } }
        if (act == 2) { z_cfg_sets("remoto_rele", ""); order("recargar"); strcpy(msg, tr("Relé quitado.")); z_log("[prueba] remoto: rele quitado"); break; }
        if (act == 3) break;
        if (act == 4) { int k = 0; for (int i = 0; r[i]; i++) if (r[i] != ' ') r[k++] = r[i]; r[k] = 0; u32 tmp; if (r[0] && !parse_id(r, &tmp)) { snprintf(st, sizeof st, "%s", tr("Eso parece el número de un equipo: aquí va la dirección de la máquina donde está en marcha el relé.")); stc = 0xB45309; continue; }
            z_cfg_sets("remoto_rele", r); order("recargar"); strcpy(msg, tr(r[0] ? "Relé guardado." : "Relé quitado.")); { char lg[160]; snprintf(lg, 160, "[prueba] remoto: rele guardado %s", r); z_log(lg); } break; }
        (void)done; }
    zw_close(d); }
static void connect_to(const char *d) { char a[140]; snprintf(a, 140, "--ver %s", d); z_spawn("/rd/bin/remoto", a); }
int main(const char *args) {
    if (!strncmp(args, "--servicio", 10)) { if (zl_wayland()) { z_log("[prueba] remoto: sesion Wayland, el servicio necesita X11"); return 1; } return remoto_servicio(); }
    if (!strncmp(args, "--ver ", 6)) return remoto_visor(args + 6);
    ident_load(); nkn = known_load(kn, 64); svc_on = z_cfg_get("remoto_activo", 0); if (svc_on) svc_start();
    W = zw_new("Escritorio remoto", -1, 0, 860, WH, WF_DECOR); z_log("[prueba] remoto abierto"); u64 last = 0;
    { zwininfo wi; zw_info(W->id, &wi); char lg[160]; snprintf(lg, 160, "[prueba] remoto campo en %d,%d (rele en %d,%d)", wi.x + RX + 150, wi.y + 138, wi.x + CX + 255, wi.y + WH - 29); z_log(lg); }
    int lan_y[6], kn_y[5];
    for (;;) {
        zevent e; int got = z_event(&e, 250); u64 now = z_ms();
        if (now - last >= 1000 || !got) { int on = svc_alive(); if (!on) st_id[0] = 0; lan_poll(); if (now - last >= 1000) { last = now; draw(); } }
        if (!got) continue;
        if (e.type == EV_CLOSE) break;
        if (e.type == EV_REDRAW) { draw(); continue; }
        if (e.type == EV_KEY) { if (e.ch == '\n' || e.key == K_ENTER) { if (dest[0]) connect_to(dest); } else ui_input_key(dest, sizeof dest, &dcur, &e); draw(); continue; }
        if (e.type != EV_DOWN) continue;
        int x = e.x, y = e.y;
        if (ui_in(x, y, CX, 104, 380, 24)) { svc_on = !svc_on; z_cfg_set("remoto_activo", svc_on); autostart(svc_on); if (svc_on) svc_start(); else order("salir"); z_log(svc_on ? "[prueba] remoto: servicio activado" : "[prueba] remoto: servicio desactivado"); draw(); continue; }
        if (svc_on && ui_in(x, y, CX + 220, b_nueva_y, 90, 28)) { order("nueva_clave"); continue; }
        if (svc_on && ui_in(x, y, CX, b_desc_y, 130, 28)) { order("desconectar"); continue; }
        if (ui_in(x, y, RX, 124, 300, 28)) { foc = 1; ui_input_click(W, &e, dest, &dcur); draw(); continue; }
        if (ui_in(x, y, RX + 310, 124, 110, 28)) { if (dest[0]) connect_to(dest); continue; }
        { int y0 = 188; for (int i = 0; i < 6; i++) lan_y[i] = y0 + i * 26; int r = -1; for (int i = 0; i < MIN(nlan, 6); i++) if (y >= lan_y[i] && y < lan_y[i] + 24) r = i;
          if (x >= RX && x < RX + 420 && r >= 0) { char id[16]; zzr_fmt_id(lan[r].id, id); strncpy0(dest, id, sizeof dest); dcur = strlen(dest); if (ui_clicks(&e) >= 2) connect_to(dest); draw(); continue; }
          int y1 = y0 + (nlan ? MIN(nlan, 6) * 26 : 26 + (z_ms() - lan_t0 > 7000 ? 44 : 0)) + 30; for (int i = 0; i < 5; i++) kn_y[i] = y1 + i * 26; r = -1; for (int i = 0; i < MIN(nkn, 5); i++) if (y >= kn_y[i] && y < kn_y[i] + 24) r = i;
          if (x >= RX && x < RX + 420 && r >= 0) { char id[16]; zzr_fmt_id(kn[r].id, id); strncpy0(dest, id, sizeof dest); dcur = strlen(dest); if (ui_clicks(&e) >= 2) connect_to(dest); draw(); continue; } }
        if (ui_in(x, y, CX, W->h - 44, 190, 30)) { char p[64] = ""; if (ui_prompt("Contraseña fija", "Para entrar sin que nadie acepte (vacía: quitarla). Mínimo 8 caracteres.", p, 64)) {
                int l = strlen(p); if (!l) { has_fixed = 0; ident_save(); order("recargar"); strcpy(msg, tr("Contraseña fija quitada.")); }
                else if (l < 8) strcpy(msg, tr("La contraseña fija necesita 8 caracteres o más."));
                else { char up[64]; int k = 0; for (int i = 0; p[i] && k < 63; i++) if (p[i] != ' ') up[k++] = toupper(p[i]); up[k] = 0; zzr_pass_key(up, my_pub, fixed_key); has_fixed = 1; ident_save(); order("recargar"); strcpy(msg, tr("Contraseña fija guardada.")); memset(up, 0, sizeof up); }
                memset(p, 0, sizeof p); } draw(); continue; }
        if (ui_in(x, y, CX + 200, W->h - 44, 110, 30)) { relay_dialog(); draw(); continue; }
        if (ui_in(x, y, CX + 320, W->h - 44, 110, 30)) { char n[64]; strncpy0(n, my_name, 64); if (ui_prompt("Nombre", "Cómo verán este equipo los demás:", n, 64) && n[0]) { z_cfg_sets("remoto_nombre", n); strncpy0(my_name, n, 64); order("recargar"); } draw(); continue; }
    }
    return 0; }
