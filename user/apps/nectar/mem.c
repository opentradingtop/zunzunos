/* Nectar: memoria. Todo lo que ve el programa de Windows vive por debajo de NX_LOW_TOP (0x7C000000), asi sirve
   tambien a los programas de 32 bits. El kernel reserva las zonas (z_vmem) y pone las paginas a cero al tocarlas. */
#include "nx.h"

static inline long z_vmem(int op, u64 a, u64 n) { return SC3(118, op, a, n); }

void nx_lock(volatile int *l) { while (__atomic_exchange_n(l, 1, __ATOMIC_ACQUIRE)) z_yield(); }
void nx_unlock(volatile int *l) { __atomic_store_n(l, 0, __ATOMIC_RELEASE); }

/* ---------- zonas reservadas (VirtualAlloc) ---------- */
#define MAXV 2048
static nx_vreg V[MAXV]; static int nv; static volatile int vlock;
static int v_overlap(u64 a, u64 n) { for (int i = 0; i < nv; i++) if (a < V[i].base + V[i].size && a + n > V[i].base) return 1; return 0; }
static int v_add(u64 a, u64 n, int kind) {
    if (nv >= MAXV) return 0; int i = nv; while (i > 0 && V[i - 1].base > a) { V[i] = V[i - 1]; i--; }
    V[i].base = a; V[i].size = n; V[i].kind = kind; V[i].prot = 0x40; nv++; return 1;
}
u64 nx_vres(u64 addr, u64 size, int kind) {
    if (!size) return 0;
    size = ALIGN(size, 4096); u64 r = 0; nx_lock(&vlock);
    if (addr) {
        addr &= ~0xFFFFUL;
        if (!v_overlap(addr, size) && !z_vmem(0, addr, size)) { if (v_add(addr, size, kind)) r = addr; else z_vmem(1, addr, size); }
    } else {
        u64 a = 0x01000000UL;
        for (int tries = 0; tries < 100000 && a + size <= NX_LOW_TOP; tries++) {
            int hit = -1; for (int i = 0; i < nv; i++) if (a < V[i].base + V[i].size && a + size > V[i].base) { hit = i; break; }
            if (hit >= 0) { a = ALIGN(V[hit].base + V[hit].size, 0x10000); continue; }
            if (!z_vmem(0, a, size)) { if (v_add(a, size, kind)) r = a; else z_vmem(1, a, size); break; }
            a += 0x10000;
        }
    }
    nx_unlock(&vlock); return r;
}
int nx_vfree(u64 addr) {
    nx_lock(&vlock); int ok = 0;
    for (int i = 0; i < nv; i++) if (V[i].base == addr) { z_vmem(1, addr, V[i].size); memmove(V + i, V + i + 1, (nv - i - 1) * sizeof *V); nv--; ok = 1; break; }
    nx_unlock(&vlock); return ok;
}
int nx_vdiscard(u64 addr, u64 size) { return z_vmem(2, addr & ~4095UL, ALIGN(size + (addr & 4095), 4096)) == 0; }
nx_vreg *nx_vfind(u64 a) { for (int i = 0; i < nv; i++) if (a >= V[i].base && a < V[i].base + V[i].size) return &V[i]; return 0; }

/* ---------- monton ---------- */
/* Bloques pequenos por clases de tamano (listas libres); medianos por numero de paginas; grandes, una zona cada uno.
   Cabecera de 16 bytes: tamano pedido, marca y clase. */
