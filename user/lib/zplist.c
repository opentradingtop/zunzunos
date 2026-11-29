/* Listas de propiedades de Apple en XML (plist), escritas desde cero: crear, leer y escribir.
   Las usa el lockdownd del iPhone en cada mensaje y el registro de emparejamiento que se guarda en /sys. */
#include "zplist.h"
#include "zcert.h"
static zpl *nuevo(int t) { zpl *p = calloc(1, sizeof *p); if (p) p->t = t; return p; }
zpl *zpl_dict(void) { return nuevo(ZPL_DICT); }
zpl *zpl_arr(void) { return nuevo(ZPL_ARR); }
zpl *zpl_str(const char *s) { zpl *p = nuevo(ZPL_STR); if (p) p->s = strdup(s ? s : ""); return p; }
zpl *zpl_int(i64 v) { zpl *p = nuevo(ZPL_INT); if (p) p->i = v; return p; }
zpl *zpl_bool(int v) { zpl *p = nuevo(ZPL_BOOL); if (p) p->i = !!v; return p; }
zpl *zpl_data(const void *b, int n) { zpl *p = nuevo(ZPL_DATA); if (p) { p->b = malloc(n > 0 ? n : 1); if (n > 0) memcpy(p->b, b, n); p->n = n; } return p; }
void zpl_free(zpl *p) {
    while (p) { zpl *s = p->sig; zpl_free(p->hijo); free(p->k); free(p->s); free(p->b); free(p); p = s; } }
static void anade(zpl *c, zpl *v) { v->sig = 0; if (c->ult) c->ult->sig = v; else c->hijo = v; c->ult = v; }
zpl *zpl_add(zpl *a, zpl *v) { if (a && v) anade(a, v); return a; }
zpl *zpl_get(const zpl *d, const char *k) { if (!d || d->t != ZPL_DICT) return 0; for (zpl *c = d->hijo; c; c = c->sig) if (c->k && !strcmp(c->k, k)) return c; return 0; }
const char *zpl_gs(const zpl *d, const char *k) { zpl *v = zpl_get(d, k); return v && v->t == ZPL_STR ? v->s : 0; }
zpl *zpl_set(zpl *d, const char *k, zpl *v) {
    if (!d || !v) return d; v->k = strdup(k);
    for (zpl *c = d->hijo, *prev = 0; c; prev = c, c = c->sig) if (c->k && !strcmp(c->k, k)) {   /* sustituye */
        v->sig = c->sig; if (prev) prev->sig = v; else d->hijo = v; if (d->ult == c) d->ult = v; c->sig = 0; zpl_free(c); return d; }
    anade(d, v); return d; }
/* ---------- escribir ---------- */
typedef struct { char *b; int n, cap, err; } sbuf;
static void put(sbuf *s, const char *t, int l) {
    if (s->err) return;
    if (s->n + l + 1 > s->cap) { int c = s->cap ? s->cap * 2 : 1024; while (c < s->n + l + 1) c *= 2; char *nb = realloc(s->b, c); if (!nb) { s->err = 1; return; } s->b = nb; s->cap = c; }
    memcpy(s->b + s->n, t, l); s->n += l; s->b[s->n] = 0; }
static void puts_(sbuf *s, const char *t) { put(s, t, strlen(t)); }
static void esc(sbuf *s, const char *t) { for (; *t; t++) if (*t == '&') puts_(s, "&amp;"); else if (*t == '<') puts_(s, "&lt;"); else if (*t == '>') puts_(s, "&gt;"); else put(s, t, 1); }
static void tabs(sbuf *s, int d) { for (int i = 0; i < d; i++) put(s, "\t", 1); }
static void wr(sbuf *s, const zpl *p, int d) {
    char num[24]; int k = 0; u8 *b; char *t;
    switch (p->t) {
    case ZPL_DICT: case ZPL_ARR: {
        const char *nm = p->t == ZPL_DICT ? "dict" : "array";
        if (!p->hijo) { put(s, "<", 1); puts_(s, nm); puts_(s, "/>\n"); break; }
        put(s, "<", 1); puts_(s, nm); puts_(s, ">\n");
        for (zpl *c = p->hijo; c; c = c->sig) { tabs(s, d + 1); if (p->t == ZPL_DICT) { puts_(s, "<key>"); esc(s, c->k ? c->k : ""); puts_(s, "</key>\n"); tabs(s, d + 1); } wr(s, c, d + 1); }
        tabs(s, d); puts_(s, "</"); puts_(s, nm); puts_(s, ">\n"); break; }
    case ZPL_STR: puts_(s, "<string>"); esc(s, p->s); puts_(s, "</string>\n"); break;
    case ZPL_INT: {
        u64 v = p->i < 0 ? -(u64)p->i : (u64)p->i; char r[24]; do { r[k++] = '0' + v % 10; v /= 10; } while (v);
        int o = 0; if (p->i < 0) num[o++] = '-'; while (k) num[o++] = r[--k]; num[o] = 0;
        puts_(s, "<integer>"); puts_(s, num); puts_(s, "</integer>\n"); break; }
    case ZPL_BOOL: puts_(s, p->i ? "<true/>\n" : "<false/>\n"); break;
    case ZPL_DATA:
        t = malloc(p->n / 3 * 4 + 8); if (!t) { s->err = 1; break; } b = p->b; zb64_enc(b, p->n, t, 0);
        puts_(s, "<data>"); puts_(s, t); puts_(s, "</data>\n"); free(t); break;
    case ZPL_REAL: puts_(s, "<real>"); esc(s, p->s); puts_(s, "</real>\n"); break;
    case ZPL_DATE: puts_(s, "<date>"); esc(s, p->s); puts_(s, "</date>\n"); break; } }
