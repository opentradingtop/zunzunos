/* Escritorio remoto: lo que comparten el anfitrion (el equipo controlado) y el visor (el que controla):
   conexion cifrada, identidad, equipos conocidos, descubrimiento en la red local, rele, portapapeles y archivos. */
#define ALFA "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"   /* contrasenas de un solo uso: sin 0/O ni 1/I */
#define CHUNK 65536
#define CLIP_AUTO (256L << 20)                    /* archivos copiados: hasta aqui pasan solos; mas, se pregunta */

static void lk(volatile int *l) { while (__sync_lock_test_and_set(l, 1)) z_yield(); }
static void ulk(volatile int *l) { __sync_lock_release(l); }
static void th_end(void) { SC1(120, 0); for (;;) z_sleep(1000); }   /* terminar solo este hilo */
static void hexs(const u8 *b, int n, char *o) { for (int i = 0; i < n; i++) snprintf(o + i * 2, 3, "%02x", b[i]); }
static int unhex(const char *s, u8 *o, int n) { for (int i = 0; i < n; i++) { int v = 0; for (int k = 0; k < 2; k++) { char c = s[i * 2 + k]; int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; if (d < 0) return -1; v = v * 16 + d; } o[i] = v; } return 0; }
static u64 atou(const char *s) { u64 v = 0; while (*s >= '0' && *s <= '9') v = v * 10 + (u64)(*s++ - '0'); return v; }
static int ct_eq(const u8 *a, const u8 *b, int n) { u8 d = 0; for (int i = 0; i < n; i++) d |= a[i] ^ b[i]; return !d; }
static const char *kv(const char *t, const char *k, char *o, int cap) {   /* "clave=valor" en un texto de lineas */
    o[0] = 0; if (!t) return o; int l = strlen(k);
    for (const char *p = t; *p; ) { if (!strncmp(p, k, l) && p[l] == '=') { p += l + 1; int i = 0; while (*p && *p != '\n' && i < cap - 1) o[i++] = *p++; o[i] = 0; return o; } while (*p && *p != '\n') p++; if (*p) p++; }
    return o; }

/* texto en varias lineas, cortando por los espacios; devuelve la y de la linea siguiente */
static int g_wrap(zwin *w, int x, int y, int maxw, const char *s, u32 col) {
    int cols = MAX(10, maxw / 8);
    while (*s) {
        const char *q = s, *sp = 0; int n = 0;
        while (*q && *q != '\n' && n < cols) { if (*q == ' ') sp = q; utf8_next(&q); n++; }
        const char *end = q; if (*q && *q != '\n' && *q != ' ' && sp && sp > s) end = sp;
        int len = MIN((int)(end - s), 299); char ln[300]; memcpy(ln, s, len); ln[len] = 0; g_text(w, x, y, ln, col); y += 20;
        s = end; while (*s == ' ' || *s == '\n') s++; }
    return y; }

/* ---------- identidad: clave fija de este equipo (una por tarjeta de red, como Red local), numero y nombre ---------- */
static u8 my_priv[32], my_pub[32], fixed_key[32]; static int has_fixed; static u32 my_id; static char my_name[64], my_os[80], id_path[96], mac_hex[16];
static void ident_save(void) { char b[400], h1[65], h2[65]; hexs(my_priv, 32, h1); hexs(fixed_key, 32, h2); int n = snprintf(b, 400, "ZZREMOTO1\nprivada=%s\nfija=%s\n", h1, has_fixed ? h2 : "-"); z_mkdir("/sys/ZUNZUN"); z_writefile(id_path, b, n); memset(b, 0, sizeof b); }
static void ident_load(void) {
    zsys si; z_sysinfo(&si); hexs(si.hwmac, 6, mac_hex); snprintf(id_path, sizeof id_path, "/sys/ZUNZUN/REMOTO-ID-%s.TXT", mac_hex);
    char *t = z_readfile(id_path, 0), v[80]; int ok = 0;
    if (t && !unhex(kv(t, "privada", v, 80), my_priv, 32)) { ok = 1; x25519_base(my_pub, my_priv); }
    has_fixed = t && strlen(kv(t, "fija", v, 80)) == 64 && !unhex(v, fixed_key, 32);
    if (t) { memset(t, 0, strlen(t)); free(t); }
    if (!ok) { nx_keypair(my_priv, my_pub); has_fixed = 0; ident_save(); }
    my_id = zzr_id_of(my_pub);
    z_cfg_gets("remoto_nombre", my_name, 64);
    if (!my_name[0]) { char p[96]; snprintf(p, 96, "/sys/ZUNZUN/RED-ID-%s.TXT", mac_hex); char *r = z_readfile(p, 0); if (r) { kv(r, "nombre", my_name, 64); free(r); } }
#ifdef Z_LINUX
    if (!my_name[0]) { char *h = z_readfile("/etc/hostname", 0); if (h) { int i = 0; while (h[i] && h[i] != '\n' && i < 63) { my_name[i] = h[i]; i++; } my_name[i] = 0; free(h); } }
    { char *o = z_readfile("/etc/os-release", 0); kv(o, "PRETTY_NAME", my_os, 80); free(o); int l = strlen(my_os); if (l >= 2 && my_os[0] == '"') { memmove(my_os, my_os + 1, l - 2); my_os[l - 2] = 0; } if (!my_os[0]) strcpy(my_os, "Linux"); }
#else
    snprintf(my_os, 80, "ZunzunOS %s", ZZ_VERSION);
#endif
    if (!my_name[0]) snprintf(my_name, 64, "Equipo-%s", mac_hex + 8);
}
static void new_password(char *o) { u8 r[8]; zc_random(r, 8); for (int i = 0; i < 8; i++) o[i] = ALFA[r[i] & 31]; o[8] = 0; }