#define MAGIC 0x4E584842u
typedef struct { u64 req; u32 magic, cls; } bh;
static const u32 CLS[] = {16, 32, 48, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 448, 512, 640, 768, 896, 1024, 1280, 1536, 1792, 2048, 2560, 3072, 3584, 4080};
#define NCLS (int)(sizeof CLS / sizeof CLS[0])
#define NPG 64
#define BIGC 1000
static void *fl[NCLS], *fp[NPG + 1]; static u8 *bump, *bump_end; static volatile int hlock;
static u8 *carve(u64 n) {
    if (bump + n > bump_end) {
        u64 sz = n > (4UL << 20) ? ALIGN(n, 1 << 20) : (4UL << 20);
        u64 a = nx_vres(0, sz, VK_HEAP); if (!a) return 0;
        bump = (u8 *)a; bump_end = bump + sz;
    }
    u8 *p = bump; bump += n; return p;
}
void *nx_alloc(u64 n) {
    if (n > (1UL << 40)) return 0;
    bh *b = 0; u32 cls;
    nx_lock(&hlock);
    if (n + 16 <= 4096) {
        int c = 0; while (CLS[c] < n) c++; cls = c;
        if (fl[c]) { b = fl[c]; fl[c] = *(void **)b; } else b = (bh *)carve(CLS[c] + 16);
    } else if (n + 16 <= NPG * 4096UL) {
        int pg = (n + 16 + 4095) / 4096; cls = 100 + pg;
        if (fp[pg]) { b = fp[pg]; fp[pg] = *(void **)b; } else b = (bh *)carve((u64)pg * 4096);
    } else {
        nx_unlock(&hlock); cls = BIGC;
        u64 a = nx_vres(0, n + 16, VK_HEAP); if (!a) return 0; b = (bh *)a; nx_lock(&hlock);
    }
    nx_unlock(&hlock);
    if (!b) return 0;
    b->req = n; b->magic = MAGIC; b->cls = cls; return b + 1;
}
static u64 usable(bh *b) { return b->cls < NCLS ? CLS[b->cls] : b->cls < BIGC ? (u64)(b->cls - 100) * 4096 - 16 : ALIGN(b->req + 16, 4096) - 16; }
void nx_free(void *p) {
    if (!p) return; bh *b = (bh *)p - 1;
    if (b->magic != MAGIC) { nx_note("nectar: free de un bloque que no es del monton (0x%lx)", (unsigned long)p); return; }
    b->magic = 0;
    if (b->cls == BIGC) { nx_vfree((u64)b); return; }
    nx_lock(&hlock);
    if (b->cls < NCLS) { *(void **)b = fl[b->cls]; fl[b->cls] = b; }
    else { int pg = b->cls - 100; *(void **)b = fp[pg]; fp[pg] = b; }
    nx_unlock(&hlock);
}
u64 nx_size(void *p) { if (!p) return 0; bh *b = (bh *)p - 1; return b->magic == MAGIC ? b->req : 0; }
void *nx_calloc(u64 n) { void *p = nx_alloc(n); if (p) memset(p, 0, n); return p; }
void *nx_realloc(void *p, u64 n) {
    if (!p) return nx_alloc(n); if (!n) { nx_free(p); return 0; }
    bh *b = (bh *)p - 1; if (b->magic != MAGIC) return 0;
    if (n <= usable(b)) { b->req = n; return p; }
    void *q = nx_alloc(n); if (!q) return 0; memcpy(q, p, MIN(n, b->req)); nx_free(p); return q;
}
char *nx_strdup(const char *s) { long n = strlen(s) + 1; char *d = nx_alloc(n); if (d) memcpy(d, s, n); return d; }

/* ---------- textos ---------- */
int nx_acp = 1252;
/* Windows-1252: 0x80-0x9F; el resto coincide con Latin-1 */
static const u16 W1252[32] = {0x20AC,0x81,0x201A,0x0192,0x201E,0x2026,0x2020,0x2021,0x02C6,0x2030,0x0160,0x2039,0x0152,0x8D,0x017D,0x8F,
    0x90,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,0x02DC,0x2122,0x0161,0x203A,0x0153,0x9D,0x017E,0x0178};
/* pagina 850 (consola en espanol), 0x80-0xFF */
static const u16 C850[128] = {0xC7,0xFC,0xE9,0xE2,0xE4,0xE0,0xE5,0xE7,0xEA,0xEB,0xE8,0xEF,0xEE,0xEC,0xC4,0xC5,0xC9,0xE6,0xC6,0xF4,0xF6,0xF2,0xFB,0xF9,0xFF,0xD6,0xDC,0xF8,0xA3,0xD8,0xD7,0x192,
    0xE1,0xED,0xF3,0xFA,0xF1,0xD1,0xAA,0xBA,0xBF,0xAE,0xAC,0xBD,0xBC,0xA1,0xAB,0xBB,0x2591,0x2592,0x2593,0x2502,0x2524,0xC1,0xC2,0xC0,0xA9,0x2563,0x2551,0x2557,0x255D,0xA2,0xA5,0x2510,
    0x2514,0x2534,0x252C,0x251C,0x2500,0x253C,0xE3,0xC3,0x255A,0x2554,0x2569,0x2566,0x2560,0x2550,0x256C,0xA4,0xF0,0xD0,0xCA,0xCB,0xC8,0x131,0xCD,0xCE,0xCF,0x2518,0x250C,0x2588,0x2584,0xA6,0xCC,0x2580,
    0xD3,0xDF,0xD4,0xD2,0xF5,0xD5,0xB5,0xFE,0xDE,0xDA,0xDB,0xD9,0xFD,0xDD,0xAF,0xB4,0xAD,0xB1,0x2017,0xBE,0xB6,0xA7,0xF7,0xB8,0xB0,0xA8,0xB7,0xB9,0xB3,0xB2,0x25A0,0xA0};
