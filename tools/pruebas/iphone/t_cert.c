/* Certificados propios en el Mac: raiz, equipo e "iPhone" (otra clave), como en el emparejamiento de Apple.
   Deja PEM en DIR para que openssl verifique la cadena. Uso: t_cert DIR */
#include <stdio.h>
#include <stdlib.h>
#include <sys/random.h>
#include "../../../user/lib/zcert.h"
static char dir[512];
static void guarda(const char *nm, const char *label, const u8 *der, int n) { char p[700], pem[8000]; snprintf(p, sizeof p, "%s/%s", dir, nm); int l = zpem_enc(label, der, n, pem); FILE *f = fopen(p, "w"); fwrite(pem, 1, l, f); fclose(f); }
int main(int argc, char **argv) {
    snprintf(dir, sizeof dir, "%s", argv[1]); u8 ent[32]; getentropy(ent, 32); zc_seed(ent, 32);
    static zrsa raiz, equipo, movil, otra; int bad = 0;
    if (rsa_keygen(&raiz, 2048) || rsa_keygen(&equipo, 2048) || rsa_keygen(&movil, 2048)) { printf("claves: FALLO\n"); return 1; }
    ztm t = {2026, 11, 28, 19, 30, 5}; u8 c[2600]; int n;
    n = zx509_make(c, sizeof c, raiz.n, raiz.nl, &raiz, 1, &t, 10); if (n < 0) bad = 1; guarda("raiz.pem", "CERTIFICATE", c, n);
    n = zx509_make(c, sizeof c, equipo.n, equipo.nl, &raiz, 0, &t, 10); if (n < 0) bad = 1; guarda("equipo.pem", "CERTIFICATE", c, n);
    /* el iPhone da su clave publica en PEM "RSA PUBLIC KEY": ida y vuelta por zrsa_pub_der/zpem/zrsa_pub_parse */
    u8 pd[600]; int pl = zrsa_pub_der(movil.n, movil.nl, pd); char pem[2000]; int ml = zpem_enc("RSA PUBLIC KEY", pd, pl, pem);
    u8 back[600]; int bl = zpem_dec(pem, ml, "RSA PUBLIC KEY", back, sizeof back); const u8 *mn = movil.n, *me = 0; int mnl = movil.nl, mel = 0;
    if (bl != pl || zrsa_pub_parse(back, bl, &mn, &mnl, &me, &mel) || mnl != movil.nl || memcmp(mn, movil.n, mnl) || mel != 3) { printf("clave publica PEM: FALLO\n"); bad = 1; }
    guarda("movil_pub.pem", "RSA PUBLIC KEY", pd, pl);
    n = zx509_make(c, sizeof c, mn, mnl, &raiz, 0, &(ztm){2048, 2, 29, 0, 0, 0}, 3); if (n < 0) bad = 1; guarda("movil_2048.pem", "CERTIFICATE", c, n);
    n = zx509_make(c, sizeof c, mn, mnl, &raiz, 0, &t, 10); if (n < 0) bad = 1; guarda("movil.pem", "CERTIFICATE", c, n);
    /* la fecha revuelta de la version 2.10 ({segundo, minuto, hora, dia, mes, ano} leido al reves) no debe salir nunca */
    if (zx509_make(c, sizeof c, mn, mnl, &raiz, 0, &(ztm){24, 24, 17, 29, 11, 2026}, 10) >= 0) { printf("fecha imposible aceptada: FALLO\n"); bad = 1; }
    /* clave privada PKCS#1 en PEM: ida y vuelta */
    u8 kd[2400]; int kl = zrsa_priv_der(&equipo, kd); guarda("equipo_clave.pem", "RSA PRIVATE KEY", kd, kl);
    if (zrsa_priv_parse(kd, kl, &otra) || otra.nl != equipo.nl || memcmp(&otra, &equipo, sizeof otra)) { printf("clave privada PKCS#1: FALLO\n"); bad = 1; }
    /* Base64 con todos los restos de longitud */
    for (int len = 0; len < 40; len++) { u8 x[40], y[40]; char s[80]; for (int i = 0; i < len; i++) x[i] = i * 37 + len; int sl = zb64_enc(x, len, s, 0); if (zb64_dec(s, sl, y, 40) != len || memcmp(x, y, len)) { printf("base64 %d: FALLO\n", len); bad = 1; } }
    if (zb64_dec("ab$c", 4, (u8 *)pem, 10) >= 0) { printf("base64 malo aceptado\n"); bad = 1; }
    printf("certificados y claves propios: %s\n", bad ? "FALLO" : "ok"); return bad; }