/* ---------- equipos conocidos: id|clave publica|nombre|direccion|clave de la contrasena guardada ---------- */
#define KNOWN "/sys/ZUNZUN/REMOTO-EQUIPOS.TXT"
typedef struct { u32 id; u8 pub[32]; char name[64], addr[80]; u8 key[32]; int has_key; } known_t;
static int known_load(known_t *o, int max) {
    char *t = z_readfile(KNOWN, 0); if (!t) return 0; int n = 0;
    for (char *p = t; *p && n < max; ) { char *e = strchr(p, '\n'); if (e) *e = 0; char *f[6]; int k = 0; f[k++] = p; for (char *q = p; *q && k < 6; q++) if (*q == '|') { *q = 0; f[k++] = q + 1; }
        if (k >= 5 && strlen(f[1]) == 64) { known_t *x = &o[n]; memset(x, 0, sizeof *x); x->id = (u32)atoi(f[0]); if (!unhex(f[1], x->pub, 32) && zzr_id_of(x->pub) == x->id) { strncpy0(x->name, f[2], 64); strncpy0(x->addr, f[3], 80); x->has_key = strlen(f[4]) == 64 && !unhex(f[4], x->key, 32); n++; } }
        if (!e) break; p = e + 1; }
    memset(t, 0, strlen(t)); free(t); return n; }
static void known_save(const known_t *o, int n) {
    sb_t b = {0}; for (int i = 0; i < n; i++) { char h1[65], h2[65]; hexs(o[i].pub, 32, h1); hexs(o[i].key, 32, h2); sb_f(&b, "%u|%s|%s|%s|%s\n", o[i].id, h1, o[i].name, o[i].addr, o[i].has_key ? h2 : "-"); }
    z_mkdir("/sys/ZUNZUN"); z_writefile(KNOWN, b.p ? b.p : "", b.n); if (b.p) { memset(b.p, 0, b.n); free(b.p); } }
static int known_find(const known_t *o, int n, u32 id) { for (int i = 0; i < n; i++) if (o[i].id == id) return i; return -1; }

/* ---------- conexion cifrada ---------- */
typedef struct {
    int s; zcs_t tx, rx; volatile int slock; volatile int dead; u8 hash[32], peer[32];
    u32 ip; int relay; zb_t in; u64 last_rx; volatile long btx, brx; char pinfo[400]; const char *why;
    long nsent, nrecv; zb_t q; volatile int qlk;   /* mensajes pequenos que deja el hilo que recibe y manda el que envia */
} conn_t;
static int send_all(int s, const void *b, long n) { const u8 *p = b; while (n > 0) { long r = z_send(s, p, n); if (r <= 0) return -1; p += r; n -= r; } return 0; }
static int recv_all(int s, void *b, long n, int to) {
    u8 *p = b; u64 end = z_ms() + to;
    while (n > 0) { long left = (long)(end - z_ms()); if (left <= 0) return -110; long r = z_recv(s, p, n, (int)MIN(left, 500)); if (r == -110) continue; if (r <= 0) return -1; p += r; n -= r; }
    return 0; }
static int c_send2(conn_t *c, int type, const void *a, long an, const void *b, long bn) {
    if (c->dead) return -1; long n = 1 + an + bn; u8 *pt = malloc(n), *ct = malloc(n + 20); if (!pt || !ct) { free(pt); free(ct); return -1; }
    pt[0] = type; if (an) memcpy(pt + 1, a, an); if (bn) memcpy(pt + 1 + an, b, bn);
    lk(&c->slock); long m = nx_seal(&c->tx, pt, n, ct + 4); zp32(ct, (u32)m); int r = c->dead ? -1 : send_all(c->s, ct, m + 4); if (!r) c->btx += m + 4; c->nsent++; ulk(&c->slock);
    free(pt); free(ct); if (r && !c->dead) { c->why = "envio fallido"; c->dead = 1; } return r; }
