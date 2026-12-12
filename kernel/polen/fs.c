/* Polen: archivos. La raiz que ven los programas es un arbol en memoria que nace del indice del paquete (.zpk);
   el contenido se lee y descomprime por trozos la primera vez que hace falta. Lo que escriben se queda en memoria.
   /proc y /dev son minimos y /zunzun lleva a las unidades de ZunzunOS. */
#include "polen.h"
static u32 next_ino = 10; static u64 next_ck = 3;
#define HN 8192
static dent_t *htab[HN];
u64 lx_real_ns(void);

/* ---------- nodos y paginas ---------- */
node_t *node_new(int type, u32 mode) { node_t *n = kzalloc(sizeof *n); if (!n) return 0; n->type = type; n->mode = mode; n->refs = 1; n->nlink = 1; n->ino = next_ino++; n->uid = 1000; n->mt = n->ct = lx_real_ns(); return n; }
void node_ref(node_t *n) { n->refs++; }
static void pages_free(node_t *n, u64 from) {
    for (u64 b = from / 512; b < n->npg; b++) { if (!n->pg[b]) continue; int left = 0;
        for (int i = 0; i < 512; i++) if (n->pg[b][i]) { if (b * 512 + i >= from) { pg_put(n->pg[b][i]); n->pg[b][i] = 0; n->npages--; } else left = 1; }
        if (!left) { pmm_free(V2P(n->pg[b])); n->pg[b] = 0; } }
}
void node_put(node_t *n) {
    if (!n || --n->refs > 0) return;
    pages_free(n, 0); kfree(n->pg); kfree(n->link); while (n->lk) { flk_t *l = n->lk; n->lk = l->next; kfree(l); } kfree(n);
}
static u64 *slot(node_t *n, u64 idx, int make) {
    if (idx >= LX_FMAX / PAGE) return 0;
    u64 b = idx / 512;
    if (b >= n->npg) { if (!make) return 0; u32 c = MAX(b + 1, n->npg ? n->npg * 2 : 1); u64 **p = kzalloc(c * 8); if (!p) return 0; if (n->pg) { memcpy(p, n->pg, n->npg * 8); kfree(n->pg); } n->pg = p; n->npg = c; }
    if (!n->pg[b]) { if (!make) return 0; u64 pa = pmm_alloc(); if (!pa) return 0; memset(P2V(pa), 0, PAGE); n->pg[b] = P2V(pa); }
    return &n->pg[b][idx % 512];
}
u64 node_peek(node_t *n, u64 idx) { u64 *s = slot(n, idx, 0); return s ? *s : 0; }

/* ---------- paquete .zpk ---------- */
typedef struct PACKED { char magic[4]; u32 ver, nnodes, shift; u64 idx, idxn, ctab, nch, data, total; } zhdr_t;
typedef struct PACKED { u32 parent, mode; u64 size, off; u16 nl, ll; } zent_t;
typedef struct zpk { char path[200]; file_t *f; mutex_t lock; u32 shift; u64 nch, data, cur; u64 *ctab; u8 *cb, *db; node_t *root; u64 rd; struct zpk *next; } zpk_t;
static zpk_t *zpks;
int lz4_dec(const u8 *s, u64 n, u8 *d, u64 cap) {   /* bloque LZ4 */
    const u8 *e = s + n; u8 *o = d, *oe = d + cap;
    while (s < e) {
        u32 t = *s++; u64 l = t >> 4; if (l == 15) { u8 b; do { if (s >= e) return -1; b = *s++; l += b; } while (b == 255); }
        if (l > (u64)(e - s) || l > (u64)(oe - o)) return -1; memcpy(o, s, l); o += l; s += l; if (s >= e) break;
        if (e - s < 2) return -1; u32 of = s[0] | s[1] << 8; s += 2; if (!of || of > (u64)(o - d)) return -1;
        l = t & 15; if (l == 15) { u8 b; do { if (s >= e) return -1; b = *s++; l += b; } while (b == 255); } l += 4;
        if (l > (u64)(oe - o)) return -1; u8 *m = o - of;
        if (of >= l) { memcpy(o, m, l); o += l; } else while (l--) *o++ = *m++;
    }
    return o - d;
}
static int zread(zpk_t *z, u64 off, void *b, u64 n) { z->f->pos = off; u64 g = 0; while (g < n) { i64 r = vfs_read(z->f, (u8 *)b + g, n - g); if (r <= 0) return LE_IO; g += r; } return 0; }
static int zload(node_t *n, u64 idx) {
    zpk_t *z = n->z; mutex_lock(&z->lock); int r = 0;
    if (node_peek(n, idx)) goto out;
    u64 ch = (n->zoff + idx * PAGE) >> z->shift, cs = 1UL << z->shift;
    if (z->cur != ch) {
        u64 a = z->ctab[ch], raw = a >> 63, len; a &= ~(1UL << 63); len = (z->ctab[ch + 1] & ~(1UL << 63)) - a; z->cur = ~0UL;
        if (len > (raw ? cs : cs + 4096) || (r = zread(z, z->data + a, raw ? z->db : z->cb, len))) { r = LE_IO; goto out; }
        if (!raw) { int k = lz4_dec(z->cb, len, z->db, cs); if (k < 0) { kprintf("polen: trozo %lu del paquete danado\n", ch); r = LE_IO; goto out; } if ((u64)k < cs) memset(z->db + k, 0, cs - k); }
        z->cur = ch; z->rd += len;
    }
    for (u64 o = 0; o < cs; o += PAGE) {
        u64 la = (ch << z->shift) + o; if (la < n->zoff) continue; u64 i = (la - n->zoff) >> 12; if (i * PAGE >= n->zsize) break;
        u64 *s = slot(n, i, 1); if (!s) { r = LE_NOMEM; break; } if (*s) continue;
        u64 pa = upage(); if (!pa) { r = LE_NOMEM; break; } u8 *d = P2V(pa); u64 l = MIN(PAGE, n->zsize - i * PAGE); memcpy(d, z->db + o, l); if (l < PAGE) memset(d + l, 0, PAGE - l); *s = pa; n->npages++;
    }
out: mutex_unlock(&z->lock); return r;
}
u64 node_page(node_t *n, u64 idx, int make) {
    u64 *s = slot(n, idx, 0); if (s && *s) return *s;
    if (n->z && idx * PAGE < n->zsize) { if (zload(n, idx)) return 0; return node_peek(n, idx); }
    if (!make) return 0;
    u64 pa = upage(); if (!pa) return 0; memset(P2V(pa), 0, PAGE); s = slot(n, idx, 1); if (!s) { pmm_free(pa); return 0; } *s = pa; n->npages++; return pa;
}
int node_trunc(node_t *n, u64 size) {
    if (size > LX_FMAX) return LE_FBIG;
    if (size < n->size) { u64 p = ALIGN(size, PAGE) >> 12; pages_free(n, p); if (size & (PAGE - 1)) { u64 pa = node_page(n, size >> 12, 0); if (pa) memset((u8 *)P2V(pa) + (size & (PAGE - 1)), 0, PAGE - (size & (PAGE - 1))); } n->zsize = MIN(n->zsize, size); }
    n->size = size; n->mt = lx_real_ns(); return 0;
}
i64 node_rw(node_t *n, u64 pos, u64 ub, void *kb, u64 len, int wr) {
    if (!wr) { if (pos >= n->size) return 0; len = MIN(len, n->size - pos); }
    else { if (!len) return 0; if (pos >= LX_FMAX) return LE_FBIG; len = MIN(len, LX_FMAX - pos); }
    u64 done = 0;
    while (done < len) {
        u64 o = pos & (PAGE - 1), c = MIN(PAGE - o, len - done), pa = node_page(n, pos >> 12, wr); int r = 0;
        if (!pa && wr) return done ? (i64)done : LE_NOSPC;
        if (!pa && n->z && pos < n->zsize) return done ? (i64)done : LE_IO;
        if (pa) pg_ref(pa);   /* la copia puede esperar al disco y, mientras, otro hilo recortar el archivo */
        if (wr) { u8 *d = (u8 *)P2V(pa) + o; if (kb) memcpy(d, (u8 *)kb + done, c); else r = cin(d, ub + done, c); }
        else if (!pa) { if (kb) memset((u8 *)kb + done, 0, c); else r = czero(ub + done, c); }
        else { u8 *d = (u8 *)P2V(pa) + o; if (kb) memcpy((u8 *)kb + done, d, c); else r = cout(ub + done, d, c); }
        if (pa) pg_put(pa); if (r) return done ? (i64)done : r;
        done += c; pos += c; if (wr && pos > n->size) n->size = pos;
    }
    if (wr && done) n->mt = lx_real_ns();
    return done;
}

