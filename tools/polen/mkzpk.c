/* mkzpk: hace un paquete .zpk (programa de Linux para ZunzunOS) a partir de un .tar con su arbol de archivos.
   cc -O2 -o mkzpk mkzpk.c
   mkzpk salida.zpk raiz.tar [-x lista-de-exclusiones] [-a ruta/en/el/paquete=archivo]...
   Formato ZPK1: cabecera, indice de nodos, tabla de trozos y datos. El contenido de los archivos forma un flujo seguido (cada uno
   empieza en un multiplo de 4096) que se corta en trozos de 128 KB comprimidos por separado con el formato de bloque LZ4. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <fnmatch.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
#define SH 17
#define CS (1u << SH)
typedef struct __attribute__((packed)) { char magic[4]; u32 ver, nnodes, shift; u64 idx, idxn, ctab, nch, data, total; } hdr_t;
typedef struct __attribute__((packed)) { u32 parent, mode; u64 size, off; u16 nl, ll; } ent_t;
typedef struct { char *path, *name, *link; u32 parent, mode; u64 size, off; u8 *data; } node_t;
static node_t *nd; static u32 nn, ncap; static char *ex[4096]; static int nex; static u32 *ht; static u32 hcap;
static void die(const char *m) { fprintf(stderr, "mkzpk: %s\n", m); exit(1); }
static u32 hs(const char *s) { u32 h = 2166136261u; while (*s) h = (h ^ (u8)*s++) * 16777619u; return h; }
static u32 find(const char *p) { if (!*p) return 1; for (u32 h = hs(p) % hcap;; h = (h + 1) % hcap) { if (!ht[h]) return 0; if (!strcmp(nd[ht[h]].path, p)) return ht[h] + 1; } }   /* 0 no esta; si no, numero + 1 */
static u32 add(const char *p, u32 mode) {
    u32 f = find(p); if (f) return f - 1; const char *s = strrchr(p, '/'); char d[1024] = ""; if (s) { memcpy(d, p, s - p); d[s - p] = 0; }
    u32 par = add(d, 040755); if (++nn >= ncap) { ncap = ncap * 2 + 1024; nd = realloc(nd, ncap * sizeof *nd); } node_t *n = &nd[nn]; memset(n, 0, sizeof *n); n->path = strdup(p); n->name = strdup(s ? s + 1 : p); n->parent = par; n->mode = mode;
    u32 h = hs(p) % hcap; while (ht[h]) h = (h + 1) % hcap; ht[h] = nn; return nn;
}
static int excluded(const char *p) { for (int i = 0; i < nex; i++) { if (!fnmatch(ex[i], p, 0)) return 1; char q[1100]; snprintf(q, sizeof q, "%s/*", ex[i]); if (!fnmatch(q, p, 0)) return 1; } return 0; }
static u64 oct(const u8 *b, int n) { if (b[0] & 0x80) { u64 v = b[0] & 0x7F; for (int i = 1; i < n; i++) v = v << 8 | b[i]; return v; } u64 v = 0; for (int i = 0; i < n && b[i]; i++) if (b[i] >= '0' && b[i] <= '7') v = v * 8 + b[i] - '0'; return v; }
static u8 *slurp(const char *p, u64 *n) { FILE *f = fopen(p, "rb"); if (!f) { perror(p); exit(1); } fseeko(f, 0, SEEK_END); *n = ftello(f); rewind(f); u8 *b = malloc(*n + 1); if (fread(b, 1, *n, f) != *n) die("lectura"); b[*n] = 0; fclose(f); return b; }
static char *clean(char *p) { while (*p == '.' && p[1] == '/') p += 2; while (*p == '/') p++; size_t l = strlen(p); while (l && p[l - 1] == '/') p[--l] = 0; if (!strcmp(p, ".")) *p = 0; return p; }
/* compresor LZ4: cadenas de busqueda de hasta 64 pasos y comparacion perezosa */
static int clen(u8 *o, u64 l) { int n = 0; while (l >= 255) { o[n++] = 255; l -= 255; } o[n++] = l; return n; }
static u32 lz4(const u8 *s, u32 n, u8 *o) {
    static int32_t head[65536], prev[CS]; memset(head, 0xFF, sizeof head); u32 a = 0, i = 0, w = 0, ins = 0;
    #define H4(p) ((*(u32 *)(s + (p)) * 2654435761u) >> 16)
    #define INS(to) while (ins < (to) && ins + 4 <= n) { u32 h = H4(ins); prev[ins] = head[h]; head[h] = ins++; }
    #define BEST(p, bl, bo) do { bl = 0; bo = 0; if ((p) + 12 < n) { INS(p); int32_t c = head[H4(p)]; u32 mx = n - 5 - (p); for (int k = 0; c >= 0 && (p) - c <= 65535 && k < 64; k++, c = prev[c]) { if (s[c + bl] != s[(p) + bl]) continue; u32 e_ = 0; while (e_ < mx && s[c + e_] == s[(p) + e_]) e_++; if (e_ > bl) { bl = e_; bo = (p) - c; if (e_ == mx) break; } } } } while (0)
    while (i + 12 < n) {
        u32 l, of, l2, o2; BEST(i, l, of); if (l < 4) { i++; continue; } for (;;) { BEST(i + 1, l2, o2); if (l2 > l + 1) { i++; l = l2; of = o2; } else break; }
        u32 lit = i - a, m = l - 4; o[w++] = (lit < 15 ? lit : 15) << 4 | (m < 15 ? m : 15); if (lit >= 15) w += clen(o + w, lit - 15); memcpy(o + w, s + a, lit); w += lit; o[w++] = of; o[w++] = of >> 8; if (m >= 15) w += clen(o + w, m - 15); i += l; a = i;
    }
    u32 lit = n - a; o[w++] = (lit < 15 ? lit : 15) << 4; if (lit >= 15) w += clen(o + w, lit - 15); memcpy(o + w, s + a, lit); return w + lit;
}
static FILE *fo; static u8 cb[CS]; static u32 cn; static u64 *ct, nch, cc, dpos;
static void flush(void) { if (!cn) return; memset(cb + cn, 0, CS - cn); static u8 o[CS + CS / 100 + 64]; u32 l = lz4(cb, CS, o); if (nch + 2 > cc) { cc = cc * 2 + 4096; ct = realloc(ct, cc * 8); } if (l < CS) { ct[nch++] = dpos; fwrite(o, 1, l, fo); dpos += l; } else { ct[nch++] = dpos | 1ull << 63; fwrite(cb, 1, CS, fo); dpos += CS; } cn = 0; }
static void put(const u8 *b, u64 n) { while (n) { u32 c = CS - cn < n ? CS - cn : n; if (b) { memcpy(cb + cn, b, c); b += c; } else memset(cb + cn, 0, c); cn += c; n -= c; if (cn == CS) flush(); } }
int main(int c, char **v) {
    if (c < 3) die("uso: mkzpk salida.zpk raiz.tar [-x exclusiones] [-a ruta=archivo]"); hcap = 1 << 18; ht = calloc(hcap, 4); ncap = 4096; nd = calloc(ncap, sizeof *nd); nd[0].path = "";
    for (int i = 3; i + 1 < c; i += 2) if (!strcmp(v[i], "-x")) { u64 n; char *b = (char *)slurp(v[i + 1], &n); for (char *l = strtok(b, "\n"); l; l = strtok(0, "\n")) if (*l && *l != '#' && nex < 4096) ex[nex++] = l; }
    u64 tn; u8 *t = slurp(v[2], &tn); char lname[1100] = "", llink[1100] = ""; u64 psize = 0; int hp = 0;
    for (u64 o = 0; o + 512 <= tn;) {
        u8 *h = t + o; if (!h[0]) break; u64 sz = hp ? psize : oct(h + 124, 12); u8 ty = h[156], *d = h + 512; if (o + 512 + sz > tn) die("tar cortado"); o += 512 + ((sz + 511) & ~511ull); char nm[1100], ln[1100];
        if (ty == 'L') { snprintf(lname, sizeof lname, "%.*s", (int)sz, d); continue; } if (ty == 'K') { snprintf(llink, sizeof llink, "%.*s", (int)sz, d); continue; } if (ty == 'g') continue;
        if (ty == 'x') { for (u64 p = 0; p < sz;) { int l = atoi((char *)d + p); if (l <= 0) break; char *k = strchr((char *)d + p, ' ') + 1; int kl = l - (k - (char *)d - p) - 1; if (!strncmp(k, "path=", 5)) snprintf(lname, sizeof lname, "%.*s", kl - 5, k + 5); else if (!strncmp(k, "linkpath=", 9)) snprintf(llink, sizeof llink, "%.*s", kl - 9, k + 9); else if (!strncmp(k, "size=", 5)) { psize = strtoull(k + 5, 0, 10); hp = 1; } p += l; } continue; }
        if (lname[0]) strcpy(nm, lname); else if (!memcmp(h + 257, "ustar", 5) && h[345]) snprintf(nm, sizeof nm, "%.155s/%.100s", h + 345, h); else snprintf(nm, sizeof nm, "%.100s", h); if (llink[0]) strcpy(ln, llink); else snprintf(ln, sizeof ln, "%.100s", h + 157); lname[0] = llink[0] = 0; hp = 0;
        char *p = clean(nm); if (!*p || excluded(p)) continue; u32 m = oct(h + 100, 8) & 07777;
        if (ty == '5') { u32 i = add(p, 040000 | m); nd[i].mode = 040000 | m; } else if (ty == '2') { u32 i = add(p, 0120777); nd[i].link = strdup(ln); } else if (ty == '0' || ty == 0) { u32 i = add(p, 0100000 | m); nd[i].size = sz; nd[i].data = d; }
        else if (ty == '1') { u32 f = find(clean(ln)); if (f) { u32 i = add(p, nd[f - 1].mode); nd[i].size = nd[f - 1].size; nd[i].data = nd[f - 1].data; } }
    }
    for (int i = 3; i + 1 < c; i += 2) if (!strcmp(v[i], "-a")) { char *e = strchr(v[i + 1], '='); if (!e) die("-a ruta=archivo"); *e = 0; u64 n; u8 *b = slurp(e + 1, &n); u32 k = add(clean(v[i + 1]), 0100644); nd[k].mode = !memcmp(b, "\177ELF", n > 4 ? 4 : 1) || (n > 2 && b[0] == '#' && b[1] == '!') ? 0100755 : 0100644; nd[k].size = n; nd[k].data = b; free(nd[k].link); nd[k].link = 0; }
    /* los nodos ya salen con el padre antes que el hijo */
    u64 pos = 0, in = 0; for (u32 i = 1; i <= nn; i++) { node_t *n = &nd[i]; in += sizeof(ent_t) + strlen(n->name) + (n->link ? strlen(n->link) : 0); if (n->size) { n->off = pos; pos += (n->size + 4095) & ~4095ull; } }
    fo = fopen(v[1], "wb"); if (!fo) die("no se puede crear la salida"); hdr_t h = {"ZPK1", 1, nn, SH, sizeof h, in, 0, 0, 0, 0}; fwrite(&h, sizeof h, 1, fo);
    for (u32 i = 1; i <= nn; i++) { node_t *n = &nd[i]; ent_t e = {n->parent, n->mode, n->size, n->off, strlen(n->name), n->link ? strlen(n->link) : 0}; fwrite(&e, sizeof e, 1, fo); fwrite(n->name, 1, e.nl, fo); if (e.ll) fwrite(n->link, 1, e.ll, fo); }
    h.nch = (pos + CS - 1) >> SH; h.ctab = sizeof h + in; h.data = h.ctab + (h.nch + 1) * 8; u64 z = 0; for (u64 i = 0; i <= h.nch; i++) fwrite(&z, 8, 1, fo);
    for (u32 i = 1; i <= nn; i++) if (nd[i].size) { put(nd[i].data, nd[i].size); put(0, (4096 - (nd[i].size & 4095)) & 4095); } flush(); if (!ct) ct = calloc(1, 8); ct[nch] = dpos; if (nch != h.nch) die("cuenta de trozos");
    h.total = h.data + dpos; fseeko(fo, 0, SEEK_SET); fwrite(&h, sizeof h, 1, fo); fseeko(fo, h.ctab, SEEK_SET); fwrite(ct, 8, nch + 1, fo); fclose(fo);
    printf("%s: %u archivos, %llu MB sin comprimir, %llu MB\n", v[1], nn, (unsigned long long)pos >> 20, (unsigned long long)h.total >> 20); return 0;
}
