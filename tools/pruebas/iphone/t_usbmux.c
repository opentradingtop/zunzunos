/* usbmux propio en el Mac contra falso_usbmux.py (que lo pasa al iPhone real): version, conexion al lockdownd,
   sesion TLS con el registro ya emparejado, un dato protegido y cierre. Uso: t_usbmux PUERTO REGISTRO */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/random.h>
#include "../../../user/lib/zusbmux.h"
#include "../../../user/lib/ziphone.h"
static int escribe(void *io, const void *p, int n) { return send(*(int *)io, p, n, 0) == n ? n : -1; }
static int lee(void *io, void *p, int n, int ms) { struct pollfd f = {*(int *)io, POLLIN, 0}; int r = poll(&f, 1, ms); if (r <= 0) return r; r = recv(*(int *)io, p, n, 0); return r > 0 ? r : -1; }
static long rcv(void *m, void *d, long n, int ms) { return mux_recibe(m, d, n, ms); }
int main(int argc, char **argv) {
    u8 ent[32]; getentropy(ent, 32); zc_seed(ent, 32);
    struct addrinfo h = {0}, *res; h.ai_socktype = SOCK_STREAM; h.ai_family = AF_INET; getaddrinfo("127.0.0.1", argv[1], &h, &res);
    int s = socket(AF_INET, SOCK_STREAM, 0); if (connect(s, res->ai_addr, res->ai_addrlen)) { printf("sin falso iPhone\n"); return 1; }
    static zmux m; m.io = &s; m.escribe = escribe; m.lee = lee;
    if (mux_inicia(&m, 3000)) { printf("FALLO version: %s\n", m.err); return 1; } printf("usbmux version %d\n", m.version);
    if (mux_conecta(&m, 62078, 5000)) { printf("FALLO conexion: %s\n", m.err); return 1; } printf("conectado al lockdownd por usbmux\n");
    FILE *f = fopen(argv[2], "r"); static char b[64000]; int n = fread(b, 1, sizeof b, f); fclose(f); zpl *reg = zpl_parse(b, n);
    zld l = {0}; l.io = &m; l.snd = mux_envia; l.rcv = rcv;
    zpl *r = ld_pide(&l, ld_peticion("QueryType")); printf("QueryType: %s\n", zpl_gs(r, "Type") ? zpl_gs(r, "Type") : l.err); zpl_free(r);
    time_t tt = time(0); struct tm g; gmtime_r(&tt, &g); long now = (long)(g.tm_year + 1900) * 10000000000L + (g.tm_mon + 1) * 100000000L + g.tm_mday * 1000000L + g.tm_hour * 10000 + g.tm_min * 100 + g.tm_sec;
    if (ip_sesion(&l, reg, now)) { printf("FALLO sesion: %s\n", l.err); return 1; }
    int ok = 1; for (int i = 0; i < 5; i++) { zpl *q = ld_peticion("GetValue"); zpl_set(q, "Key", zpl_str("ActivationState")); r = ld_pide(&l, q); const char *v = zpl_gs(r, "Value"); if (!v) ok = 0; if (!i) printf("sesion %s; ActivationState = %s\n", l.tls->v12 ? "TLS 1.2" : "TLS 1.3", v ? v : l.err); zpl_free(r); }
    ip_fin_sesion(&l); mux_cierra(&m); printf("usbmux de ida y vuelta: %s\n", ok ? "ok" : "FALLO"); close(s); return !ok; }