static int c_send(conn_t *c, int type, const void *d, long n) { return c_send2(c, type, d, n, 0, 0); }
/* El hilo que recibe NUNCA manda por la red: si los dos lados tienen la conexion llena, cada uno esperaria a que el otro lea
   (bloqueo mutuo). Deja el mensaje en la cola y lo manda el hilo que envia (c_flush). */
static void c_post(conn_t *c, int type, const void *d, long n) { u8 h[5]; zp32(h, (u32)n); h[4] = type; lk(&c->qlk); zb_put(&c->q, h, 5); zb_put(&c->q, d, n); ulk(&c->qlk); }
static int c_flush(conn_t *c) {
    lk(&c->qlk); if (!c->q.n) { ulk(&c->qlk); return 0; } zb_t b = c->q; memset(&c->q, 0, sizeof c->q); ulk(&c->qlk);
    for (long i = 0; i + 5 <= b.n; ) { long n = zg32(b.p + i); c_send(c, b.p[i + 4], b.p + i + 5, n); i += 5 + n; }
    zb_free(&b); return 1; }
/* 1 mensaje (en c->in: tipo en p[0]), 0 nada en ese tiempo, -1 cerrada o rota */
static int c_recv(conn_t *c, int to) {
    u8 h[4]; long r = z_recv(c->s, h, 1, to); if (r == -110) return 0; if (r <= 0) { c->why = r ? "error al recibir" : "el otro cerro"; c->dead = 1; return -1; }
    if (recv_all(c->s, h + 1, 3, 30000)) { c->why = "cabecera cortada"; c->dead = 1; return -1; }
    long n = zg32(h); if (n < 17 || n > ZZR_MAXMSG + 17) { c->why = "largo imposible"; c->dead = 1; return -1; }
    u8 *ct = malloc(n); if (!ct || recv_all(c->s, ct, n, 60000)) { free(ct); c->why = "mensaje cortado"; c->dead = 1; return -1; }
    c->in.n = 0; if (zb_need(&c->in, n)) { free(ct); c->why = "sin memoria"; c->dead = 1; return -1; }
    long m = nx_open(&c->rx, ct, n, c->in.p); free(ct); if (m < 1) { c->why = "no se pudo descifrar"; c->dead = 1; return -1; }
    c->in.n = m; c->brx += n + 4; c->last_rx = z_ms(); c->nrecv++; return 1; }
static int hs_send(conn_t *c, const u8 *m, long n) { u8 h[2]; zp16(h, (u32)n); return send_all(c->s, h, 2) || send_all(c->s, m, n) ? -1 : 0; }
static long hs_recv(conn_t *c, u8 *m, long cap, int to) { u8 h[2]; if (recv_all(c->s, h, 2, to)) return -1; long n = zg16(h); if (n > cap || recv_all(c->s, m, n, to)) return -1; return n; }
/* saludo del visor: "ZZR1" y los tres mensajes de Noise XX. Devuelve 0 y deja en c->peer la clave del anfitrion */
static int hs_client(conn_t *c, const char *info) {
    zhs_t hs; nx_init(&hs, 1, my_priv, my_pub); u8 m[1024], pl[600]; long n, k;
    if (send_all(c->s, ZZR_MAGIC, 4)) return -1;
    n = nx_write1(&hs, (const u8 *)"v=1", 3, m); if (hs_send(c, m, n)) return -1;
    if ((n = hs_recv(c, m, sizeof m, 10000)) < 0 || (k = nx_read2(&hs, m, n, pl, sizeof pl - 1)) < 0) return -1;
    pl[k] = 0; strncpy0(c->pinfo, (char *)pl, sizeof c->pinfo); memcpy(c->peer, hs.rs, 32);
    n = nx_write3(&hs, (const u8 *)info, strlen(info), m); if (hs_send(c, m, n)) return -1;
    nx_split(&hs, &c->tx, &c->rx); memcpy(c->hash, hs.h, 32); c->last_rx = z_ms(); return 0; }
static int hs_server(conn_t *c, const char *info) {
    zhs_t hs; nx_init(&hs, 0, my_priv, my_pub); u8 m[1024], pl[600]; long n, k;
    if (recv_all(c->s, m, 4, 8000) || memcmp(m, ZZR_MAGIC, 4)) return -1;
    if ((n = hs_recv(c, m, sizeof m, 8000)) < 0 || nx_read1(&hs, m, n, pl, sizeof pl) < 0) return -1;
    n = nx_write2(&hs, (const u8 *)info, strlen(info), m); if (hs_send(c, m, n)) return -1;
    if ((n = hs_recv(c, m, sizeof m, 8000)) < 0 || (k = nx_read3(&hs, m, n, pl, sizeof pl - 1)) < 0) return -1;
    pl[k] = 0; strncpy0(c->pinfo, (char *)pl, sizeof c->pinfo); memcpy(c->peer, hs.rs, 32);
    nx_split(&hs, &c->tx, &c->rx); memcpy(c->hash, hs.h, 32); c->last_rx = z_ms(); return 0; }