/* pagina 437 (consolas de EE. UU.): solo cambia 0x80-0xFF */
static const u16 C437[128] = {0xC7,0xFC,0xE9,0xE2,0xE4,0xE0,0xE5,0xE7,0xEA,0xEB,0xE8,0xEF,0xEE,0xEC,0xC4,0xC5,0xC9,0xE6,0xC6,0xF4,0xF6,0xF2,0xFB,0xF9,0xFF,0xD6,0xDC,0xA2,0xA3,0xA5,0x20A7,0x192,
    0xE1,0xED,0xF3,0xFA,0xF1,0xD1,0xAA,0xBA,0xBF,0x2310,0xAC,0xBD,0xBC,0xA1,0xAB,0xBB,0x2591,0x2592,0x2593,0x2502,0x2524,0x2561,0x2562,0x2556,0x2555,0x2563,0x2551,0x2557,0x255D,0x255C,0x255B,0x2510,
    0x2514,0x2534,0x252C,0x251C,0x2500,0x253C,0x255E,0x255F,0x255A,0x2554,0x2569,0x2566,0x2560,0x2550,0x256C,0x2567,0x2568,0x2564,0x2565,0x2559,0x2558,0x2552,0x2553,0x256B,0x256A,0x2518,0x250C,0x2588,0x2584,0x258C,0x2590,0x2580,
    0x3B1,0xDF,0x393,0x3C0,0x3A3,0x3C3,0xB5,0x3C4,0x3A6,0x398,0x3A9,0x3B4,0x221E,0x3C6,0x3B5,0x2229,0x2261,0xB1,0x2265,0x2264,0x2320,0x2321,0xF7,0x2248,0xB0,0x2219,0xB7,0x221A,0x207F,0xB2,0x25A0,0xA0};
u32 cp_to_uni(int cp, u8 c) {
    if (c < 0x80) return c;
    if (cp == 850) return C850[c - 0x80]; if (cp == 437) return C437[c - 0x80];
    if (cp == 1252 && c < 0xA0) return W1252[c - 0x80];
    return c;
}
int uni_to_cp(int cp, u32 u) {
    if (u < 0x80) return u;
    if (cp == 850 || cp == 437) { const u16 *t = cp == 850 ? C850 : C437; for (int i = 0; i < 128; i++) if (t[i] == u) return 0x80 + i; return '?'; }
    if (u >= 0xA0 && u < 0x100) return u;
    for (int i = 0; i < 32; i++) if (W1252[i] == u) return 0x80 + i;
    return '?';
}
int wlen(const WCHAR *w) { int n = 0; if (w) while (w[n]) n++; return n; }
static int put8(u32 c, char *o, int cap, int k) { char t[4]; int l = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
    if (l == 4) { t[0] = 0xF0 | c >> 18; t[1] = 0x80 | (c >> 12 & 63); t[2] = 0x80 | (c >> 6 & 63); t[3] = 0x80 | (c & 63); } else utf8_put(c, t);
    if (k + l >= cap) return -1; memcpy(o + k, t, l); return l; }
int nx_a2u(const char *a, int n, char *o, int cap) {
    int k = 0; if (!a) { if (cap) o[0] = 0; return 0; }
    for (int i = 0; n < 0 ? a[i] != 0 : i < n; i++) { int l = put8(cp_to_uni(nx_acp, a[i]), o, cap, k); if (l < 0) break; k += l; }
    if (cap) o[k] = 0; return k;
}
int nx_w2u(const WCHAR *w, int n, char *o, int cap) {
    int k = 0; if (!w) { if (cap) o[0] = 0; return 0; }
    for (int i = 0; n < 0 ? w[i] != 0 : i < n; i++) {
        u32 c = w[i]; if (c >= 0xD800 && c < 0xDC00 && (n < 0 || i + 1 < n) && w[i + 1] >= 0xDC00 && w[i + 1] < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (w[i + 1] - 0xDC00); i++; }
        int l = put8(c, o, cap, k); if (l < 0) break; k += l;
    }
    if (cap) o[k] = 0; return k;
}
static u32 next8(const char **s) { const u8 *p = (const u8 *)*s; u32 c = *p++;
    if (c >= 0xF0 && (p[0] & 0xC0) == 0x80) { c = (c & 7) << 18 | (p[0] & 63) << 12 | (p[1] & 63) << 6 | (p[2] & 63); p += 3; }
    else if (c >= 0xE0 && (p[0] & 0xC0) == 0x80) { c = (c & 15) << 12 | (p[0] & 63) << 6 | (p[1] & 63); p += 2; }
    else if (c >= 0xC0 && (p[0] & 0xC0) == 0x80) { c = (c & 31) << 6 | (p[0] & 63); p++; }
    *s = (const char *)p; return c; }