/* ---------- carpetas ---------- */
static u32 hname(node_t *d, const char *s) { u32 h = 2166136261u ^ (u32)((u64)d >> 5); while (*s) h = (h ^ (u8)*s++) * 16777619u; return h; }
static dent_t *dfind(node_t *d, const char *nm) { u32 h = hname(d, nm); for (dent_t *e = htab[h % HN]; e; e = e->hn) if (e->h == h && e->dir == d && !strcmp(e->name, nm)) return e; return 0; }
static int dadd(node_t *d, const char *nm, node_t *n) {   /* la entrada guarda su propia referencia */
    u64 l = strlen(nm); dent_t *e = kmalloc(sizeof *e + l + 1); if (!e) return LE_NOMEM;
    memcpy(e->name, nm, l + 1); e->dir = d; e->n = n; e->h = hname(d, nm); e->ck = next_ck++; e->hn = htab[e->h % HN]; htab[e->h % HN] = e; e->next = d->ents; d->ents = e; d->nents++;
    node_ref(n); if (n->type == N_DIR) { n->parent = d; d->nlink++; } else if (!n->parent) n->parent = d; d->mt = lx_real_ns(); return 0;
}
static void ddel(dent_t *e) {
    node_t *d = e->dir, *n = e->n; for (dent_t **p = &htab[e->h % HN]; *p; p = &(*p)->hn) if (*p == e) { *p = e->hn; break; }
    for (dent_t **p = &d->ents; *p; p = &(*p)->next) if (*p == e) { *p = e->next; break; }
    d->nents--; if (n->type == N_DIR) d->nlink--; if (n->parent == d) n->parent = 0; d->mt = lx_real_ns(); kfree(e); node_put(n);
}
node_t *fs_mk(node_t *dir, const char *name, int type, u32 mode) { node_t *n = node_new(type, mode); if (!n) return 0; if (type == N_DIR) n->nlink = 2; if (dadd(dir, name, n)) { node_put(n); return 0; } return n; }   /* devuelve una referencia */
void fs_path(node_t *n, char *o, int cap) {
    char b[1024]; int p = sizeof b - 1; b[p] = 0; node_t *r = cur->proc && cur->proc->lx ? LP->root : 0;
    if (n->type == N_ZD || n->type == N_ZF) { snprintf(o, cap, "/zunzun%s", n->link); return; }
    while (n && n != r && n->parent) {
        dent_t *e = n->parent->ents; while (e && e->n != n) e = e->next; if (!e) break;
        int l = strlen(e->name); if (p < l + 1) break; p -= l; memcpy(b + p, e->name, l); b[--p] = '/'; n = n->parent;
    }
    strncpy0(o, b[p] ? b + p : "/", cap);
}
static node_t *pathmk(node_t *r, const char *p, int type, u32 mode) {
    char c[256]; node_t *d = r;
    for (;;) {
        while (*p == '/') p++; int k = 0; while (*p && *p != '/' && k < 255) c[k++] = *p++; c[k] = 0; while (*p == '/') p++;
        dent_t *e = dfind(d, c); int last = !*p;
        if (e) { d = e->n; if (last) return d->type == type ? d : 0; if (d->type != N_DIR) return 0; continue; }
        node_t *n = fs_mk(d, c, last ? type : N_DIR, last ? mode : S_IFDIR | 0755); if (!n) return 0; node_put(n); d = n; if (last) return d;
    }
}
int fs_mount(const char *path, node_t **root) {
    for (zpk_t *z = zpks; z; z = z->next) if (!strcmp(z->path, path)) { *root = z->root; return 0; }
    zpk_t *z = kzalloc(sizeof *z); int r = LE_NOMEM; u8 *ix = 0; node_t **t = 0; zhdr_t h; if (!z) return r;
    strncpy0(z->path, path, sizeof z->path); if ((r = vfs_open(path, O_READ, &z->f))) { kfree(z); return r; }
    r = LE_INVAL; if (zread(z, 0, &h, sizeof h) || memcmp(h.magic, "ZPK1", 4) || h.ver != 1 || h.shift < 14 || h.shift > 20 || h.total != z->f->size || h.nnodes > 200000 || h.idxn > (64UL << 20) || h.nch > (1UL << 22)) goto bad;
    r = LE_NOMEM; z->shift = h.shift; z->nch = h.nch; z->data = h.data; z->cur = ~0UL; z->ctab = kmalloc((h.nch + 1) * 8); z->cb = kmalloc((1UL << h.shift) + 4096); z->db = kmalloc(1UL << h.shift); ix = kmalloc(h.idxn); t = kzalloc((h.nnodes + 1) * 8);
    if (!z->ctab || !z->cb || !z->db || !ix || !t || pg_init()) goto bad;
    r = LE_IO; if (zread(z, h.ctab, z->ctab, (h.nch + 1) * 8) || zread(z, h.idx, ix, h.idxn)) goto bad;
    t[0] = z->root = node_new(N_DIR, S_IFDIR | 0755); z->root->parent = z->root; z->root->uid = 0; u64 o = 0;
    for (u32 i = 1; i <= h.nnodes; i++) {
        zent_t *e = (zent_t *)(ix + o); r = LE_INVAL; if (o + sizeof *e > h.idxn || o + sizeof *e + e->nl + e->ll > h.idxn || e->parent >= i || !t[e->parent] || t[e->parent]->type != N_DIR || e->nl > 250 || !e->nl) goto bad;
        char nm[256]; memcpy(nm, e + 1, e->nl); nm[e->nl] = 0; u32 k = e->mode & S_IFMT; int ty = k == S_IFDIR ? N_DIR : k == S_IFLNK ? N_LNK : N_REG;
        node_t *n = fs_mk(t[e->parent], nm, ty, e->mode); if (!n) { r = LE_NOMEM; goto bad; } n->uid = 0; n->mt = n->ct = 1735689600UL * 1000000000UL; t[i] = n; node_put(n);
        if (ty == N_LNK) { n->link = kmalloc(e->ll + 1); if (!n->link) { r = LE_NOMEM; goto bad; } memcpy(n->link, (u8 *)(e + 1) + e->nl, e->ll); n->link[e->ll] = 0; n->size = e->ll; }
        else if (ty == N_REG) { if (e->size > LX_FMAX || e->off > LX_FMAX || (e->size && (e->off & (PAGE - 1) || (e->off + e->size - 1) >> h.shift >= h.nch))) goto bad; n->z = z; n->zoff = e->off; n->size = n->zsize = e->size; }
        o += sizeof *e + e->nl + e->ll;
    }
    static const char *dirs[] = {"tmp", "run/user/1000", "dev/shm", "home/zunzun", "var/tmp", "var/cache/fontconfig"};
    for (unsigned i = 0; i < sizeof dirs / sizeof *dirs; i++) pathmk(z->root, dirs[i], N_DIR, S_IFDIR | (i == 1 || i == 3 ? 0700 : 0777));
    static const struct { const char *n; int d; } devs[] = {{"dev/null", 1}, {"dev/zero", 2}, {"dev/urandom", 3}, {"dev/random", 3}, {"dev/full", 4}, {"dev/console", 6}, {"dev/zunzun-sonido", 8}};
    for (unsigned i = 0; i < sizeof devs / sizeof *devs; i++) { node_t *n = pathmk(z->root, devs[i].n, N_CHR, S_IFCHR | 0666); r = LE_INVAL; if (!n) goto bad; n->dev = devs[i].d; }
    pathmk(z->root, "proc", N_PROC, S_IFDIR | 0555); node_t *zz = pathmk(z->root, "zunzun", N_ZD, S_IFDIR | 0755), *dn = pathmk(z->root, "etc/resolv.conf", N_REG, S_IFREG | 0644); if (!zz || !dn || !(zz->link = kzalloc(2))) goto bad; dn->dev = 77;
    for (u32 i = 0; i <= h.nnodes; i++) t[i]->mt = t[i]->ct = 1735689600UL * 1000000000UL;   /* al llenarlas, las carpetas quedaban con la hora del montaje */
    kfree(ix); kfree(t); z->next = zpks; zpks = z; *root = z->root; kprintf("polen: paquete %s montado (%u archivos, %lu MB)\n", path, h.nnodes, h.total >> 20); return 0;
bad:
    kfree(ix); kfree(t); kfree(z->ctab); kfree(z->cb); kfree(z->db); vfs_close(z->f); kfree(z); return r;
}

