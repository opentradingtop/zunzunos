/* Cifrado del escritorio remoto: el saludo Noise XX (patron publicado por Trevor Perrin, "The Noise Protocol
   Framework", rev. 34) con X25519, AES-256-GCM y SHA-256, escrito aqui con las primitivas de zcrypto.
     -> e
     <- e, ee, s, es
     -> s, se
   Los dos lados terminan con dos claves de transporte (una por sentido) y la huella h de la sesion, que liga la
   prueba de la contrasena a esta conexion. Cada lado tiene una clave fija (s): la del anfitrion da su numero
   de 9 cifras (zzr_id_of), y el visor la recuerda para avisar si cambia. */
#define ZN_NAME "Noise_XX_25519_AESGCM_SHA256"

static void nx_sha(const u8 *a, long an, const u8 *b, long bn, u8 *out) { zsha256 c; sha256_init(&c); sha256_up(&c, a, an); if (bn) sha256_up(&c, b, bn); sha256_end(&c, out); }
static void mix_hash(zhs_t *hs, const u8 *d, long n) { nx_sha(hs->h, 32, d, n, hs->h); }
static void nx_hkdf2(const u8 *ck, const u8 *ikm, int il, u8 *o1, u8 *o2) {
    u8 t[32], b[33]; zc_hmac(256, ck, 32, ikm, il, t); b[0] = 1; zc_hmac(256, t, 32, b, 1, o1);
    memcpy(b, o1, 32); b[32] = 2; zc_hmac(256, t, 32, b, 33, o2); memset(t, 0, 32); }
static void cs_set(zcs_t *c, const u8 *k) { memcpy(c->k, k, 32); c->n = 0; c->has = 1; gcm_init(&c->g, k, 32); }
static void nx_iv(u64 n, u8 *iv) { memset(iv, 0, 4); zp64(iv + 4, n); }
static long cs_enc(zcs_t *c, const u8 *ad, int al, const u8 *in, long n, u8 *out) {
    if (!c->has) { memmove(out, in, n); return n; }
    u8 iv[12]; nx_iv(c->n++, iv); gcm_seal(&c->g, iv, ad, al, in, n, out, out + n); return n + 16; }
static long cs_dec(zcs_t *c, const u8 *ad, int al, const u8 *in, long n, u8 *out) {
    if (!c->has) { memmove(out, in, n); return n; }
    if (n < 16) return -1; u8 iv[12]; nx_iv(c->n, iv); if (gcm_open(&c->g, iv, ad, al, in, n - 16, out, in + n - 16)) return -1; c->n++; return n - 16; }
static void mix_key(zhs_t *hs, const u8 *ikm) { u8 k[32]; nx_hkdf2(hs->ck, ikm, 32, hs->ck, k); cs_set(&hs->cs, k); memset(k, 0, 32); }
static long enc_hash(zhs_t *hs, const u8 *in, long n, u8 *out) { long r = cs_enc(&hs->cs, hs->h, 32, in, n, out); mix_hash(hs, out, r); return r; }
static long dec_hash(zhs_t *hs, const u8 *in, long n, u8 *out) { u8 h0[32]; memcpy(h0, hs->h, 32); mix_hash(hs, in, n); long r = cs_dec(&hs->cs, h0, 32, in, n, out); return r; }
static void nx_dh(const u8 *priv, const u8 *pub, u8 *out) { x25519(out, priv, pub); }

void nx_keypair(u8 *priv, u8 *pub) { zc_random(priv, 32); priv[0] &= 248; priv[31] = (priv[31] & 127) | 64; x25519_base(pub, priv); }
void nx_init(zhs_t *hs, int initiator, const u8 *s_priv, const u8 *s_pub) {
    memset(hs, 0, sizeof *hs); hs->initiator = initiator; memcpy(hs->h, ZN_NAME, sizeof ZN_NAME - 1); memcpy(hs->ck, hs->h, 32);
    mix_hash(hs, (const u8 *)"ZZREMOTO1", 9);   /* prologo */
    memcpy(hs->s_priv, s_priv, 32); memcpy(hs->s_pub, s_pub, 32); }

/* 1: -> e */
long nx_write1(zhs_t *hs, const u8 *pl, long pn, u8 *out) {
    nx_keypair(hs->e_priv, hs->e_pub); memcpy(out, hs->e_pub, 32); mix_hash(hs, hs->e_pub, 32); return 32 + enc_hash(hs, pl, pn, out + 32); }
long nx_read1(zhs_t *hs, const u8 *in, long n, u8 *pl, long cap) {
    if (n < 32 || n - 32 > cap) return -1; memcpy(hs->re, in, 32); mix_hash(hs, hs->re, 32); return dec_hash(hs, in + 32, n - 32, pl); }
/* 2: <- e, ee, s, es */
long nx_write2(zhs_t *hs, const u8 *pl, long pn, u8 *out) {
    u8 k[32]; nx_keypair(hs->e_priv, hs->e_pub); memcpy(out, hs->e_pub, 32); mix_hash(hs, hs->e_pub, 32);
    nx_dh(hs->e_priv, hs->re, k); mix_key(hs, k); long o = 32; o += enc_hash(hs, hs->s_pub, 32, out + o);
    nx_dh(hs->s_priv, hs->re, k); mix_key(hs, k); memset(k, 0, 32); return o + enc_hash(hs, pl, pn, out + o); }
