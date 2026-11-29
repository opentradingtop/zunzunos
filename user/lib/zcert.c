/* Crear certificados X.509 y guardar claves RSA en DER/PEM, escrito desde cero.
   Lo usa el emparejamiento del iPhone ("Confiar en este ordenador"): un certificado raiz propio, el del equipo
   y el del iPhone, todos firmados por la raiz. Ver docs/IPHONE.md. */
#include "zcert.h"
#ifdef ZC_HOST
#include <string.h>
#endif
/* ---------- Base64 y PEM ---------- */
static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
int zb64_enc(const u8 *in, int n, char *out, int wrap) {
    int o = 0, col = 0;
    for (int i = 0; i < n; i += 3) {
        u32 v = (u32)in[i] << 16 | (i + 1 < n ? in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);
        out[o++] = B64[v >> 18 & 63]; out[o++] = B64[v >> 12 & 63]; out[o++] = i + 1 < n ? B64[v >> 6 & 63] : '='; out[o++] = i + 2 < n ? B64[v & 63] : '=';
        if (wrap && (col += 4) >= wrap && i + 3 < n) { out[o++] = '\n'; col = 0; } }
    out[o] = 0; return o; }
int zb64_dec(const char *in, int n, u8 *out, int cap) {
    u32 v = 0; int bits = 0, o = 0, pad = 0;
    for (int i = 0; i < n; i++) {
        char c = in[i]; int x;
        if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
        if (c == '=') { pad++; continue; }
        if (pad) return -1;
        if (c >= 'A' && c <= 'Z') x = c - 'A'; else if (c >= 'a' && c <= 'z') x = c - 'a' + 26; else if (c >= '0' && c <= '9') x = c - '0' + 52;
        else if (c == '+' || c == '-') x = 62; else if (c == '/' || c == '_') x = 63; else return -1;
        v = v << 6 | x; bits += 6; if (bits >= 8) { bits -= 8; if (o >= cap) return -1; out[o++] = v >> bits; } }
    return o; }
int zpem_enc(const char *label, const u8 *der, int n, char *out) {
    int o = 0, ll = strlen(label);
    memcpy(out + o, "-----BEGIN ", 11); o += 11; memcpy(out + o, label, ll); o += ll; memcpy(out + o, "-----\n", 6); o += 6;
    o += zb64_enc(der, n, out + o, 64); out[o++] = '\n';
    memcpy(out + o, "-----END ", 9); o += 9; memcpy(out + o, label, ll); o += ll; memcpy(out + o, "-----\n", 6); o += 6; out[o] = 0; return o; }
static const char *find(const char *s, int n, const char *w) { int wl = strlen(w); for (int i = 0; i + wl <= n; i++) if (!memcmp(s + i, w, wl)) return s + i; return 0; }
int zpem_dec(const char *pem, int n, const char *label, u8 *out, int cap) {
    char b[80]; int bl = 0; const char *beg = "-----BEGIN "; memcpy(b, beg, 11); bl = 11; int ll = strlen(label); if (ll > 60) return -1; memcpy(b + bl, label, ll); bl += ll; memcpy(b + bl, "-----", 6);
    const char *s = find(pem, n, b); if (!s) return -1; s += strlen(b);
    const char *e = find(s, n - (s - pem), "-----END "); if (!e) return -1;
    return zb64_dec(s, e - s, out, cap); }
/* ---------- DER ---------- */
static int dlen(u8 *o, int n) { if (n < 128) { o[0] = n; return 1; } if (n < 256) { o[0] = 0x81; o[1] = n; return 2; } o[0] = 0x82; o[1] = n >> 8; o[2] = n; return 3; }
static int tlv(u8 *o, int tag, const u8 *c, int cl) { u8 h[4]; h[0] = tag; int hl = 1 + dlen(h + 1, cl); memmove(o + hl, c, cl); memcpy(o, h, hl); return hl + cl; }
static int der_uint(u8 *o, const u8 *b, int n) { while (n > 1 && !*b) { b++; n--; } u8 t[520]; int k = 0; if (b[0] & 0x80) t[k++] = 0; memcpy(t + k, b, n); return tlv(o, 0x02, t, k + n); }
static int rd(const u8 *p, int n, int *tag, const u8 **c, int *cl) {
    if (n < 2) return -1; *tag = p[0]; int l = p[1], h = 2;
    if (l & 0x80) { int k = l & 0x7f; if (k < 1 || k > 3 || n < 2 + k) return -1; l = 0; for (int i = 0; i < k; i++) l = l << 8 | p[2 + i]; h = 2 + k; }
    if (l > n - h) return -1; *c = p + h; *cl = l; return h + l; }