int nx_u2a(const char *u, char *o, int cap) { int k = 0; if (!u) u = ""; while (*u && k + 1 < cap) o[k++] = uni_to_cp(nx_acp, next8(&u)); if (cap) o[k] = 0; return k; }
int nx_u2w(const char *u, WCHAR *o, int cap) {
    int k = 0; if (!u) u = "";
    while (*u) { u32 c = next8(&u); if (c >= 0x10000) { if (k + 2 >= cap) break; c -= 0x10000; o[k++] = 0xD800 + (c >> 10); o[k++] = 0xDC00 + (c & 1023); } else { if (k + 1 >= cap) break; o[k++] = c; } }
    if (cap) o[k] = 0; return k;
}
char *nx_a2u_dup(const char *a) { if (!a) return 0; int n = strlen(a) * 3 + 1; char *o = nx_alloc(n); nx_a2u(a, -1, o, n); return o; }
char *nx_w2u_dup(const WCHAR *w) { if (!w) return 0; int n = wlen(w) * 4 + 1; char *o = nx_alloc(n); nx_w2u(w, -1, o, n); return o; }

/* ---------- rutas ---------- */
char nx_cdir[300] = "C:\\"; char nx_croot[64] = "/sys/NECTAR/C";
static int drive_root(char d, char *o, int cap) {
    d = toupper(d);
    if (d == 'Z') { o[0] = 0; return 0; }
    if (d == 'C') { strncpy0(o, nx_croot, cap); return 0; }
    snprintf(o, cap, "%.*s/%c", (int)(strlen(nx_croot) - 2), nx_croot, d); return 0;
}
int nx_path(const char *w, char *z, int cap) {
    char t[600], full[700];
    if (!w) return -1;
    if (!strncmp(w, "\\\\?\\", 4) || !strncmp(w, "\\\\.\\", 4)) w += 4;
    int k = 0; for (; w[k] && k < 599; k++) t[k] = w[k] == '\\' ? '/' : w[k]; t[k] = 0;
    if (t[0] && t[1] == ':') snprintf(full, sizeof full, "%s", t);
    else if (t[0] == '/') snprintf(full, sizeof full, "%c:%s", nx_cdir[0], t);
    else { char cd[310]; int i = 0; for (; nx_cdir[i] && i < 300; i++) cd[i] = nx_cdir[i] == '\\' ? '/' : nx_cdir[i]; cd[i] = 0; snprintf(full, sizeof full, "%s/%s", cd, t); }
    char root[80]; drive_root(full[0], root, 80);
    /* componentes: quitar . y .., barras repetidas y espacios o puntos finales (como Windows) */
    char out[700]; int ol = snprintf(out, sizeof out, "%s", root); const char *p = full + 2;
    while (*p) {
        while (*p == '/') p++; if (!*p) break;
        const char *e = p; while (*e && *e != '/') e++;
        int n = e - p; while (n > 0 && (p[n - 1] == ' ' || (p[n - 1] == '.' && !(n == 1 || (n == 2 && p[0] == '.'))))) n--;
        if (n == 1 && p[0] == '.') {}
        else if (n == 2 && p[0] == '.' && p[1] == '.') { int rl = strlen(root); while (ol > rl && out[ol - 1] != '/') ol--; if (ol > rl) ol--; out[ol] = 0; }
        else if (n > 0 && ol + n + 2 < (int)sizeof out) { out[ol++] = '/'; memcpy(out + ol, p, n); ol += n; out[ol] = 0; }
        p = e;
    }
    if (!ol) { out[0] = '/'; out[1] = 0; }
    strncpy0(z, out, cap); return 0;
}
void nx_winpath(const char *z, char *w, int cap) {
    int cl = strlen(nx_croot); char t[600];
    if (!strncasecmp(z, nx_croot, cl) && (z[cl] == '/' || !z[cl])) snprintf(t, sizeof t, "C:%s", z[cl] ? z + cl : "/");
    else snprintf(t, sizeof t, "Z:%s", z);
    for (char *p = t; *p; p++) if (*p == '/') *p = '\\';
    strncpy0(w, t, cap);
}

/* ---------- fechas ---------- */
i64 nx_days(int y, int m, int d) { y -= m <= 2; i64 era = (y >= 0 ? y : y - 399) / 400; int yoe = y - era * 400; int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1; int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy; return era * 146097 + doe - 719468; }
void nx_civil(i64 z, int *y, int *m, int *d) { z += 719468; i64 era = (z >= 0 ? z : z - 146096) / 146097; int doe = z - era * 146097; int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365; int doy = doe - (365 * yoe + yoe / 4 - yoe / 100); int mp = (5 * doy + 2) / 153;
    *d = doy - (153 * mp + 2) / 5 + 1; *m = mp < 10 ? mp + 3 : mp - 9; *y = yoe + era * 400 + (*m <= 2); }
u64 nx_now_ft(void) { u32 t[6]; z_time(t); i64 s = nx_days(t[5], t[4], t[3]) * 86400 + t[2] * 3600 + t[1] * 60 + t[0]; return (u64)s * 10000000ULL + FT_EPOCH + (z_ms() % 1000) * 10000ULL; }
