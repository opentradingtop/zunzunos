/* ZunzunOS - memoria virtual de 32 bits (paginacion de dos niveles sin PAE). Cada proceso tiene su directorio de
   paginas (4 KB, 1024 entradas): la mitad baja es suya y la alta (0x80000000-) es copia de la del kernel, que no
   cambia despues de mm_init: la RAM en paginas de 4 MB y 64 tablas de 4 KB ya reservadas para ioremap. */
#include "../kernel.h"

extern char __kstart[], __kend[];
extern u8 *pmm_bitmap; extern u64 pmm_max_pfn, pmm_nfree, pmm_ntotal;
u64 kernel_cr3; static u32 *kpd; static u32 io_next = IOVA_BASE; static u32 pte_g;   /* PTE_G si hay paginas globales */
#define PTE_G 0x100u
#define NIOPT ((IOVA_END - IOVA_BASE) >> 22)

u64 V2P(const void *v) {
    u32 a = (u32)v;
    if (a >= DMAP && a < IOVA_BASE) return a - DMAP;
    if (a >= IOVA_BASE && a < IOVA_END) { u64 p = vm_lookup(kernel_cr3, a, 0); if (p) return p | (a & 0xFFF); }
    panic("V2P: direccion no directa %p", v);
}

static struct { u32 a, b; } resv[8]; static int nresv;
static void reserve(u64 a, u64 len) { if (len && a < DMAP_SIZE) { resv[nresv].a = (u32)a & ~(PAGE - 1); resv[nresv].b = (u32)MIN(ALIGN(a + len, PAGE), (u64)DMAP_SIZE); nresv++; } }
static int is_resv(u32 a) { for (int i = 0; i < nresv; i++) if (a >= resv[i].a && a < resv[i].b) return 1; return 0; }

void mm_init(void) {
    static mment_t mm[256]; u32 cnt = MIN(bi.mmap_count, 256);
    memcpy(mm, P2V(bi.mmap), cnt * sizeof(mment_t));
    bi.kernel_size = (u32)__kend - (u32)__kstart;
    reserve(0, 1 << 20); reserve(bi.kernel_phys, bi.kernel_size);
    reserve(bi.initrd_phys, bi.initrd_size); reserve(bi.arena_phys, bi.arena_size);
    u64 ram_top = 0, total = 0, lost = 0;
    for (u32 i = 0; i < cnt; i++) if (mm[i].type == 1) {
        u64 e = mm[i].base + mm[i].len; total += mm[i].len;
        if (e > DMAP_SIZE) lost += e - MAX(mm[i].base, (u64)DMAP_SIZE);
        if (e > ram_top) ram_top = e;
    }
    if (ram_top > DMAP_SIZE) ram_top = DMAP_SIZE;
    pmm_max_pfn = ram_top >> 12;
    u32 bm_bytes = ALIGN((u32)(pmm_max_pfn / 8 + 1), PAGE), need = bm_bytes + (1 + NIOPT) * PAGE, at = 0;
    /* hueco libre por encima de 1 MB para el mapa de bits, el directorio del kernel y las tablas de ioremap */
    for (u32 i = 0; i < cnt && !at; i++) {
        if (mm[i].type != 1 || mm[i].base >= DMAP_SIZE) continue;
        u64 a = ALIGN(MAX(mm[i].base, (u64)(1 << 20)), PAGE), e = MIN(mm[i].base + mm[i].len, (u64)DMAP_SIZE);
        while (a + need <= e) {
            int hit = 0;
            for (int r = 0; r < nresv; r++) if (a < resv[r].b && a + need > resv[r].a) { a = resv[r].b; hit = 1; break; }
            if (!hit) { at = (u32)a; break; }
        }
    }
    if (!at) panic("no hay memoria para arrancar");
    reserve(at, need);
    pmm_bitmap = P2V(at);
    u32 pd = at + bm_bytes; kpd = P2V(pd); memset(kpd, 0, PAGE);
    u32 r[4]; __asm__ volatile("cpuid" : "=a"(r[0]), "=b"(r[1]), "=c"(r[2]), "=d"(r[3]) : "a"(1), "c"(0));
    if (r[3] & (1 << 13)) pte_g = PTE_G;
    /* RAM (y tablas ACPI) vista entera en DMAP: paginas de 4 MB solo donde hay memoria, nunca sobre registros */
    for (u32 j = 0; j < (DMAP_SIZE >> 22); j++) {
        u64 a = (u64)j << 22; int ok = j == 0;
        for (u32 i = 0; i < cnt && !ok; i++)
            if ((mm[i].type == 1 || mm[i].type == 3 || mm[i].type == 4) && a < mm[i].base + mm[i].len && a + (4 << 20) > mm[i].base) ok = 1;
        if (ok) kpd[(DMAP >> 22) + j] = (u32)a | PTE_P | PTE_W | PTE_PS | pte_g;
    }
    for (u32 k = 0; k < NIOPT; k++) {
        u32 pt = pd + (1 + k) * PAGE; memset(P2V(pt), 0, PAGE);
        kpd[(IOVA_BASE >> 22) + k] = pt | PTE_P | PTE_W;
    }
    kernel_cr3 = pd;
    write_cr3(kernel_cr3);   /* desde aqui ya no esta la identidad de los primeros 8 MB */
    if (pte_g) { u32 c; __asm__ volatile("mov %%cr4,%0" : "=r"(c)); c |= 0x80; __asm__ volatile("mov %0,%%cr4" : : "r"(c)); }
    memset(pmm_bitmap, 0xFF, bm_bytes);
    for (u32 i = 0; i < cnt; i++) {
        if (mm[i].type != 1 || mm[i].base >= DMAP_SIZE) continue;
        u32 a = ALIGN((u32)mm[i].base, PAGE), e = (u32)MIN(mm[i].base + mm[i].len, (u64)DMAP_SIZE) & ~(PAGE - 1);
        for (; a < e && (a >> 12) < pmm_max_pfn; a += PAGE) {
            if (is_resv(a)) continue;
            pmm_bitmap[a >> 15] &= ~(1 << ((a >> 12) & 7)); pmm_nfree++;
        }
    }
    pmm_ntotal = total >> 12;
    kprintf("memoria: %u MB en total, %u MB libres%s\n", (u32)(total >> 20), (u32)(pmm_nfree >> 8), pte_g ? "" : " (sin paginas globales)");
    if (lost) kprintf("memoria: %u MB por encima de 1,5 GB no se usan en 32 bits\n", (u32)(lost >> 20));
}