static const u8 E65537[3] = {1, 0, 1};
int zrsa_pub_der(const u8 *n, int nl, u8 *out) { u8 c[540]; int k = der_uint(c, n, nl); k += der_uint(c + k, E65537, 3); return tlv(out, 0x30, c, k); }
static void unz(const u8 **b, int *n) { while (*n > 1 && !**b) { (*b)++; (*n)--; } }
int zrsa_pub_parse(const u8 *der, int dl, const u8 **n, int *nl, const u8 **e, int *el) {
    int t, cl, k; const u8 *c; if (rd(der, dl, &t, &c, &cl) < 0 || t != 0x30) return -1;
    const u8 *x; int xl; if ((k = rd(c, cl, &t, &x, &xl)) < 0) return -1;
    if (t == 0x30) {   /* SubjectPublicKeyInfo: algoritmo y luego BIT STRING con la clave PKCS#1 */
        if (rd(c + k, cl - k, &t, &x, &xl) < 0 || t != 0x03 || xl < 2 || x[0]) return -1; return zrsa_pub_parse(x + 1, xl - 1, n, nl, e, el); }
    if (t != 0x02) return -1; *n = x; *nl = xl; unz(n, nl);
    if (rd(c + k, cl - k, &t, &x, &xl) < 0 || t != 0x02) return -1; *e = x; *el = xl; unz(e, el); return 0; }
int zrsa_priv_der(const zrsa *k, u8 *out) {
    u8 c[2400], z = 0; int o = der_uint(c, &z, 1);
    o += der_uint(c + o, k->n, k->nl); o += der_uint(c + o, E65537, 3); o += der_uint(c + o, k->d, k->nl);
    o += der_uint(c + o, k->p, k->pl); o += der_uint(c + o, k->q, k->pl); o += der_uint(c + o, k->dp, k->pl); o += der_uint(c + o, k->dq, k->pl); o += der_uint(c + o, k->qi, k->pl);
    return tlv(out, 0x30, c, o); }
static int put(u8 *d, int w, const u8 *s, int n) { unz(&s, &n); if (n > w) return -1; memset(d, 0, w - n); memcpy(d + w - n, s, n); return 0; }
int zrsa_priv_parse(const u8 *der, int dl, zrsa *k) {
    int t, cl, o = 0; const u8 *c, *v[9]; int vl[9]; if (rd(der, dl, &t, &c, &cl) < 0 || t != 0x30) return -1;
    for (int i = 0; i < 9; i++) { int r = rd(c + o, cl - o, &t, &v[i], &vl[i]); if (r < 0 || t != 0x02) return -1; o += r; }
    const u8 *n = v[1]; int nl = vl[1]; unz(&n, &nl); if (nl > 512 || nl < 64) return -1; k->nl = nl; k->pl = (nl + 1) / 2;
    if (put(k->n, k->nl, v[1], vl[1]) || put(k->d, k->nl, v[3], vl[3])) return -1;
    for (int i = 4; i < 9; i++) if (put(i == 4 ? k->p : i == 5 ? k->q : i == 6 ? k->dp : i == 7 ? k->dq : k->qi, k->pl, v[i], vl[i])) return -1;
    return 0; }
/* ---------- X.509 ---------- */
static const u8 OID_SHA256RSA[] = {0x06, 0x09, 0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x01, 0x0B, 0x05, 0x00};
static const u8 OID_RSA[] = {0x06, 0x09, 0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x01, 0x01, 0x05, 0x00};
static int fecha(u8 *o, const ztm *t, int anos) {
    int y = t->y + anos, d = t->d; if (t->mo == 2 && d == 29 && anos % 4) d = 28;
    char s[16]; int k = 0, g = y < 1950 || y >= 2050; int nums[6] = {g ? y / 100 : -1, y % 100, t->mo, d, t->h, t->mi}, i0 = g ? 0 : 1;
    for (int i = i0; i < 6; i++) { s[k++] = '0' + nums[i] / 10 % 10; s[k++] = '0' + nums[i] % 10; }
    s[k++] = '0' + t->s / 10 % 10; s[k++] = '0' + t->s % 10; s[k++] = 'Z';
    return tlv(o, g ? 0x18 : 0x17, (const u8 *)s, k); }
