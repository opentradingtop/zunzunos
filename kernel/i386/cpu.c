/* ZunzunOS - CPU de 32 bits: segmentos, interrupciones, TSS, FPU/SSE, temporizador y tareas */
#include "../kernel.h"

typedef struct PACKED { u16 lo, sel; u8 zero, type; u16 hi; } idte_t;
typedef struct PACKED { u32 link, esp0, ss0, esp1, ss1, esp2, ss2, cr3, eip, eflags, eax, ecx, edx, ebx, esp, ebp, esi, edi, es, cs, ss, ds, fs, gs, ldt; u16 trap, iomap; } tss_t;
static idte_t idt[256]; static tss_t tss; static u64 gdt[6];
static struct PACKED { u16 lim; u32 base; } gdtr, idtr;
extern char isr_table[]; extern void load_gdt(void *); extern void kthread_tramp(void); extern void isr_return(void);
volatile u64 ticks; u64 tsc_khz; char cpu_brand[49]; static volatile u8 *lapic; static int pit_timer;   /* sin APIC: IRQ 0 del PIT */
static u8 fx_default[512] __attribute__((aligned(16)));
#define LAPIC(r) (*(volatile u32 *)(lapic + (r)))
static void cpuid(u32 l, u32 *r) { __asm__ volatile("cpuid" : "=a"(r[0]), "=b"(r[1]), "=c"(r[2]), "=d"(r[3]) : "a"(l), "c"(0)); }

void tss_set_rsp0(u64 v) { tss.esp0 = (u32)v; }
void fpu_save(void *p) { __asm__ volatile("fxsave (%0)" : : "r"(p) : "memory"); }
void fpu_load(void *p) { __asm__ volatile("fxrstor (%0)" : : "r"(p)); }
void fpu_init_state(void *p) { memcpy(p, fx_default, 512); }

static void set_gate(int n, int dpl) { u32 a = (u32)isr_table + n * 16; idt[n] = (idte_t){ a & 0xFFFF, 0x08, 0, (u8)(0x8E | dpl << 5), a >> 16 }; }

void cpu_init(void) {
    gdt[1] = 0x00CF9A000000FFFFULL; gdt[2] = 0x00CF92000000FFFFULL;   /* kernel: codigo 0x08, datos 0x10 */
    gdt[3] = 0x00CFFA000000FFFFULL; gdt[4] = 0x00CFF2000000FFFFULL;   /* procesos: codigo 0x1B, datos 0x23 */
    u32 t = (u32)&tss, l = sizeof tss - 1;
    gdt[5] = (l & 0xFFFF) | (u64)(t & 0xFFFFFF) << 16 | 0x89ULL << 40 | (u64)((l >> 16) & 0xF) << 48 | (u64)(t >> 24) << 56;
    tss.ss0 = 0x10; tss.iomap = sizeof tss;
    gdtr.lim = sizeof gdt - 1; gdtr.base = (u32)gdt;
    load_gdt(&gdtr);
    for (int i = 0; i < 256; i++) set_gate(i, 0);
    set_gate(0x40, 3);
    idtr.lim = sizeof idt - 1; idtr.base = (u32)idt;
    __asm__ volatile("lidt %0" : : "m"(idtr));
    u32 r[4]; cpuid(1, r); u32 fd = r[3];
    /* FPU y SSE (fxsave: Pentium III y posteriores; el Pentium M, el Celeron M y el Atom lo tienen) */
    u32 c;
    __asm__ volatile("mov %%cr0,%0" : "=r"(c)); c &= ~4u; c |= 2 | 32; __asm__ volatile("mov %0,%%cr0" : : "r"(c));
    __asm__ volatile("mov %%cr4,%0" : "=r"(c)); if (fd & (1 << 24)) c |= (3 << 9); __asm__ volatile("mov %0,%%cr4" : : "r"(c));
    __asm__ volatile("fninit"); fpu_save(fx_default);
    /* PAT: entrada 1 = write-combining (para el framebuffer) */
    if (fd & (1 << 16)) { u64 pat = rdmsr(0x277); pat = (pat & ~0xFF00ULL) | (1ULL << 8); wrmsr(0x277, pat); }
    cpuid(0x80000000, r); u32 maxe = r[0];
    if (maxe >= 0x80000004) { u32 b[12]; for (u32 i = 0; i < 3; i++) cpuid(0x80000002 + i, b + i * 4); memcpy(cpu_brand, b, 48); cpu_brand[48] = 0; }
    else { cpuid(0, r); memcpy(cpu_brand, &r[1], 4); memcpy(cpu_brand + 4, &r[3], 4); memcpy(cpu_brand + 8, &r[2], 4); memcpy(cpu_brand + 12, " (i686)", 8); }
    char *p = cpu_brand; while (*p == ' ') p++;
    memmove(cpu_brand, p, strlen(p) + 1);
}

