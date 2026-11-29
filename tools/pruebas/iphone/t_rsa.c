/* RSA propio en el Mac: genera claves, firma PKCS#1 v1.5 y PSS, y deja todo en hex para que openssl lo compruebe.
   Uso: t_rsa DIR BITS */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <sys/random.h>
#include "../../../user/lib/zcrypto.h"
static void hexf(FILE *f, const char *k, const u8 *b, int n) { fprintf(f, "%s=", k); for (int i = 0; i < n; i++) fprintf(f, "%02x", b[i]); fprintf(f, "\n"); }
int main(int argc, char **argv) {
    u8 ent[32]; getentropy(ent, 32); zc_seed(ent, 32);
    int bits = argc > 2 ? atoi(argv[2]) : 2048; static zrsa k; char p[512];
    clock_t t0 = clock(); if (rsa_keygen(&k, bits)) { printf("rsa_keygen: FALLO\n"); return 1; }
    printf("clave de %d bits en %.2f s\n", bits, (double)(clock() - t0) / CLOCKS_PER_SEC);
    snprintf(p, sizeof p, "%s/clave.txt", argv[1]); FILE *f = fopen(p, "w");
    hexf(f, "n", k.n, k.nl); hexf(f, "d", k.d, k.nl); hexf(f, "p", k.p, k.pl); hexf(f, "q", k.q, k.pl); hexf(f, "dp", k.dp, k.pl); hexf(f, "dq", k.dq, k.pl); hexf(f, "qi", k.qi, k.pl);
    const char *msg = "ZunzunOS empareja el iPhone"; u8 h[32], s[512]; static const u8 E[3] = {1, 0, 1}; int bad = 0;
    zc_hash(256, msg, 27, h);
    if (rsa_sign_pkcs1(&k, 256, h, s) != k.nl || rsa_verify_pkcs1(k.n, k.nl, E, 3, s, k.nl, 256, h)) bad = 1; hexf(f, "pkcs1", s, k.nl);
    if (rsa_sign_pss(&k, 256, h, s) != k.nl || rsa_verify_pss(k.n, k.nl, E, 3, s, k.nl, 256, h)) bad = 1; hexf(f, "pss", s, k.nl);
    s[5] ^= 1; if (!rsa_verify_pss(k.n, k.nl, E, 3, s, k.nl, 256, h)) bad = 1;
    fclose(f); printf("firmas propias: %s\n", bad ? "FALLO" : "ok"); return bad; }
