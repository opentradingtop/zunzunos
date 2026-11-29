/* Emparejar el iPhone desde el Mac con el codigo de ZunzunOS (ziphone, zcert, zplist, ztls). El usbmuxd de macOS solo
   hace de cable hasta el lockdownd del iPhone (puerto 62078). El registro, con claves privadas, queda en DIR/registro.plist
   (fuera del repositorio). Uso: t_emparejar DIR */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/random.h>
#include "../../../user/lib/ziphone.h"
static long snd(void *io, const void *d, long n) { return send(*(int *)io, d, n, 0); }
static long rcv(void *io, void *d, long n, int ms) { struct timeval tv = {ms / 1000, 0}; setsockopt(*(int *)io, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); return recv(*(int *)io, d, n, MSG_WAITALL); }
static int full(int s, void *d, int n) { return recv(s, d, n, MSG_WAITALL) == n ? 0 : -1; }
static zpl *mux(int s, zpl *q) {   /* mensaje plist al usbmuxd de macOS: cabecera de 16 bytes (longitud, version 1, tipo 8, etiqueta) */
    char *x; int n = zpl_xml(q, &x); zpl_free(q); unsigned h[4] = {16 + n, 1, 8, 1}; send(s, h, 16, 0); send(s, x, n, 0); free(x);
    if (full(s, h, 16)) return 0; char *b = malloc(h[0]); if (full(s, b, h[0] - 16)) return 0; zpl *r = zpl_parse(b, h[0] - 16); free(b); return r; }
static int abre(void) {
    int s = socket(AF_UNIX, SOCK_STREAM, 0); struct sockaddr_un a = {0}; a.sun_family = AF_UNIX; strcpy(a.sun_path, "/var/run/usbmuxd");
    if (connect(s, (void *)&a, sizeof a)) { printf("no hay usbmuxd\n"); exit(1); } return s; }
static int conecta(void) {
    int s = abre(); zpl *q = zpl_dict(); zpl_set(q, "MessageType", zpl_str("ListDevices")); zpl_set(q, "ClientVersionString", zpl_str("zz")); zpl_set(q, "ProgName", zpl_str("zz"));
    zpl *r = mux(s, q); close(s); long id = -1; zpl *l = zpl_get(r, "DeviceList");
    for (zpl *d = l ? l->hijo : 0; d; d = d->sig) { const char *ct = zpl_gs(zpl_get(d, "Properties"), "ConnectionType"); if (ct && !strcmp(ct, "USB")) id = zpl_get(d, "DeviceID")->i; }
    zpl_free(r); if (id < 0) { printf("no hay ningun iPhone por USB\n"); exit(1); }
    s = abre(); q = zpl_dict(); zpl_set(q, "MessageType", zpl_str("Connect")); zpl_set(q, "DeviceID", zpl_int(id)); zpl_set(q, "PortNumber", zpl_int(((62078 & 255) << 8) | (62078 >> 8)));
    zpl_set(q, "ClientVersionString", zpl_str("zz")); zpl_set(q, "ProgName", zpl_str("zz")); r = mux(s, q);
    zpl *num = zpl_get(r, "Number"); if (!num || num->i) { printf("el usbmuxd no conecta con el lockdownd\n"); exit(1); } zpl_free(r); return s; }
static char ruta[600];
static void guarda(zpl *reg) { char *x; int n = zpl_xml(reg, &x); FILE *f = fopen(ruta, "w"); fwrite(x, 1, n, f); fclose(f); chmod(ruta, 0600); free(x); }
int main(int argc, char **argv) {
    u8 ent[32]; getentropy(ent, 32); zc_seed(ent, 32); snprintf(ruta, sizeof ruta, "%s/registro.plist", argv[1]);
    time_t tt = time(0); struct tm g; gmtime_r(&tt, &g); ztm ahora = {g.tm_year + 1900, g.tm_mon + 1, g.tm_mday, g.tm_hour, g.tm_min, g.tm_sec};
    long now = (long)ahora.y * 10000000000L + ahora.mo * 100000000L + ahora.d * 1000000L + ahora.h * 10000 + ahora.mi * 100 + ahora.s;
    int s = conecta(); zld l = {0}; l.io = &s; l.snd = snd; l.rcv = rcv;
    zpl *r = ld_pide(&l, ld_peticion("QueryType")); const char *ty = zpl_gs(r, "Type"); printf("lockdownd: %s\n", ty ? ty : l.err); if (!ty) return 1; zpl_free(r);
    zpl *reg = 0; FILE *f = fopen(ruta, "r");
    if (f) { static char b[64000]; int n = fread(b, 1, sizeof b, f); fclose(f); reg = zpl_parse(b, n); printf("registro existente: %s\n", reg ? "leido" : "ROTO"); if (!reg) return 1; }
    else {
        zpl *q = ld_peticion("GetValue"); zpl_set(q, "Key", zpl_str("DevicePublicKey")); r = ld_pide(&l, q); zpl *pk = zpl_get(r, "Value");
        if (!pk || pk->t != ZPL_DATA) { printf("sin DevicePublicKey: %s\n", zpl_gs(r, "Error") ? zpl_gs(r, "Error") : l.err); return 1; }
        clock_t c0 = clock(); reg = ip_registro_nuevo(pk->b, pk->n, &ahora); zpl_free(r); if (!reg) { printf("no se pudo crear el registro\n"); return 1; }
        printf("registro nuevo: claves y certificados en %.1f s\n", (double)(clock() - c0) / CLOCKS_PER_SEC); guarda(reg); }
    if (!zpl_get(reg, "EscrowBag")) {
        int avisado = -9;
        for (int i = 0; i < 300; i++) {
            int e = ip_emparejar(&l, reg);
            if (e == IP_OK) { printf("EMPAREJADO: el iPhone confia en este registro\n"); guarda(reg); break; }
            if (e == IP_DENEGADO) { printf("el iPhone dice: No confiar\n"); return 3; }
            if (e == IP_ERROR && !strstr(l.err, "dice")) { close(s); s = conecta(); continue; }   /* conexion cortada: otra */
            if (e == IP_ERROR) { printf("FALLO: %s\n", l.err); return 1; }
            if (e != avisado) { printf(e == IP_ESPERA ? "ESPERANDO: en el iPhone pulsa \"Confiar\" y escribe tu codigo\n" : "BLOQUEADO: desbloquea el iPhone\n"); fflush(stdout); avisado = e; }
            sleep(2); if (e == IP_BLOQUEADO) { close(s); s = conecta(); } }   /* bloqueado: preguntar por una conexion nueva */
        if (!zpl_get(reg, "EscrowBag")) { printf("se acabo el tiempo sin respuesta\n"); return 2; } }
    int e = ip_sesion(&l, reg, now); if (e) { printf("FALLO sesion: %s\n", l.err); return 1; }
    printf("sesion abierta: %s\n", l.tls ? (l.tls->v12 ? "cifrada con TLS 1.2" : "cifrada con TLS 1.3") : "sin cifrar");
    zpl *q = ld_peticion("GetValue"); zpl_set(q, "Key", zpl_str("ActivationState")); r = ld_pide(&l, q);
    printf("dato protegido (ActivationState) dentro de la sesion: %s\n", zpl_gs(r, "Value") ? zpl_gs(r, "Value") : zpl_gs(r, "Error") ? zpl_gs(r, "Error") : l.err); zpl_free(r);
    ip_fin_sesion(&l); close(s); zpl_free(reg); return 0; }
