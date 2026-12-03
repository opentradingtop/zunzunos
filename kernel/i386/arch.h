/* ZunzunOS - PC de 32 bits (i686: Pentium M, Celeron M y Atom de los Asus Eee PC y equipos de esa epoca)
   Mapa de memoria virtual (paginacion de dos niveles, paginas de 4 KB y de 4 MB):
     0x00000000-0x7FFFFFFF  procesos (un directorio de paginas por proceso)
       0x00400000           programa (APP_BASE), detras el monticulo (brk)
       0x30000000           lienzos de las ventanas (CANVAS_BASE + id * CANVAS_STEP)
       0x7FF00000           tope de la pila
     0x80000000-0xDFFFFFFF  RAM fisica 0-1,5 GB vista entera (DMAP), en paginas de 4 MB; el kernel esta en 0x80200000
     0xE0000000-0xEFFFFFFF  ioremap (framebuffer, registros de los dispositivos), en paginas de 4 KB
   La mitad alta (0x80000000-) es la misma en todos los procesos: sus tablas de segundo nivel son comunes. */
#pragma once

/* --- puertos y CPU (como en x86_64) --- */
static inline void outb(u16 p, u8 v) { __asm__ volatile("outb %0,%1" : : "a"(v), "Nd"(p)); }
static inline void outw(u16 p, u16 v) { __asm__ volatile("outw %0,%1" : : "a"(v), "Nd"(p)); }
static inline void outl(u16 p, u32 v) { __asm__ volatile("outl %0,%1" : : "a"(v), "Nd"(p)); }
static inline u8 inb(u16 p) { u8 v; __asm__ volatile("inb %1,%0" : "=a"(v) : "Nd"(p)); return v; }
static inline u16 inw(u16 p) { u16 v; __asm__ volatile("inw %1,%0" : "=a"(v) : "Nd"(p)); return v; }
static inline u32 inl(u16 p) { u32 v; __asm__ volatile("inl %1,%0" : "=a"(v) : "Nd"(p)); return v; }
static inline u64 rdmsr(u32 m) { u32 a, d; __asm__ volatile("rdmsr" : "=a"(a), "=d"(d) : "c"(m)); return ((u64)d << 32) | a; }
static inline void wrmsr(u32 m, u64 v) { __asm__ volatile("wrmsr" : : "c"(m), "a"((u32)v), "d"((u32)(v >> 32))); }
static inline u64 rdtsc(void) { u32 a, d; __asm__ volatile("rdtsc" : "=a"(a), "=d"(d)); return ((u64)d << 32) | a; }
static inline u64 read_cr2(void) { u32 v; __asm__ volatile("mov %%cr2,%0" : "=r"(v)); return v; }
static inline u64 read_cr3(void) { u32 v; __asm__ volatile("mov %%cr3,%0" : "=r"(v)); return v; }
static inline void write_cr3(u64 v) { __asm__ volatile("mov %0,%%cr3" : : "r"((u32)v) : "memory"); }
static inline void invlpg(u64 a) { __asm__ volatile("invlpg (%0)" : : "r"((u32)a) : "memory"); }
static inline u64 irq_save(void) { u32 f; __asm__ volatile("pushfl; pop %0; cli" : "=r"(f) : : "memory"); return f; }
static inline void irq_restore(u64 f) { if (f & 0x200) __asm__ volatile("sti" : : : "memory"); }
/* clflush y mfence son de SSE2: los tienen el Pentium M, el Celeron M y el Atom */
static inline void dma_sync(const void *p, u64 n) { u32 a = (u32)p & ~63u, e = (u32)p + (u32)n; __asm__ volatile("mfence" : : : "memory"); for (; a < e; a += 64) __asm__ volatile("clflush (%0)" : : "r"(a) : "memory"); __asm__ volatile("mfence" : : : "memory"); }
static inline void mb(void) { __asm__ volatile("mfence" : : : "memory"); }
static inline void irq_on(void) { __asm__ volatile("sti"); }
static inline void irq_off(void) { __asm__ volatile("cli"); }
static inline void cpu_idle(void) { __asm__ volatile("sti; hlt"); }
static inline void cpu_halt(void) { __asm__ volatile("cli; hlt"); }

/* --- registros guardados al entrar al kernel (i386/start.S) --- */
typedef struct { u32 es, ds, edi, esi, ebp, esp0, ebx, edx, ecx, eax, vec, err, eip, cs, eflags, esp, ss; } regs_t;
#define SC_NUM(r) ((r)->eax)
/* los argumentos llegan en 32 bits: se extiende el signo (los procesos pasan -1 como "sin limite") */
#define SC_ARGS(r, a, b, c, d, e) u64 a = (u64)(i64)(i32)(r)->ebx, b = (u64)(i64)(i32)(r)->ecx, c = (u64)(i64)(i32)(r)->edx, \
    d = (u64)(i64)(i32)(r)->esi, e = (u64)(i64)(i32)(r)->edi

#define DMAP 0x80000000UL
#define DMAP_SIZE 0x60000000UL                 /* 1,5 GB de RAM vistos enteros */
#define KVMA 0x80000000UL
#define P2V(p) ((void *)(u32)((u64)(p) + DMAP))
#define IOVA_BASE 0xE0000000UL
#define IOVA_END 0xF0000000UL

#define APP_BASE 0x400000UL
#define STACK_TOP 0x7FF00000UL
#define STACK_SIZE (8UL << 20)
#define USER_TOP 0x80000000ULL
#define USER_BRK_MAX 0x30000000ULL
#define CANVAS_BASE 0x30000000ULL
#define CANVAS_STEP 0x800000ULL   /* 8 MB por ventana: hasta 1920x1080 */

struct task;
void arch_kthread_init(struct task *t, void (*fn)(void *), void *arg);
void arch_user_init(struct task *t, u64 pc, u64 sp, u64 arg);
static inline void arch_code_sync(void *va, u32 n) { (void)va; (void)n; }   /* en x86 las caches de codigo y datos van solas */
