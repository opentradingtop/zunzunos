/* Nectar: cargador de ejecutables PE (.exe y .dll de 32 y 64 bits) y puentes hacia nuestras funciones. */
#include "nx.h"

nx_mod *nx_mods, *nx_exe;
#define R16(p) (*(const u16 *)(p))
#define R32(p) (*(const u32 *)(p))
#define R64(p) (*(const u64 *)(p))

/* ---------- puentes y fichas de las funciones importadas ---------- */
typedef struct { const nx_fn *fn; char dll[40], name[64]; } nx_imp;
static nx_imp *imps; static int nimps, capimps; static volatile int ilock;
static u8 *code, *code_end; static u64 code_base;
static u8 *code_alloc(int n) {
    if (!code || code + n > code_end) { u64 a = nx_vres(0, 1 << 20, VK_CODE); if (!a) nx_fatal("Néctar", "Sin memoria para los puentes."); code = (u8 *)a; code_end = code + (1 << 20); if (!code_base) code_base = a; }
    u8 *p = code; code += (n + 15) & ~15; return p;
}
static int imp_add(const nx_fn *fn, const char *dll, const char *name) {
    nx_lock(&ilock);
    if (nimps == capimps) { int nc = capimps ? capimps * 2 : 1024; nx_imp *n = nx_alloc(nc * sizeof *n); if (imps) { memcpy(n, imps, nimps * sizeof *n); nx_free(imps); } imps = n; capimps = nc; }
    int i = nimps++; imps[i].fn = fn; strncpy0(imps[i].dll, dll ? dll : "?", 40); strncpy0(imps[i].name, name ? name : "?", 64);
    nx_unlock(&ilock); return i;
}
static u64 stub32(int idx) {
    u8 *p = code_alloc(12); u64 t = (u64)nx_entry32;
    p[0] = 0xB8; memcpy(p + 1, &idx, 4); p[5] = 0xEA; u32 o = (u32)t; memcpy(p + 6, &o, 4); p[10] = 0x2B; p[11] = 0;
    return (u64)p;
}
static u64 stub64_missing(int idx) {
    u8 *p = code_alloc(24);
    u64 a = idx, b = (u64)nx_missing64;
    p[0] = 0x48; p[1] = 0xB8; memcpy(p + 2, &a, 8); p[10] = 0x49; p[11] = 0xBB; memcpy(p + 12, &b, 8); p[20] = 0x41; p[21] = 0xFF; p[22] = 0xE3;
    return (u64)p;
}
/* en 32 bits cada funcion propia tiene un unico puente (GetProcAddress puede pedirla muchas veces) */
#define HSZ 4096
static struct { const nx_fn *f; u64 a; } stubc[HSZ];
u64 nx_fnaddr(const nx_fn *f) {
    if ((f->fl & F_ARCH)) return nx_is32 ? (u64)(void *)f->f32 : (u64)f->f64;
    if (!nx_is32 || (f->fl & F_DATA)) return (u64)f->f64;
    u32 h = ((u64)f >> 3) % HSZ;
    for (int i = 0; i < HSZ; i++, h = (h + 1) % HSZ) { if (stubc[h].f == f) return stubc[h].a; if (!stubc[h].f) break; }
    u64 a = stub32(imp_add(f, 0, f->name)); stubc[h].f = f; stubc[h].a = a; return a;
}
static const nx_fn *stub_fn(u64 a) {
    nx_vreg *r = nx_vfind(a); if (!r || r->kind != VK_CODE) return 0;
    const u8 *p = (const u8 *)a; if (p[0] != 0xB8 || p[5] != 0xEA) return 0;
    u32 i = R32(p + 1); return i < (u32)nimps ? imps[i].fn : 0;
}

