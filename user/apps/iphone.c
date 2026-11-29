/* iPhone: al enchufarlo, lo empareja ("Confiar en este ordenador") y abre una sesion con su lockdownd, que es lo que
   iOS pide para compartir Internet por el cable. Lo lanza el escritorio cuando el nucleo ve el usbmux del iPhone.
   El registro de cada iPhone (claves y certificados) queda en /sys/ZUNZUN/IPHONE. Todo se anota en el registro de
   arranque (DIAGNOST.TXT) para saber en que paso se queda. Ver docs/IPHONE.md. */
#include "z.h"
#include "ziphone.h"
#include "zusbmux.h"
static int escribe(void *io, const void *p, int n) { return z_imux(1, (void *)p, n, 0) == n ? n : -1; }
static int lee(void *io, void *p, int n, int ms) { return (int)z_imux(2, p, n, ms); }
static long rcv(void *m, void *d, long n, int ms) { return mux_recibe(m, d, n, ms); }
static zmux M; static zld L; static long GEN; static zwin *W; static char est[200], det[200];
static void nota(const char *a, const char *b) { char s[300]; snprintf(s, sizeof s, "iphone: %s%s", a, b ? b : ""); z_log(s); }
static void dibuja(void) {
    if (!W) return; g_clear(W, 0xFFFFFF); g_rect(W, 0, 0, W->w, 56, 0x0F766E); g_text2(W, 20, 14, "iPhone", 0xFFFFFF, 2);
    g_textb(W, 20, 80, est, 0x0F172A); g_text(W, 20, 112, det, 0x475569); g_text(W, 20, W->h - 30, "Cierra esta ventana para cancelar.", 0x94A3B8); zw_present(W); }
static void pon(const char *e, const char *d) { snprintf(est, sizeof est, "%s", tr(e)); snprintf(det, sizeof det, "%s", d ? tr(d) : ""); dibuja(); }
/* espera ms atendiendo la ventana; 1 si el usuario la cierra */
static int espera(int ms) {
    zevent e; long fin = z_ms() + ms;
    for (;;) { long q = fin - z_ms(); if (q <= 0) return 0; if (!z_event(&e, (int)q)) continue;
        if (W && e.type == EV_CLOSE) return 1; if (W && e.type == EV_REDRAW) dibuja(); } }
/* como espera, pero recogiendo lo que mande el iPhone por usbmux: usbmuxd nunca deja de leer ese canal */
static long RECOGIDOS;
static int espera_mux(int ms) {
    zevent e; long fin = z_ms() + ms;
    for (;;) { long q = fin - z_ms(); if (q <= 0 || z_imux(0, 0, 0, 0) != GEN) return 0;   /* con otra conexion, sus datos son del siguiente iphone */
        int r = mux_vacia(&M, q < 250 ? (int)q : 250); if (r > 0) RECOGIDOS++; else if (r < 0) { if (z_imux(0, 0, 0, 0) != GEN) return 0; z_sleep(q < 250 ? (int)q : 250); }
        while (W && z_event(&e, 0)) { if (e.type == EV_CLOSE) return 1; if (e.type == EV_REDRAW) dibuja(); } } }
/* mientras siga enchufado: el programa sigue vivo vaciando el canal usbmux */
static void vigila(void) {
    if (W) { zw_close(W); W = 0; }
    while (z_imux(0, 0, 0, 0) == GEN) espera_mux(5000);
    char b[60]; snprintf(b, sizeof b, "%ld transferencias usbmux recogidas", RECOGIDOS); nota("desenchufado; ", b); }
static int conecta(void) {
    if (L.tls || L.sesion[0]) ip_fin_sesion(&L); mux_cierra(&M);
    if (z_imux(0, 0, 0, 0) != GEN) { nota("se ha desenchufado", 0); return -1; }
    if (mux_conecta(&M, 62078, 8000)) { nota("no conecta con el lockdownd: ", M.err); return -1; }
    L.io = &M; L.snd = mux_envia; L.rcv = rcv; return 0; }