static void c_close(conn_t *c) { c->dead = 1; lk(&c->slock); if (c->s >= 0) z_close(c->s); c->s = -1; ulk(&c->slock); zb_free(&c->in); lk(&c->qlk); zb_free(&c->q); ulk(&c->qlk); }

/* ---------- direcciones, rele y descubrimiento ---------- */
static int dial(const char *hostport, int defport, int to, u32 *ipo) {
    char h[120]; strncpy0(h, hostport, 120); char *sl = strchr(h, '/'); if (sl) *sl = 0; int port = defport; char *c = strrchr(h, ':'); if (c) { *c = 0; port = atoi(c + 1); }
    u32 ip; if (!z_parse_ip(h, &ip) && z_dns(h, &ip)) return -2;   /* z_parse_ip: 1 si es una IP */ int s = z_socket(1); if (s < 0) return -1;
    if (z_connect(s, ip, port, to)) { z_close(s); return -1; } if (ipo) *ipo = ip; return s; }
static void rele_cfg(char *o, int cap) { z_cfg_gets("remoto_rele", o, cap); }
static void buzon(u32 id, char *o) { u8 h[32]; char m[40]; int l = snprintf(m, 40, "zzremoto1 buzon %u", id); zc_hash(256, m, l, h); hexs(h, 12, o); }
static int line_recv(int s, char *o, int cap, int to) { int n = 0; u64 end = z_ms() + to; while (n < cap - 1) { long left = (long)(end - z_ms()); if (left <= 0) return -110; char ch; long r = z_recv(s, &ch, 1, (int)MIN(left, 500)); if (r == -110) continue; if (r <= 0) return -1; if (ch == '\n') break; if (ch != '\r') o[n++] = ch; } o[n] = 0; return n; }
/* rele: -5 sin rele, -2 no se encuentra su nombre, -1 no contesta, -3 contesta pero el equipo no espera en el, -4 no acepta (clave) */
static int rele_open_at(const char *r, const char *verb, u32 id, int to) {
    if (!r[0]) return -5; int s = dial(r, 7142, to, 0); if (s < 0) return s == -2 ? -2 : -1;
    const char *sl = strchr(r, '/'); char box[32], l[200]; if (id) buzon(id, box); else strcpy(box, "-"); int n = snprintf(l, 200, "ZRELE1|%s|%s|%s\n", verb, box, sl && sl[1] ? sl + 1 : "-");
    if (send_all(s, l, n)) { z_close(s); return -1; } return s; }
static int rele_open(const char *verb, u32 id, int to) { char r[120]; rele_cfg(r, 120); return rele_open_at(r, verb, id, to); }
static int rele_call(u32 id) { int s = rele_open("CONECTA", id, 5000); if (s < 0) return s; char l[100]; int k = line_recv(s, l, 100, 6000);
    if (k >= 0 && !strcmp(l, "ZRELE1|UNIDO")) return s; z_close(s); return k < 0 ? -1 : !strcmp(l, "ZRELE1|NADIE") ? -3 : !strcmp(l, "ZRELE1|NO") ? -4 : -1; }
/* "Probar" en la ventana del rele: 0 y la IP publica con la que el rele ve a este equipo */
static int rele_whoami(const char *addr, char *ip, int cap) { ip[0] = 0; int s = rele_open_at(addr, "QUIENSOY", 0, 5000); if (s < 0) return s; char l[100]; int k = line_recv(s, l, 100, 5000); z_close(s);
    if (k < 0) return -1; if (!strncmp(l, "ZRELE1|ERES|", 12)) { strncpy0(ip, l + 12, cap); return 0; } return !strcmp(l, "ZRELE1|NO") ? -4 : -1; }
/* la direccion de este equipo en la red local (la de la tarjeta con la que sale a la red) */
static int local_ip(char *o) { znet n; o[0] = 0; if (z_netinfo(&n) || !n.ip) return -1; z_fmt_ip(n.ip, o); return 0; }
/* descubrimiento: "ZZR1|BUSCA|id o *" por difusion; contesta "ZZR1|AQUI|id|puerto|nombre|sistema" */
typedef struct { u32 id, ip; int port; char name[64], os[64]; u64 seen; } found_t;
static int parse_aqui(const char *m, u32 ip, found_t *f) {
    if (strncmp(m, "ZZR1|AQUI|", 10)) return 0; char b[300]; strncpy0(b, m + 10, 300); char *v[4]; int k = 0; v[k++] = b; for (char *q = b; *q && k < 4; q++) if (*q == '|') { *q = 0; v[k++] = q + 1; }
    if (k < 4) return 0; f->id = (u32)atoi(v[0]); f->ip = ip; f->port = atoi(v[1]); strncpy0(f->name, v[2], 64); strncpy0(f->os, v[3], 64); f->seen = z_ms(); return f->id >= 100000000; }