NORET void nx_missing(u64 idx) {
    char m[300]; nx_imp *im = idx < (u64)nimps ? &imps[idx] : 0;
    snprintf(m, sizeof m, tr("El programa ha usado %s!%s, que Néctar todavía no tiene. El programa se cerrará."), im ? im->dll : "?", im ? im->name : "?");
    nx_note("nectar: falta %s!%s", im ? im->dll : "?", im ? im->name : "?");
    nx_fatal("Néctar", m);
}
/* desde nx_entry32: idx = puente, a = argumentos en la pila de 32 bits */
typedef struct { u64 r, info; } nx_r2;
static u64 call_fn(const nx_fn *f, u32 *a) {
    if (f->f32) return f->f32(a);
    u64 v[16] = {0}; for (int i = 0; i < f->n32 && i < 16; i++) v[i] = a[i];
    return ((nx_ms16)f->f64)(v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10], v[11], v[12], v[13], v[14], v[15]);
}
nx_r2 nx_call32(u32 idx, u32 *a) {
    const nx_fn *f = idx < (u32)nimps ? imps[idx].fn : 0;
    if (!f) nx_missing(idx);
    u64 r = call_fn(f, a);
    if (!(f->fl & F_R64)) r = (u32)r;
    return (nx_r2){r, (u64)((f->fl & F_CDECL) ? 0 : f->n32 * 4) | ((f->fl & F_RF) ? 0x10000 : 0)};
}
u64 nx_call(u64 fn, int n, ...) {
    __builtin_va_list ap; __builtin_va_start(ap, n); u64 a[16] = {0};
    for (int i = 0; i < n && i < 16; i++) a[i] = __builtin_va_arg(ap, u64);
    __builtin_va_end(ap);
    if (nx_is32) {
        u32 b[16]; for (int i = 0; i < 16; i++) b[i] = (u32)a[i];
        const nx_fn *f = stub_fn(fn); if (f) return (u32)call_fn(f, b);
        return (u32)nx_cb32((u32)fn, b, n);
    }
    return ((nx_ms16)fn)(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11], a[12], a[13], a[14], a[15]);
}

/* ---------- DLL propias ---------- */
static void base_name(const char *n, char *o, int cap) {
    const char *s = n; for (const char *p = n; *p; p++) if (*p == '\\' || *p == '/') s = p + 1;
    int k = 0; for (; s[k] && k < cap - 1; k++) o[k] = tolower(s[k]); o[k] = 0;
    if (!z_ends(o, ".dll") && !z_ends(o, ".exe") && !z_ends(o, ".drv") && k + 4 < cap && !strchr(o, '.')) strcat(o, ".dll");
}
const nx_dll *nx_bi_dll(const char *name) {
    char b[64]; base_name(name, b, 64); char s[64]; strncpy0(s, b, 64); char *dot = strrchr(s, '.'); if (dot) *dot = 0;
    for (int i = 0; i < nx_ndlls; i++) { const char *n = nx_dlls[i].name; int l = strlen(n);
        if (n[l - 1] == '*' ? !strncmp(s, n, l - 1) : !strcmp(s, n)) return &nx_dlls[i]; }
    return 0;
}
const nx_fn *nx_bi_find(const nx_dll *d, const char *name, int ord) {
    for (int k = 0; d && k < 3; k++) {
        for (int i = 0; i < d->n; i++) { const nx_fn *f = &d->fn[i]; if (name ? !strcmp(f->name, name) : (f->ord && f->ord == ord)) return f; }
        d = d->alias ? nx_bi_dll(d->alias) : 0;
    }
    return 0;
}
nx_mod *nx_findmod(const char *name) {
    char b[64]; base_name(name, b, 64);
    for (nx_mod *m = nx_mods; m; m = m->next) if (!strcmp(m->name, b)) return m;
    return 0;
}
nx_mod *nx_modbyaddr(u64 a) { for (nx_mod *m = nx_mods; m; m = m->next) if (a >= m->base && a < m->base + m->size) return m; return 0; }
static void mod_link(nx_mod *m) { nx_mod **p = &nx_mods; while (*p) p = &(*p)->next; *p = m; }
static nx_mod *bi_mod(const nx_dll *d, const char *bname) {
    nx_mod *m = nx_calloc(sizeof *m); strncpy0(m->name, bname, 64); m->bi = d; m->dll = 1; m->is32 = nx_is32; m->attached = 1;
    snprintf(m->wpath, sizeof m->wpath, "C:\\windows\\system32\\%s", bname); m->zpath[0] = 0;
    u64 a = nx_vres(0, 0x10000, VK_IMAGE); m->base = a; m->size = 0x1000;
    if (a) { u8 *p = (u8 *)a; p[0] = 'M'; p[1] = 'Z'; *(u32 *)(p + 0x3C) = 0x40; memcpy(p + 0x40, "PE\0\0", 4); *(u16 *)(p + 0x44) = nx_is32 ? 0x14C : 0x8664; *(u16 *)(p + 0x58) = nx_is32 ? 0x10B : 0x20B; }
    mod_link(m); return m;
}