long nx_read2(zhs_t *hs, const u8 *in, long n, u8 *pl, long cap) {
    if (n < 32 + 48 || n - 80 - 16 > cap) return -1; u8 k[32]; memcpy(hs->re, in, 32); mix_hash(hs, hs->re, 32);
    nx_dh(hs->e_priv, hs->re, k); mix_key(hs, k); u8 tmp[48]; if (dec_hash(hs, in + 32, 48, tmp) != 32) return -1; memcpy(hs->rs, tmp, 32);
    nx_dh(hs->e_priv, hs->rs, k); mix_key(hs, k); memset(k, 0, 32); return dec_hash(hs, in + 80, n - 80, pl); }
/* 3: -> s, se */
long nx_write3(zhs_t *hs, const u8 *pl, long pn, u8 *out) {
    u8 k[32]; long o = enc_hash(hs, hs->s_pub, 32, out); nx_dh(hs->s_priv, hs->re, k); mix_key(hs, k); memset(k, 0, 32); return o + enc_hash(hs, pl, pn, out + o); }
long nx_read3(zhs_t *hs, const u8 *in, long n, u8 *pl, long cap) {
    if (n < 48 || n - 48 - 16 > cap) return -1; u8 k[32], tmp[48]; if (dec_hash(hs, in, 48, tmp) != 32) return -1; memcpy(hs->rs, tmp, 32);
    nx_dh(hs->e_priv, hs->rs, k); mix_key(hs, k); memset(k, 0, 32); return dec_hash(hs, in + 48, n - 48, pl); }
void nx_split(zhs_t *hs, zcs_t *tx, zcs_t *rx) {
    u8 k1[32], k2[32]; nx_hkdf2(hs->ck, (const u8 *)"", 0, k1, k2);
    memset(tx, 0, sizeof *tx); memset(rx, 0, sizeof *rx);
    if (hs->initiator) { cs_set(tx, k1); cs_set(rx, k2); } else { cs_set(tx, k2); cs_set(rx, k1); }
    memset(k1, 0, 32); memset(k2, 0, 32); memset(hs->e_priv, 0, 32); memset(hs->s_priv, 0, 32); }
long nx_seal(zcs_t *c, const u8 *in, long n, u8 *out) { return cs_enc(c, 0, 0, in, n, out); }
long nx_open(zcs_t *c, const u8 *in, long n, u8 *out) { return cs_dec(c, 0, 0, in, n, out); }

u32 zzr_id_of(const u8 *pub) { u8 h[32]; nx_sha((const u8 *)"zzremoto id", 11, pub, 32, h); u64 v = 0; for (int i = 0; i < 8; i++) v = v << 8 | h[i]; return (u32)(v % 900000000u) + 100000000u; }
void zzr_fmt_id(u32 id, char *o) { snprintf(o, 16, "%03u %03u %03u", id / 1000000, id / 1000 % 1000, id % 1000); }
/* PBKDF2-HMAC-SHA256 (RFC 8018) de un bloque, con los estados de las dos rondas de HMAC calculados una sola vez */
void zzr_pbkdf2(const char *pass, const u8 *salt, int sl, int iters, u8 *key) {
    u8 kb[64], pad[64], u[32]; int pl = strlen(pass); memset(kb, 0, 64);
    if (pl > 64) nx_sha((const u8 *)pass, pl, 0, 0, kb); else memcpy(kb, pass, pl);
    zsha256 in0, out0, c; sha256_init(&in0); for (int i = 0; i < 64; i++) pad[i] = kb[i] ^ 0x36; sha256_up(&in0, pad, 64);
    sha256_init(&out0); for (int i = 0; i < 64; i++) pad[i] = kb[i] ^ 0x5c; sha256_up(&out0, pad, 64);
    u8 one[4] = {0, 0, 0, 1}; c = in0; sha256_up(&c, salt, sl); sha256_up(&c, one, 4); sha256_end(&c, u); c = out0; sha256_up(&c, u, 32); sha256_end(&c, u); memcpy(key, u, 32);
    for (int it = 1; it < iters; it++) { c = in0; sha256_up(&c, u, 32); sha256_end(&c, u); c = out0; sha256_up(&c, u, 32); sha256_end(&c, u); for (int i = 0; i < 32; i++) key[i] ^= u[i]; }
    memset(kb, 0, 64); memset(pad, 0, 64); memset(u, 0, 32); }
void zzr_pass_key(const char *pass, const u8 *host_pub, u8 *key) { zzr_pbkdf2(pass, host_pub, 32, 20000, key); }
void zzr_proof(const u8 *key, const u8 *hash, u8 *out) { u8 m[40]; memcpy(m, "zzr auth", 8); memcpy(m + 8, hash, 32); zc_hmac(256, key, 32, m, 40, out); }
