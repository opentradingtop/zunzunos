/* iPhone: emparejamiento ("Confiar en este ordenador") y sesion con su lockdownd, escrito desde cero.
   Mensajes: 4 bytes de longitud (big endian) + plist XML. Ver docs/IPHONE.md. */
#include "ziphone.h"
static void error(zld *l, const char *a, const char *b) {
    int k = 0; for (; a && *a && k < 126; a++) l->err[k++] = *a; for (; b && *b && k < 126; b++) l->err[k++] = *b; l->err[k] = 0; }
static int envia(zld *l, const void *d, long n) {
    if (l->tls) return tls_write(l->tls, d, n) == n ? 0 : -1;
    const u8 *p = d; while (n > 0) { long r = l->snd(l->io, p, n); if (r <= 0) return -1; p += r; n -= r; } return 0; }
static int recibe(zld *l, void *d, long n) {
    u8 *p = d; while (n > 0) { long r = l->tls ? tls_read(l->tls, p, n) : l->rcv(l->io, p, n, 20000); if (r <= 0) return -1; p += r; n -= r; } return 0; }
zpl *ld_peticion(const char *req) { zpl *d = zpl_dict(); zpl_set(d, "Label", zpl_str("ZunzunOS")); zpl_set(d, "Request", zpl_str(req)); return d; }
zpl *ld_pide(zld *l, zpl *req) {
    char *x; int n = zpl_xml(req, &x); zpl_free(req); if (n < 0) { error(l, "sin memoria", 0); return 0; }
    u8 h[4] = {(u8)(n >> 24), (u8)(n >> 16), (u8)(n >> 8), (u8)n}; int mal = envia(l, h, 4) || envia(l, x, n); free(x);
    if (mal) { error(l, "no se pudo enviar al iPhone", 0); return 0; }
    if (recibe(l, h, 4)) { error(l, "el iPhone no contesta", 0); return 0; }
    u32 m = (u32)h[0] << 24 | h[1] << 16 | h[2] << 8 | h[3]; if (!m || m > (4u << 20)) { error(l, "respuesta del iPhone no valida", 0); return 0; }
    char *b = malloc(m); if (!b) { error(l, "sin memoria", 0); return 0; }
    if (recibe(l, b, m)) { free(b); error(l, "el iPhone corto la respuesta", 0); return 0; }
    zpl *r = zpl_parse(b, m); free(b); if (!r) error(l, "respuesta del iPhone no valida", 0); return r; }
/* UUID version 4 en mayusculas, como los de Apple */
static void uuid(char *o) {
    u8 b[16]; zc_random(b, 16); b[6] = (b[6] & 0x0F) | 0x40; b[8] = (b[8] & 0x3F) | 0x80; static const char hx[] = "0123456789ABCDEF"; int k = 0;
    for (int i = 0; i < 16; i++) { if (i == 4 || i == 6 || i == 8 || i == 10) o[k++] = '-'; o[k++] = hx[b[i] >> 4]; o[k++] = hx[b[i] & 15]; } o[k] = 0; }
static void pon_pem(zpl *r, const char *k, const char *label, const u8 *der, int n, char *tmp) { int l = zpem_enc(label, der, n, tmp); zpl_set(r, k, zpl_data(tmp, l)); }
zpl *ip_registro_nuevo(const u8 *pem, int pl, const ztm *ahora) {
    u8 der[700]; int dl = zpem_dec((const char *)pem, pl, "RSA PUBLIC KEY", der, sizeof der); if (dl < 0) dl = zpem_dec((const char *)pem, pl, "PUBLIC KEY", der, sizeof der);
    const u8 *n, *e; int nl, el; if (dl < 0 || zrsa_pub_parse(der, dl, &n, &nl, &e, &el) || el != 3 || e[0] != 1 || e[1] || e[2] != 1) return 0;
    zrsa *raiz = malloc(sizeof(zrsa)), *eq = malloc(sizeof(zrsa)); u8 *c = malloc(2600); char *t = malloc(8000); zpl *r = 0;
    if (!raiz || !eq || !c || !t || rsa_keygen(raiz, 2048) || rsa_keygen(eq, 2048)) goto fin;
    r = zpl_dict(); int cl;
    if ((cl = zx509_make(c, 2600, n, nl, raiz, 0, ahora, 10)) < 0) goto mal; pon_pem(r, "DeviceCertificate", "CERTIFICATE", c, cl, t);
    if ((cl = zx509_make(c, 2600, eq->n, eq->nl, raiz, 0, ahora, 10)) < 0) goto mal; pon_pem(r, "HostCertificate", "CERTIFICATE", c, cl, t);
    if ((cl = zx509_make(c, 2600, raiz->n, raiz->nl, raiz, 1, ahora, 10)) < 0) goto mal; pon_pem(r, "RootCertificate", "CERTIFICATE", c, cl, t);
    cl = zrsa_priv_der(eq, c); pon_pem(r, "HostPrivateKey", "RSA PRIVATE KEY", c, cl, t);
    cl = zrsa_priv_der(raiz, c); pon_pem(r, "RootPrivateKey", "RSA PRIVATE KEY", c, cl, t);
    char id[40]; uuid(id); zpl_set(r, "HostID", zpl_str(id)); uuid(id); zpl_set(r, "SystemBUID", zpl_str(id));
    goto fin;
mal: zpl_free(r); r = 0;
fin: if (raiz) { memset(raiz, 0, sizeof *raiz); free(raiz); } if (eq) { memset(eq, 0, sizeof *eq); free(eq); } if (c) { memset(c, 0, 2600); free(c); } if (t) { memset(t, 0, 8000); free(t); }
    return r; }