static zpl *valor(const char *k) { zpl *q = ld_peticion("GetValue"); zpl_set(q, "Key", zpl_str(k)); return ld_pide(&L, q); }
static void guarda(const char *ruta, zpl *reg) { char *x; int n = zpl_xml(reg, &x); if (n > 0) { z_writefile(ruta, x, n); memset(x, 0, n); free(x); } }
static zpl *lee_reg(const char *ruta) { long n; char *b = z_readfile(ruta, &n); if (!b) return 0; zpl *r = zpl_parse(b, n); memset(b, 0, n); free(b); return r; }
/* fecha de los certificados: desde hace un ano (el reloj del equipo puede ir por delante del iPhone) */
/* z_time da {segundo, minuto, hora, dia, mes, ano} */
static void desde(ztm *t) { u32 a[6]; z_time(a); t->y = a[5] - 1; t->mo = a[4]; t->d = a[3] == 29 && a[4] == 2 ? 28 : a[3]; t->h = a[2]; t->mi = a[1]; t->s = a[0]; }
static long ahora(void) { u32 a[6]; z_time(a); return (long)a[5] * 10000000000L + a[4] * 100000000L + a[3] * 1000000L + a[2] * 10000 + a[1] * 100 + a[0]; }
/* fecha AAAAMMDDhhmmss con sentido */
static int fecha_ok(long v) { long y = v / 10000000000L, mo = v / 100000000 % 100, d = v / 1000000 % 100, h = v / 10000 % 100, mi = v / 100 % 100, s = v % 100;
    return y >= 2000 && y < 2200 && mo >= 1 && mo <= 12 && d >= 1 && d <= 31 && h < 24 && mi < 60 && s < 60; }
/* los registros de la version 2.10 se hicieron con las fechas revueltas y el iPhone no puede abrir la sesion con ellos */
static int certs_ok(zpl *reg) {
    static const char *const K[] = {"DeviceCertificate", "HostCertificate", "RootCertificate"}; u8 *der = malloc(2600); int ok = der != 0;
    for (int i = 0; i < 3 && ok; i++) { zpl *c = zpl_get(reg, K[i]); zcert x; int n;
        ok = c && c->t == ZPL_DATA && (n = zpem_dec((const char *)c->b, c->n, "CERTIFICATE", der, 2600)) > 0 && !x509_parse(der, n, &x) && fecha_ok(x.nb) && fecha_ok(x.na) && x.nb < x.na; }
    free(der); return ok; }
/* empareja: el iPhone muestra "Confiar en este ordenador" y pide su codigo */
static int empareja(const char *ruta, zpl **pr) {
    W = zw_new("iPhone", -1, 0, 560, 220, WF_DECOR); pon("Preparando las claves del emparejamiento...", 0);
    zpl *r = valor("DevicePublicKey"); zpl *pk = zpl_get(r, "Value");
    if (!pk || pk->t != ZPL_DATA) { nota("sin DevicePublicKey: ", zpl_gs(r, "Error") ? zpl_gs(r, "Error") : L.err); zpl_free(r); pon("No se pudo emparejar con el iPhone.", "Desenchufa el iPhone y vuelve a enchufarlo."); espera(60000); return -1; }
    ztm t; desde(&t); zpl *reg = ip_registro_nuevo(pk->b, pk->n, &t); zpl_free(r);
    if (!reg) { nota("no se pudo crear el registro", 0); pon("No se pudo emparejar con el iPhone.", 0); espera(60000); return -1; }
    nota("registro nuevo creado; se pide el emparejamiento", 0);
    int ultimo = -9; long fin = z_ms() + 5 * 60000;
    while (z_ms() < fin) {
        int e = ip_emparejar(&L, reg);
        if (e == IP_OK) { nota("EMPAREJADO: el iPhone ha pulsado Confiar", 0); guarda(ruta, reg); *pr = reg; pon("iPhone emparejado.", "Abriendo la conexion con el iPhone..."); return 0; }
        if (e == IP_DENEGADO) { nota("el usuario ha pulsado No confiar", 0); pon("Has pulsado «No confiar» en el iPhone.", "Desenchufa el iPhone y vuelve a enchufarlo para intentarlo de nuevo."); zpl_free(reg); espera(120000); return -1; }
        if (e == IP_ERROR && strstr(L.err, "dice")) { nota("", L.err); pon("No se pudo emparejar con el iPhone.", "Desenchufa el iPhone y vuelve a enchufarlo."); zpl_free(reg); espera(120000); return -1; }
        if (e != ultimo) { nota(e == IP_ESPERA ? "esperando a que se pulse Confiar" : e == IP_BLOQUEADO ? "el iPhone esta bloqueado" : "conexion cortada: ", e == IP_ERROR ? L.err : 0); ultimo = e;
            if (e == IP_ESPERA) pon("En el iPhone, pulsa «Confiar» y escribe tu código.", 0);
            else if (e == IP_BLOQUEADO) pon("Desbloquea el iPhone.", "Después aparecerá «¿Confiar en este ordenador?»."); }
        if (espera(2000)) { nota("emparejamiento cancelado", 0); zpl_free(reg); return -1; }
        if ((e == IP_BLOQUEADO || e == IP_ERROR) && conecta()) { zpl_free(reg); return -1; } }
    nota("sin respuesta en 5 minutos", 0); zpl_free(reg); pon("El iPhone no ha respondido.", "Desenchufa el iPhone y vuelve a enchufarlo para intentarlo de nuevo."); espera(60000); return -1; }
