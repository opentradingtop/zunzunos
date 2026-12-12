/* Polen: memoria de los programas de Linux. Zonas (vma) ordenadas por direccion, paginas a demanda, copia al escribir
   y paginas compartidas con contador de referencias. */
#include "polen.h"
extern u64 pmm_max_pfn, cpu_nx;

/* --- referencias por pagina fisica: 0 = un solo dueno --- */
static u32 *pgref;
int pg_init(void) { if (!pgref) pgref = kzalloc(pmm_max_pfn * 4); return pgref ? 0 : LE_NOMEM; }
void pg_ref(u64 pa) { pgref[pa >> 12]++; }
void pg_put(u64 pa) { u32 *r = &pgref[pa >> 12]; if (*r) --*r; else pmm_free(pa); }
u32 pg_refs(u64 pa) { return pgref[pa >> 12]; }
#define RESERVA 2048   /* paginas (8 MB) que los programas no pueden gastar: sin ellas el propio kernel se quedaria sin sitio */
u64 upage(void) { return pmm_free_pages() > RESERVA ? pmm_alloc() : 0; }
void *umalloc(u64 n) { return pmm_free_pages() > RESERVA + (n >> 12) ? kmalloc(n) : 0; }

/* --- copia entre el kernel y el programa --- */
int cin(void *k, u64 u, u64 n) { if (!n) return 0; if (u >= LX_USER_TOP || n > LX_USER_TOP - u) return LE_FAULT; return ucopy(k, (void *)u, n); }
int cout(u64 u, const void *k, u64 n) { if (!n) return 0; if (u >= LX_USER_TOP || n > LX_USER_TOP - u) return LE_FAULT; return ucopy((void *)u, k, n); }
int czero(u64 u, u64 n) { static const u8 z[512]; while (n) { u64 c = MIN(n, sizeof z); int r = cout(u, z, c); if (r) return r; u += c; n -= c; } return 0; }
long cstr(char *k, u64 u, u64 cap) {
    u64 n = 0;
    while (n < cap) {
        u64 c = MIN(cap - n, PAGE - ((u + n) & (PAGE - 1))); c = MIN(c, 256UL);
        int r = cin(k + n, u + n, c); if (r) return r;
        for (u64 i = 0; i < c; i++) if (!k[n + i]) return n + i;
        n += c;
    }
    return LE_NAMETOOLONG;
}

/* --- tablas de paginas --- */
static u64 *pte_next(u64 cr3, u64 *va, u64 hi) {   /* siguiente entrada con tabla; salta de golpe los huecos */
    while (*va < hi) {
        u64 *t = P2V(cr3); int sh;
        for (sh = 39; sh > 12; sh -= 9) { u64 e = t[(*va >> sh) & 511]; if (!(e & PTE_P)) break; t = P2V(e & PTE_ADDR); }
        if (sh == 12) return &t[(*va >> 12) & 511];
        *va = ((*va >> sh) + 1) << sh;
    }
    return 0;
}
static void tlb_page(lxmm_t *mm, u64 va) { if (read_cr3() == mm->cr3) invlpg(va); }
static void tlb_all(lxmm_t *mm) { if (read_cr3() == mm->cr3) write_cr3(mm->cr3); }
static void drop(lxmm_t *mm, u64 lo, u64 hi) {
    u64 va = lo, *e; int n = 0;
    while ((e = pte_next(mm->cr3, &va, hi))) {
        if (*e & PTE_P) { u64 pa = *e & PTE_ADDR; int nf = !!(*e & PTE_NOFREE); *e = 0; if (n++ < 32) tlb_page(mm, va); if (!nf) { pg_put(pa); if (mm->rss) mm->rss--; } }
        va += PAGE;
    }
    if (n > 32) tlb_all(mm);
}