static int ext(u8 *o, const u8 *oid, int ol, int critical, const u8 *val, int vl) {
    u8 c[96]; int k = 0; memcpy(c, oid, ol); k = ol; if (critical) { c[k++] = 0x01; c[k++] = 0x01; c[k++] = 0xFF; }
    k += tlv(c + k, 0x04, val, vl); return tlv(o, 0x30, c, k); }
int zx509_make(u8 *out, int cap, const u8 *pub_n, int pub_nl, const zrsa *firma, int ca, const ztm *desde, int anos) {
    u8 tbs[1800], tmp[1200], pk[600]; int k = 0; const ztm *f = desde;
    if (f->y < 1950 || f->y > 9000 || f->mo < 1 || f->mo > 12 || f->d < 1 || f->d > 31 || f->h < 0 || f->h > 23 || f->mi < 0 || f->mi > 59 || f->s < 0 || f->s > 59) return -1;   /* fecha imposible */
    static const u8 ver[] = {0xA0, 0x03, 0x02, 0x01, 0x02}, serial[] = {0x02, 0x01, 0x00}, noname[] = {0x30, 0x00};
    memcpy(tbs + k, ver, 5); k += 5; memcpy(tbs + k, serial, 3); k += 3;
    k += tlv(tbs + k, 0x30, OID_SHA256RSA, sizeof OID_SHA256RSA);
    memcpy(tbs + k, noname, 2); k += 2;                                                            /* emisor: sin nombre */
    int t = fecha(tmp, desde, 0); t += fecha(tmp + t, desde, anos); k += tlv(tbs + k, 0x30, tmp, t);
    memcpy(tbs + k, noname, 2); k += 2;                                                            /* sujeto: sin nombre */
    int pl = zrsa_pub_der(pub_n, pub_nl, pk + 1); pk[0] = 0;                                       /* BIT STRING sin bits sobrantes */
    t = tlv(tmp, 0x30, OID_RSA, sizeof OID_RSA); t += tlv(tmp + t, 0x03, pk, pl + 1); k += tlv(tbs + k, 0x30, tmp, t);
    /* extensiones: basicConstraints, keyUsage (solo el del equipo y el del iPhone) e identificador de la clave
       (los 20 primeros bytes del SHA-256 de la clave, como permite el RFC 7093) */
    static const u8 BC[] = {0x06, 0x03, 0x55, 0x1D, 0x13}, KU[] = {0x06, 0x03, 0x55, 0x1D, 0x0F}, SKI[] = {0x06, 0x03, 0x55, 0x1D, 0x0E};
    static const u8 ca_t[] = {0x30, 0x03, 0x01, 0x01, 0xFF}, ca_f[] = {0x30, 0x00}, ku[] = {0x03, 0x02, 0x05, 0xA0};
    u8 h[32], ski[22]; zc_hash(256, pk + 1, pl, h); ski[0] = 0x04; ski[1] = 20; memcpy(ski + 2, h, 20);
    u8 ex[200]; int e = ext(ex, BC, 5, 1, ca ? ca_t : ca_f, ca ? 5 : 2);
    if (!ca) e += ext(ex + e, KU, 5, 1, ku, 4);
    e += ext(ex + e, SKI, 5, 0, ski, 22);
    t = tlv(tmp, 0x30, ex, e); k += tlv(tbs + k, 0xA3, tmp, t);
    int tl = tlv(tbs, 0x30, tbs, k);
    u8 sig[513]; zc_hash(256, tbs, tl, h); sig[0] = 0; int sl = rsa_sign_pkcs1(firma, 256, h, sig + 1); if (sl < 0) return -1;
    u8 c[2400]; memcpy(c, tbs, tl); int o = tl; o += tlv(c + o, 0x30, OID_SHA256RSA, sizeof OID_SHA256RSA); o += tlv(c + o, 0x03, sig, sl + 1);
    u8 hd[4]; int hl = 1 + dlen(hd + 1, o); if (hl + o > cap) return -1;
    return tlv(out, 0x30, c, o); }