/* espera hasta s segundos a que la red del iPhone tenga direccion; 1 si la tiene */
static int red_ok(int s) {
    for (int i = 0; i < s; i++) { znet ni; if (!z_netinfo(&ni) && ni.up && ni.dhcp && strstr(ni.kind, "iPhone")) {
            char b[80]; snprintf(b, sizeof b, "%u.%u.%u.%u", ni.ip & 255, ni.ip >> 8 & 255, ni.ip >> 16 & 255, ni.ip >> 24); nota("COMPARTE INTERNET: direccion ", b); return 1; }
        if (espera_mux(1000) || z_imux(0, 0, 0, 0) != GEN) return 0; }
    return 0; }
static int sesion(zpl *reg) {
    int r = ip_sesion(&L, reg, ahora());
    if (r) { char m[260]; snprintf(m, sizeof m, "%s%s%s%s", L.err, M.err[0] ? " (usbmux: " : "", M.err, M.err[0] ? ")" : ""); nota("no abre la sesion: ", m); return r; }
    zpl *v = valor("ProductVersion"); nota(L.tls ? (L.tls->v12 ? "sesion abierta (TLS 1.2), iOS " : "sesion abierta (TLS 1.3), iOS ") : "sesion abierta sin cifrar, iOS ", zpl_gs(v, "Value")); zpl_free(v);
    return 0; }
int main(const char *a) {
    GEN = z_imux(0, 0, 0, 0); if (GEN <= 0) return 0;
    M.escribe = escribe; M.lee = lee;
    if (mux_inicia(&M, 5000)) { nota("usbmux no responde: ", M.err); return 1; }
    nota("usbmux de version ", M.version == 2 ? "2" : "1"); if (conecta()) return 1;
    zpl *r = ld_pide(&L, ld_peticion("QueryType")); const char *ty = zpl_gs(r, "Type");
    if (!ty || strcmp(ty, "com.apple.mobile.lockdown")) { nota("el lockdownd no responde: ", L.err); zpl_free(r); return 1; } zpl_free(r);
    r = valor("UniqueDeviceID"); char id[64] = "iphone", ruta[120]; const char *u = zpl_gs(r, "Value");
    if (u) { int k = 0; for (; u[k] && k < 63; k++) id[k] = (u[k] >= '0' && u[k] <= '9') || (u[k] >= 'A' && u[k] <= 'Z') || (u[k] >= 'a' && u[k] <= 'z') || u[k] == '-' ? u[k] : '_'; id[k] = 0; } zpl_free(r);
    z_mkdir("/sys/ZUNZUN"); z_mkdir("/sys/ZUNZUN/IPHONE"); snprintf(ruta, sizeof ruta, "/sys/ZUNZUN/IPHONE/%s.plist", id);
    zpl *reg = lee_reg(ruta); if (reg && !zpl_get(reg, "EscrowBag")) { zpl_free(reg); reg = 0; }
    if (reg && !certs_ok(reg)) { nota("el registro guardado tiene fechas no validas: se empareja de nuevo", 0); zpl_free(reg); reg = 0; z_unlink(ruta); }
    if (reg) { nota("registro guardado encontrado", 0); int e = sesion(reg);
        if (e == IP_DENEGADO) { nota("el iPhone ya no reconoce este equipo: se empareja de nuevo", 0); zpl_free(reg); reg = 0; z_unlink(ruta); if (conecta()) return 1; }
        else if (e) return 1; }
    if (!reg) { if (empareja(ruta, &reg) || conecta() || sesion(reg)) return 1; }
    /* como hace usbmuxd en Linux: la sesion se cierra y el iPhone queda emparejado. Si la red del iPhone no llega a tener
       direccion, se vuelve a abrir la sesion y se mantiene mientras siga enchufado (se anota cual de las dos funciona). */
    ip_fin_sesion(&L); mux_cierra(&M);   /* como usbmuxd: la conexion con el lockdownd se cierra y el canal se sigue vaciando */
    if (W) pon("iPhone emparejado.", "Para compartir Internet, activa «Punto de acceso personal» en los Ajustes del iPhone.");
    if (red_ok(25)) { if (W) espera_mux(4000); vigila(); return 0; }
    nota("sin direccion con la sesion cerrada: se abre otra y se mantiene", 0);
    if (conecta() || sesion(reg)) return 1;
    if (red_ok(40)) nota("la direccion llego con la sesion abierta", 0); else nota("tampoco con la sesion abierta: mira las lineas usb-red", 0);
    vigila();   /* la sesion sigue abierta mientras el iPhone este enchufado */
    ip_fin_sesion(&L); mux_cierra(&M); return 0; }