/* ---------- exportaciones de un .dll ---------- */
u64 nx_proc(nx_mod *m, const char *name, int ord);
static u64 pe_export(nx_mod *m, const char *name, int ord, int depth) {
    if (!m->exp_rva || depth > 8) return 0;
    const u8 *b = (const u8 *)m->base, *ed = b + m->exp_rva;
    u32 nf = R32(ed + 20), nn = R32(ed + 24), obase = R32(ed + 16);
    const u32 *fa = (const u32 *)(b + R32(ed + 28)), *na = (const u32 *)(b + R32(ed + 32)); const u16 *oa = (const u16 *)(b + R32(ed + 36));
    i64 idx = -1;
    if (name) { int lo = 0, hi = (int)nn - 1;
        while (lo <= hi) { int mid = (lo + hi) / 2, c = strcmp((const char *)b + na[mid], name); if (!c) { idx = oa[mid]; break; } if (c < 0) lo = mid + 1; else hi = mid - 1; }
        if (idx < 0) for (u32 i = 0; i < nn; i++) if (!strcmp((const char *)b + na[i], name)) { idx = oa[i]; break; } }
    else idx = ord - (i64)obase;
    if (idx < 0 || idx >= nf || !fa[idx]) return 0;
    u32 rva = fa[idx];
    if (rva >= m->exp_rva && rva < m->exp_rva + m->exp_size) {   /* reenviada: "OTRA.Funcion" o "OTRA.#5" */
        char t[128]; strncpy0(t, (const char *)b + rva, 128); char *dot = strchr(t, '.'); if (!dot) return 0; *dot = 0;
        char e[8]; nx_mod *o = nx_load(t, 1, e, 8); if (!o) return 0;
        return dot[1] == '#' ? nx_proc(o, 0, atoi(dot + 2)) : nx_proc(o, dot + 1, 0);
    }
    return m->base + rva;
}
u64 nx_proc(nx_mod *m, const char *name, int ord) {
    if (!m) return 0;
    if (m->bi) { const nx_fn *f = nx_bi_find(m->bi, name, ord); return f ? nx_fnaddr(f) : 0; }
    return pe_export(m, name, ord, 0);
}