static int lan_find(u32 id, found_t *o, int to) {
    int s = z_socket(2); if (s < 0) return -1; char q[40]; int n = snprintf(q, 40, "ZZR1|BUSCA|%u", id); z_sendto(s, 0xFFFFFFFF, ZZR_PORT, q, n);
    u64 end = z_ms() + to; int r = -1, again = 0;
    while (z_ms() < end) { char m[300]; u32 fr[2]; long k = z_recvfrom(s, m, 299, 200, fr); if (k == -110) { if (!again && z_ms() + to / 2 > end) { again = 1; z_sendto(s, 0xFFFFFFFF, ZZR_PORT, q, n); } continue; } if (k <= 0) break; m[k] = 0;
        if (parse_aqui(m, fr[0], o) && o->id == id) { r = 0; break; } }
    z_close(s); return r; }
static int parse_id(const char *s, u32 *id) { u32 v = 0; int d = 0; for (; *s; s++) { if (*s == ' ' || *s == '-') continue; if (*s < '0' || *s > '9') return -1; v = v * 10 + (*s - '0'); if (++d > 9) return -1; } if (d != 9) return -1; *id = v; return 0; }

/* ---------- archivos (portapapeles y "Enviar archivos") ---------- */
typedef struct { u32 id; u64 size; int dir; char rel[300]; char *src; } fent_t;
typedef struct { u32 lot; int out, kind, n, cur, fd, done, failed; fent_t *e; u64 total, got, fgot; u32 crc; char base[300]; char top[16][300]; int ntop; } lot_t;
#define MAXLOT 8
static lot_t lots[MAXLOT]; static volatile int lotlk; static u32 next_lot = 1;
typedef struct { u32 lot, id; u64 pos; int fd; } sjob_t;
static sjob_t sjobs[8]; static int nsjob; static volatile int joblk;
static lot_t *lot_get(u32 lot, int out) { for (int i = 0; i < MAXLOT; i++) if (lots[i].e && lots[i].lot == lot && lots[i].out == out) return &lots[i]; return 0; }
static void lot_free(lot_t *l) { if (l->fd >= 0) z_close(l->fd); for (int i = 0; i < l->n; i++) free(l->e[i].src); free(l->e); memset(l, 0, sizeof *l); l->fd = -1; }
static lot_t *lot_new(void) { int best = 0; for (int i = 0; i < MAXLOT; i++) if (!lots[i].e) { best = i; goto got; } for (int i = 1; i < MAXLOT; i++) if (lots[i].lot < lots[best].lot) best = i; lot_free(&lots[best]); got: memset(&lots[best], 0, sizeof lots[best]); lots[best].fd = -1; return &lots[best]; }
static int name_ok(const char *r) {   /* ruta relativa sin "..", sin barra inicial ni caracteres de control */
    if (!r[0] || r[0] == '/' || strlen(r) > 280) return 0;
    for (const char *p = r; *p; p++) if ((u8)*p < 32 || *p == '\\' || *p == ':') return 0;
    for (const char *p = r; *p; ) { const char *e = strchr(p, '/'); int l = e ? e - p : (int)strlen(p); if (!l || (l == 1 && p[0] == '.') || (l == 2 && p[0] == '.' && p[1] == '.')) return 0; p += l; if (*p) p++; }
    return 1; }
static void join(const char *a, const char *b, char *o) { int l = strlen(a); snprintf(o, 600, "%s%s%s", a, l && a[l - 1] == '/' ? "" : "/", b); }
/* lista de archivos de una carpeta, recursiva */
static void add_tree(lot_t *l, int *cap, const char *path, const char *rel, int depth) {
    zdirent d; if (z_stat(path, &d) || depth > 12 || l->n >= 20000) return;
    if (l->n == *cap) { *cap = *cap ? *cap * 2 : 64; l->e = realloc(l->e, *cap * sizeof *l->e); }
    fent_t *f = &l->e[l->n]; memset(f, 0, sizeof *f); f->id = l->n; f->dir = d.is_dir; f->size = d.is_dir ? 0 : d.size; strncpy0(f->rel, rel, 300); f->src = strdup(path); l->n++; l->total += f->size;
    if (d.is_dir) for (int i = 0; i < 100000; i++) { zdirent c; if (z_readdir(path, i, &c)) break; if (!strcmp(c.name, ".") || !strcmp(c.name, "..")) continue; char p2[600], r2[600]; join(path, c.name, p2); snprintf(r2, 600, "%s/%s", rel, c.name); add_tree(l, cap, p2, r2, depth + 1); } }