/* --- zonas --- */
static int vidx(lxmm_t *mm, u64 a) {   /* primera zona con hi > a */
    if (mm->last < mm->n && mm->v[mm->last]->hi > a && (!mm->last || mm->v[mm->last - 1]->hi <= a)) return mm->last;
    int lo = 0, hi = mm->n;
    while (lo < hi) { int m = (lo + hi) / 2; if (mm->v[m]->hi > a) hi = m; else lo = m + 1; }
    mm->last = lo; return lo;
}
static vma_t *vfind(lxmm_t *mm, u64 a) { int i = vidx(mm, a); return i < mm->n && mm->v[i]->lo <= a ? mm->v[i] : 0; }
static int vins(lxmm_t *mm, int i, vma_t *v) {
    if (mm->n >= 65530) return LE_NOMEM;
    if (mm->n == mm->cap) { int c = mm->cap ? mm->cap * 2 : 64; vma_t **p = kmalloc(c * sizeof *p); if (!p) return LE_NOMEM; if (mm->v) { memcpy(p, mm->v, mm->n * sizeof *p); kfree(mm->v); } mm->v = p; mm->cap = c; }
    memmove(&mm->v[i + 1], &mm->v[i], (mm->n - i) * sizeof *mm->v); mm->v[i] = v; mm->n++; return 0;
}
static void vdel(lxmm_t *mm, int i) { vma_t *v = mm->v[i]; if (v->n) { if (v->fl & VM_SHARED && v->prot & PR_W) v->n->wshare--; node_put(v->n); } kfree(v); memmove(&mm->v[i], &mm->v[i + 1], (mm->n - i - 1) * sizeof *mm->v); mm->n--; }
static int vsplit(lxmm_t *mm, u64 a) {   /* deja un limite de zona justo en a */
    int i = vidx(mm, a); if (i >= mm->n || mm->v[i]->lo >= a) return 0;
    vma_t *v = mm->v[i], *w = kmalloc(sizeof *w); if (!w) return LE_NOMEM;
    *w = *v; w->lo = a; if (w->n) { w->off += a - v->lo; node_ref(w->n); if (w->fl & VM_SHARED && w->prot & PR_W) w->n->wshare++; } v->hi = a;
    if (vins(mm, i + 1, w)) { kfree(w); return LE_NOMEM; }
    return 0;
}
static int same(vma_t *a, vma_t *b) { return a->hi == b->lo && a->prot == b->prot && a->fl == b->fl && a->n == b->n && (!a->n || a->off + (a->hi - a->lo) == b->off); }
static void vmerge(lxmm_t *mm, int i) {   /* une la zona i con sus vecinas iguales */
    if (i + 1 < mm->n && i >= 0 && same(mm->v[i], mm->v[i + 1])) { mm->v[i]->hi = mm->v[i + 1]->hi; vdel(mm, i + 1); }
    if (i > 0 && i < mm->n && same(mm->v[i - 1], mm->v[i])) { mm->v[i - 1]->hi = mm->v[i]->hi; vdel(mm, i); }
}
long mm_unmap(lxmm_t *mm, u64 a, u64 len) {
    u64 hi = a + len; if (vsplit(mm, a) || vsplit(mm, hi)) return LE_NOMEM;
    int i = vidx(mm, a), any = 0;
    while (i < mm->n && mm->v[i]->lo < hi) { vdel(mm, i); any = 1; }
    if (any) drop(mm, a, hi);
    return 0;
}
static u64 find_free(lxmm_t *mm, u64 len, u64 hint) {
    if (hint && !(hint & (PAGE - 1)) && hint >= 0x10000 && hint + len > hint && hint + len <= mm->top) { int i = vidx(mm, hint); if (i >= mm->n || mm->v[i]->lo >= hint + len) return hint; }
    u64 top = mm->top;
    for (int i = vidx(mm, top - 1); ; i--) {   /* de arriba abajo, el primer hueco que valga */
        if (i < mm->n && mm->v[i]->lo < top) { if (mm->v[i]->hi <= top && top - mm->v[i]->hi >= len) return top - len; top = mm->v[i]->lo; }
        if (i <= 0) break;
    }
    return top > len + 0x10000 && (!mm->n || mm->v[0]->lo >= top) ? top - len : 0;
}
long mm_map(lxmm_t *mm, u64 a, u64 len, u32 prot, u32 fl, node_t *n, u64 off, int fixed) {
    len = ALIGN(len, PAGE); if (!len) return LE_INVAL;
    if (fixed) { if (a & (PAGE - 1) || a + len < a || a + len > LX_USER_TOP || a < 0x1000) return LE_INVAL; if (fixed == 2) { int i = vidx(mm, a); if (i < mm->n && mm->v[i]->lo < a + len) return LE_EXIST; } else { long r = mm_unmap(mm, a, len); if (r) return r; } }
    else if (!(a = find_free(mm, len, a))) return LE_NOMEM;
    vma_t *v = umalloc(sizeof *v); if (!v) return LE_NOMEM; memset(v, 0, sizeof *v);
    v->lo = a; v->hi = a + len; v->prot = prot; v->fl = fl; v->n = n; v->off = off;
    int i = vidx(mm, a); if (vins(mm, i, v)) { kfree(v); return LE_NOMEM; }
    if (n) { node_ref(n); if (fl & VM_SHARED && prot & PR_W) n->wshare++; }
    vmerge(mm, i); return a;
}