/* ---------- /proc ---------- */
static node_t *textnode(const char *b, u64 n) { node_t *t = node_new(N_REG, S_IFREG | 0444); if (t) { node_rw(t, 0, 0, (void *)b, n, 1); t->uid = 1000; } return t; }
static node_t *linknode(const char *b) { node_t *t = node_new(N_LNK, S_IFLNK | 0777); if (t) { u64 l = strlen(b); t->link = kmalloc(l + 1); memcpy(t->link, b, l + 1); t->size = l; } return t; }
static int count_threads; static void ct(task_t *t, void *a) { count_threads++; }
/* la "carpeta" lleva en dev el pid (0 = /proc) y en uid que es: 0 raiz, 1 proceso, 2 fd, 3 task, 4 sys y demas */
static node_t *procdir(int pid, int kind) { node_t *n = node_new(N_PROC, S_IFDIR | 0555); if (n) { n->dev = pid; n->uid = kind; } return n; }
static int atoi_(const char *s) { int v = 0; if (!*s) return -1; while (*s) { if (*s < '0' || *s > '9') return -1; v = v * 10 + *s++ - '0'; } return v; }
static node_t *proc_look(node_t *d, const char *nm, int *err) {
    char b[1200]; int n = 0; *err = 0; u64 tot = pmm_total_pages() * 4, fr = pmm_free_pages() * 4;
    if (d->uid == 1000 || d->uid == 0) {
        if (!strcmp(nm, "self")) return procdir(LP->pid, 1);
        if (!strcmp(nm, "thread-self")) return procdir(LP->pid, 1);
        int pid = atoi_(nm); if (pid > 0) { if (lxp_find(pid)) return procdir(pid, 1); *err = LE_NOENT; return 0; }
        if (!strcmp(nm, "sys")) return procdir(0, 4);
        if (!strcmp(nm, "meminfo")) n = snprintf(b, sizeof b, "MemTotal:       %8lu kB\nMemFree:        %8lu kB\nMemAvailable:   %8lu kB\nBuffers:               0 kB\nCached:                0 kB\nSwapCached:            0 kB\nSwapTotal:             0 kB\nSwapFree:              0 kB\n", tot, fr, fr);
        else if (!strcmp(nm, "cpuinfo")) n = snprintf(b, sizeof b, "processor\t: 0\nvendor_id\t: GenuineIntel\ncpu family\t: 6\nmodel\t\t: 42\nmodel name\t: %s\nstepping\t: 7\ncpu MHz\t\t: %lu.000\ncache size\t: 3072 KB\nphysical id\t: 0\nsiblings\t: 1\ncore id\t\t: 0\ncpu cores\t: 1\nflags\t\t: fpu tsc msr cx8 sep cmov mmx fxsr sse sse2 syscall nx lm\n\n", cpu_brand, tsc_khz / 1000);
        else if (!strcmp(nm, "uptime")) n = snprintf(b, sizeof b, "%lu.00 0.00\n", lx_ms() / 1000);
        else if (!strcmp(nm, "loadavg")) n = snprintf(b, sizeof b, "0.00 0.00 0.00 1/1 1\n");
        else if (!strcmp(nm, "version")) n = snprintf(b, sizeof b, "Linux version 6.6.0 (ZunzunOS Polen)\n");
        else if (!strcmp(nm, "stat")) n = snprintf(b, sizeof b, "cpu  %lu 0 0 0 0 0 0 0 0 0\ncpu0 %lu 0 0 0 0 0 0 0 0 0\nbtime %lu\n", ticks / 10, ticks / 10, lx_real_ns() / 1000000000UL - lx_ms() / 1000);
        else if (!strcmp(nm, "filesystems")) n = snprintf(b, sizeof b, "nodev\ttmpfs\nnodev\tproc\n");
        else if (!strcmp(nm, "mounts")) n = snprintf(b, sizeof b, "tmpfs / tmpfs rw 0 0\nproc /proc proc rw 0 0\n");
        else { *err = LE_NOENT; return 0; }
        return textnode(b, n);
    }
    if (d->uid == 4) {
        if (!strcmp(nm, "kernel") || !strcmp(nm, "vm") || !strcmp(nm, "fs") || !strcmp(nm, "net") || !strcmp(nm, "random") || !strcmp(nm, "inotify")) return procdir(0, 4);
        if (!strcmp(nm, "osrelease")) n = snprintf(b, sizeof b, "6.6.0\n"); else if (!strcmp(nm, "overcommit_memory")) n = snprintf(b, sizeof b, "1\n"); else if (!strcmp(nm, "max_user_watches")) n = snprintf(b, sizeof b, "65536\n");
        else if (!strcmp(nm, "boot_id") || !strcmp(nm, "uuid")) { u8 r[16]; lx_random(r, 16); n = snprintf(b, sizeof b, "%02x%02x%02x%02x-%02x%02x-4%02x%x-a%02x%x-%02x%02x%02x%02x%02x%02x\n", r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7] & 15, r[8], r[9] & 15, r[10], r[11], r[12], r[13], r[14], r[15]); }
        else if (!strcmp(nm, "cap_last_cap")) n = snprintf(b, sizeof b, "40\n"); else if (!strcmp(nm, "pid_max")) n = snprintf(b, sizeof b, "4194304\n"); else if (!strcmp(nm, "max_map_count")) n = snprintf(b, sizeof b, "1048576\n");
        else { *err = LE_NOENT; return 0; }
        return textnode(b, n);
    }
    lxp_t *p = lxp_find(d->dev); if (!p) { *err = LE_NOENT; return 0; }
    if (d->uid == 2) {   /* fd/N: el propio archivo abierto */
        int i = atoi_(nm); lxf_t *f = p->fs && i >= 0 && i < p->fs->cap ? p->fs->v[i].f : 0; if (!f) { *err = LE_NOENT; return 0; }
        if (f->n && (f->type == F_NODE || f->type == F_MEM)) { node_ref(f->n); return f->n; }
        snprintf(b, sizeof b, "anon:[%d]", f->type); return linknode(b);
    }
    if (d->uid == 3) { if (atoi_(nm) > 0) return procdir(p->pid, 1); *err = LE_NOENT; return 0; }
    if (!strcmp(nm, "fd")) return procdir(p->pid, 2); if (!strcmp(nm, "task")) return procdir(p->pid, 3);
    if (!strcmp(nm, "exe")) { if (!p->exe) { *err = LE_NOENT; return 0; } fs_path(p->exe, b, sizeof b); return linknode(b); }
    if (!strcmp(nm, "cwd") || !strcmp(nm, "root")) { fs_path(nm[0] == 'c' ? p->cwd : p->root, b, sizeof b); return linknode(b); }
    if (!strcmp(nm, "maps") || !strcmp(nm, "smaps")) { int cap = 2 << 20; char *m = kmalloc(cap); if (!m) { *err = LE_NOMEM; return 0; } n = p->mm ? mm_maps(p->mm, m, cap) : 0; node_t *t = textnode(m, n); kfree(m); return t; }
    if (!strcmp(nm, "cmdline")) return textnode(p->cmd ? p->cmd : "", p->cmdn);
    if (!strcmp(nm, "comm")) { n = snprintf(b, sizeof b, "%s\n", p->comm); return textnode(b, n); }
    if (!strcmp(nm, "environ") || !strcmp(nm, "mountinfo") || !strcmp(nm, "cgroup") || !strcmp(nm, "mounts") || !strcmp(nm, "auxv")) return textnode("", 0);
    if (!strcmp(nm, "oom_score_adj") || !strcmp(nm, "setgroups") || !strcmp(nm, "uid_map") || !strcmp(nm, "gid_map")) { node_t *t = textnode("0\n", 2); if (t) t->mode |= 0666; return t; }
    count_threads = 0; if (p->p) lx_tasks(p->p, ct, 0); u64 rss = p->mm ? p->mm->rss : 0, vs = 0; if (p->mm) for (int i = 0; i < p->mm->n; i++) vs += p->mm->v[i]->hi - p->mm->v[i]->lo;
    if (!strcmp(nm, "statm")) { n = snprintf(b, sizeof b, "%lu %lu 0 0 0 %lu 0\n", vs >> 12, rss, rss); return textnode(b, n); }
    if (!strcmp(nm, "stat")) { n = snprintf(b, sizeof b, "%d (%s) %c %d %d %d 0 -1 4194304 0 0 0 0 0 0 0 0 20 0 %d 0 0 %lu %lu 18446744073709551615 0 0 0 0 0 0 0 0 0 0 0 0 17 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n", p->pid, p->comm, p->zombie ? 'Z' : 'S', p->ppid, p->pgid, p->sid, count_threads, vs, rss); return textnode(b, n); }
    if (!strcmp(nm, "status")) { n = snprintf(b, sizeof b, "Name:\t%s\nUmask:\t%04x\nState:\t%s\nTgid:\t%d\nPid:\t%d\nPPid:\t%d\nTracerPid:\t0\nUid:\t1000\t1000\t1000\t1000\nGid:\t1000\t1000\t1000\t1000\nVmSize:\t%8lu kB\nVmRSS:\t%8lu kB\nThreads:\t%d\nSeccomp:\t0\n", p->comm, 0x22, p->zombie ? "Z (zombie)" : "S (sleeping)", p->pid, p->pid, p->ppid, vs >> 10, rss * 4, count_threads); return textnode(b, n); }
    *err = LE_NOENT; return 0;
}

/* ---------- busqueda de rutas ---------- */
/* que ven los programas de Linux de las unidades de ZunzunOS: las memorias y los demas discos, y del disco del sistema solo
   los documentos y el escritorio (ni ajustes, ni permisos de red, ni programas). Todas las rutas pasan por aqui */
