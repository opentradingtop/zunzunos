/* Crear certificados X.509 y guardar claves RSA (DER y PEM): emparejar el iPhone y certificado de cliente en TLS */
#pragma once
#include "zcrypto.h"
int zb64_enc(const u8 *in, int n, char *out, int wrap);       /* wrap: 64 para PEM, 0 en una linea; devuelve la longitud */
int zb64_dec(const char *in, int n, u8 *out, int cap);        /* salta espacios y saltos de linea; -1 si no es Base64 */
int zpem_enc(const char *label, const u8 *der, int n, char *out); /* "-----BEGIN label-----\n...\n-----END label-----\n" */
int zpem_dec(const char *pem, int n, const char *label, u8 *out, int cap); /* primer bloque con esa etiqueta; -1 si no hay */
int zrsa_pub_der(const u8 *n, int nl, u8 *out);               /* RSAPublicKey (PKCS#1) con e = 65537 */
int zrsa_pub_parse(const u8 *der, int dl, const u8 **n, int *nl, const u8 **e, int *el); /* PKCS#1 o SubjectPublicKeyInfo */
int zrsa_priv_der(const zrsa *k, u8 *out);                    /* RSAPrivateKey (PKCS#1) */
int zrsa_priv_parse(const u8 *der, int dl, zrsa *k);
typedef struct { int y, mo, d, h, mi, s; } ztm;
/* X.509 v3 sin nombres, numero de serie 0, firmado con SHA-256 por 'firma' (si es el propio, autofirmado).
   ca = 1: CA:TRUE; ca = 0: CA:FALSE con usos firma y cifrado de claves. Devuelve los bytes DER, -1 si no cabe. */
int zx509_make(u8 *out, int cap, const u8 *pub_n, int pub_nl, const zrsa *firma, int ca, const ztm *desde, int anos);