/* --- fallo de pagina --- */
int lx_fault(u64 a, u64 err) {
    lxmm_t *mm = cur->proc->lx->mm; int w = !!(err & 2), x = !!(err & 16); u64 pg = a & ~(PAGE - 1);
    if (!mm) return 0;
again:;
    vma_t *v = vfind(mm, a); if (!v) return 0;
    if (w ? !(v->prot & PR_W) : x ? !(v->prot & PR_X) : !v->prot) return 0;
    u64 fl = PTE_P | PTE_U | (v->prot & PR_X ? 0 : cpu_nx), wr = v->prot & PR_W ? PTE_W : 0, pa, np;
    u64 *e = vm_pte(mm->cr3, pg, 1); if (!e) goto oom;
    if (*e & PTE_P) {
        pa = *e & PTE_ADDR;
        if (!w) { *e = pa | fl | (*e & PTE_W); invlpg(pg); return 1; }
        if (!(v->fl & VM_SHARED) && pgref[pa >> 12]) { if (!(np = upage())) goto oom; memcpy(P2V(np), P2V(pa), PAGE); pg_put(pa); pa = np; }
        *e = pa | fl | PTE_W; invlpg(pg); return 1;
    }
    if (!v->n) { if (!(pa = upage())) goto oom; memset(P2V(pa), 0, PAGE); *e = pa | fl | wr; mm->rss++;
        if (w && pg & 0x1FFFFF && e[-1] & PTE_P && pg - PAGE >= v->lo) for (int k = 1; k < 16; k++) {   /* se escribe en orden: se adelantan las paginas siguientes */
            u64 va = pg + k * PAGE; if (va >= v->hi || !(va & 0x1FFFFF) || e[k] & PTE_P || !(pa = upage())) break; memset(P2V(pa), 0, PAGE); e[k] = pa | fl | wr; mm->rss++; }
        return 1; }
    u64 idx = (pg - v->lo + v->off) >> 12; node_t *n = v->n;
    if (idx >= ALIGN(n->size, PAGE) >> 12) return -1;
    if (!(pa = node_peek(n, idx))) { node_ref(n); pa = node_page(n, idx, 1); node_put(n); if (!pa) return -1; goto again; }   /* pudo esperar al disco: se mira todo otra vez */
    mm->rss++;
    if (v->fl & VM_SHARED) { pg_ref(pa); *e = pa | fl | wr; return 1; }
    if (w) { if (!(np = upage())) goto oom; memcpy(P2V(np), P2V(pa), PAGE); *e = np | fl | PTE_W;
        if (pg & 0x1FFFFF && (e[-1] & (PTE_P | PTE_W)) == (PTE_P | PTE_W) && pg - PAGE >= v->lo) for (int k = 1; k < 16; k++) {   /* el enlazador dinamico corrige las direcciones en orden */
            u64 va = pg + k * PAGE; if (va >= v->hi || !(va & 0x1FFFFF) || e[k] & PTE_P || !(pa = node_peek(n, idx + k)) || !(np = upage())) break; memcpy(P2V(np), P2V(pa), PAGE); e[k] = np | fl | PTE_W; mm->rss++; }
        return 1; }
    pg_ref(pa); *e = pa | fl;
    for (int k = 1; k < 16; k++) {   /* de paso, las paginas siguientes que ya esten en memoria */
        u64 va = pg + k * PAGE; if (va >= v->hi || (va & 0x1FFFFF) == 0 || !(pa = node_peek(n, idx + k))) break;
        if (!(e[k] & PTE_P)) { pg_ref(pa); e[k] = pa | fl; mm->rss++; }
    }
    return 1;
oom:
    kprintf("polen: sin memoria (%s)\n", cur->proc->name); return 0;
}
int lx_vma_ok(u64 a) { lxmm_t *mm = cur->proc->lx ? cur->proc->lx->mm : 0; return mm && vfind(mm, a); }