int zpl_xml(const zpl *p, char **out) {
    sbuf s = {0};
    puts_(&s, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n<plist version=\"1.0\">\n");
    wr(&s, p, 0); puts_(&s, "</plist>\n");
    if (s.err) { free(s.b); return -1; } *out = s.b; return s.n; }
/* ---------- leer ---------- */
typedef struct { const char *p, *e; } rd_t;
static int espacio(char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; }
static int empieza(rd_t *r, const char *w) { int l = strlen(w); return r->e - r->p >= l && !memcmp(r->p, w, l); }
static void hasta(rd_t *r, const char *w) { int l = strlen(w); while (r->e - r->p >= l && memcmp(r->p, w, l)) r->p++; r->p = r->e - r->p >= l ? r->p + l : r->e; }
static void meta(rd_t *r) {   /* espacios, <?xml ...?>, <!DOCTYPE ...> y comentarios */
    for (;;) { while (r->p < r->e && espacio(*r->p)) r->p++;
        if (empieza(r, "<!--")) hasta(r, "-->"); else if (empieza(r, "<?")) hasta(r, "?>"); else if (empieza(r, "<!")) hasta(r, ">"); else return; } }
/* una etiqueta: tipo 0 <x>, 1 </x>, 2 <x/> */
static int etiqueta(rd_t *r, char *nm, int cap, int *tipo) {
    meta(r); if (r->p >= r->e || *r->p != '<') return -1; r->p++; *tipo = 0;
    if (r->p < r->e && *r->p == '/') { *tipo = 1; r->p++; }
    int n = 0; while (r->p < r->e && *r->p != '>' && *r->p != '/' && !espacio(*r->p)) { if (n < cap - 1) nm[n++] = *r->p; r->p++; } nm[n] = 0;
    char ant = 0; while (r->p < r->e && *r->p != '>') { if (!espacio(*r->p)) ant = *r->p; r->p++; }
    if (r->p >= r->e) return -1; if (ant == '/' && !*tipo) *tipo = 2; r->p++; return n ? 0 : -1; }
static int utf8(char *o, u32 c) { if (c < 0x80) { o[0] = c; return 1; } if (c < 0x800) { o[0] = 0xC0 | c >> 6; o[1] = 0x80 | (c & 63); return 2; }
    if (c < 0x10000) { o[0] = 0xE0 | c >> 12; o[1] = 0x80 | (c >> 6 & 63); o[2] = 0x80 | (c & 63); return 3; }
    o[0] = 0xF0 | c >> 18; o[1] = 0x80 | (c >> 12 & 63); o[2] = 0x80 | (c >> 6 & 63); o[3] = 0x80 | (c & 63); return 4; }