/* ---------- cargar un PE ---------- */
static const char *machine_txt(u16 m) { return m == 0xAA64 ? "ARM64" : m == 0x1C4 || m == 0x1C0 ? "ARM" : m == 0x200 ? "Itanium" : "?"; }
static nx_mod *load_pe(const char *zpath, const char *wpath, int dll, int depth, char *err, int ecap) {
    long len; u8 *f = z_readfile(zpath, &len);
    if (!f) { snprintf(err, ecap, tr("No se puede leer %s."), wpath); return 0; }
    nx_mod *m = 0;
    #define FAIL(...) do { snprintf(err, ecap, __VA_ARGS__); goto out; } while (0)
    if (len < 64 || f[0] != 'M' || f[1] != 'Z') FAIL("%s", tr("No es un programa de Windows (falta la cabecera MZ)."));
    u32 pe = R32(f + 0x3C);
    if (pe + 4 <= (u64)len && (!memcmp(f + pe, "NE", 2) || !memcmp(f + pe, "LE", 2))) FAIL("%s", tr("Es un programa de 16 bits (Windows 3.x u OS/2). Néctar solo ejecuta programas de 32 y 64 bits."));
    if (pe + 24 > (u64)len || memcmp(f + pe, "PE\0\0", 4)) FAIL("%s", tr("Es un programa de MS-DOS. Néctar solo ejecuta programas de Windows de 32 y 64 bits."));
    const u8 *ch = f + pe + 4, *oh = ch + 20; u16 mach = R16(ch), nsec = R16(ch + 2), optsz = R16(ch + 16), chars = R16(ch + 18);
    if (mach != 0x14C && mach != 0x8664) FAIL(tr("Es un programa para procesadores %s. Néctar ejecuta programas para PC (x86 y x86-64)."), machine_txt(mach));
    int is32 = mach == 0x14C;
    if (oh + optsz > f + len || optsz < (is32 ? 96 : 112) || R16(oh) != (is32 ? 0x10B : 0x20B)) FAIL("%s", tr("La cabecera del programa está dañada."));
    if (!nx_exe && !dll) nx_is32 = is32;
    else if (is32 != nx_is32) FAIL(tr("%s es de %d bits y el programa de %d bits."), wpath, is32 ? 32 : 64, nx_is32 ? 32 : 64);
    u64 ibase = is32 ? R32(oh + 28) : R64(oh + 24); u32 isize = R32(oh + 56), hsize = R32(oh + 60);
    u32 ndd = R32(oh + (is32 ? 92 : 108)); const u8 *dd = oh + (is32 ? 96 : 112);
    #define DD(i) ((u32)(i) < ndd ? R32(dd + (i) * 8) : 0)
    #define DS(i) ((u32)(i) < ndd ? R32(dd + (i) * 8 + 4) : 0)
    if (DD(14) && !dll) FAIL("%s", tr("Es un programa de .NET. Néctar todavía no ejecuta programas de .NET."));
    if (!isize || isize > (512U << 20)) FAIL("%s", tr("La cabecera del programa está dañada."));
    int relocs = !(chars & 1);   /* sin la marca "sin reubicaciones" se puede mover (aunque no haya ninguna) */
    u64 base = nx_vres(ibase, isize, VK_IMAGE);
    if (!base && relocs) base = nx_vres(0, isize, VK_IMAGE);
    if (!base) FAIL(tr("No hay sitio en la memoria para %s en la dirección 0x%lx."), wpath, (unsigned long)ibase);
    u8 *im = (u8 *)base;
    memcpy(im, f, MIN((u64)hsize, (u64)len));
    const u8 *sh = oh + optsz;
    for (int i = 0; i < nsec; i++, sh += 40) {
        u32 va = R32(sh + 12), vs = R32(sh + 8), rs = R32(sh + 16), rp = R32(sh + 20);
        if (va >= isize) continue; u32 n = MIN(rs, vs ? vs : rs); if (va + n > isize) n = isize - va;
        if (rp < (u64)len && n) memcpy(im + va, f + rp, MIN((u64)n, (u64)len - rp));
    }
    i64 delta = (i64)(base - ibase);
    if (delta && DD(5)) {
        const u8 *r = im + DD(5), *re = r + DS(5);
        while (r + 8 <= re) { u32 pg = R32(r), bs = R32(r + 4); if (bs < 8) break;
            for (u32 k = 8; k + 2 <= bs; k += 2) { u16 e = R16(r + k); u32 off = pg + (e & 0xFFF); if (off + 8 > isize) continue;
                switch (e >> 12) { case 3: *(u32 *)(im + off) += (u32)delta; break; case 10: *(u64 *)(im + off) += delta; break;
                    case 1: *(u16 *)(im + off) += (u16)(delta >> 16); break; case 2: *(u16 *)(im + off) += (u16)delta; break; } }
            r += bs; }
    }
    /* actualizar ImageBase en la copia de las cabeceras (hay codigo que lo lee) */
    if (is32) *(u32 *)(im + pe + 24 + 28) = (u32)base; else *(u64 *)(im + pe + 24 + 24) = base;
    m = nx_calloc(sizeof *m); m->base = base; m->size = isize; m->entry = R32(oh + 16); m->dll = dll; m->is32 = is32;
    base_name(wpath, m->name, 64); strncpy0(m->wpath, wpath, 300); strncpy0(m->zpath, zpath, 300);
    m->exp_rva = DD(0); m->exp_size = DS(0); m->res_rva = DD(2); m->res_size = DS(2); m->tls_idx = -1;
    if (!nx_exe && !dll) nx_exe = m;
    mod_link(m);
    nx_log("cargado %s en 0x%lx (%d bits%s)", m->name, (unsigned long)base, is32 ? 32 : 64, delta ? ", reubicado" : "");
    /* importaciones */
    if (DD(1)) for (const u8 *d = im + DD(1); R32(d + 12); d += 20) {
        const char *dn = (const char *)im + R32(d + 12); char e2[200] = "";
        nx_mod *dm = nx_load(dn, depth + 1, e2, 200);
        if (!dm) nx_note("nectar: no se encuentra %s (%s)", dn, e2);
        u32 lt = R32(d) ? R32(d) : R32(d + 16), at = R32(d + 16); int ps = is32 ? 4 : 8;
        for (int i = 0; ; i++) {
            u64 v = is32 ? R32(im + lt + i * 4) : R64(im + lt + i * 8); if (!v) break;
            int byord = is32 ? (v >> 31) & 1 : (int)(v >> 63); int ord = byord ? (int)(v & 0xFFFF) : 0;
            const char *fname = byord ? 0 : (const char *)im + (u32)(v & 0x7FFFFFFF) + 2;
            u64 a = dm ? nx_proc(dm, fname, ord) : 0;
            if (!a) { char on[16]; snprintf(on, 16, "#%d", ord); int idx = imp_add(0, dn, fname ? fname : on); a = is32 ? stub32(idx) : stub64_missing(idx); }
            if (ps == 4) *(u32 *)(im + at + i * 4) = (u32)a; else *(u64 *)(im + at + i * 8) = a;
        }
    }
    /* TLS */
    if (DD(9)) { const u8 *t = im + DD(9);
        if (is32) { m->tls_start = R32(t); m->tls_end = R32(t + 4); m->tls_index_va = R32(t + 8); m->tls_cbs = R32(t + 12); m->tls_zero = R32(t + 16); }
        else { m->tls_start = R64(t); m->tls_end = R64(t + 8); m->tls_index_va = R64(t + 16); m->tls_cbs = R64(t + 24); m->tls_zero = R32(t + 32); }
        static int ntls; m->tls_idx = ntls++; if (m->tls_index_va) *(u32 *)m->tls_index_va = m->tls_idx; }
out:
    free(f);
    return m;
}
static int file_ok(const char *z) { zdirent d; return !z_stat(z, &d) && !d.is_dir; }
nx_mod *nx_load(const char *wname, int depth, char *err, int ecap) {
    if (depth > 24) { snprintf(err, ecap, "demasiadas DLL encadenadas"); return 0; }
    char b[64]; base_name(wname, b, 64);
    for (nx_mod *m = nx_mods; m; m = m->next) if (!strcmp(m->name, b)) return m;
    int haspath = strchr(wname, '\\') || strchr(wname, '/');
    const nx_dll *bi = haspath ? 0 : nx_bi_dll(b);
    if (bi) return bi_mod(bi, b);
    /* un .dll de verdad: junto al programa, en el directorio actual, en C:\windows\system32 o C:\windows */
    char z[320], w[320]; char u[300]; nx_a2u(wname, -1, u, 300);
    if (haspath) { nx_path(u, z, 320); if (file_ok(z)) { nx_winpath(z, w, 320); return load_pe(z, w, 1, depth, err, ecap); } }
    else {
        char dirs[4][300]; int nd = 0;
        if (nx_exe) { strncpy0(dirs[nd], nx_exe->wpath, 300); char *s = strrchr(dirs[nd], '\\'); if (s) { *s = 0; nd++; } }
        strncpy0(dirs[nd++], nx_cdir, 300); strcpy(dirs[nd++], "C:\\windows\\system32"); strcpy(dirs[nd++], "C:\\windows");
        for (int i = 0; i < nd; i++) { char t[620]; snprintf(t, sizeof t, "%s\\%s", dirs[i], b); nx_path(t, z, 320);
            if (file_ok(z)) { nx_winpath(z, w, 320); return load_pe(z, w, 1, depth, err, ecap); } }
    }
    snprintf(err, ecap, tr("No se encuentra %s."), b); return 0;
}

