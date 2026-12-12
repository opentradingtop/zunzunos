/* Polen: entrada de las llamadas de Linux y puerta para el programa nativo (llamada 123). */
#include "polen.h"
extern u64 lx_ent; void lx_set_offset(i64 s);
static u32 nosys[16]; static u64 count[512]; static u64 tcount[512];
int lx_trace; extern int lx_ice;
/* muestreo: en cada tic del reloj, quien tenia el procesador (para saber en que se va el tiempo) */
int lx_sampling; static struct { char n[28]; u32 c; } smp[96]; static u32 smpn;
void lx_sample(regs_t *r) {
    char b[28]; if (!cur) return; if (!(r->cs & 3) && !(cur->proc && cur->proc->pid) && !strcmp(cur->name, "idle")) strncpy0(b, "(libre)", 28); else if (!cur->proc || !cur->proc->pid) snprintf(b, 28, "nucleo %s", cur->name); else if (r->cs & 3) snprintf(b, 28, "%s", cur->lx ? cur->lx->comm : cur->proc->name); else if (cur->lx) snprintf(b, 28, "%d %s", (int)cur->lx->nr, cur->proc->name); else snprintf(b, 28, "nuc. %s", cur->proc->name);
    smpn++; for (int i = 0; i < 96; i++) { if (!smp[i].c) { strncpy0(smp[i].n, b, 28); smp[i].c = 1; return; } if (!strcmp(smp[i].n, b)) { smp[i].c++; return; } }
}
static void smp_dump(void) { kprintf("polen: muestreo de %u ms\n", smpn); for (int k = 0; k < 28; k++) { int m = 0; for (int i = 1; i < 96; i++) if (smp[i].c > smp[m].c) m = i; if (!smp[m].c) break; kprintf("polen: %6u  %s\n", smp[m].c, smp[m].n); smp[m].c = 0; } for (int i = 0; i < 96; i++) smp[i].c = 0; smpn = 0; }
void lx_dispatch(regs_t *r) {
    long nr = (int)r->rax; cur->nopre = 1; if (cur->lx) cur->lx->nr = nr; __asm__("sti"); int hit = 0; lx_ent = (lx_ent << 7 | lx_ent >> 57) ^ rdtsc();
    if (!cur->proc->lx) { kprintf("[%s] instruccion syscall sin Polen\n", cur->proc->name); proc_exit(-38); }
    if (!cur->lx && lxt_make(LP, cur, lx_newid())) proc_exit(-12);
    if (LT->sec && sec_check(r, nr)) nr = -1;
    else if (nr == 15) { r->rax = sig_return(r); nr = -1; }
    else {
        u64 a = r->rdi, b = r->rsi, c = r->rdx, d = r->r10, e = r->r8, f = r->r9; long v = LE_NOSYS; u64 t0 = rdtsc();
        if (nr == 202 || nr == 228 || nr == 28 || nr == 9 || nr == 11) v = proc_call(r, nr, a, b, c, d, e, f, &hit);
        if (!hit) v = fs_call(nr, a, b, c, d, e, f, &hit); if (!hit) v = ipc_call(nr, a, b, c, d, e, f, &hit); if (!hit) v = proc_call(r, nr, a, b, c, d, e, f, &hit);
        if (!hit) { v = LE_NOSYS; if (nr >= 0 && nr < 512 && !(nosys[nr / 32] >> nr % 32 & 1)) { nosys[nr / 32] |= 1u << nr % 32; kprintf("polen: %s pide la llamada %ld, sin atender\n", LP->comm, nr); } }
        if (nr >= 0 && nr < 512) { count[nr]++; tcount[nr] += rdtsc() - t0; }
        if (lx_sampling == 3 && nr == 9 && b >= 1 << 20) kprintf("mmap %s: %lu KB prot %lx fl %lx fd %d\n", LT->comm, b >> 10, c, d, (int)e);
        if (lx_trace && LP->pid >= lx_trace) kprintf("%d/%d %s: %ld(%lx, %lx, %lx, %lx, %lx) = %lx\n", LP->pid, LT->tid, LT->comm, nr, a, b, c, d, e, v);
        if (nr != 59 || v) r->rax = v;
        lx_soltar(LT);
    }
    for (;;) { if (lx_pending() || LT->restore) lx_signals(r, nr, nr >= 0); __asm__("cli"); if (!lx_resched) break; lx_resched = 0; schedule(); __asm__("sti"); if (!lx_pending()) { __asm__("cli"); break; } }
    cur->nopre = 0;
    if (cur->proc->killed) { __asm__("sti"); proc_exit(LP->code); }
}
/* excepcion en modo usuario de un programa de Linux (interrupciones cortadas al entrar y al salir) */
int lx_trap(regs_t *r, u64 addr) {
    static const struct { u8 s, c; } m[20] = {{8, 1}, {5, 2}, {0, 0}, {5, 1}, {11, 0}, {11, 0}, {4, 2}, {11, 0}, {0, 0}, {8, 0}, {11, 0}, {7, 0}, {7, 0}, {11, 0}, {11, 1}, {0, 0}, {8, 0}, {7, 1}, {0, 0}, {8, 0}};
    if (!cur->lx || LP->native) return 0; u64 v = r->vec; if (v >= 20 || !m[v].s) return 0; cur->nopre++; __asm__("sti"); int s = m[v].s, c = m[v].c; if (v == 14) { if (r->err & 1) c = 2; } else addr = v == 13 ? 0 : r->rip; if (v == 13) c = 128;
    int k = sig_fault(r, s, c, addr); __asm__("cli"); cur->nopre--; return k;
}
/* fallo de pagina en una direccion del programa: 1 resuelto */
int lx_page(regs_t *r, u64 a) { cur->nopre++; __asm__("sti"); int k = lx_fault(a, r->err); __asm__("cli"); cur->nopre--; if (k < 0 && r->cs & 3) { cur->nopre++; __asm__("sti"); sig_fault(r, 7, 2, a); __asm__("cli"); cur->nopre--; return 1; } return k > 0; }
int lx_foreign(void) { return LP && !LP->native; }
void lx_return(regs_t *r) { if (!cur->lx || !lx_pending()) return; cur->nopre++; __asm__("sti"); lx_signals(r, -1, 0); __asm__("cli"); cur->nopre--; }