void udelay(u64 us) { u64 s = rdtsc(), n = us * (tsc_khz ? tsc_khz : 1000000) / 1000; while (rdtsc() - s < n) __asm__("pause"); }
void mdelay_busy(u64 ms) { udelay(ms * 1000); }

void timer_init(void) {
    outb(0x20, 0x11); outb(0xA0, 0x11); outb(0x21, 0x50); outb(0xA1, 0x58);
    outb(0x21, 4); outb(0xA1, 2); outb(0x21, 1); outb(0xA1, 1); outb(0x21, 0xFF); outb(0xA1, 0xFF);
    u32 r[4]; cpuid(1, r); int has_apic = (r[3] >> 9) & 1;
    if (has_apic) { u64 base = rdmsr(0x1B); wrmsr(0x1B, base | 0x800); lapic = ioremap(base & 0xFFFFF000, 4096); LAPIC(0xF0) = 0x1FF; LAPIC(0x80) = 0; LAPIC(0x320) = 0x10000; LAPIC(0x3E0) = 3; }
    /* calibrar el TSC (y el APIC) con el canal 2 del PIT: 10 ms */
    u8 g = inb(0x61); outb(0x61, (g & 0xFD) | 1); outb(0x43, 0xB0);
    outb(0x42, 11932 & 0xFF); outb(0x42, 11932 >> 8);
    (void)inb(0x61); outb(0x61, (inb(0x61) & 0xFD)); outb(0x61, inb(0x61) | 1);
    extern u32 acpi_pm_tmr;
    if (lapic) LAPIC(0x380) = 0xFFFFFFFF; u64 t0 = rdtsc(); u64 guard = 0; int ok = 1; const char *src = "PIT";
    while (!(inb(0x61) & 0x20)) if (++guard > 2000000) { ok = 0; break; }
    if (!ok && acpi_pm_tmr) {
        src = "ACPI"; if (lapic) LAPIC(0x380) = 0xFFFFFFFF; t0 = rdtsc(); u32 a = inl(acpi_pm_tmr) & 0xFFFFFF; ok = 1; guard = 0;
        while (((inl(acpi_pm_tmr) - a) & 0xFFFFFF) < 35795) if (++guard > 5000000) { ok = 0; break; } }
    u64 t1 = rdtsc(); u32 left = lapic ? LAPIC(0x390) : 0; if (lapic) LAPIC(0x380) = 0;
    u64 per10 = lapic ? 0xFFFFFFFFULL - left : 0;
    if (!ok || (lapic && per10 < 1000)) { per10 = 625000; tsc_khz = 1000000; src = "valores por defecto"; }
    else tsc_khz = (t1 - t0) / 10;
    kprintf("timer: calibrado con %s\n", src);
    if (lapic) { LAPIC(0x320) = 0x20 | (1 << 17); LAPIC(0x380) = (u32)(per10 / 10 * 1000 / HZ); kprintf("timer: LAPIC %lu ticks/10ms, TSC %lu MHz\n", per10, tsc_khz / 1000); }
    else {   /* procesador sin APIC local: el canal 0 del PIT a 1000 Hz por la IRQ 0 (vector 0x50) */
        u32 div = 1193182 / HZ; outb(0x43, 0x34); outb(0x40, div & 0xFF); outb(0x40, div >> 8); outb(0x21, 0xFE); pit_timer = 1;
        kprintf("timer: sin APIC, PIT a %d Hz; TSC %lu MHz\n", HZ, tsc_khz / 1000); }
}