/* anuncia al otro lado unos archivos locales (lista de rutas absolutas separadas por \n) */
static int files_announce(conn_t *c, const char *paths, int type) {
    lk(&lotlk); lot_t *l = lot_new(); l->lot = next_lot++; l->out = 1; int cap = 0;
    for (const char *p = paths; *p; ) { const char *e = strchr(p, '\n'); int n = e ? e - p : (int)strlen(p); char pa[600]; if (n > 0 && n < 590) { memcpy(pa, p, n); pa[n] = 0; const char *b = strrchr(pa, '/'); if (b && b[1]) add_tree(l, &cap, pa, b + 1, 0); } p += n; if (*p) p++; }
    if (!l->n) { lot_free(l); ulk(&lotlk); return -1; }
    zb_t m = {0}; zb_u32(&m, l->lot); zb_u32(&m, l->n); zb_u64(&m, l->total);
    for (int i = 0; i < l->n; i++) { zb_u32(&m, l->e[i].id); zb_u64(&m, l->e[i].size); zb_u8(&m, l->e[i].dir); int rl = strlen(l->e[i].rel); zb_u16(&m, rl); zb_put(&m, l->e[i].rel, rl); }
    ulk(&lotlk); int r = c_send(c, type, m.p, m.n); zb_free(&m); return r; }
static void clip_files_dir(char *o) {
#ifdef Z_LINUX
    strcpy(o, "/cache/portapapeles");   /* ~/.cache/zzremoto: en disco (en /run/user puede faltar sitio) */
#else
    strcpy(o, "/rd/tmp/remoto-portapapeles");
#endif
}
static void recv_dir(char *o) { strcpy(o, "/sys/DOCS/Recibidos"); }
static void unique_path(const char *dir, const char *name, char *o) { join(dir, name, o); zdirent d; char base[300], ext[40] = ""; strncpy0(base, name, 300); char *dot = strrchr(base, '.'); if (dot && dot != base) { strncpy0(ext, dot, 40); *dot = 0; }
    for (int k = 2; !z_stat(o, &d) && k < 1000; k++) { char nm[400]; snprintf(nm, 400, "%s (%d)%s", base, k, ext); join(dir, nm, o); } }
static void mkdirs(const char *p) { char b[600]; strncpy0(b, p, 600); for (char *q = b + 1; *q; q++) if (*q == '/') { *q = 0; z_mkdir(b); *q = '/'; } z_mkdir(b); }
/* el otro anuncia archivos: se crea el lote de llegada (dest: carpeta donde quedan) */
static lot_t *files_incoming(const u8 *d, long n, int kind, const char *dest, u64 *total) {
    if (n < 16) return 0; u32 lot = zg32(d), cnt = zg32(d + 4); u64 tot = zg64(d + 8); if (total) *total = tot; if (cnt == 0 || cnt > 20000) return 0;
    lk(&lotlk); lot_t *l = lot_new(); l->lot = lot; l->out = 0; l->kind = kind; l->n = cnt; l->total = tot; l->e = calloc(cnt, sizeof *l->e);
    if (kind == 0) snprintf(l->base, 300, "%s/%u-%lu", dest, lot, (unsigned long)z_ms()); else strncpy0(l->base, dest, 300);   /* portapapeles: una carpeta nueva cada vez */
    dest = l->base;
    const u8 *p = d + 16, *e = d + n; int bad = !l->e;
    for (u32 i = 0; i < cnt && !bad; i++) { if (e - p < 15) { bad = 1; break; } fent_t *f = &l->e[i]; f->id = zg32(p); f->size = zg64(p + 4); f->dir = p[12]; int rl = zg16(p + 13); p += 15; if (rl > 299 || rl > e - p) { bad = 1; break; } memcpy(f->rel, p, rl); f->rel[rl] = 0; p += rl; if (!name_ok(f->rel)) bad = 1; }
    if (bad) { lot_free(l); ulk(&lotlk); return 0; }
    mkdirs(dest);
    /* lo de arriba (lo que se pega o se ve en Recibidos) con nombres que no pisen nada si es Recibidos */
    for (u32 i = 0; i < cnt; i++) { fent_t *f = &l->e[i]; if (strchr(f->rel, '/')) continue; char p2[600];
        if (kind == 1) { unique_path(dest, f->rel, p2); const char *b = strrchr(p2, '/') + 1; char old[300]; strncpy0(old, f->rel, 300); for (u32 j = 0; j < cnt; j++) { fent_t *g = &l->e[j]; int ol = strlen(old); if (!strcmp(g->rel, old) || (!strncmp(g->rel, old, ol) && g->rel[ol] == '/')) { char r2[300]; snprintf(r2, 300, "%s%s", b, g->rel + ol); strncpy0(g->rel, r2, 300); } } }
        if (l->ntop < 16) { join(dest, f->rel, p2); strncpy0(l->top[l->ntop++], p2, 300); } }
    l->cur = -1; l->fd = -1; ulk(&lotlk); return l; }