static int zpath(char *p, int w) {
    static const char *sys[] = {"DOCS", "ESCRITORIO", 0}, *rd[] = {"tmp", 0}; char a[16], b[16]; int i = 1, k = 0; while (p[i] && p[i] != '/' && k < 15) a[k++] = p[i++]; a[k] = 0; while (p[i] == '/') i++; k = 0; while (p[i] && p[i] != '/' && k < 15) b[k++] = p[i++]; b[k] = 0;
    const char **l = !strcasecmp(a, "sys") ? sys : !strcasecmp(a, "rd") ? rd : 0; if (l && b[0]) { int ok = 0; for (; *l; l++) if (!strcasecmp(b, *l) && (!p[i] || p[i] == '/')) ok = 1; if (!ok) return E_ACCES; } if (l && !b[0] && w) return E_ACCES; return sess_path(p, w);
}
static node_t *zlook(node_t *d, const char *nm, int *err) {   /* unidades de ZunzunOS */
    char p[256]; if (snprintf(p, sizeof p, "%s/%s", d->link, nm) >= (int)sizeof p) { *err = LE_NAMETOOLONG; return 0; }
    int r = zpath(p, 0); zdirent_t *e = kmalloc(sizeof *e); if (!r) r = vfs_stat(p, e); if (r) { kfree(e); *err = r; return 0; }
    node_t *n = node_new(e->is_dir ? N_ZD : N_ZF, e->is_dir ? S_IFDIR | 0755 : S_IFREG | 0644); if (n) { n->size = e->size; n->mt = e->mtime ? e->mtime * 1000000000UL : n->mt; u64 l = strlen(p); n->link = kmalloc(l + 1); memcpy(n->link, p, l + 1); u32 h = 5381; for (char *q = p; *q; q++) h = h * 33 ^ (u8)*q; n->ino = h | 0x80000000; }
    kfree(e); return n;
}
static int nenl;   /* enlaces seguidos en la busqueda en curso: sin tope, unos pocos enlazados entre si no acabarian nunca */
static node_t *walk(node_t *at, const char *p, int follow, int *err, int depth, char *leaf) {
    /* con leaf se queda en la carpeta que contiene el ultimo componente y copia ahi su nombre */
    node_t *d = *p == '/' ? LP->root : at; char c[256]; *err = 0; node_ref(d); if (!depth) nenl = 0;
    for (;;) {
        while (*p == '/') p++; if (!*p) { if (leaf) leaf[0] = 0; return d; }
        int k = 0; while (*p && *p != '/') { if (k >= 255) { *err = LE_NAMETOOLONG; goto bad; } c[k++] = *p++; } c[k] = 0; int slash = *p == '/'; while (*p == '/') p++; int last = !*p;
        if (d->type != N_DIR && d->type != N_PROC && d->type != N_ZD) { *err = LE_NOTDIR; goto bad; }
        if (leaf && last && strcmp(c, ".") && strcmp(c, "..")) { strncpy0(leaf, c, 256); return d; }
        if (!strcmp(c, ".")) continue;
        node_t *n = 0;
        if (!strcmp(c, "..")) {
            if (d->type == N_ZD) { char *s = strrchr(d->link, '/'); if (s && s != d->link) { char q[256]; strncpy0(q, d->link, 256); *strrchr(q, '/') = 0; node_t t = *d; t.link = ""; n = zlook(&t, q + 1, err); if (!n) goto bad; } else { n = LP->root; node_ref(n); } }
            else if (d->type == N_PROC) { n = LP->root; node_ref(n); } else { n = d == LP->root || !d->parent ? d : d->parent; node_ref(n); }
            node_put(d); d = n; continue;
        }
        if (d->type == N_PROC) { n = proc_look(d, c, err); if (!n) { if (!*err) *err = LE_NOMEM; goto bad; } }
        else if (d->type == N_ZD) { n = zlook(d, c, err); if (!n) { if (!*err) *err = LE_NOMEM; goto bad; } }
        else { dent_t *e = dfind(d, c); if (!e) { *err = LE_NOENT; goto bad; } n = e->n; node_ref(n); }
        if (n->type == N_LNK && (!last || follow || slash)) {
            if (depth > 20 || ++nenl > 400) { node_put(n); *err = LE_LOOP; goto bad; }
            node_t *t = walk(d, n->link, 1, err, depth + 1, 0); node_put(n); if (!t) goto bad; n = t;
        }
        node_put(d); d = n;
    }
bad: node_put(d); return 0;
}
node_t *fs_lookup(node_t *at, const char *path, int follow, int *err) { if (!*path) { *err = LE_NOENT; return 0; } return walk(at ? at : LP->cwd, path, follow, err, 0, 0); }
static node_t *atdir(int dfd, const char *p, int *err) {   /* carpeta de partida (sin referencia nueva) */
    *err = 0; if (*p == '/' || dfd == -100) return LP->cwd; lxf_t *f = fget(dfd); if (!f) { *err = LE_BADF; return 0; } if (!f->n) { *err = LE_NOTDIR; return 0; } return f->n;
}
static node_t *look_at(int dfd, u64 up, int follow, int empty, int *err) {
    char *p = kmalloc(1024); long l = cstr(p, up, 1024); node_t *n = 0; if (l < 0) { *err = l; kfree(p); return 0; }
    if (!l && empty) { if (dfd == -100) n = LP->cwd; else { lxf_t *f = fget(dfd); n = f ? f->n : 0; if (!n) *err = f ? LE_INVAL : LE_BADF; } if (n) node_ref(n); }
    else { node_t *d = atdir(dfd, p, err); if (d) n = fs_lookup(d, p, follow, err); }
    kfree(p); return n;
}
/* carpeta y nombre final de una ruta del programa; leaf mide 256 */
static node_t *parent_at(int dfd, u64 up, char *leaf, int *err) {
    char *p = kmalloc(1024); long l = cstr(p, up, 1024); node_t *n = 0; if (l < 0) *err = l; else if (!l) *err = LE_NOENT;
    else { node_t *d = atdir(dfd, p, err); if (d) { n = walk(d, p, 0, err, 0, leaf); if (n && !leaf[0]) { node_put(n); n = 0; *err = LE_EXIST; } else if (n && n->type != N_DIR && n->type != N_ZD) { node_put(n); n = 0; *err = LE_PERM; } } }
    kfree(p); return n;
}
node_t *fs_create_at(int dfd, const char *path, int type, u32 mode, int *err) {   /* ruta del kernel: sockets con nombre */
    char leaf[256]; node_t *d = atdir(dfd, path, err); if (!d) return 0; d = walk(d, path, 0, err, 0, leaf); if (!d) return 0; node_t *n = 0;
    if (!leaf[0] || d->type != N_DIR) *err = LE_INVAL; else if (dfind(d, leaf)) *err = LE_EXIST; else if (!(n = fs_mk(d, leaf, type, mode))) *err = LE_NOMEM; node_put(d); return n;
}

/* ---------- descriptores ---------- */
lxf_t *lxf_new(int type, u32 fl) { lxf_t *f = kzalloc(sizeof *f); if (f) { f->refs = 1; f->type = type; f->fl = fl; } return f; }
void fref(lxf_t *f) { f->refs++; }
lxf_t *fget(int fd) {
    lxfs_t *s = LP->fs; lxf_t *f = fd >= 0 && s && fd < s->cap ? s->v[fd].f : 0; lxt_t *t = LT;
    if (f && t && t->nuso < 4) { t->uso[t->nuso++] = f; fref(f); } return f;
}
void lx_soltar(lxt_t *t) { while (t->nuso) { lxf_t *f = t->uso[--t->nuso]; fput(f); } }
void fput(lxf_t *f) {
    if (!f || --f->refs) return;
    if (f->eps) ep_forget(f);
    if (f->n && f->lk) { if (f->lk == 2) f->n->fl_ex--; else f->n->fl_sh--; wq_wake(&f->n->wq); }
    if (f->type == F_ZFILE) vfs_close(f->o); else if (f->type != F_NODE && f->type != F_MEM) ipc_release(f);
    if (f->n) node_put(f->n); kfree(f->path); kfree(f);
}
int fd_put(lxf_t *f, int from, int cx) {
    lxfs_t *s = LP->fs; if (from < 0) from = 0; int i = from; while (i < s->cap && s->v[i].f) i++;
    if (i >= 65536) { fput(f); return LE_MFILE; }
    if (i >= s->cap) { int c = MAX(i + 1, s->cap ? s->cap * 2 : 64); lxfd_t *v = kzalloc(c * sizeof *v); if (!v) { fput(f); return LE_MFILE; } if (s->v) { memcpy(v, s->v, s->cap * sizeof *v); kfree(s->v); } s->v = v; s->cap = c; }
    s->v[i].f = f; s->v[i].cx = cx; return i;
}
static void lk_drop(node_t *n, int pid) { int any = 0; for (flk_t **p = &n->lk; *p;) if ((*p)->pid == pid) { flk_t *l = *p; *p = l->next; kfree(l); any = 1; } else p = &(*p)->next; if (any) wq_wake(&n->wq); }
static void slot_close(lxfs_t *s, int fd, int pid) { lxf_t *f = s->v[fd].f; if (!f) return; s->v[fd].f = 0; s->v[fd].cx = 0; if (f->n && f->n->lk) lk_drop(f->n, pid); fput(f); }
long fd_close(int fd) { lxfs_t *s = LP->fs; if (fd < 0 || fd >= s->cap || !s->v[fd].f) return LE_BADF; slot_close(s, fd, LP->pid); return 0; }
lxfs_t *files_new(void) { lxfs_t *s = kzalloc(sizeof *s); if (s) s->refs = 1; return s; }
lxfs_t *files_copy(lxfs_t *o) { lxfs_t *s = files_new(); if (!s) return 0; s->v = kzalloc(o->cap * sizeof *s->v); s->cap = o->cap; for (int i = 0; i < o->cap; i++) if (o->v[i].f) { s->v[i] = o->v[i]; fref(o->v[i].f); } return s; }
void files_put(lxfs_t *s) { if (!s || --s->refs) return; for (int i = 0; i < s->cap; i++) slot_close(s, i, LP ? LP->pid : 0); kfree(s->v); kfree(s); }