/* ---------- TLS y avisos a los .dll ---------- */
void nx_tls_thread(int reason) {
    int nt = 0; for (nx_mod *m = nx_mods; m; m = m->next) if (m->tls_idx >= 0 && m->tls_idx + 1 > nt) nt = m->tls_idx + 1;
    if (nt && (reason == 1 || reason == 2)) {
        u8 *arr = nx_calloc(nt * 8);
        for (nx_mod *m = nx_mods; m; m = m->next) if (m->tls_idx >= 0) {
            u64 n = m->tls_end > m->tls_start ? m->tls_end - m->tls_start : 0; u8 *blk = nx_calloc(n + m->tls_zero + 16);
            if (n) memcpy(blk, (void *)m->tls_start, n);
            if (nx_is32) ((u32 *)arr)[m->tls_idx] = (u32)(u64)blk; else ((u64 *)arr)[m->tls_idx] = (u64)blk;
        }
        nx_thread *t = nx_cur();
        if (nx_is32) *(u32 *)(u64)(t->teb32 + 0x2C) = (u32)(u64)arr; else *(u64 *)(t->teb64 + 0x58) = (u64)arr;
    }
    for (nx_mod *m = nx_mods; m; m = m->next) if (m->tls_cbs) {
        for (int i = 0; ; i++) { u64 cb = nx_is32 ? *(u32 *)(m->tls_cbs + i * 4) : *(u64 *)(m->tls_cbs + i * 8); if (!cb) break;
            nx_log("llamada TLS 0x%lx (%d)", (unsigned long)cb, reason); nx_call(cb, 3, m->base, (u64)reason, 0); }
    }
}
void nx_dll_notify(int reason) {
    for (nx_mod *m = nx_mods; m; m = m->next) if (m->dll && !m->bi && m->entry && (reason == 1 ? !m->attached : m->attached)) {
        if (reason == 1) m->attached = 1;
        nx_log("DllMain de %s (%d)", m->name, reason);
        u64 r = nx_call(m->base + m->entry, 3, m->base, (u64)reason, 0);
        if (reason == 1 && !(u32)r) nx_note("nectar: DllMain de %s devolvio FALSE", m->name);
    }
}