/* pide el siguiente archivo del lote (las carpetas se crean al pasar); 1 si ya no queda nada */
static int lot_next(conn_t *c, lot_t *l) {
    for (;;) { l->cur++; if (l->cur >= l->n) { l->done = 1; return 1; } fent_t *f = &l->e[l->cur]; char p[600]; join(l->base, f->rel, p);
        if (f->dir) { mkdirs(p); continue; }
        char dir[600]; strncpy0(dir, p, 600); char *s = strrchr(dir, '/'); if (s) { *s = 0; mkdirs(dir); }
        l->fd = z_open(p, O_WRITE | O_CREATE | O_TRUNC); if (l->fd < 0) { l->failed++; continue; } l->crc = 0; l->fgot = 0;
        if (!f->size) { z_close(l->fd); l->fd = -1; continue; }
        u8 q[16]; zp32(q, l->lot); zp32(q + 4, f->id); zp64(q + 8, 0); c_post(c, M_FILEREQ, q, 16); return 0; } }
/* datos de un archivo que llega; devuelve el lote si con esto se termino */
static lot_t *file_data(conn_t *c, const u8 *d, long n) {
    if (n < 16) return 0; u32 lot = zg32(d), id = zg32(d + 4); lk(&lotlk); lot_t *l = lot_get(lot, 0); lot_t *fin = 0;
    if (l && l->cur >= 0 && l->cur < l->n && l->e[l->cur].id == id) {
        if (n > 16 && l->fd >= 0) { if (z_write(l->fd, d + 16, n - 16) != n - 16) { z_close(l->fd); l->fd = -1; l->failed++; } l->got += n - 16; l->fgot += n - 16; l->crc = z_crc_add(l->crc, d + 16, n - 16); }
        if (n == 16) { if (l->fd >= 0) { z_close(l->fd); char lg[400]; snprintf(lg, 400, "[prueba] remoto: archivo %s %lu bytes crc %08x", l->e[l->cur].rel, (unsigned long)l->fgot, l->crc); z_log(lg); } l->fd = -1; if (lot_next(c, l)) fin = l; } }
    ulk(&lotlk); return fin; }
/* el otro pide un archivo nuestro: se pone en la cola del hilo que manda */
static void file_req(conn_t *c, const u8 *d, long n) {
    if (n < 16) return; u32 lot = zg32(d), id = zg32(d + 4); u64 pos = zg64(d + 8); lk(&lotlk); lot_t *l = lot_get(lot, 1); int fd = -1;
    if (l && id < (u32)l->n && !l->e[id].dir) { fd = z_open(l->e[id].src, O_READ); if (fd >= 0 && pos) z_seek(fd, pos, 0); }
    ulk(&lotlk); u8 q[16]; zp32(q, lot); zp32(q + 4, id); zp64(q + 8, pos);
    if (fd < 0) { c_post(c, M_FILEDATA, q, 16); return; }   /* no se puede leer: fin del archivo (vacio) */
    lk(&joblk); if (nsjob < 8) sjobs[nsjob++] = (sjob_t){lot, id, pos, fd}; else z_close(fd); ulk(&joblk); }
/* un trozo de lo que haya que mandar; 1 si mando algo */
static int file_pump(conn_t *c) {
    lk(&joblk); if (!nsjob) { ulk(&joblk); return 0; } sjob_t j = sjobs[0]; ulk(&joblk);
    static u8 buf[16 + CHUNK]; zp32(buf, j.lot); zp32(buf + 4, j.id); zp64(buf + 8, j.pos); long r = z_read(j.fd, buf + 16, CHUNK);
    if (r > 0) { c_send(c, M_FILEDATA, buf, 16 + r); lk(&joblk); sjobs[0].pos += r; ulk(&joblk); return 1; }
    c_send(c, M_FILEDATA, buf, 16); z_close(j.fd); lk(&joblk); memmove(sjobs, sjobs + 1, --nsjob * sizeof *sjobs); ulk(&joblk); return 1; }

