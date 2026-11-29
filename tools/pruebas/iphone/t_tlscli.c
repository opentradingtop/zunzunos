/* TLS propio con certificado de cliente en el Mac: openssl s_server -Verify 1 lo exige (TLS 1.3 y 1.2).
   Uso: t_tlscli DIR crea   (clave y certificado autofirmado -> DIR/cli.pem para -CAfile)
        t_tlscli DIR PUERTO  (se conecta con ese certificado y pide GET /) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/random.h>
#include "../../../user/lib/ztls.h"
#include "../../../user/lib/zcert.h"
static long snd(void *io, const void *d, long n) { return send(*(int *)io, d, n, 0); }
static long rcv(void *io, void *d, long n, int to) { struct timeval tv = {5, 0}; setsockopt(*(int *)io, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); return recv(*(int *)io, d, n, 0); }
static void *al(long n) { return malloc(n); }
int main(int argc, char **argv) {
    char p[600]; static zrsa k; static u8 der[2600]; int dl;
    if (!strcmp(argv[2], "crea")) {
        u8 ent[32]; getentropy(ent, 32); zc_seed(ent, 32); if (rsa_keygen(&k, 2048)) return 1;
        ztm t = {2026, 11, 27, 0, 0, 0}; dl = zx509_make(der, sizeof der, k.n, k.nl, &k, 0, &t, 2); char pem[8000];
        snprintf(p, sizeof p, "%s/cli.pem", argv[1]); FILE *f = fopen(p, "w"); fwrite(pem, 1, zpem_enc("CERTIFICATE", der, dl, pem), f); fclose(f);
        snprintf(p, sizeof p, "%s/cli.key", argv[1]); f = fopen(p, "w"); u8 kd[2400]; int kl = zrsa_priv_der(&k, kd); fwrite(pem, 1, zpem_enc("RSA PRIVATE KEY", kd, kl, pem), f); fclose(f); return 0; }
    char pem[8000]; snprintf(p, sizeof p, "%s/cli.pem", argv[1]); FILE *f = fopen(p, "r"); int pl = fread(pem, 1, sizeof pem, f); fclose(f); dl = zpem_dec(pem, pl, "CERTIFICATE", der, sizeof der);
    snprintf(p, sizeof p, "%s/cli.key", argv[1]); f = fopen(p, "r"); pl = fread(pem, 1, sizeof pem, f); fclose(f); u8 kd[2600]; int kl = zpem_dec(pem, pl, "RSA PRIVATE KEY", kd, sizeof kd); if (zrsa_priv_parse(kd, kl, &k)) return 1;
    struct addrinfo hints = {0}, *res; hints.ai_socktype = SOCK_STREAM; hints.ai_family = AF_INET; getaddrinfo("127.0.0.1", argv[2], &hints, &res);
    int s = socket(AF_INET, SOCK_STREAM, 0); if (connect(s, res->ai_addr, res->ai_addrlen)) { printf("sin conexion\n"); return 1; }
    static ztls t; t.io = &s; t.snd = snd; t.rcv = rcv; t.alloc = al; t.free_ = free; t.ccert = der; t.ccertl = dl; t.ckey = &k;
    if (tls_handshake(&t, "", 20261128000000L)) { printf("FALLO saludo: %s\n", t.err); return 1; }
    tls_write(&t, "GET / HTTP/1.0\r\n\r\n", 18); char buf[400]; long got = tls_read(&t, buf, 399); buf[got > 0 ? got : 0] = 0; char *e = strchr(buf, '\r'); if (e) *e = 0;
    int ok = !strncmp(buf, "HTTP/1.0 200", 12); printf("%s TLS 1.%d con certificado de cliente: %s\n", ok ? "ok" : "FALLO", t.v12 ? 2 : 3, buf); return !ok; }