/* ---------- recursos ---------- */
int nx_res_is_int(u64 v) { return v < 0x10000; }
static int res_name_eq(const u8 *rb, u32 off, const char *s) {
    const u16 *w = (const u16 *)(rb + off); int n = w[0]; char u[256]; nx_w2u(w + 1, n, u, 256); return !strcasecmp(u, s);
}
static const u8 *res_level(const u8 *rb, const u8 *dir, u64 id) {
    int nn = R16(dir + 12), ni = R16(dir + 14); const u8 *e = dir + 16;
    long want = -1; const char *s = 0;
    if (id == (u64)-1) return (nn + ni) ? e : 0;
    if (nx_res_is_int(id)) want = (long)id; else { s = (const char *)id; if (s[0] == '#') { want = atoi(s + 1); s = 0; } }
    for (int i = 0; i < nn + ni; i++, e += 8) {
        u32 n = R32(e);
        if (n & 0x80000000) { if (s && res_name_eq(rb, n & 0x7FFFFFFF, s)) return e; }
        else if (want >= 0 && (long)n == want) return e;
    }
    return 0;
}
u64 nx_res_find(nx_mod *m, u64 type, u64 name, u32 *size) {
    if (!m || !m->res_rva) return 0;
    const u8 *rb = (const u8 *)(m->base + m->res_rva), *d = rb;
    u64 ids[3] = {type, name, (u64)-1};
    for (int l = 0; l < 3; l++) { const u8 *e = res_level(rb, d, ids[l]); if (!e) return 0; u32 o = R32(e + 4);
        if (l < 2) { if (!(o & 0x80000000)) return 0; d = rb + (o & 0x7FFFFFFF); }
        else { if (o & 0x80000000) { d = rb + (o & 0x7FFFFFFF); e = res_level(rb, d, (u64)-1); if (!e) return 0; o = R32(e + 4); }
            const u8 *de = rb + o; if (size) *size = R32(de + 4); return m->base + R32(de); } }
    return 0;
}