static zpl *copia(const zpl *v) {
    if (!v) return 0;
    switch (v->t) { case ZPL_DATA: return zpl_data(v->b, v->n); case ZPL_STR: return zpl_str(v->s); case ZPL_INT: return zpl_int(v->i); case ZPL_BOOL: return zpl_bool(v->i); }
    return 0; }
int ip_emparejar(zld *l, zpl *reg) {
    static const char *const K[] = {"DeviceCertificate", "HostCertificate", "RootCertificate", "HostID", "SystemBUID"};
    zpl *pr = zpl_dict(); for (int i = 0; i < 5; i++) { zpl *v = copia(zpl_get(reg, K[i])); if (!v) { zpl_free(pr); error(l, "registro incompleto: ", K[i]); return IP_ERROR; } zpl_set(pr, K[i], v); }
    zpl *q = ld_peticion("Pair"); zpl_set(q, "PairRecord", pr); zpl_set(q, "ProtocolVersion", zpl_str("2"));
    zpl_set(q, "PairingOptions", zpl_set(zpl_dict(), "ExtendedPairingErrors", zpl_bool(1)));
    zpl *r = ld_pide(l, q); if (!r) return IP_ERROR;
    const char *e = zpl_gs(r, "Error"); int res = IP_OK;
    if (!e) { zpl *eb = zpl_get(r, "EscrowBag"); if (eb && eb->t == ZPL_DATA) zpl_set(reg, "EscrowBag", zpl_data(eb->b, eb->n));
        zpl *w = zpl_get(r, "WiFiMACAddress"); if (w && w->t == ZPL_STR) zpl_set(reg, "WiFiMACAddress", zpl_str(w->s)); }
    else if (!strcmp(e, "PairingDialogResponsePending")) res = IP_ESPERA;
    else if (!strcmp(e, "UserDeniedPairing")) res = IP_DENEGADO;
    else if (!strcmp(e, "PasswordProtected")) res = IP_BLOQUEADO;
    else { res = IP_ERROR; error(l, "el iPhone dice: ", e); }
    zpl_free(r); return res; }
static void *al(long n) { return malloc(n); }
int ip_sesion(zld *l, zpl *reg, long ahora) {
    const char *hid = zpl_gs(reg, "HostID"), *bid = zpl_gs(reg, "SystemBUID"); if (!hid || !bid) { error(l, "registro sin HostID", 0); return IP_ERROR; }
    zpl *q = ld_peticion("StartSession"); zpl_set(q, "HostID", zpl_str(hid)); zpl_set(q, "SystemBUID", zpl_str(bid));
    zpl *r = ld_pide(l, q); if (!r) return IP_ERROR;
    const char *e = zpl_gs(r, "Error"); if (e) { error(l, "el iPhone no abre la sesion: ", e); zpl_free(r); return !strcmp(e, "InvalidHostID") ? IP_DENEGADO : IP_ERROR; }
    const char *sid = zpl_gs(r, "SessionID"); int k = 0; if (sid) for (; sid[k] && k < 79; k++) l->sesion[k] = sid[k]; l->sesion[k] = 0;
    zpl *ssl = zpl_get(r, "EnableSessionSSL"); int cifra = ssl && ssl->t == ZPL_BOOL && ssl->i; zpl_free(r);
    if (!cifra) return IP_OK;
    /* TLS sobre la misma conexion: el equipo se identifica con su certificado y su clave del registro */
    zpl *hc = zpl_get(reg, "HostCertificate"), *hk = zpl_get(reg, "HostPrivateKey"); if (!hc || !hk || hc->t != ZPL_DATA || hk->t != ZPL_DATA) { error(l, "registro sin certificado del equipo", 0); return IP_ERROR; }
    ztls *t = calloc(1, sizeof(ztls)); u8 *cd = malloc(2600), *kd = malloc(2600); zrsa *key = malloc(sizeof(zrsa)); int cl, kl;
    if (!t || !cd || !kd || !key || (cl = zpem_dec((const char *)hc->b, hc->n, "CERTIFICATE", cd, 2600)) < 0 || (kl = zpem_dec((const char *)hk->b, hk->n, "RSA PRIVATE KEY", kd, 2600)) < 0 || zrsa_priv_parse(kd, kl, key)) {
        free(t); free(cd); free(kd); free(key); error(l, "certificado del equipo no valido", 0); return IP_ERROR; }
    memset(kd, 0, 2600); free(kd);
    t->io = l->io; t->snd = l->snd; t->rcv = l->rcv; t->alloc = al; t->free_ = free; t->ccert = cd; t->ccertl = cl; t->ckey = key;
    if (tls_handshake(t, "", ahora)) { error(l, "TLS con el iPhone: ", t->err); memset(key, 0, sizeof *key); free(key); free(cd); free(t); return IP_ERROR; }
    l->tls = t; return IP_OK; }
void ip_fin_sesion(zld *l) {
    if (l->sesion[0]) { zpl *q = ld_peticion("StopSession"); zpl_set(q, "SessionID", zpl_str(l->sesion)); zpl *r = ld_pide(l, q); zpl_free(r); l->sesion[0] = 0; }
    if (l->tls) { ztls *t = l->tls; l->tls = 0; if (t->ckey) { memset((void *)t->ckey, 0, sizeof(zrsa)); free((void *)t->ckey); } free((void *)t->ccert); free(t); } }