/* --- espacios --- */
lxmm_t *mm_new(u64 cr3) { lxmm_t *m = kzalloc(sizeof *m); if (m) { m->refs = 1; m->cr3 = cr3; m->top = 0x7FFFF0000000UL; } return m; }
void mm_clear(lxmm_t *mm) { while (mm->n) vdel(mm, mm->n - 1); }
void mm_put(lxmm_t *mm) {
    if (!mm || --mm->refs) return;
    for (int i = 0; i < mm->n; i++) drop(mm, mm->v[i]->lo, mm->v[i]->hi);
    mm_clear(mm); kfree(mm->v); vm_free_space(mm->cr3); kfree(mm);
}
lxmm_t *mm_fork(lxmm_t *o) {
    if (pmm_free_pages() < RESERVA + (o->rss >> 9) + 64) return 0;   /* las tablas de paginas del hijo */
    u64 cr3 = vm_new_space(); if (!cr3) return 0;
    lxmm_t *m = mm_new(cr3); if (!m) { vm_free_space(cr3); return 0; }
    m->brk0 = o->brk0; m->brk = o->brk; m->top = o->top;
    for (int i = 0; i < o->n; i++) {
        vma_t *v = kmalloc(sizeof *v); if (!v) { mm_put(m); return 0; }
        *v = *o->v[i]; if (v->n) { node_ref(v->n); if (v->fl & VM_SHARED && v->prot & PR_W) v->n->wshare++; } if (vins(m, i, v)) { kfree(v); mm_put(m); return 0; }
        u64 va = v->lo, *e;
        while ((e = pte_next(o->cr3, &va, v->hi))) {
            if (*e & PTE_P) { if (!(v->fl & VM_SHARED)) *e &= ~PTE_W; u64 *d = vm_pte(cr3, va, 1); if (!d) { mm_put(m); tlb_all(o); return 0; } *d = *e; pg_ref(*e & PTE_ADDR); m->rss++; }
            va += PAGE;
        }
    }
    tlb_all(o); return m;
}