/* ---------- portapapeles ---------- */
static long clip_seen, clip_ours;
static void clip_init(void) { clip_seen = z_remote(5, 0, 0, 0, 0); clip_ours = -1; }
/* mira si cambio el portapapeles local y se lo manda al otro (texto, imagen o archivos) */
static void clip_poll(conn_t *c, int *announce_big, u64 *big_total) {
    long g = z_remote(5, 0, 0, 0, 0); if (g == clip_seen) return; clip_seen = g; if (g == clip_ours) return;
    long n = z_clip_get(0, 0); if (n <= 0 || n > (32L << 20)) return; char *t = malloc(n + 1); if (!t) return; n = z_clip_get(t, n); t[n] = 0;
    if (n >= 12 && !memcmp(t, "ZIMG", 4)) { int w, h; u32 *px = z_clip_get_img(&w, &h); u8 *png = 0; long pn = 0; if (px && !z_png_encode(px, w, h, &png, &pn)) c_send(c, M_CLIPIMG, png, pn); free(px); free(png); }
    else if (!strncmp(t, "ZFILES1 ", 8)) { char *l = strchr(t, '\n'); if (l) { if (announce_big) { u64 tot = 0; for (char *p = l + 1; *p; ) { char *e = strchr(p, '\n'); if (e) *e = 0; zdirent d; if (*p && !z_stat(p, &d)) tot += d.is_dir ? 0 : d.size; if (!e) break; *e = '\n'; p = e + 1; } if (tot > CLIP_AUTO) { *announce_big = 1; *big_total = tot; free(t); return; } } files_announce(c, l + 1, M_CLIPFILES); } }
    else c_send(c, M_CLIPTXT, t, n);
    free(t); }
static void clip_set_text(const u8 *d, long n) { { char lg[120], t[40]; int k = MIN(n, 39); memcpy(t, d, k); t[k] = 0; for (int i = 0; i < k; i++) if ((u8)t[i] < 32) t[i] = ' '; snprintf(lg, 120, "[prueba] remoto: portapapeles recibido texto %ld bytes: %s", n, t); z_log(lg); } z_clip_set((const char *)d, n); clip_ours = z_remote(5, 0, 0, 0, 0); clip_seen = clip_ours; }
static void clip_set_img(const u8 *d, long n) { u32 *px; int w, h; if (!z_png_decode(d, n, &px, &w, &h)) { z_clip_set_img(px, w, h); free(px); clip_ours = z_remote(5, 0, 0, 0, 0); clip_seen = clip_ours; } }
static void clip_set_files(lot_t *l) { sb_t b = {0}; sb_s(&b, "ZFILES1 C\n"); for (int i = 0; i < l->ntop; i++) { sb_s(&b, l->top[i]); sb_s(&b, "\n"); } z_clip_set(b.p, b.n); free(b.p); clip_ours = z_remote(5, 0, 0, 0, 0); clip_seen = clip_ours; }

/* ---------- formas del puntero de ZunzunOS (las del gestor de ventanas) para mandarlas al visor ---------- */
static const char *ARROW[] = {"X","XX","X.X","X..X","X...X","X....X","X.....X","X......X","X.......X","X........X","X.....XXXXX","X..X..X","X.X X..X","XX  X..X","X    X..X","     X..X","      XX"};
static int cursor_img(int kind, u32 *px, int *w, int *h, int *hx, int *hy) {
    if (!kind) { *w = 12; *h = 17; *hx = *hy = 0; for (int i = 0; i < 12 * 17; i++) px[i] = 0; for (int j = 0; j < 17; j++) for (int i = 0; ARROW[j][i]; i++) { char ch = ARROW[j][i]; if (ch != ' ') px[j * 12 + i] = ch == 'X' ? 0xFF000000 : 0xFFFFFFFF; } return 0; }
    *w = *h = 17; *hx = *hy = 8; for (int i = 0; i < 17 * 17; i++) px[i] = 0;
    int dx = kind == 1 || kind == 3 || kind == 4 ? 1 : 0, dy = kind == 2 || kind == 3 ? 1 : kind == 4 ? -1 : 0;
    for (int pass = 0; pass < 2; pass++) for (int t = -7; t <= 7; t++) for (int o = -pass; o <= pass; o++) {
        int x = 8 + t * dx, y = 8 + t * dy; if (dx && dy) x += o; else if (dx) y += o; else x += o;
        if (x >= 0 && x < 17 && y >= 0 && y < 17) px[y * 17 + x] = pass ? (px[y * 17 + x] ? px[y * 17 + x] : 0xFF000000) : 0xFFFFFFFF; }
    for (int s = -1; s <= 1; s += 2) for (int k = 1; k <= 3; k++) for (int q = -k; q <= k; q++) { int ex = 8 + s * (7 - k) * dx, ey = 8 + s * (7 - k) * dy, x = ex + (dy ? q : 0), y = ey + (dx && !dy ? q : 0); if (dx && dy) { x = ex + q; y = ey; } if (x >= 0 && x < 17 && y >= 0 && y < 17) px[y * 17 + x] = 0xFFFFFFFF; }
    return 0; }