/* llamada 123 del sistema, solo para el programa "polen": 0 preparar la capa con un paquete, 1 lanzar un programa de Linux, 2 descriptor
   que avisa de los sucesos de ventana, 3 segundos que hay que sumar a la hora, 4 estado (procesos, hilos, memoria), 5 traza,
   6 parar (1) o seguir (0) todos los programas de Linux: para copiar sus archivos en un instante coherente */
static int nt; static void cnt(task_t *t, void *a) { nt++; }
long lx_native(u64 op, u64 a, u64 b) {
    if (strcmp(cur->proc->name, "polen") || sess_guest()) return E_ACCES; cur->nopre++; long r = E_INVAL; char p[256];
    if (op == 0) { if (user_str((char *)a, p, 256) >= 0) r = lx_enable(p); }
    else if (!LP) r = E_INVAL;
    else if (op == 1) { if (b && b < 65536 && user_ok((void *)a, b) && !((char *)a)[b - 1]) r = lx_spawn((char *)a, b); }
    else if (op == 2) r = ipc_evq();
    else if (op == 3) { lx_set_offset((i64)a); r = 0; }
    else if (op == 4) { u64 o[4] = {0}; for (lxp_t *q = lx_procs; q; q = q->next) if (!q->native && q->p) { o[0]++; nt = 0; lx_tasks(q->p, cnt, 0); o[1] += nt; o[2] += q->mm ? q->mm->rss * 4 : 0; } if (user_ok((void *)a, 32)) { memcpy((void *)a, o, 32); r = 0; } }
    else if (op == 5) { if (a == 1) { for (int k = 0; k < 24; k++) { int m = 0; for (int i = 1; i < 512; i++) if (tcount[i] > tcount[m]) m = i; if (!tcount[m]) break; kprintf("polen: llamada %d: %lu veces, %lu ms\n", m, count[m], tcount[m] / tsc_khz); tcount[m] = 0; count[m] = 0; } } else if (a == 2) { if (b == 1) smp_dump(); lx_sampling = b == 2 ? 0 : b == 3 ? 3 : 1; } else lx_trace = b; r = 0; }
    else if (op == 6) { lx_ice = a != 0; r = 0; }
    cur->nopre--; return r;
}