static char *texto(rd_t *r) {
    const char *s = r->p; while (r->p < r->e && *r->p != '<') r->p++; int n = r->p - s; char *o = malloc(n + 1); if (!o) return 0; int k = 0;
    for (int i = 0; i < n; i++) {
        if (s[i] != '&') { o[k++] = s[i]; continue; }
        int j = i + 1; while (j < n && s[j] != ';' && j - i < 12) j++; if (j >= n || s[j] != ';') { o[k++] = '&'; continue; }
        const char *x = s + i + 1; int xl = j - i - 1; u32 c = 0;
        if (xl == 3 && !memcmp(x, "amp", 3)) c = '&'; else if (xl == 2 && !memcmp(x, "lt", 2)) c = '<'; else if (xl == 2 && !memcmp(x, "gt", 2)) c = '>';
        else if (xl == 4 && !memcmp(x, "quot", 4)) c = '"'; else if (xl == 4 && !memcmp(x, "apos", 4)) c = '\'';
        else if (xl > 1 && x[0] == '#') { int hex = x[1] == 'x' || x[1] == 'X'; for (int q = hex ? 2 : 1; q < xl; q++) { char d = x[q]; int v = d >= '0' && d <= '9' ? d - '0' : hex && (d | 32) >= 'a' && (d | 32) <= 'f' ? (d | 32) - 'a' + 10 : -1; if (v < 0) { c = 0; break; } c = c * (hex ? 16 : 10) + v; } }
        if (!c || c > 0x10FFFF) { o[k++] = '&'; continue; } k += utf8(o + k, c); i = j; }
    o[k] = 0; return o; }
static int cierra(rd_t *r, const char *nm) { char x[16]; int t; return !etiqueta(r, x, sizeof x, &t) && t == 1 && !strcmp(x, nm); }
static zpl *valor(rd_t *r, int dep);
static zpl *lista(rd_t *r, zpl *c, int dep) {   /* elementos de <dict> o <array> hasta su cierre */
    const char *nm = c->t == ZPL_DICT ? "dict" : "array";
    for (;;) {
        rd_t ant = *r; char x[16]; int t; if (etiqueta(r, x, sizeof x, &t)) break;
        if (t == 1) { if (strcmp(x, nm)) break; return c; }
        char *k = 0;
        if (c->t == ZPL_DICT) { if (strcmp(x, "key")) break; k = t == 2 ? strdup("") : texto(r); if (!k || (t == 0 && !cierra(r, "key"))) { free(k); break; } }
        else *r = ant;
        zpl *v = valor(r, dep + 1); if (!v) { free(k); break; } v->k = k; anade(c, v); }
    zpl_free(c); return 0; }
static zpl *valor(rd_t *r, int dep) {
    char x[16]; int t; if (dep > 64 || etiqueta(r, x, sizeof x, &t) || t == 1) return 0;
    if (!strcmp(x, "dict") || !strcmp(x, "array")) { zpl *c = nuevo(x[0] == 'd' ? ZPL_DICT : ZPL_ARR); if (!c || t == 2) return c; return lista(r, c, dep); }
    if (!strcmp(x, "true") || !strcmp(x, "false")) { if (t == 0 && !cierra(r, x)) return 0; return zpl_bool(x[0] == 't'); }
    int ty = !strcmp(x, "string") ? ZPL_STR : !strcmp(x, "integer") ? ZPL_INT : !strcmp(x, "data") ? ZPL_DATA : !strcmp(x, "real") ? ZPL_REAL : !strcmp(x, "date") ? ZPL_DATE : -1;
    if (ty < 0) return 0;
    char *s = t == 2 ? strdup("") : texto(r); if (!s || (t == 0 && !cierra(r, x))) { free(s); return 0; }
    zpl *p = nuevo(ty); if (!p) { free(s); return 0; }
    if (ty == ZPL_INT) { const char *q = s; while (espacio(*q)) q++; int neg = *q == '-'; if (*q == '-' || *q == '+') q++; u64 v = 0; int dig = 0;
        while (*q >= '0' && *q <= '9') { v = v * 10 + (*q++ - '0'); dig++; } while (espacio(*q)) q++; if (!dig || *q) { free(s); free(p); return 0; } p->i = neg ? -(i64)v : (i64)v; free(s); }
    else if (ty == ZPL_DATA) { int l = strlen(s); p->b = malloc(l * 3 / 4 + 4); p->n = p->b ? zb64_dec(s, l, p->b, l * 3 / 4 + 4) : -1; free(s); if (p->n < 0) { zpl_free(p); return 0; } }
    else p->s = s;
    return p; }
zpl *zpl_parse(const char *x, int n) {
    rd_t r = {x, x + n}; char nm[16]; int t;
    if (etiqueta(&r, nm, sizeof nm, &t) || strcmp(nm, "plist") || t != 0) return 0;
    zpl *v = valor(&r, 0); if (!v) return 0;
    if (!cierra(&r, "plist")) { zpl_free(v); return 0; } return v; }