static const char *exc_names[] = {"division","debug","NMI","breakpoint","overflow","bound","opcode invalido","sin FPU","doble fallo","?","TSS","segmento","pila","proteccion general","fallo de pagina","?","FPU","alineacion","maquina","SIMD"};
void timer_tick(void); u64 syscall_dispatch(regs_t *); int vm_fault(u64);
void isr_dispatch(regs_t *r) {
    u32 v = r->vec;
    if (v == 0x20 || (pit_timer && v == 0x50)) {
        ticks++; if (lapic && v == 0x20) LAPIC(0xB0) = 0; if (v == 0x50) outb(0x20, 0x20);
        timer_tick();
    } else if (v == 0x40) {
        __asm__("sti");
        u64 ret = syscall_dispatch(r); r->eax = (u32)ret; r->edx = (u32)(ret >> 32);
        __asm__("cli");
    } else if (v == 14) {
        u64 a = read_cr2();
        if (!(r->err & 1) && vm_fault(a)) return;
        if (r->cs & 3) {
            kprintf("[%s] fallo de pagina en %p eip=%p err=%x: proceso terminado\n", cur->name, (void *)(u32)a, (void *)r->eip, r->err);
            __asm__("sti"); proc_exit(-11);
        }
        panic("fallo de pagina kernel addr=%p eip=%p err=%x tarea=%s", (void *)(u32)a, (void *)r->eip, r->err, cur ? cur->name : "?");
    } else if (v < 32) {
        if (r->cs & 3) {
            kprintf("[%s] excepcion %s eip=%p: proceso terminado\n", cur->name, v < 20 ? exc_names[v] : "?", (void *)r->eip);
            __asm__("sti"); proc_exit(-(int)v);
        }
        panic("excepcion %s (%u) eip=%p err=%x tarea=%s", v < 20 ? exc_names[v] : "?", v, (void *)r->eip, r->err, cur ? cur->name : "?");
    } else if (v >= 0x50 && v < 0x60) { if (v >= 0x58) outb(0xA0, 0x20); outb(0x20, 0x20); }   /* IRQ del PIC que no se usa */
    else if (v != 0xFF) { if (lapic) LAPIC(0xB0) = 0; }
    if ((r->cs & 3) && cur->proc && cur->proc->killed) { __asm__("sti"); proc_exit(-9); }
}

/* --- pilas iniciales de las tareas (las recoge switch_context en i386/start.S) --- */
void arch_kthread_init(struct task *t, void (*fn)(void *), void *arg) {
    u32 *s = (u32 *)(u32)t->kstack_top;
    *--s = 0; *--s = (u32)kthread_tramp; *--s = 0; *--s = (u32)fn; *--s = (u32)arg; *--s = 0;   /* ret, ebp, ebx, esi, edi */
    t->rsp = (u32)s;
}
void arch_user_init(struct task *t, u64 pc, u64 sp, u64 arg) {
    regs_t *r = (regs_t *)(u32)(t->kstack_top - sizeof(regs_t)); memset(r, 0, sizeof *r);
    r->eip = (u32)pc; r->cs = 0x1B; r->eflags = 0x202; r->esp = (u32)sp; r->ss = 0x23; r->ds = r->es = 0x23; r->edi = (u32)arg;
    u32 *s = (u32 *)r; *--s = (u32)isr_return; for (int i = 0; i < 4; i++) *--s = 0;
    t->rsp = (u32)s;
}