/* ---------- abrir, leer y escribir ---------- */
static long z_open_(node_t *n, const char *path, int fl) {   /* archivo de una unidad de ZunzunOS */
    int w = (fl & LO_ACC) != 0; char p[256]; strncpy0(p, path, 256); int r = zpath(p, w); if (r) return r; file_t *z;
    r = vfs_open(p, ((fl & LO_ACC) != 1 ? O_READ : 0) | (w ? O_WRITE : 0) | (fl & LO_CREAT ? O_CREATE : 0) | (fl & LO_TRUNC && w ? O_TRUNC : 0), &z); if (r) return r;
    lxf_t *f = lxf_new(F_ZFILE, fl & ~(LO_CREAT | LO_EXCL | LO_TRUNC | LO_CLOEXEC)); f->o = z; f->n = n; if (n) node_ref(n); return fd_put(f, 0, !!(fl & LO_CLOEXEC));
}
static long do_open(int dfd, u64 up, int fl, u32 mode) {
    int err = 0; node_t *n = 0; char leaf[256];
    if ((fl & LO_TMPFILE) && (fl & LO_DIRECTORY)) { n = node_new(N_REG, S_IFREG | (mode & 0777)); if (!n) return LE_NOMEM; lxf_t *f = lxf_new(F_NODE, fl & ~LO_TMPFILE); f->n = n; return fd_put(f, 0, !!(fl & LO_CLOEXEC)); }
    n = look_at(dfd, up, !(fl & LO_NOFOLLOW) && !((fl & LO_CREAT) && (fl & LO_EXCL)), 0, &err);
    if (n && (fl & LO_CREAT) && (fl & LO_EXCL)) { node_put(n); return LE_EXIST; }
    if (!n) {
        if (err != LE_NOENT || !(fl & LO_CREAT)) return err;
        node_t *d = parent_at(dfd, up, leaf, &err); if (!d) return err;
        if (d->type == N_ZD) { char p[256]; int k = snprintf(p, 256, "%s/%s", d->link, leaf); node_put(d); if (k >= 256) return LE_NAMETOOLONG; return z_open_(0, p, fl); }
        dent_t *e = dfind(d, leaf); if (e) { n = e->n; node_put(d); if (n->type == N_LNK) return LE_LOOP; node_ref(n); }
        else { n = fs_mk(d, leaf, N_REG, S_IFREG | (mode & 0777 & ~LP->umask)); node_put(d); if (!n) return LE_NOSPC; fl &= ~LO_TRUNC; }
    }
    long r;
    if (n->type == N_ZF) { r = z_open_(n, n->link, fl); node_put(n); return r; }
    if (n->type == N_LNK && !(fl & LO_PATH)) { node_put(n); return LE_LOOP; }
    if (n->type == N_CHR && n->dev == 8 && !(fl & LO_PATH)) { node_put(n); return ipc_snd(fl); }
    int dir = n->type == N_DIR || n->type == N_PROC || n->type == N_ZD;
    if ((fl & LO_DIRECTORY) && !dir) { node_put(n); return LE_NOTDIR; }
    if (dir && ((fl & LO_ACC) || (fl & LO_CREAT))) { node_put(n); return LE_ISDIR; }
    if (n->type == N_SOCK) { node_put(n); return -6; }
    if (n->dev == 77 && n->type == N_REG) { u32 d = net_lx_dns(); char b[80]; int k = snprintf(b, 80, "nameserver %u.%u.%u.%u\noptions timeout:3\n", d & 255, d >> 8 & 255, d >> 16 & 255, d >> 24); node_trunc(n, 0); node_rw(n, 0, 0, b, k, 1); }
    if (n->type == N_REG && (fl & LO_TRUNC) && (fl & LO_ACC)) node_trunc(n, 0);
    lxf_t *f = lxf_new(F_NODE, fl & ~(LO_CREAT | LO_EXCL | LO_TRUNC | LO_CLOEXEC | LO_NOCTTY)); if (!f) { node_put(n); return LE_NOMEM; } f->n = n; return fd_put(f, 0, !!(fl & LO_CLOEXEC));
}
static void console_write(u64 ub, u64 n) {   /* lo que escriben por stdout y stderr va al registro del sistema, por lineas */
    static char ln[400]; static int k; char b[256];
    for (u64 o = 0; o < n; o += sizeof b) { u64 c = MIN(n - o, sizeof b); if (cin(b, ub + o, c)) return; for (u64 i = 0; i < c; i++) { if (b[i] == '\n' || k >= 398) { ln[k] = 0; if (k) kprintf("[%s] %s\n", LP->comm, ln); k = 0; } if (b[i] != '\n' && b[i] != '\r') ln[k++] = b[i]; } }
}
i64 f_read(lxf_t *f, u64 ub, u64 n, i64 pos) {
    if (f->type != F_NODE && f->type != F_MEM && f->type != F_ZFILE) return pos >= 0 ? LE_SPIPE : ipc_read(f, ub, n);
    if ((f->fl & LO_ACC) == 1 || f->fl & LO_PATH) return LE_BADF; n = MIN(n, 0x7FFFF000UL);
    if (f->type == F_ZFILE) { file_t *z = f->o; u8 *b = kmalloc(65536); if (!b) return LE_NOMEM; u64 d = 0, p = pos >= 0 ? (u64)pos : f->pos; i64 r = 0; while (d < n) { vfs_seek(z, p + d, 0); r = vfs_read(z, b, MIN(65536UL, n - d)); if (r <= 0) break; if (cout(ub + d, b, r)) { r = LE_FAULT; break; } d += r; } kfree(b); if (pos < 0) f->pos += d; return d ? (i64)d : r; }
    node_t *x = f->n;
    if (x->type == N_CHR) { switch (x->dev) { case 2: case 4: { int r = czero(ub, n); return r ? r : (i64)n; } case 3: { u8 b[256]; u64 o = 0; while (o < n) { u64 c = MIN(n - o, sizeof b); lx_random(b, c); if (cout(ub + o, b, c)) return LE_FAULT; o += c; } return n; } } return 0; }
    if (x->type != N_REG) return x->type == N_DIR || x->type == N_PROC || x->type == N_ZD ? LE_ISDIR : LE_INVAL;
    i64 r = node_rw(x, pos >= 0 ? (u64)pos : f->pos, ub, 0, n, 0); if (r > 0 && pos < 0) f->pos += r; return r;
}
i64 f_write(lxf_t *f, u64 ub, u64 n, i64 pos) {
    if (f->type != F_NODE && f->type != F_MEM && f->type != F_ZFILE) return pos >= 0 ? LE_SPIPE : ipc_write(f, ub, n);
    if ((f->fl & LO_ACC) == 0 || f->fl & LO_PATH) return LE_BADF; n = MIN(n, 0x7FFFF000UL);
    if (f->type == F_ZFILE) { file_t *z = f->o; u8 *b = kmalloc(65536); if (!b) return LE_NOMEM; u64 d = 0, p = pos >= 0 ? (u64)pos : f->fl & LO_APPEND ? z->size : f->pos; i64 r = 0; while (d < n) { u64 c = MIN(65536UL, n - d); if (cin(b, ub + d, c)) { r = LE_FAULT; break; } vfs_seek(z, p + d, 0); r = vfs_write(z, b, c); if (r <= 0) break; d += r; } kfree(b); if (pos < 0) f->pos = p + d; return d ? (i64)d : r; }
    node_t *x = f->n;
    if (x->type == N_CHR) { if (x->dev == 4) return LE_NOSPC; if (x->dev == 6) console_write(ub, n); return n; }
    if (x->type != N_REG) return LE_INVAL; if (x->seals & (8 | 16)) return LE_PERM;
    u64 p = pos >= 0 ? (u64)pos : f->fl & LO_APPEND ? x->size : f->pos; if (x->seals & 4 && p + n > x->size) return LE_PERM;
    i64 r = node_rw(x, p, ub, 0, n, 1); if (r > 0 && pos < 0) f->pos = p + r; return r;
}
static i64 vec(int fd, u64 iov, int cnt, i64 pos, int wr) {
    lxf_t *f = fget(fd); if (!f) return LE_BADF; if (cnt < 0 || cnt > 1024) return LE_INVAL; i64 tot = 0; fref(f);
    for (int i = 0; i < cnt; i++) {
        u64 v[2]; i64 r; if (cin(v, iov + i * 16, 16)) r = LE_FAULT; else if (!v[1]) continue; else if (tot && !wr && !(f_poll(f) & P_IN)) break; else r = wr ? f_write(f, v[0], v[1], pos) : f_read(f, v[0], v[1], pos);
        if (r < 0) { if (!tot) tot = r; break; } tot += r; if (pos >= 0) pos += r; if ((u64)r < v[1]) break;
    }
    fput(f); return tot;
}
typedef struct { u64 dev, ino, nlink; u32 mode, uid, gid, pad; u64 rdev; i64 size, blksize, blocks; u64 at[2], mt[2], ct[2]; i64 un[3]; } stat_t;
static void fill(node_t *n, stat_t *s) {
    memset(s, 0, sizeof *s); s->dev = n->type == N_PROC ? 5 : n->type >= N_ZF ? 3 : 1; s->ino = n->ino; s->nlink = n->nlink > 0 ? n->nlink : 0; s->mode = n->mode; s->uid = s->gid = n->uid > 1000 || n->type == N_PROC ? 1000 : n->uid; s->rdev = n->type == N_CHR ? 0x100 + n->dev : 0;
    s->size = n->type == N_DIR ? 4096 : n->size; s->blksize = 4096; s->blocks = ALIGN(n->size, 4096) / 512; s->mt[0] = s->at[0] = n->mt / 1000000000UL; s->mt[1] = s->at[1] = n->mt % 1000000000UL; s->ct[0] = n->ct / 1000000000UL; s->ct[1] = n->ct % 1000000000UL;
}
static void ffill(lxf_t *f, stat_t *s) {
    if (f->n) { fill(f->n, s); if (f->type == F_ZFILE) s->size = ((file_t *)f->o)->size; return; }
    memset(s, 0, sizeof *s); s->dev = 9; s->ino = ((u64)f->o >> 4 & 0xFFFFFFF) + 1; s->nlink = 1; s->uid = s->gid = 1000; s->blksize = 4096; s->mode = 0600 | (f->type == F_PIPE ? S_IFIFO : f->type == F_USOCK || f->type == F_ISOCK ? S_IFSOCK : 0); if (f->type == F_ZFILE) { s->mode = S_IFREG | 0644; s->size = ((file_t *)f->o)->size; }
}
static long do_statx(node_t *n, lxf_t *f, u64 ub) {
    stat_t s; if (f) ffill(f, &s); else fill(n, &s); u8 b[256]; memset(b, 0, sizeof b); *(u32 *)b = 0x7FF; *(u32 *)(b + 4) = 4096; *(u32 *)(b + 16) = s.nlink; *(u32 *)(b + 20) = s.uid; *(u32 *)(b + 24) = s.gid; *(u16 *)(b + 28) = s.mode; *(u64 *)(b + 32) = s.ino; *(u64 *)(b + 40) = s.size; *(u64 *)(b + 48) = s.blocks;
    u64 *t[4] = {s.at, s.ct, s.ct, s.mt}; for (int i = 0; i < 4; i++) { *(u64 *)(b + 64 + i * 16) = t[i][0]; *(u32 *)(b + 72 + i * 16) = t[i][1]; } *(u32 *)(b + 128) = s.rdev >> 8; *(u32 *)(b + 132) = s.rdev & 255; *(u32 *)(b + 140) = s.dev; return cout(ub, b, 256);
}
static long emit(u64 ub, u64 *o, u64 cap, u64 ino, u64 off, int type, const char *nm) {
    u64 l = strlen(nm), rl = ALIGN(19 + l + 1, 8); if (*o + rl > cap) return 1; u8 b[300]; memset(b, 0, rl); *(u64 *)b = ino; *(u64 *)(b + 8) = off; *(u16 *)(b + 16) = rl; b[18] = type; memcpy(b + 19, nm, l);
    if (cout(ub + *o, b, rl)) return LE_FAULT; *o += rl; return 0;
}
static int dtype(node_t *n) { return (n->mode & S_IFMT) >> 12; }
#define BIG (1UL << 62)
static long getdents(int fd, u64 ub, u64 cap) {
    lxf_t *f = fget(fd); if (!f) return LE_BADF; if (!f->n || (f->n->type != N_DIR && f->n->type != N_PROC && f->n->type != N_ZD)) return LE_NOTDIR; node_t *d = f->n; u64 o = 0; long r = 0; char b[32];
    if (f->pos == 0) { r = emit(ub, &o, cap, d->ino, BIG + 1, 4, "."); if (r) return r == 1 ? LE_INVAL : r; f->pos = BIG + 1; }
    if (f->pos == BIG + 1) { r = emit(ub, &o, cap, 1, BIG, 4, ".."); if (r) return r == 1 ? (long)o : r; f->pos = BIG; }
    if (d->type == N_DIR) { for (dent_t *e = d->ents; e; e = e->next) if (e->ck < f->pos) { r = emit(ub, &o, cap, e->n->ino, e->ck, dtype(e->n), e->name); if (r) break; f->pos = e->ck; } }
    else if (d->type == N_PROC) {
        u64 i = BIG - f->pos; lxp_t *p = lxp_find(d->dev);
        if (d->uid == 2 && p && p->fs) for (; i < (u64)p->fs->cap; i++) { if (!p->fs->v[i].f) continue; snprintf(b, 32, "%lu", i); r = emit(ub, &o, cap, 100 + i, BIG - i - 1, 10, b); if (r) break; f->pos = BIG - i - 1; }
        else if (d->uid == 0 || d->uid == 1000) { u64 k = 0; for (lxp_t *q = lx_procs; q; q = q->next, k++) { if (k < i) continue; snprintf(b, 32, "%d", q->pid); r = emit(ub, &o, cap, 1000 + q->pid, BIG - k - 1, 4, b); if (r) break; f->pos = BIG - k - 1; } }
    } else {
        zdirent_t *z = kmalloc(sizeof *z); for (u64 i = BIG - f->pos;; i++) { if (vfs_readdir(d->link[0] ? d->link : "/", i, z)) break; char q[300]; snprintf(q, 300, "%s/%s", d->link, z->name); if (zpath(q, 0)) { f->pos = BIG - i - 1; continue; } r = emit(ub, &o, cap, 0x80000000 + i, BIG - i - 1, z->is_dir ? 4 : 8, z->name); if (r) break; f->pos = BIG - i - 1; } kfree(z);
    }
    if (r < 0 && !o) return r; if (r == 1 && !o) return LE_INVAL; return o;
}
static int is_under(node_t *n, node_t *d) { for (int i = 0; i < 64; i++) { if (n == d) return 1; if (!n->parent || n->parent == n) return 0; n = n->parent; } return 0; }
static long do_unlink(int dfd, u64 up, int rmdir) {
    int err = 0; char leaf[256]; node_t *d = parent_at(dfd, up, leaf, &err); if (!d) return err == LE_EXIST ? LE_BUSY : err;
    if (d->type == N_ZD) { char p[256]; snprintf(p, 256, "%s/%s", d->link, leaf); node_put(d); int r = zpath(p, 1); return r ? r : vfs_unlink(p); }
    dent_t *e = dfind(d, leaf); long r = 0; if (!e) r = LE_NOENT; else if (rmdir) { if (e->n->type != N_DIR) r = LE_NOTDIR; else if (e->n->nents) r = LE_NOTEMPTY; } else if (e->n->type == N_DIR) r = LE_ISDIR;
    if (!r) { if (!rmdir) e->n->nlink--; else e->n->nlink = 0; ddel(e); } node_put(d); return r;
}
static long do_rename(int d1, u64 a, int d2, u64 b, u32 fl) {
    int err = 0; char l1[256], l2[256]; node_t *x = parent_at(d1, a, l1, &err); if (!x) return err; node_t *y = parent_at(d2, b, l2, &err); if (!y) { node_put(x); return err; } long r = 0;
    if (x->type == N_ZD && y->type == N_ZD) { char p[256], q[256]; snprintf(p, 256, "%s/%s", x->link, l1); snprintf(q, 256, "%s/%s", y->link, l2); r = zpath(p, 1); if (!r) r = zpath(q, 1); zdirent_t *z = kmalloc(sizeof *z); if (!r && !vfs_stat(q, z) && !z->is_dir && strcmp(p, q)) vfs_unlink(q); kfree(z); if (!r) r = vfs_rename(p, q); goto out; }
    if (x->type != y->type) { r = LE_XDEV; goto out; }
    dent_t *e = dfind(x, l1), *t = dfind(y, l2); if (!e) { r = LE_NOENT; goto out; } node_t *n = e->n;
    if (t && (fl & 1)) { r = LE_EXIST; goto out; } if (t && t->n == n) goto out; if (n->type == N_DIR && is_under(y, n)) { r = LE_INVAL; goto out; }
    if (t) { if (t->n->type == N_DIR) { if (n->type != N_DIR) r = LE_ISDIR; else if (t->n->nents) r = LE_NOTEMPTY; } else if (n->type == N_DIR) r = LE_NOTDIR; if (r) goto out; t->n->nlink--; ddel(t); }
    node_ref(n); ddel(dfind(x, l1)); r = dadd(y, l2, n); node_put(n);
out: node_put(x); node_put(y); return r;
}
/* cerrojos de fcntl (por proceso) */
static flk_t *lk_hit(node_t *n, int pid, int ex, u64 lo, u64 hi) { for (flk_t *l = n->lk; l; l = l->next) if (l->pid != pid && l->lo < hi && lo < l->hi && (ex || l->ex)) return l; return 0; }
static void lk_set(node_t *n, int pid, int type, u64 lo, u64 hi) {
    for (flk_t **p = &n->lk; *p;) { flk_t *l = *p; if (l->pid != pid || l->hi <= lo || l->lo >= hi) { p = &l->next; continue; }
        if (l->lo < lo && l->hi > hi) { flk_t *m = kmalloc(sizeof *m); *m = *l; m->lo = hi; l->hi = lo; m->next = l->next; l->next = m; break; }
        if (l->lo < lo) { l->hi = lo; p = &l->next; } else if (l->hi > hi) { l->lo = hi; p = &l->next; } else { *p = l->next; kfree(l); } }
    if (type != 2) { flk_t *l = kmalloc(sizeof *l); l->pid = pid; l->ex = type == 1; l->lo = lo; l->hi = hi; l->next = n->lk; n->lk = l; }
    wq_wake(&n->wq);
}
typedef struct { short type, wh; int pad; i64 start, len; int pid, pad2; } flock_t;
static long do_lock(lxf_t *f, int cmd, u64 ua) {
    flock_t l; if (cin(&l, ua, sizeof l)) return LE_FAULT; node_t *n = f->n; if (!n) return LE_BADF; int pid = cmd >= 36 ? -(int)((u64)f >> 4 & 0x3FFFFFFF) : LP->pid;
    i64 st = l.start + (l.wh == 1 ? (i64)f->pos : l.wh == 2 ? (i64)n->size : 0); if (st < 0) return LE_INVAL; u64 lo = st, hi = l.len > 0 ? lo + l.len : ~0UL; if (l.len < 0) { hi = lo; lo += l.len; }
    if (cmd == 5 || cmd == 36) { flk_t *h = lk_hit(n, pid, l.type == 1, lo, hi); if (!h) l.type = 2; else { l.type = h->ex; l.wh = 0; l.start = h->lo; l.len = h->hi == ~0UL ? 0 : h->hi - h->lo; l.pid = h->pid; } return cout(ua, &l, sizeof l); }
    if (l.type != 2) while (lk_hit(n, pid, l.type == 1, lo, hi)) { if (cmd == 6 || cmd == 37) return LE_AGAIN; if (lx_wait(&n->wq, 0)) return LE_INTR; }
    lk_set(n, pid, l.type, lo, hi); return 0;
}
static long do_fcntl(int fd, int cmd, u64 a) {
    lxf_t *f = fget(fd); if (!f) return LE_BADF; lxfd_t *s = &LP->fs->v[fd];
    switch (cmd) {
    case 0: case 1030: fref(f); return fd_put(f, a, cmd == 1030);
    case 1: return s->cx; case 2: s->cx = a & 1; return 0;
    case 3: return f->fl; case 4: f->fl = (f->fl & ~(LO_APPEND | LO_NONBLOCK)) | (a & (LO_APPEND | LO_NONBLOCK)); return 0;
    case 5: case 6: case 7: case 36: case 37: case 38: return do_lock(f, cmd, a);
    case 8: case 9: case 10: case 11: case 15: case 16: return 0;
    case 1031: case 1032: return 65536;
    case 1033: if (!f->n || f->type != F_MEM) return LE_INVAL; if (f->n->seals & 1) return LE_PERM; if (a & 8 && f->n->wshare) return LE_BUSY; f->n->seals |= a & 31; return 0;
    case 1034: return f->n && f->type == F_MEM ? (long)f->n->seals : LE_INVAL;
    }
    return LE_INVAL;
}
static long do_statfs(u64 ub) { u64 b[15]; memset(b, 0, sizeof b); b[0] = 0x01021994; b[1] = 4096; b[2] = pmm_total_pages(); b[3] = b[4] = pmm_free_pages(); b[5] = 1000000; b[6] = 900000; b[8] = 255; b[9] = 4096; return cout(ub, b, 120); }
static long do_mkdir(int dfd, u64 up, u32 mode) {
    int err = 0; char leaf[256]; node_t *d = parent_at(dfd, up, leaf, &err); if (!d) return err; long r = 0;
    if (d->type == N_ZD) { char p[256]; snprintf(p, 256, "%s/%s", d->link, leaf); r = zpath(p, 1); if (!r) r = vfs_mkdir(p); }
    else if (dfind(d, leaf)) r = LE_EXIST; else { node_t *n = fs_mk(d, leaf, N_DIR, S_IFDIR | (mode & 01777 & ~LP->umask)); if (n) node_put(n); else r = LE_NOMEM; } node_put(d); return r;
}
static long do_times(node_t *n, u64 ut) { u64 t[4]; u64 now = lx_real_ns(); if (!ut) n->mt = now; else { if (cin(t, ut, 32)) return LE_FAULT; if (t[3] == 0x3FFFFFFF) n->mt = now; else if (t[3] != 0x3FFFFFFE) n->mt = t[2] * 1000000000UL + t[3]; } return 0; }
static long do_access(int dfd, u64 up, int mode, int fl) { int e = 0; node_t *n = look_at(dfd, up, !(fl & 0x100), fl & 0x1000, &e); if (!n) return e; long r = mode & 1 && n->type == N_REG && !(n->mode & 0111) ? LE_ACCES : 0; node_put(n); return r; }