/* --- tablas de paginas --- */
static u32 *pte_of(u64 cr3, u32 va, int create, u64 fl) {
    u32 *pd = va >= USER_TOP ? kpd : (u32 *)P2V(cr3), *e = &pd[va >> 22];
    if (*e & PTE_P) {
        if (*e & PTE_PS) return 0;
        if (fl & PTE_U) *e |= PTE_U;
    } else {
        if (!create || va >= USER_TOP) return 0;
        u64 p = pmm_alloc(); if (!p) return 0;
        memset(P2V(p), 0, PAGE);
        *e = (u32)p | PTE_P | PTE_W | (fl & PTE_U);
    }
    return (u32 *)P2V(*e & ~0xFFFu) + ((va >> 12) & 1023);
}
int vm_map(u64 cr3, u64 va, u64 pa, u64 fl) {
    u32 *e = pte_of(cr3, (u32)va, 1, fl);
    if (!e) return -1;
    *e = ((u32)pa & ~0xFFFu) | (u32)fl | PTE_P | ((u32)va >= USER_TOP ? pte_g : 0);
    if ((u32)va >= USER_TOP || read_cr3() == cr3) invlpg(va);
    return 0;
}
void vm_unmap(u64 cr3, u64 va) { u32 *e = pte_of(cr3, (u32)va, 0, 0); if (e) { *e = 0; if ((u32)va >= USER_TOP || read_cr3() == cr3) invlpg(va); } }
u64 vm_lookup(u64 cr3, u64 va, u64 *fl) {
    u32 a = (u32)va, *pd = a >= USER_TOP ? kpd : (u32 *)P2V(cr3), d = pd[a >> 22];
    if (!(d & PTE_P)) return 0;
    if (d & PTE_PS) { if (fl) *fl = d; return (d & 0xFFC00000u) + (a & 0x3FF000u); }
    u32 e = ((u32 *)P2V(d & ~0xFFFu))[(a >> 12) & 1023];
    if (!(e & PTE_P)) return 0;
    if (fl) *fl = e;
    return e & ~0xFFFu;
}
u64 vm_new_space(void) {
    u64 p = pmm_alloc();
    if (!p) return 0;
    u32 *t = P2V(p); memset(t, 0, PAGE / 2); memcpy(t + 512, kpd + 512, PAGE / 2);
    return p;
}
void vm_free_space(u64 cr3) {
    u32 *pd = P2V(cr3);
    for (int i = 0; i < 512; i++) {
        if (!(pd[i] & PTE_P) || (pd[i] & PTE_PS)) continue;
        u32 *pt = P2V(pd[i] & ~0xFFFu);
        for (int j = 0; j < 1024; j++) if ((pt[j] & PTE_P) && !(pt[j] & PTE_NOFREE)) pmm_free(pt[j] & ~0xFFFu);
        pmm_free(pd[i] & ~0xFFFu);
    }
    pmm_free(cr3);
}
static void *io_map(u64 phys, u64 size, u64 fl) {
    if (phys >> 32) panic("ioremap: direccion fisica %lx por encima de 4 GB", phys);
    u32 off = (u32)phys & (PAGE - 1), n = ALIGN((u32)size + off, PAGE);
    u64 f = irq_save(); u32 va = io_next; io_next += n + PAGE; irq_restore(f);
    if (io_next > IOVA_END || io_next < va) panic("ioremap: sin espacio");
    for (u32 i = 0; i < n; i += PAGE) if (vm_map(kernel_cr3, va + i, ((u32)phys & ~(PAGE - 1)) + i, PTE_W | fl)) panic("ioremap");
    return (void *)(va + off);
}
void *ioremap(u64 p, u64 s) { return io_map(p, s, PTE_PCD | PTE_PWT); }
void *ioremap_wc(u64 p, u64 s) { return io_map(p, s, PTE_PWT); }