/* --- llamadas --- */
long sys_mmap(u64 a, u64 len, u32 prot, u32 fl, int fd, u64 off) {
    lxmm_t *mm = LP->mm; if (!len || off & (PAGE - 1)) return LE_INVAL; if (len > LX_USER_TOP) return LE_NOMEM;
    int fixed = fl & 0x100000 ? 2 : !!(fl & 0x10), type = fl & 15; u32 vf = type == 1 || type == 3 ? VM_SHARED : 0; prot &= 7;
    if (fl & 0x20) {   /* MAP_ANONYMOUS */
        if (!vf) return mm_map(mm, a, len, prot, 0, 0, 0, fixed);
        if (len > LX_FMAX) return LE_NOMEM; node_t *n = node_new(N_REG, S_IFREG | 0600); if (!n) return LE_NOMEM; n->size = ALIGN(len, PAGE);
        long r = mm_map(mm, a, len, prot, VM_SHARED | VM_FILE, n, 0, fixed); node_put(n); return r;
    }
    lxf_t *f = fget(fd); if (!f) return LE_BADF;
    if (f->type == F_ZFILE) {   /* archivo de una unidad de ZunzunOS: copia privada completa */
        node_t *n = node_new(N_REG, S_IFREG | 0600); u64 sz = ((file_t *)f->o)->size; if (!n) return LE_NOMEM; node_trunc(n, sz > off ? MIN(sz - off, len) : 0);
        u8 *b = kmalloc(65536); u64 p = 0; file_t *z = f->o; while (b && p < n->size) { z->pos = off + p; i64 r = vfs_read(z, b, MIN(65536UL, n->size - p)); if (r <= 0) break; if (node_rw(n, p, 0, b, r, 1) != r) { kfree(b); node_put(n); return LE_NOMEM; } p += r; } kfree(b);
        long r = mm_map(mm, a, len, prot, VM_FILE, n, 0, fixed); node_put(n); return r;
    }
    if (f->type == F_NODE && f->n->type == N_CHR) return mm_map(mm, a, len, prot, 0, 0, 0, fixed);   /* /dev/zero */
    if ((f->type != F_NODE && f->type != F_MEM) || f->n->type != N_REG) return LE_NODEV;
    if (vf && prot & PR_W && (f->fl & LO_ACC) == 0) return LE_ACCES;
    if (vf && prot & PR_W && f->n->seals & (8 | 16)) return LE_PERM;
    return mm_map(mm, a, len, prot, vf | VM_FILE, f->n, off, fixed);
}
long sys_mprotect(u64 a, u64 len, u32 prot) {
    lxmm_t *mm = LP->mm; if (a & (PAGE - 1)) return LE_INVAL; len = ALIGN(len, PAGE); if (!len) return 0; u64 hi = a + len; prot &= 7;
    if (hi < a || hi > LX_USER_TOP) return LE_NOMEM;
    u64 p = a; for (int i = vidx(mm, a); p < hi; i++) { if (i >= mm->n || mm->v[i]->lo > p) return LE_NOMEM; p = mm->v[i]->hi; }
    if (vsplit(mm, a) || vsplit(mm, hi)) return LE_NOMEM;
    int i0 = vidx(mm, a), i = i0, nt = 0;
    for (; i < mm->n && mm->v[i]->lo < hi; i++) {
        vma_t *v = mm->v[i]; if (v->prot == prot) continue;
        if (v->n && v->fl & VM_SHARED) { if (prot & PR_W && !(v->prot & PR_W)) v->n->wshare++; else if (!(prot & PR_W) && v->prot & PR_W) v->n->wshare--; }
        v->prot = prot; u64 va = v->lo, *e;
        while ((e = pte_next(mm->cr3, &va, v->hi))) {
            if (*e & PTE_P) {
                u64 pa = *e & PTE_ADDR, o = *e & PTE_NOFREE; *e = pa | PTE_P | o | (prot ? PTE_U : 0) | (prot & PR_X ? 0 : cpu_nx) | (prot & PR_W && (v->fl & VM_SHARED || !pgref[pa >> 12]) ? PTE_W : 0);
                if (nt++ < 32) tlb_page(mm, va);
            }
            va += PAGE;
        }
    }
    if (nt > 32) tlb_all(mm);
    for (int k = i; k >= i0; k--) if (k < mm->n) vmerge(mm, k);
    return 0;
}
long sys_mremap(u64 a, u64 olen, u64 nlen, u32 fl, u64 na) {
    lxmm_t *mm = LP->mm; if (a & (PAGE - 1) || !nlen || olen > LX_USER_TOP) return LE_INVAL; if (nlen > LX_USER_TOP) return LE_NOMEM; olen = ALIGN(olen, PAGE); nlen = ALIGN(nlen, PAGE); if (!olen) return LE_INVAL;
    vma_t *v = vfind(mm, a); if (!v || v->hi < a + olen) return LE_FAULT;
    if (!(fl & 2)) {
        if (nlen <= olen) { if (nlen < olen) mm_unmap(mm, a + nlen, olen - nlen); return a; }
        int i = vidx(mm, a);
        if (v->hi == a + olen && a + nlen <= mm->top && (i + 1 >= mm->n || mm->v[i + 1]->lo >= a + nlen)) { v->hi = a + nlen; vmerge(mm, i); return a; }
        if (!(fl & 1)) return LE_NOMEM;
    } else if (na & (PAGE - 1) || (na < a + olen && a < na + nlen)) return LE_INVAL;
    if (nlen < olen) { mm_unmap(mm, a + nlen, olen - nlen); olen = nlen; v = vfind(mm, a); }
    u32 prot = v->prot, vf = v->fl; node_t *n = v->n; u64 off = n ? v->off + (a - v->lo) : 0; if (n) node_ref(n);
    long r = mm_map(mm, fl & 2 ? na : 0, nlen, prot, vf, n, off, !!(fl & 2)); if (n) node_put(n); if (r < 0) return r;
    u64 va = a, *e;
    while ((e = pte_next(mm->cr3, &va, a + olen))) { if (*e & PTE_P) { u64 *d = vm_pte(mm->cr3, r + (va - a), 1); if (!d) return LE_NOMEM; *d = *e; *e = 0; } va += PAGE; }
    tlb_all(mm); if (!(fl & 4)) mm_unmap(mm, a, olen); return r;
}
long sys_madvise(u64 a, u64 len, int adv) {
    lxmm_t *mm = LP->mm; if (a & (PAGE - 1)) return LE_INVAL; len = ALIGN(len, PAGE); if (adv == 100 || adv == 101 || (adv >= 20 && adv <= 25) || adv >= 102) return LE_INVAL;
    if (adv == 4 || adv == 9) {   /* DONTNEED, REMOVE */
        u64 hi = a + len;
        for (int i = vidx(mm, a); i < mm->n && mm->v[i]->lo < hi; i++) drop(mm, MAX(a, mm->v[i]->lo), MIN(hi, mm->v[i]->hi));
    }
    return 0;
}
long sys_brk(u64 a) {
    lxmm_t *mm = LP->mm; if (a < mm->brk0 || a > mm->brk0 + (1UL << 36)) return mm->brk;
    u64 o = ALIGN(mm->brk, PAGE), n = ALIGN(a, PAGE);
    if (n > o) { if (mm_map(mm, o, n - o, PR_R | PR_W, 0, 0, 0, 2) < 0) return mm->brk; } else if (n < o) mm_unmap(mm, n, o - n);
    return mm->brk = a;
}
long sys_mincore(u64 a, u64 len, u64 v) {
    lxmm_t *mm = LP->mm; if (a & (PAGE - 1)) return LE_INVAL;
    for (u64 i = 0; i < ALIGN(len, PAGE) >> 12; i++) { if (!vfind(mm, a + i * PAGE)) return LE_NOMEM; u64 *e = vm_pte(mm->cr3, a + i * PAGE, 0); u8 b = e && *e & PTE_P ? 1 : 0; int r = cout(v + i, &b, 1); if (r) return r; }
    return 0;
}
int mm_maps(lxmm_t *mm, char *b, int cap) {
    int n = 0; char p[256];
    for (int i = 0; i < mm->n && n < cap - 320; i++) {
        vma_t *v = mm->v[i]; p[0] = 0; if (v->n && v->n->parent) fs_path(v->n, p, sizeof p); else if (v->fl & VM_STACK) strncpy0(p, "[stack]", sizeof p);
        n += snprintf(b + n, cap - n, "%lx-%lx %c%c%c%c %08lx 00:01 %u %s%s\n", v->lo, v->hi, v->prot & PR_R ? 'r' : '-', v->prot & PR_W ? 'w' : '-', v->prot & PR_X ? 'x' : '-', v->fl & VM_SHARED ? 's' : 'p', v->off, v->n ? v->n->ino : 0, p[0] ? "                  " : "", p);
    }
    return n;
}
node_t *mm_shared(lxmm_t *mm, u64 u, u64 *off) { vma_t *v = vfind(mm, u); if (!v || !v->n || !(v->fl & VM_SHARED)) return 0; *off = v->off + (u - v->lo); return v->n; }
void mm_where(lxmm_t *mm, u64 a) { vma_t *v = mm ? vfind(mm, a) : 0; char p[200] = "memoria anonima"; if (!v) { kprintf("polen: %p no esta en ninguna zona\n", (void *)a); return; } if (v->n) fs_path(v->n, p, sizeof p); kprintf("polen: %p = %s+%lx\n", (void *)a, p, a - v->lo + v->off); }
int lx_poke(lxmm_t *mm, u64 va, int x) {   /* escribe en la memoria de otro proceso recien copiado */
    u64 *e = vm_pte(mm->cr3, va & ~(PAGE - 1), 0); if (!e || !(*e & PTE_P)) return LE_FAULT; u64 pa = *e & PTE_ADDR;
    if (pgref[pa >> 12]) { u64 np = pmm_alloc(); if (!np) return LE_NOMEM; memcpy(P2V(np), P2V(pa), PAGE); *e = np | (*e & ~PTE_ADDR); pg_put(pa); pa = np; } memcpy((u8 *)P2V(pa) + (va & (PAGE - 1)), &x, 4); return 0;
}