long fs_call(long nr, u64 a, u64 b, u64 c, u64 d, u64 e, u64 g, int *hit) {
    int err = 0; node_t *n; lxf_t *f; long r; stat_t st; char leaf[256]; *hit = 1;
    switch (nr) {
    case 0: case 1: if (!(f = fget(a))) return LE_BADF; fref(f); r = nr ? f_write(f, b, c, -1) : f_read(f, b, c, -1); fput(f); return r;
    case 17: case 18: if (!(f = fget(a))) return LE_BADF; if ((i64)d < 0) return LE_INVAL; fref(f); r = nr == 18 ? f_write(f, b, c, d) : f_read(f, b, c, d); fput(f); return r;
    case 19: case 20: return vec(a, b, c, -1, nr == 20);
    case 295: case 296: case 327: case 328: return vec(a, b, c, (i64)d, nr == 296 || nr == 328);   /* pos -1 en las dos ultimas: la del archivo */
    case 2: return do_open(-100, a, b, c); case 85: return do_open(-100, a, LO_CREAT | LO_TRUNC | 1, b); case 257: return do_open(a, b, c, d);
    case 437: { u64 h[3]; if (cin(h, c, 24)) return LE_FAULT; if (h[2] & ~0x2UL) return LE_AGAIN; return do_open(a, b, h[0], h[1]); }
    case 3: return fd_close(a);
    case 436: { lxfs_t *s = LP->fs; for (u64 i = a; i <= b && i < (u64)s->cap; i++) if (s->v[i].f) { if (c & 4) s->v[i].cx = 1; else fd_close(i); } return 0; }
    case 4: case 6: case 262: n = nr == 262 ? look_at(a, b, !(d & 0x100), 1, &err) : look_at(-100, a, nr == 4, 0, &err);
        if (!n) { if (nr == 262 && err == LE_INVAL && (f = fget(a))) { ffill(f, &st); return cout(c, &st, sizeof st); } return err; } fill(n, &st); node_put(n); return cout(nr == 262 ? c : b, &st, sizeof st);
    case 5: if (!(f = fget(a))) return LE_BADF; ffill(f, &st); return cout(b, &st, sizeof st);
    case 332: n = look_at(a, b, !(c & 0x100), 1, &err); if (!n) { if (err == LE_INVAL && (f = fget(a))) return do_statx(0, f, e); return err; } r = do_statx(n, 0, e); node_put(n); return r;
    case 8: if (!(f = fget(a))) return LE_BADF; if (!f->n && f->type != F_ZFILE) return LE_SPIPE;
        { i64 sz = f->type == F_ZFILE ? (i64)((file_t *)f->o)->size : (i64)f->n->size, p = b; if (c == 1) p += f->pos; else if (c == 2) p += sz; else if (c == 3) { if (p >= sz) return -6; } else if (c == 4) { if (p >= sz) return -6; p = sz; } else if (c) return LE_INVAL; if (p < 0) return LE_INVAL; return f->pos = p; }
    case 21: return do_access(-100, a, b, 0); case 269: return do_access(a, b, c, 0); case 439: return do_access(a, b, c, d);
    case 32: if (!(f = fget(a))) return LE_BADF; fref(f); return fd_put(f, 0, 0);
    case 33: case 292: { if (!(f = fget(a))) return LE_BADF; if (a == b) return nr == 33 ? (long)b : LE_INVAL; if (b >= 65536) return LE_BADF; fref(f); if (b < (u64)LP->fs->cap && LP->fs->v[b].f) fd_close(b); return fd_put(f, b, nr == 292 && c & LO_CLOEXEC); }
    case 72: return do_fcntl(a, b, c);
    case 73: { if (!(f = fget(a)) || !f->n) return LE_BADF; n = f->n; if (f->lk) { if (f->lk == 2) n->fl_ex--; else n->fl_sh--; f->lk = 0; wq_wake(&n->wq); } if (b & 8) return 0; while (n->fl_ex || ((b & 3) == 2 && n->fl_sh)) { if (b & 4) return LE_AGAIN; if (lx_wait(&n->wq, 0)) return LE_INTR; } if ((b & 3) == 2) { n->fl_ex++; f->lk = 2; } else { n->fl_sh++; f->lk = 1; } return 0; }
    case 74: case 75: case 277: case 306: case 221: case 187: if (!(f = fget(a))) return LE_BADF; if (f->type == F_ZFILE) vfs_sync(); return 0; case 162: return 0;
    case 76: if ((i64)b < 0) return LE_INVAL; n = look_at(-100, a, 1, 0, &err); if (!n) return err; r = n->type == N_REG ? node_trunc(n, b) : LE_INVAL; node_put(n); return r;
    case 77: if (!(f = fget(a))) return LE_BADF; if ((i64)b < 0) return LE_INVAL; if (f->type == F_ZFILE) return 0; if (!f->n || f->n->type != N_REG || (f->fl & LO_ACC) == 0) return LE_INVAL; if ((b < f->n->size && f->n->seals & 2) || (b > f->n->size && f->n->seals & 4)) return LE_PERM; return node_trunc(f->n, b);
    case 285: if (!(f = fget(a))) return LE_BADF; if (b & ~1UL) return LE_OPNOTSUPP; if (!f->n || f->n->type != N_REG) return LE_NODEV; if ((i64)c < 0 || (i64)d <= 0) return LE_INVAL; if (c > LX_FMAX || d > LX_FMAX - c) return LE_FBIG; if (f->n->seals & 4 && c + d > f->n->size) return LE_PERM; if (!(b & 1) && c + d > f->n->size) f->n->size = c + d; return 0;
    case 217: return getdents(a, b, c);
    case 79: { char p[1024]; fs_path(LP->cwd, p, 1024); u64 l = strlen(p) + 1; if (b < l) return LE_RANGE; r = cout(a, p, l); return r ? r : (long)l; }
    case 80: n = look_at(-100, a, 1, 0, &err); if (!n) return err; if (n->type != N_DIR && n->type != N_ZD) { node_put(n); return LE_NOTDIR; } node_put(LP->cwd); LP->cwd = n; return 0;
    case 81: if (!(f = fget(a))) return LE_BADF; if (!f->n || f->n->type != N_DIR) return LE_NOTDIR; node_ref(f->n); node_put(LP->cwd); LP->cwd = f->n; return 0;
    case 82: return do_rename(-100, a, -100, b, 0); case 264: case 316: return do_rename(a, b, c, d, nr == 316 ? e : 0);
    case 83: return do_mkdir(-100, a, b); case 258: return do_mkdir(a, b, c);
    case 84: return do_unlink(-100, a, 1); case 87: return do_unlink(-100, a, 0); case 263: return do_unlink(a, b, !!(c & 0x200));
    case 86: case 265: { n = nr == 86 ? look_at(-100, a, 0, 0, &err) : look_at(a, b, !!(e & 0x400), e & 0x1000, &err); if (!n) return err; if (n->type == N_DIR) { node_put(n); return LE_PERM; } node_t *p = parent_at(nr == 86 ? -100 : (int)c, nr == 86 ? b : d, leaf, &err); r = err; if (p) { r = p->type != N_DIR ? LE_XDEV : dfind(p, leaf) ? LE_EXIST : dadd(p, leaf, n); if (!r) n->nlink++; node_put(p); } node_put(n); return r; }
    case 88: case 266: { char *t = kmalloc(1024); r = cstr(t, a, 1024); if (r >= 0) { node_t *p = parent_at(nr == 88 ? -100 : (int)b, nr == 88 ? b : c, leaf, &err); if (!p) r = err; else { if (p->type != N_DIR) r = LE_PERM; else if (dfind(p, leaf)) r = LE_EXIST; else { char *q = kmalloc(r + 1); n = q ? fs_mk(p, leaf, N_LNK, S_IFLNK | 0777) : 0; if (!n) { kfree(q); r = LE_NOSPC; } else { n->link = q; memcpy(q, t, r + 1); n->size = r; node_put(n); r = 0; } } node_put(p); } } kfree(t); return r; }
    case 89: case 267: { n = nr == 89 ? look_at(-100, a, 0, 0, &err) : look_at(a, b, 0, 1, &err); if (!n) return err; u64 ub = nr == 89 ? b : c, cap = nr == 89 ? c : d; if (n->type != N_LNK) { node_put(n); return LE_INVAL; } u64 l = MIN(cap, strlen(n->link)); r = cout(ub, n->link, l); node_put(n); return r ? r : (long)l; }
    case 90: case 268: n = nr == 90 ? look_at(-100, a, 1, 0, &err) : look_at(a, b, 1, 0, &err); if (!n) return err; n->mode = (n->mode & S_IFMT) | ((nr == 90 ? b : c) & 07777); node_put(n); return 0;
    case 91: if (!(f = fget(a))) return LE_BADF; if (f->n) f->n->mode = (f->n->mode & S_IFMT) | (b & 07777); return 0;
    case 92: case 94: case 260: n = nr == 260 ? look_at(a, b, 1, 1, &err) : look_at(-100, a, nr == 92, 0, &err); if (!n) return err; node_put(n); return 0; case 93: return fget(a) ? 0 : LE_BADF;
    case 95: r = LP->umask; LP->umask = a & 0777; return r;
    case 132: case 235: case 261: return 0; case 280: if (!b) { if (!(f = fget(a)) || !f->n) return LE_BADF; return do_times(f->n, c); } n = look_at(a, b, !(d & 0x100), 0, &err); if (!n) return err; r = do_times(n, c); node_put(n); return r;
    case 137: n = look_at(-100, a, 1, 0, &err); if (!n) return err; node_put(n); return do_statfs(b); case 138: return fget(a) ? do_statfs(b) : LE_BADF;
    case 133: case 259: return LE_PERM; case 161: case 155: case 165: case 166: case 272: case 308: return LE_PERM;
    case 188: case 189: case 190: case 197: case 198: case 199: return LE_OPNOTSUPP; case 191: case 192: case 193: return LE_NODATA; case 194: case 195: case 196: return 0;
    case 319: { char nm[64] = "memfd:"; cstr(nm + 6, a, 57); n = node_new(N_REG, S_IFREG | 0777); if (!n) return LE_NOMEM; n->seals = b & 2 ? 0 : 1; n->nlink = 0; f = lxf_new(F_MEM, 2); f->n = n; return fd_put(f, 0, b & 1); }
    case 40: { lxf_t *o = fget(a); f = fget(b); if (!o || !f || !f->n) return LE_BADF; u64 pos = f->pos; if (c && cin(&pos, c, 8)) return LE_FAULT; (void)o; return LE_INVAL; }
    case 326: return LE_NOSYS;
    case 16: if (!(f = fget(a))) return LE_BADF; if ((u32)b == 0x5451) { LP->fs->v[(int)a].cx = 1; return 0; } if ((u32)b == 0x5450) { LP->fs->v[(int)a].cx = 0; return 0; }
        if ((u32)b == 0x5421) { int v; if (cin(&v, c, 4)) return LE_FAULT; f->fl = v ? f->fl | LO_NONBLOCK : f->fl & ~LO_NONBLOCK; return 0; }
        if (f->n) { if ((u32)b == 0x541B && f->n->type == N_REG) { int v = f->n->size > f->pos ? f->n->size - f->pos : 0; return cout(c, &v, 4); } return LE_NOTTY; } return ipc_ioctl(f, b, c);
    }
    *hit = 0; return 0;
}
