/* Polen: procesos e hilos. Cargador ELF, clone, execve, wait, futex, senales, reloj y numeros al azar. */
#include "polen.h"
lxp_t *lx_procs; extern void isr_return(void);
static u64 tsc0, real0;   /* origen del reloj monotonico y hora (ns desde 1970) en ese momento */

/* ---------- reloj ---------- */
static u64 tsc_ns(u64 d) { u64 q = d / tsc_khz, m = d % tsc_khz; return q * 1000000UL + m * 1000000UL / tsc_khz; }
u64 lx_ns(void) { return tsc_ns(rdtsc() - tsc0); }
u64 lx_real_ns(void) { return real0 + lx_ns(); }
static u64 epoch(const u32 *t) { i64 y = t[5], m = t[4], d = t[3]; y -= m <= 2; i64 era = y / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy; return (u64)(era * 146097 + doe - 719468) * 86400 + t[2] * 3600 + t[1] * 60 + t[0]; }
static u64 until_abs(u64 ns, int real) { u64 n = real ? lx_real_ns() : lx_ns(); return lx_ms() + (ns > n ? (ns - n + 999999) / 1000000 : 0); }

/* ---------- azar: sha-256 sobre el reloj del procesador, RDRAND si lo hay y el ritmo de las llamadas ---------- */
static u8 pool[32]; static u64 pool_n; u64 lx_ent;
static u64 hwrand(void) { static int has = -1; if (has < 0) { u32 a = 1, b, c = 0, d; __asm__ volatile("cpuid" : "+a"(a), "=b"(b), "+c"(c), "=d"(d)); has = c >> 30 & 1; } u64 v = 0; if (has) for (int i = 0; i < 10; i++) { u8 ok; __asm__ volatile("rdrand %0; setc %1" : "=r"(v), "=qm"(ok)); if (ok) break; } return v; }
void lx_random(void *b, u64 n) {
    static int seeded; u8 *o = b; sha_t c;
    if (!seeded) { sha_init(&c); for (int i = 0; i < 2048; i++) { u64 t = rdtsc(); sha_up(&c, &t, 8); for (volatile int j = 0; j < (int)(t & 31); j++) { } if (!(i & 63)) { t = hwrand(); sha_up(&c, &t, 8); } } extern u8 net_first_mac[6]; sha_up(&c, net_first_mac, 6); sha_up(&c, &real0, 8); sha_end(&c, pool); seeded = 1; }
    while (n) { u64 x[4] = {++pool_n, rdtsc(), hwrand(), lx_ent}; u8 h[32]; sha_init(&c); sha_up(&c, pool, 32); sha_up(&c, x, 32); sha_end(&c, h); u64 k = MIN(n, 32UL); memcpy(o, h, k); o += k; n -= k; }
    u64 x[2] = {~pool_n, rdtsc()}; sha_init(&c); sha_up(&c, pool, 32); sha_up(&c, x, 16); sha_end(&c, pool);
}

/* ---------- temporizadores (timerfd, setitimer) ---------- */
static task_t *tm_task; static u64 tm_next;
void lx_timer_kick(u64 at) { if (tm_task && (!tm_next || at < tm_next)) { tm_next = at; task_wake(tm_task); } }
u64 proc_timers(u64 now) { u64 nx = 0; for (lxp_t *p = lx_procs; p; p = p->next) { if (!p->itimer || p->zombie) continue; if (now >= p->itimer) { if (p->itint) p->itimer += ((now - p->itimer) / p->itint + 1) * p->itint; else p->itimer = 0; lx_kill(p, 14); } if (p->itimer && (!nx || p->itimer < nx)) nx = p->itimer; } return nx; }
static void tm_fn(void *a) {
    cur->nopre = 1;
    for (;;) { u64 now = lx_ns(), x = ipc_timers(now), y = proc_timers(now); tm_next = !x ? y : !y ? x : MIN(x, y); u64 w = tm_next ? (tm_next > now ? (tm_next - now) / 1000000 : 0) : 0; if (tm_next && !w) w = 1; if (w > 1) w--; task_block(w); }
}

/* ---------- procesos ---------- */
lxp_t *lxp_find(int pid) { for (lxp_t *p = lx_procs; p; p = p->next) if (p->pid == pid) return p; return 0; }
static void lxp_put(lxp_t *p) { if (--p->refs) return; for (lxp_t **q = &lx_procs; *q; q = &(*q)->next) if (*q == p) { *q = p->next; break; } kfree(p->cmd); kfree(p); }
static lxp_t *lxp_new(int pid) { lxp_t *p = kzalloc(sizeof *p); if (!p) return 0; p->pid = pid; p->refs = 1; p->umask = 022; p->next = lx_procs; lx_procs = p; return p; }
int lxt_make(lxp_t *p, task_t *t, int tid) { lxt_t *x = kzalloc(sizeof *x); if (!x) return LE_NOMEM; x->tid = tid; x->p = p; x->t = t; memcpy(x->comm, p->comm, 16); t->lx = x; if (cur->lx && !p->boot) sec_inherit(x, cur->lx); return 0; }
int lx_pending(void) { if (cur->proc && cur->proc->killed) return 1; lxt_t *t = LT; return t && ((t->pend | LP->pend) & ~t->mask); }
static void wake_one(task_t *t, void *a) { task_wake(t); }
static void grp_wake(lxp_t *p) { if (p->p) lx_tasks(p->p, wake_one, 0); }
static void die(lxp_t *p, int code) { if (!p->p) return; if (!p->killed) { p->killed = 1; p->code = code; } p->p->killed = 1; grp_wake(p); }
void lx_exit_group(int code) { die(LP, code); proc_exit(code); }
/* antes de que desaparezca un hilo: avisa a quien espera su final (pthread_join) */
void lx_thread_gone(void) {
    lxt_t *t = LT; if (!t) return; lxp_t *p = LP;
    if (t->ctid && p && p->mm && !p->killed) { int z = 0; if (!cout(t->ctid, &z, 4)) futex_wake_at(t->ctid, 1); }
    lx_soltar(t); cur->lx = 0; sec_put(t->sec); kfree(t);
}
int lx_ice; int lx_frozen(task_t *t) { return t->lx && !t->lx->p->native; }
static void reap(lxp_t *c) { c->zombie = 2; lxp_put(c); }
/* termino el ultimo hilo: se suelta todo y queda el resultado para el padre */
void lx_proc_gone(proc_t *pp) {
    lxp_t *p = pp->lx; if (!p->killed) { p->killed = 1; p->code = 9; }
    files_put(p->fs); p->fs = 0; if (p->cwd) node_put(p->cwd); if (p->exe) node_put(p->exe); if (p->root) node_put(p->root); p->cwd = p->exe = p->root = 0;
    lx_set_cr3(pp, kernel_cr3); mm_put(p->mm); p->mm = 0; p->vfork = 0; wq_wake(&p->vfq);
    for (lxp_t *c = lx_procs, *n; c; c = n) { n = c->next; if (c->ppid != p->pid || c == p) continue; c->ppid = 0; if (c->zombie == 1) reap(c); else if (c->pdeath) lx_kill(c, c->pdeath); }
    if (p->native) lx_ice = 0; if (p->native) for (lxp_t *c = lx_procs; c; c = c->next) if (c != p && c->sid == p->pid) lx_kill(c, 9);   /* se cierra el servidor de ventanas: fuera sus programas */
    p->p = 0; pp->lx = 0; lxp_t *q = p->ppid ? lxp_find(p->ppid) : 0;
    if (q && !q->zombie && q->p) { p->zombie = 1; int ign = q->sa[17].h == 1 || q->sa[17].fl & 2; if (ign) reap(p); lx_kill(q, 17); wq_wake(&q->chq); } else reap(p);
}

/* ---------- futex ---------- */
typedef struct fw { struct fw *next, **pp; u64 a, b; task_t *t; u32 bits; int woken; } fw_t;
#define FH 512
static struct { fw_t *head, **tail; } fq[FH];
static void fkey(u64 u, u64 *a, u64 *b) { u64 off; node_t *n = mm_shared(LP->mm, u, &off); if (n) { *a = (u64)n; *b = off; } else { *a = (u64)LP->mm; *b = u; } }
#define FHASH(a, b) ((((a) >> 4) ^ ((b) >> 2) * 0x9E3779B1u ^ (b) >> 14) % FH)
static void fw_add(fw_t *w) { u32 h = FHASH(w->a, w->b); if (!fq[h].tail) fq[h].tail = &fq[h].head; w->next = 0; w->pp = fq[h].tail; *fq[h].tail = w; fq[h].tail = &w->next; }
static void fw_del(fw_t *w) { if (!w->pp) return; u32 h = FHASH(w->a, w->b); *w->pp = w->next; if (w->next) w->next->pp = w->pp; else fq[h].tail = w->pp; w->pp = 0; }
static int fwake(u64 a, u64 b, int n, u32 bits) { int c = 0; for (fw_t *w = fq[FHASH(a, b)].head, *x; w && c < n; w = x) { x = w->next; if (w->a != a || w->b != b || !(w->bits & bits)) continue; fw_del(w); w->woken = 1; task_wake(w->t); c++; } return c; }
void futex_wake_at(u64 u, int n) { u64 a, b; fkey(u, &a, &b); fwake(a, b, n, ~0u); }
long sys_futex(u64 u, int op, u32 val, u64 to, u64 u2, u32 v3) {
    int cmd = op & 127, rt = op & 256; u64 a, b, a2, b2; u32 v; if (u & 3) return LE_INVAL;
    switch (cmd) {
    case 0: case 9: {
        u64 until = 0; int forever = 1; if (to) { i64 t[2]; if (cin(t, to, 16)) return LE_FAULT; if (t[1] < 0 || t[1] >= 1000000000 || t[0] < 0) return LE_INVAL; u64 ns = t[0] > 8000000000 ? ~0UL >> 2 : (u64)t[0] * 1000000000UL + t[1]; until = cmd ? until_abs(ns, rt) : lx_ms() + (ns + 999999) / 1000000; forever = 0; }
        if (cmd == 9 && !v3) return LE_INVAL; if (cin(&v, u, 4)) return LE_FAULT; if (v != val) return LE_AGAIN; if (!forever && lx_ms() >= until) return LE_TIMEDOUT;
        fw_t w = {.t = cur, .bits = cmd ? v3 : ~0u}; fkey(u, &w.a, &w.b); if (lx_pending()) return LE_INTR; fw_add(&w); long r = 0;
        for (;;) { u64 f = irq_save(), now = lx_ms(); task_block(forever ? 0 : until > now ? until - now : 1); irq_restore(f); if (w.woken) break; if (lx_pending()) { r = LE_INTR; break; } if (!forever && lx_ms() >= until) { r = LE_TIMEDOUT; break; } }
        fw_del(&w); return r; }
    case 1: case 10: if (cmd == 10 && !v3) return LE_INVAL; fkey(u, &a, &b); return fwake(a, b, (int)val, cmd == 10 ? v3 : ~0u);
    case 3: case 4: { if (cmd == 4) { if (cin(&v, u, 4)) return LE_FAULT; if (v != v3) return LE_AGAIN; } fkey(u, &a, &b); fkey(u2, &a2, &b2); int n = fwake(a, b, (int)val, ~0u), m = 0, lim = (int)to; if (a == a2 && b == b2) return n;
        for (fw_t *w = fq[FHASH(a, b)].head, *x; w && m < lim; w = x) { x = w->next; if (w->a != a || w->b != b) continue; fw_del(w); w->a = a2; w->b = b2; fw_add(w); m++; } return n + m; }
    case 5: { u32 o; if (cin(&o, u2, 4)) return LE_FAULT; int oop = v3 >> 28 & 7, cp = v3 >> 24 & 15, oa = (int)(v3 << 8) >> 20, ca = (int)(v3 << 20) >> 20; if (v3 >> 31) oa = 1 << (oa & 31); u32 nv = oop == 0 ? (u32)oa : oop == 1 ? o + oa : oop == 2 ? o | oa : oop == 3 ? o & ~oa : o ^ oa; if (cout(u2, &nv, 4)) return LE_FAULT;
        fkey(u, &a, &b); fkey(u2, &a2, &b2); int n = fwake(a, b, (int)val, ~0u), s = (int)o, ok = cp == 0 ? s == ca : cp == 1 ? s != ca : cp == 2 ? s < ca : cp == 3 ? s <= ca : cp == 4 ? s > ca : s >= ca; if (ok) n += fwake(a2, b2, (int)to, ~0u); return n; }
    } return LE_NOSYS;
}

/* ---------- senales ---------- */
#define BIT(s) (1UL << ((s) - 1))
static int dfl_ign(int s) { return s == 17 || s == 18 || s == 23 || s == 28; }
static int dropped(lxp_t *p, int s) { return s != 9 && (p->sa[s].h == 1 || (!p->sa[s].h && dfl_ign(s))); }
void lx_tkill(lxt_t *t, int s) { if (!t || s < 1 || s > 64) return; if (s == 9) { die(t->p, 9); return; } if (dropped(t->p, s) && !(t->mask & BIT(s))) return; t->pend |= BIT(s); t->spid = cur->proc && LP ? LP->pid : 0; wq_wake(&t->p->sigq); if (!(t->mask & BIT(s))) task_wake(t->t); }
typedef struct { int s; task_t *pick; } pk_t;
static void pick(task_t *t, void *a) { pk_t *k = a; if (t->lx && !(t->lx->mask & BIT(k->s)) && (!k->pick || t->lx->tid == t->lx->p->pid)) k->pick = t; }
void lx_kill(lxp_t *p, int s) {
    if (!p->p || p->zombie || s < 1 || s > 64) return; if (s == 9) { die(p, 9); return; }
    pk_t k = {s, 0}; lx_tasks(p->p, pick, &k); if (dropped(p, s) && k.pick) return; p->pend |= BIT(s); wq_wake(&p->sigq); if (k.pick) { k.pick->lx->spid = cur->proc && cur->proc->lx ? LP->pid : 0; task_wake(k.pick); }
}
u64 sig_take(u64 m, u32 *si) { u64 s = (LT->pend | LP->pend) & m; if (!s) return 0; int n = __builtin_ctzl(s) + 1; if (LT->pend & BIT(n)) LT->pend &= ~BIT(n); else LP->pend &= ~BIT(n); memset(si, 0, 128); si[0] = n; si[3] = LT->spid; si[4] = 1000; return n; }
void tmask_set(u64 m) { lxt_t *t = LT; if (!t->restore) { t->oldmask = t->mask; t->restore = 1; } t->mask = m & ~(BIT(9) | BIT(19)); }
long tmask_end(long r) { if (r != LE_INTR) { LT->mask = LT->oldmask; LT->restore = 0; } return r; }
static int restartable(long nr) { switch (nr) { case 7: case 271: case 23: case 270: case 232: case 281: case 441: case 35: case 230: case 34: case 130: case 128: return 0; } return 1; }
typedef struct { u64 flags, link, ss_sp; u32 ss_fl, p0; u64 ss_size, g[23], fp, rs[8], mask; } uctx_t;
static int push_frame(regs_t *r, int s, ksig_t *h) {
    lxt_t *t = LT; if (h->h >= LX_USER_TOP) return -1; u64 sp = r->rsp - 128; int alt = h->fl & 0x08000000 && t->ss_size && !(r->rsp > t->ss_sp && r->rsp <= t->ss_sp + t->ss_size); if (alt) sp = t->ss_sp + t->ss_size;
    u8 fx[512 + 16], *x = (u8 *)ALIGN((u64)fx, 16); fpu_save(x); sp = (sp - 512) & ~63UL; u64 fp = sp; if (cout(fp, x, 512)) return -1;
    u32 si[32]; memset(si, 0, sizeof si); si[0] = s; if (t->fsig == s) { si[2] = t->fcode; *(u64 *)&si[4] = t->faddr; if (s == 31) { si[1] = t->fdata; si[6] = t->fnr; si[7] = 0xC000003E; } } else { si[3] = t->spid; si[4] = 1000; if (t->spid) si[2] = 0; }
    sp = (sp - 128) & ~15UL; u64 sip = sp; if (cout(sip, si, 128)) return -1;
    uctx_t u; memset(&u, 0, sizeof u); u.flags = 6; u.ss_sp = t->ss_sp; u.ss_size = t->ss_size; u.ss_fl = !t->ss_size ? 2 : alt || (r->rsp > t->ss_sp && r->rsp <= t->ss_sp + t->ss_size && !alt && t->ss_size) ? (alt ? 0 : 1) : 0;
    u64 g[23] = {r->r8, r->r9, r->r10, r->r11, r->r12, r->r13, r->r14, r->r15, r->rdi, r->rsi, r->rbp, r->rbx, r->rdx, r->rax, r->rcx, r->rsp, r->rip, r->rflags, 0x2B | 0x23UL << 48, t->fsig == s ? r->err : 0, t->fsig == s ? r->vec : 0, 0, t->fsig == s ? t->faddr : 0};
    memcpy(u.g, g, sizeof g); u.fp = fp; u.mask = t->restore ? t->oldmask : t->mask; t->restore = 0; u.g[21] = u.mask;
    sp = ((sp - sizeof u - 128 - 8) & ~15UL) - 8; if (cout(sp + 8, &u, sizeof u) || cout(sp, &h->rest, 8)) return -1; t->fsig = 0;
    r->rdi = s; r->rsi = sip; r->rdx = sp + 8; r->rax = 0; r->rip = h->h; r->rsp = sp; r->rflags &= ~(0x400UL | 0x100);
    t->mask = (t->mask | h->mask | (h->fl & 0x40000000 ? 0 : BIT(s))) & ~(BIT(9) | BIT(19)); if (h->fl & 0x80000000) h->h = 0; return 0;
}
void lx_signals(regs_t *r, long nr, int in_sys) {
    lxt_t *t = LT; lxp_t *p = LP;
    for (;;) {
        if (cur->proc->killed) proc_exit(p->code); u64 s = (t->pend | p->pend) & ~t->mask; if (!s) break;
        int n = t->fsig && s & BIT(t->fsig) ? t->fsig : __builtin_ctzl(s) + 1; if (t->pend & BIT(n)) t->pend &= ~BIT(n); else p->pend &= ~BIT(n);
        ksig_t *h = &p->sa[n]; if (h->h == 1) continue; if (!h->h) { if (dfl_ign(n) || (n >= 19 && n <= 22)) continue; kprintf("polen: %s (%d) termina por la senal %d\n", p->comm, p->pid, n); lx_exit_group(n); }
        if (in_sys && (i64)r->rax == LE_INTR) { if (h->fl & 0x10000000 && restartable(nr)) { r->rip -= 2; r->rax = nr; } in_sys = 0; }
        if (push_frame(r, n, h)) { kprintf("polen: %s sin pila para la senal %d\n", p->comm, n); lx_exit_group(11); }
        return;
    }
    if (in_sys && (i64)r->rax == LE_INTR) { r->rip -= 2; r->rax = nr; }   /* nadie atendio la senal: la llamada se repite */
    if (t->restore) { t->mask = t->oldmask; t->restore = 0; }
}
u64 sig_return(regs_t *r) {
    uctx_t u; if (cin(&u, r->rsp, sizeof u)) lx_exit_group(11); u64 *g = u.g; if (g[16] >= LX_USER_TOP) lx_exit_group(11);
    r->r8 = g[0]; r->r9 = g[1]; r->r10 = g[2]; r->r11 = g[3]; r->r12 = g[4]; r->r13 = g[5]; r->r14 = g[6]; r->r15 = g[7]; r->rdi = g[8]; r->rsi = g[9]; r->rbp = g[10]; r->rbx = g[11]; r->rdx = g[12]; r->rcx = g[14]; r->rsp = g[15]; r->rip = g[16]; r->rflags = (g[17] & 0xDD5) | 0x202; LT->mask = u.mask & ~(BIT(9) | BIT(19));
    if (u.fp) { u8 fx[512 + 16], *x = (u8 *)ALIGN((u64)fx, 16); if (cin(x, u.fp, 512)) lx_exit_group(11); *(u32 *)(x + 24) &= 0xFFBF; fpu_load(x); } return g[13];
}
/* excepcion del procesador en modo usuario: 1 si la atiende el programa */
int sig_fault(regs_t *r, int s, int code, u64 addr) {
    lxt_t *t = LT; ksig_t *h = &LP->sa[s]; if (!t) return 0;
    if (h->h < 2 || t->mask & BIT(s)) { kprintf("polen: %s (%d/%d) senal %d en rip=%p dir=%p err=%lx rsp=%p rax=%lx rdi=%lx rsi=%lx\n", LP->comm, LP->pid, t->tid, s, (void *)r->rip, (void *)addr, r->err, (void *)r->rsp, r->rax, r->rdi, r->rsi); mm_where(LP->mm, r->rip); lx_exit_group(s); }
    t->fsig = s; t->fcode = code; t->faddr = addr; t->pend |= BIT(s); lx_signals(r, 0, 0); return 1;
}

/* ---------- ELF y execve ---------- */
typedef struct { u8 id[16]; u16 type, mach; u32 ver; u64 entry, phoff, shoff; u32 fl; u16 ehsz, phsz, phn, shsz, shn, shstr; } ehdr_t;
typedef struct { u32 type, fl; u64 off, va, pa, fsz, msz, al; } phdr_t;
typedef struct boot { char *s; u64 n; int argc, envc; } boot_t;   /* argv y envp seguidos, separados por ceros */
static int elf_head(node_t *n, ehdr_t *e, phdr_t **ph) {
    if (n->type != N_REG || node_rw(n, 0, 0, e, sizeof *e, 0) != sizeof *e || memcmp(e->id, "\177ELF\2\1", 6) || e->mach != 62 || (e->type != 2 && e->type != 3) || e->phsz != 56 || !e->phn || e->phn > 64) return LE_NOEXEC;
    *ph = kmalloc(e->phn * 56); if (!*ph) return LE_NOMEM; if (node_rw(n, e->phoff, 0, *ph, e->phn * 56, 0) != e->phn * 56) { kfree(*ph); return LE_NOEXEC; } return 0;
}
static long elf_map(lxmm_t *mm, node_t *n, ehdr_t *e, phdr_t *ph, u64 base, u64 *end) {   /* devuelve el desplazamiento de carga */
    u64 lo = ~0UL, hi = 0; for (int i = 0; i < e->phn; i++) if (ph[i].type == 1 && ph[i].msz) { lo = MIN(lo, ph[i].va & ~(PAGE - 1)); hi = MAX(hi, ALIGN(ph[i].va + ph[i].msz, PAGE)); } if (hi <= lo || hi - lo > (1UL << 34)) return LE_NOEXEC;
    u64 bias = 0; if (e->type == 3) { long r = mm_map(mm, base, hi - lo, 0, 0, 0, 0, 0); if (r < 0) return r; bias = r - lo; }
    for (int i = 0; i < e->phn; i++) {
        phdr_t *p = &ph[i]; if (p->type != 1 || !p->msz) continue; u64 a = (p->va + bias) & ~(PAGE - 1), o = p->va & (PAGE - 1), fe = p->va + bias + p->fsz, me = p->va + bias + p->msz; u32 pr = (p->fl & 4 ? PR_R : 0) | (p->fl & 2 ? PR_W : 0) | (p->fl & 1 ? PR_X : 0); long r;
        if ((p->off & (PAGE - 1)) != o) return LE_NOEXEC;
        if (p->fsz) { if ((r = mm_map(mm, a, p->fsz + o, pr, VM_FILE, n, p->off - o, 1)) < 0) return r; if (me > fe && pr & PR_W && fe & (PAGE - 1)) if (czero(fe, MIN(ALIGN(fe, PAGE), ALIGN(me, PAGE)) - fe)) return LE_FAULT; }
        u64 z = p->fsz ? ALIGN(fe, PAGE) : a; if (ALIGN(me, PAGE) > z && (r = mm_map(mm, z, ALIGN(me, PAGE) - z, pr, 0, 0, 0, 1)) < 0) return r;
    }
    if (end) *end = hi + bias; return bias;
}
/* vDSO (kernel/polen/vdso): una pagina de codigo y otra con los datos del reloj */
__asm__(".section .rodata\n.balign 16\nvdso_so: .incbin \"vdso.so\"\nvdso_fin:\n.text"); extern const char vdso_so[], vdso_fin[];
static u64 vdso_map(lxmm_t *mm) { u64 n = vdso_fin - vdso_so, d[3] = {tsc0, tsc_khz, real0}; if (n > PAGE) return 0; long a = mm_map(mm, 0, 2 * PAGE, PR_R | PR_W, 0, 0, 0, 0); if (a < 0) return 0; if (cout(a, vdso_so, n) || cout(a + PAGE, d, 24)) return 0; sys_mprotect(a, PAGE, PR_R | PR_X); sys_mprotect(a + PAGE, PAGE, PR_R); return a; }
static long do_exec(regs_t *r, node_t *n, boot_t *b, const char *path) {   /* consume n; pasado el punto sin retorno, un fallo termina el proceso */
    ehdr_t e, ie; phdr_t *ph = 0, *ip = 0; node_t *in = 0; int err; lxp_t *p = LP; char s[256];
    for (int depth = 0;; depth++) {   /* #! */
        i64 k = n->type == N_REG ? node_rw(n, 0, 0, s, 255, 0) : LE_ACCES; if (k < 4) { node_put(n); return k < 0 ? k : LE_NOEXEC; } if (!(n->mode & 0111)) { node_put(n); return LE_ACCES; } if (s[0] != '#' || s[1] != '!') break; s[k] = 0; node_put(n); if (depth > 3) return LE_LOOP;
        char *q = strchr(s, '\n'); if (!q) return LE_NOEXEC; *q = 0; q = s + 2; while (*q == ' ') q++; char *arg = q; while (*arg && *arg != ' ') arg++; if (*arg) { *arg++ = 0; while (*arg == ' ') arg++; }
        u64 a0 = b->argc ? strlen(b->s) + 1 : 0, add = strlen(q) + 1 + (*arg ? strlen(arg) + 1 : 0) + strlen(path) + 1; char *ns = kmalloc(b->n - a0 + add + 1); if (!ns) return LE_NOMEM; u64 o = 0; memcpy(ns, q, strlen(q) + 1); o = strlen(q) + 1; if (*arg) { memcpy(ns + o, arg, strlen(arg) + 1); o += strlen(arg) + 1; } memcpy(ns + o, path, strlen(path) + 1); o += strlen(path) + 1; memcpy(ns + o, b->s + a0, b->n - a0);
        kfree(b->s); b->s = ns; b->n = b->n - a0 + o; b->argc += *arg ? 2 : 1; if (!a0) b->argc++; n = fs_lookup(0, q, 1, &err); if (!n) return err; path = 0; path = b->s; 
    }
    if ((err = elf_head(n, &e, &ph))) { node_put(n); return err; }
    for (int i = 0; i < e.phn; i++) if (ph[i].type == 3) { char q[256]; memset(q, 0, sizeof q); u64 l = MIN(ph[i].fsz, 255UL); node_rw(n, ph[i].off, 0, q, l, 0); q[l] = 0; in = fs_lookup(0, q, 1, &err); if (!in || (err = elf_head(in, &ie, &ip))) { if (in) node_put(in); node_put(n); kfree(ph); return err; } break; }
    u64 cr3 = vm_new_space(); lxmm_t *mm = cr3 ? mm_new(cr3) : 0; if (!mm) { err = LE_NOMEM; goto bad; }
    /* sin vuelta atras */
    lxmm_t *old = p->mm; p->mm = mm; lx_set_cr3(cur->proc, cr3); if (old) mm_put(old); p->vfork = 0; wq_wake(&p->vfq);
    u64 end = 0, iend, entry; long bias = elf_map(mm, n, &e, ph, 0x555555554000UL, &end), ib = 0; if (bias < 0) goto dead; entry = e.entry + bias; if (in) { ib = elf_map(mm, in, &ie, ip, 0, &iend); if (ib < 0) goto dead; entry = ie.entry + ib; }
    if (entry >= LX_USER_TOP) goto dead;   /* volver a una direccion imposible seria una excepcion del propio kernel */
    mm->brk0 = mm->brk = e.type == 2 ? ALIGN(end, PAGE) : ALIGN(end, PAGE) + 0x1000;
    u64 sp = LX_USER_TOP; if (mm_map(mm, sp - (8UL << 20), 8UL << 20, PR_R | PR_W, VM_STACK, 0, 0, 1) < 0) goto dead;
    u64 phva = 0; for (int i = 0; i < e.phn; i++) { if (ph[i].type == 6) phva = ph[i].va + bias; else if (ph[i].type == 1 && e.phoff >= ph[i].off && e.phoff < ph[i].off + ph[i].fsz && !phva) phva = ph[i].va + bias + e.phoff - ph[i].off; }
    char full[300]; fs_path(n, full, sizeof full); u64 fl = strlen(full) + 1; sp -= 8; sp -= fl; u64 ufn = sp; if (cout(ufn, full, fl)) goto dead; sp -= b->n; u64 us = sp; if (b->n && cout(us, b->s, b->n)) goto dead; u8 rnd[16]; lx_random(rnd, 16); sp = (sp - 16) & ~15UL; u64 ur = sp; if (cout(ur, rnd, 16)) goto dead; sp -= 16; u64 upl = sp; if (cout(upl, "x86_64", 7)) goto dead;
    u32 ca = 1, cb, cc = 0, cd; __asm__ volatile("cpuid" : "+a"(ca), "=b"(cb), "+c"(cc), "=d"(cd));
    u64 aux[] = {3, phva, 4, 56, 5, e.phn, 6, PAGE, 7, in ? (u64)ib : 0, 8, 0, 9, e.entry + bias, 11, 1000, 12, 1000, 13, 1000, 14, 1000, 16, cd, 17, 100, 23, 0, 25, ur, 26, 0, 31, ufn, 15, upl, 33, vdso_map(mm), 0, 0}; if (!aux[sizeof aux / 8 - 3]) aux[sizeof aux / 8 - 4] = 0;
    int nw = 1 + b->argc + 1 + b->envc + 1 + sizeof aux / 8; u64 *v = kmalloc(nw * 8); if (!v) goto dead; int k = 0; v[k++] = b->argc; u64 o = 0; for (int i = 0; i < b->argc; i++) { v[k++] = us + o; o += strlen(b->s + o) + 1; } v[k++] = 0; for (int i = 0; i < b->envc; i++) { v[k++] = us + o; o += strlen(b->s + o) + 1; } v[k++] = 0; memcpy(v + k, aux, sizeof aux);
    sp = (sp - nw * 8) & ~15UL; err = cout(sp, v, nw * 8); kfree(v); if (err) goto dead;
    /* estado nuevo */
    for (int i = 0; i < p->fs->cap; i++) if (p->fs->v[i].f && p->fs->v[i].cx) fd_close(i);
    for (int i = 1; i < 65; i++) if (p->sa[i].h > 1) memset(&p->sa[i], 0, sizeof p->sa[i]); lxt_t *t = LT; t->ss_sp = t->ss_size = 0; t->ctid = 0; t->restore = 0; t->robust = 0;
    if (p->exe) node_put(p->exe); p->exe = n; if (in) node_put(in); kfree(ph); kfree(ip); kfree(p->cmd); u64 al = 0; for (int i = 0; i < b->argc; i++) al += strlen(b->s + al) + 1; p->cmd = kmalloc(al + 1); memcpy(p->cmd, b->s, al); p->cmdn = al;
    const char *bn = strrchr(full, '/'); bn = bn ? bn + 1 : full; strncpy0(p->comm, bn, 16); strncpy0(t->comm, bn, 16); strncpy0(cur->proc->name, bn, 32); strncpy0(cur->name, bn, 32);
    memset(r, 0, sizeof *r); r->rip = entry; r->cs = 0x2B; r->ss = 0x23; r->rsp = sp; r->rflags = 0x202; lx_fsbase(0); u8 fx[528], *x = (u8 *)ALIGN((u64)fx, 16); fpu_init_state(x); fpu_load(x); return 0;
dead: kprintf("polen: no se pudo cargar %s\n", path ? path : "?"); lx_exit_group(9);
bad: node_put(n); if (in) node_put(in); kfree(ph); kfree(ip); return err;
}
static long grab(u64 uv, char **buf, u64 *n, u64 *cap, int *cnt) {
    *cnt = 0; if (!uv) return 0;
    for (;; uv += 8) { u64 q; if (cin(&q, uv, 8)) return LE_FAULT; if (!q) return 0; for (;;) { if (*cap - *n < 4096) { if (*cap >= (4UL << 20)) return LE_2BIG; u64 c = *cap * 2; char *b = kmalloc(c); if (!b) return LE_NOMEM; memcpy(b, *buf, *n); kfree(*buf); *buf = b; *cap = c; } long l = cstr(*buf + *n, q, *cap - *n); if (l == LE_NAMETOOLONG && *cap < (4UL << 20)) { u64 c = *cap * 2; char *b = kmalloc(c); if (!b) return LE_NOMEM; memcpy(b, *buf, *n); kfree(*buf); *buf = b; *cap = c; continue; } if (l < 0) return l; *n += l + 1; break; } (*cnt)++; }
}
static int nthr; static void cnt_thr(task_t *t, void *a) { nthr++; }
static long sys_execve(regs_t *r, u64 up, u64 ua, u64 ue) {
    nthr = 0; lx_tasks(cur->proc, cnt_thr, 0); if (nthr > 1) return LE_AGAIN; if (LP->native) return LE_PERM;
    char *path = kmalloc(1024); boot_t b = {0}; u64 cap = 16384; long e = cstr(path, up, 1024); int err = 0; if (e < 0) { kfree(path); return e; } b.s = kmalloc(cap); if (!b.s) { kfree(path); return LE_NOMEM; }
    if (!(e = grab(ua, &b.s, &b.n, &cap, &b.argc)) && !(e = grab(ue, &b.s, &b.n, &cap, &b.envc))) { node_t *n = fs_lookup(0, path, 1, &err); if (!n) e = err; else e = do_exec(r, n, &b, path); }
    kfree(b.s); kfree(path); return e;
}

/* ---------- clone y wait ---------- */
static long sys_clone(regs_t *r, u64 fl, u64 sp, u64 ptid, u64 ctid, u64 tls) {
    lxp_t *p = LP; lxt_t *t = LT; regs_t nr = *r; nr.rax = 0; if (sp) nr.rsp = sp; if (fl & 0x7E020000 || (fl & 0x80000 && tls >= LX_USER_TOP)) return LE_PERM; if (p->native && !(fl & 0x10000)) return LE_PERM; if (pmm_free_pages() < 4096) return LE_AGAIN; int id = lx_newid(); task_t *k;
    if (fl & 0x10000) {   /* hilo */
        if (!(fl & 0x100)) return LE_INVAL; if (!(k = lx_task(cur->proc, t->comm, &nr))) return LE_AGAIN; if (lxt_make(p, k, id)) return LE_NOMEM;   /* (sin memoria: se pierde la pila del hilo, nada mas) */
        k->lx->mask = t->mask; memcpy(k->lx->comm, t->comm, 16); if (fl & 0x200000) k->lx->ctid = ctid; k->segs = 1; k->fsb = fl & 0x80000 ? tls : cur->fsb; k->gsb = cur->gsb;
        if (fl & 0x100000) cout(ptid, &id, 4); if (fl & 0x1000000) cout(ctid, &id, 4); if (cur->proc->killed) return LE_AGAIN; lx_task_link(k); return id;
    }
    proc_t *np = kzalloc(sizeof *np); lxp_t *c = lxp_new(id); if (!np || !c) { kfree(np); if (c) lxp_put(c); return LE_NOMEM; }
    if (fl & 0x100) { c->mm = p->mm; p->mm->refs++; } else if (!(c->mm = mm_fork(p->mm))) { kfree(np); lxp_put(c); return LE_NOMEM; }
    np->cr3 = c->mm->cr3; np->pid = id; strncpy0(np->name, cur->proc->name, 32); np->lx = c; c->p = np; c->ppid = p->pid; c->pgid = p->pgid; c->sid = p->sid; c->umask = p->umask; memcpy(c->sa, p->sa, sizeof c->sa); memcpy(c->comm, p->comm, 16); memcpy(c->pkg, p->pkg, 24);
    c->cwd = p->cwd; node_ref(c->cwd); c->root = p->root; node_ref(c->root); c->exe = p->exe; if (c->exe) node_ref(c->exe); if (p->cmd) { c->cmd = kmalloc(p->cmdn + 1); memcpy(c->cmd, p->cmd, p->cmdn); c->cmdn = p->cmdn; }
    if (fl & 0x400) { c->fs = p->fs; p->fs->refs++; } else c->fs = files_copy(p->fs);
    k = c->fs ? lx_task(np, t->comm, &nr) : 0; if (!k || lxt_make(c, k, id) || lx_proc_link(np, k)) { kprintf("polen: demasiados procesos\n"); c->p = 0; mm_put(c->mm); if (c->fs) files_put(c->fs); node_put(c->cwd); node_put(c->root); if (c->exe) node_put(c->exe); kfree(np); lxp_put(c); return LE_AGAIN; }
    k->lx->mask = t->mask; k->lx->ss_sp = t->ss_sp; k->lx->ss_size = t->ss_size; if (fl & 0x200000) k->lx->ctid = ctid; k->segs = 1; k->fsb = fl & 0x80000 ? tls : cur->fsb; k->gsb = cur->gsb;
    if (fl & 0x100000) cout(ptid, &id, 4); if (fl & 0x1000000) { u64 *e = vm_pte(np->cr3, ctid, 0); if (e && *e & PTE_P) { int v = id; if (!(fl & 0x100)) { lx_poke(c->mm, ctid, v); } else cout(ctid, &v, 4); } }
    if (fl & 0x4000) { c->vfork = 1; c->refs++; } lx_task_link(k);
    if (fl & 0x4000) { while (c->vfork && !cur->proc->killed) { wqe_t e = {.fn = wqe_task, .arg = cur}; u64 f = irq_save(); wq_add(&c->vfq, &e); task_block(200); wq_del(&e); irq_restore(f); } lxp_put(c); }
    return id;
}
static long sys_wait(i64 pid, u64 ust, int op, int wid, u64 uinfo) {
    for (;;) {
        int any = 0; lxp_t *c; for (c = lx_procs; c; c = c->next) { if (c->ppid != LP->pid) continue; if (pid > 0 ? c->pid != pid : pid == 0 ? c->pgid != LP->pgid : pid < -1 ? c->pgid != -pid : 0) continue; any = 1; if (c->zombie == 1) break; }
        if (c) { int id = c->pid, st = c->code; if (!(op & 0x1000000)) { c->ppid = 0; reap(c); } if (wid) { int si[32]; memset(si, 0, sizeof si); si[0] = 17; si[2] = st & 127 ? 2 : 1; si[3] = id; si[4] = 1000; si[5] = 0; si[6] = st & 127 ? st & 127 : st >> 8; if (uinfo && cout(uinfo, si, 128)) return LE_FAULT; return 0; } if (ust && cout(ust, &st, 4)) return LE_FAULT; return id; }
        if (!any) return LE_CHILD; if (op & 1) { if (wid && uinfo) czero(uinfo, 128); return 0; } int r = lx_wait(&LP->chq, 0); if (r) return r;
    }
}

/* ---------- lanzar un programa desde uno nativo ---------- */
void lx_first(regs_t *r) {   /* primer codigo del hilo nuevo, ya en su proceso */
    cur->nopre = 1; __asm__("sti"); boot_t *b = LP->boot; LP->boot = 0; int err = 0; char p[256]; strncpy0(p, b->s, 256); node_t *n = fs_lookup(0, p, 1, &err); if (n) err = do_exec(r, n, b, p);
    kfree(b->s); kfree(b); if (err) { kprintf("polen: %s: error %d\n", p, err); lx_exit_group(127 << 8); } cur->nopre = 0; __asm__("cli");
}
int lx_spawn(const char *s, u64 n) {   /* s: argumentos terminados en 0, cadena vacia, variables de entorno */
    lxp_t *p = LP; boot_t *b = kzalloc(sizeof *b); if (!b) return LE_NOMEM; b->s = kmalloc(n + 2); if (!b->s) { kfree(b); return LE_NOMEM; } u64 o = 0; int env = 0;
    for (u64 i = 0; i < n;) { u64 l = strlen(s + i); if (!l) { if (env) break; env = 1; i++; continue; } memcpy(b->s + o, s + i, l + 1); o += l + 1; i += l + 1; if (env) b->envc++; else b->argc++; } b->n = o; if (!b->argc) { kfree(b->s); kfree(b); return LE_INVAL; }
    int id = lx_newid(); proc_t *np = kzalloc(sizeof *np); lxp_t *c = lxp_new(id); np->pid = id; const char *bn = strrchr(b->s, '/'); strncpy0(np->name, bn ? bn + 1 : b->s, 32); strncpy0(c->comm, np->name, 16); memcpy(c->pkg, LP->pkg, 24); np->lx = c; c->p = np; c->ppid = p->pid; c->pgid = id; c->sid = p->pid; np->cr3 = kernel_cr3; c->boot = b; c->root = p->root; node_ref(c->root); int e; c->cwd = fs_lookup(0, "/home/zunzun", 1, &e); if (!c->cwd) { c->cwd = p->root; node_ref(c->cwd); }
    c->fs = files_new(); node_t *con = fs_lookup(0, "/dev/console", 1, &e); lxfs_t *mine = p->fs; p->fs = c->fs; for (int i = 0; i < 3; i++) { lxf_t *f = lxf_new(F_NODE, i ? 1 : 0); node_t *x = i ? con : fs_lookup(0, "/dev/null", 1, &e); if (i) node_ref(con); f->n = x; fd_put(f, 0, 0); } p->fs = mine; node_put(con);
    task_t *t = lx_task(np, np->name, 0); if (!t || lxt_make(c, t, id) || lx_proc_link(np, t)) return LE_AGAIN; t->segs = 1; lx_task_link(t); return id;
}
int lx_enable(const char *zpk) {
    if (LP) return LP->pid; node_t *root; if (!tsc_khz) return LE_NOSYS; int r = fs_mount(zpk, &root); if (r) return r; lxp_t *p = lxp_new(cur->proc->pid); if (!p) return LE_NOMEM;
    { const char *b = strrchr(zpk, '/'); strncpy0(p->pkg, "zpk.", 24); int k = 4; for (b = b ? b + 1 : zpk; *b && *b != '.' && k < 23; b++) p->pkg[k++] = *b >= 'A' && *b <= 'Z' ? *b | 32 : *b; p->pkg[k] = 0; }
    p->native = 1; p->p = cur->proc; p->pgid = p->sid = p->pid; p->mm = mm_new(cur->proc->cr3); p->mm->top = 0x7FFFF0000000UL; p->fs = files_new(); p->root = root; node_ref(root); p->cwd = root; node_ref(root); strncpy0(p->comm, cur->proc->name, 16); cur->proc->lx = p; lxt_make(p, cur, p->pid); for (int i = 1; i < 65; i++) p->sa[i].h = 1; p->sa[17].h = 0; return p->pid;
}
const char *lx_guard_name(proc_t *pp) { return pp->lx && !pp->lx->native ? pp->lx->pkg : 0; }
void lx_init(void) { tsc0 = rdtsc(); u32 t[6]; rtc_read(t); real0 = epoch(t) * 1000000000UL; tm_task = kthread("polen", tm_fn, 0); }
/* el reloj del equipo lleva la hora local: s son los segundos que hay que sumarle para tener la hora universal */
void lx_set_offset(i64 s) { u32 t[6]; rtc_read(t); real0 = epoch(t) * 1000000000UL - lx_ns() + s * 1000000000L; }

static lxt_t *found; static int want_tid; static void ftid(task_t *t, void *a) { if (t->lx && t->lx->tid == want_tid) found = t->lx; }
static lxt_t *lxt_find(int tid) { found = 0; want_tid = tid; for (lxp_t *p = lx_procs; p && !found; p = p->next) if (p->p) lx_tasks(p->p, ftid, 0); return found; }

/* ---------- llamadas ---------- */
static long clk(int id, u64 *ns) { switch (id) { case 0: case 5: case 11: *ns = lx_real_ns(); return 0; case 1: case 4: case 6: case 7: case 9: *ns = lx_ns(); return 0; case 2: { *ns = 0; *ns = cur->cpu_ticks * 1000000UL; return 0; } case 3: *ns = cur->cpu_ticks * 1000000UL; return 0; } if (id < 0) { *ns = cur->cpu_ticks * 1000000UL; return 0; } return LE_INVAL; }
static long nap(u64 until, u64 urem) { for (;;) { u64 now = lx_ms(); if (now >= until) return 0; int r = lx_wait(0, until); if (r) { if (urem) { u64 l = until > lx_ms() ? until - lx_ms() : 0, v[2] = {l / 1000, l % 1000 * 1000000}; cout(urem, v, 16); } return r; } } }
static long limits(int which, u64 o) { u64 v[2] = {~0UL, ~0UL}; if (which == 3) v[0] = 8UL << 20; else if (which == 7) { v[0] = 4096; v[1] = 65536; } else if (which == 4) v[0] = v[1] = 0; else if (which == 6) v[0] = v[1] = 4096; else if (which == 8) v[0] = v[1] = 64UL << 20; return cout(o, v, 16); }
long proc_call(regs_t *r, long nr, u64 a, u64 b, u64 c, u64 d, u64 e, u64 g, int *hit) {
    lxp_t *p = LP, *q; lxt_t *t = LT; *hit = 1; u64 v[16]; memset(v, 0, sizeof v);
    switch (nr) {
    case 202: return sys_futex(a, b, c, d, e, g);
    case 9: return sys_mmap(a, b, c, d, e, g); case 10: return sys_mprotect(a, b, c); case 11: if (a & (PAGE - 1) || !b || a + b > LX_USER_TOP || a + b < a) return LE_INVAL; return mm_unmap(p->mm, a, ALIGN(b, PAGE)); case 12: return sys_brk(a); case 25: return sys_mremap(a, b, c, d, e); case 27: return sys_mincore(a, b, c); case 28: return sys_madvise(a, b, c); case 26: case 149: case 150: case 151: case 152: case 325: return 0;
    case 13: { if (a < 1 || a > 64 || ((a == 9 || a == 19) && b)) return LE_INVAL; ksig_t k = {p->sa[a].h, p->sa[a].fl, p->sa[a].rest, p->sa[a].mask}, n; if (b && cin(&n, b, 32)) return LE_FAULT; if (c && cout(c, &k, 32)) return LE_FAULT; if (b) { p->sa[a] = n; if (dropped(p, a)) { p->pend &= ~BIT(a); t->pend &= ~BIT(a); } } return 0; }
    case 14: { u64 o = t->mask, n; if (b) { if (cin(&n, b, 8)) return LE_FAULT; t->mask = (a == 0 ? o | n : a == 1 ? o & ~n : n) & ~(BIT(9) | BIT(19)); } return c ? cout(c, &o, 8) : 0; }
    case 127: v[0] = (t->pend | p->pend) & t->mask; return cout(a, v, 8);
    case 128: { u64 m, un; u32 si[32]; if (cin(&m, a, 8)) return LE_FAULT; int fv = ts_ms(c, &un); if (fv < 0) return fv; for (;;) { long s = sig_take(m, si); if (s) return b && cout(b, si, 128) ? LE_FAULT : s; if (!fv && lx_ms() >= un) return LE_AGAIN; int x = lx_wait(&p->sigq, fv ? 0 : un); if (x) return x; } }
    case 130: { u64 m; if (cin(&m, a, 8)) return LE_FAULT; tmask_set(m); for (;;) { int x = lx_wait(0, 0); if (x) return x; } } case 34: for (;;) { int x = lx_wait(0, 0); if (x) return x; }
    case 131: { u64 sp = r->rsp; int on = t->ss_size && sp > t->ss_sp && sp <= t->ss_sp + t->ss_size; u64 o[3] = {t->ss_sp, t->ss_size ? on : 2, t->ss_size}, n[3]; if (a) { if (cin(n, a, 24)) return LE_FAULT; if (on) return LE_PERM; if ((u32)n[1] & 2) t->ss_sp = t->ss_size = 0; else { if (n[2] < 2048) return LE_NOMEM; t->ss_sp = n[0]; t->ss_size = n[2]; } } return b ? cout(b, o, 24) : 0; }
    case 62: { i64 id = (int)a; if (b > 64) return LE_INVAL; if (id > 0) { q = lxp_find(id); if (!q) return LE_SRCH; if (q->native && q != p) return LE_PERM; if (b) lx_kill(q, b); return 0; } int n = 0; for (q = lx_procs; q; q = q->next) if (!q->native && !q->zombie && (id == 0 ? q->pgid == p->pgid : id == -1 ? q != p && q->sid == p->sid : q->pgid == -id)) { n++; if (b) lx_kill(q, b); } return n ? 0 : LE_SRCH; }
    case 200: case 234: case 297: case 129: { int tid = nr == 234 || nr == 297 ? b : a, s = nr == 234 || nr == 297 ? c : b; lxt_t *x = lxt_find(tid); if (!x) return LE_SRCH; if (s < 0 || s > 64) return LE_INVAL; if (x->p->native && x->p != p) return LE_PERM; if (s) lx_tkill(x, s); return 0; }
    case 56: return sys_clone(r, a & ~0xFFUL, b, c, d, e); case 57: return sys_clone(r, 0, 0, 0, 0, 0); case 58: return sys_clone(r, 0x4100, 0, 0, 0, 0); case 435: return LE_NOSYS;
    case 59: return sys_execve(r, a, b, c);
    case 60: { nthr = 0; lx_tasks(cur->proc, cnt_thr, 0); if (nthr <= 1) lx_exit_group((a & 255) << 8); lx_thread_gone(); task_exit(); } case 231: lx_exit_group((a & 255) << 8);
    case 61: return sys_wait((int)a, b, c, 0, 0); case 247: return sys_wait(a == 0 ? -1 : a == 1 ? (i64)(int)b : -(i64)(int)b, 0, (d & 1) | (d & 0x1000000), 1, c);
    case 39: return p->pid; case 186: return t->tid; case 110: return p->ppid; case 102: case 104: case 107: case 108: return 1000; case 105: case 106: case 113: case 114: case 117: case 119: case 116: case 122: case 123: return 0; case 115: return 0;
    case 118: case 120: { int x = 1000; if (cout(a, &x, 4) || cout(b, &x, 4) || cout(c, &x, 4)) return LE_FAULT; return 0; }
    case 109: q = a ? lxp_find(a) : p; if (!q) return LE_SRCH; q->pgid = b ? (int)b : q->pid; return 0; case 111: return p->pgid; case 121: q = a ? lxp_find(a) : p; return q ? q->pgid : LE_SRCH; case 124: q = a ? lxp_find(a) : p; return q ? q->sid : LE_SRCH; case 112: p->pgid = p->pid; return p->pid;
    case 218: t->ctid = a; return t->tid; case 273: t->robust = a; return 0; case 274: v[0] = t->robust; v[1] = 24; return cout(b, v, 8) || cout(c, v + 1, 8) ? LE_FAULT : 0;
    case 63: { char *u = kzalloc(390); memcpy(u, "Linux", 6); memcpy(u + 65, "zunzun", 7); memcpy(u + 130, "6.6.0", 6); memcpy(u + 195, "#1 ZunzunOS Polen", 18); memcpy(u + 260, "x86_64", 7); long x = cout(a, u, 390); kfree(u); return x; }
    case 99: { v[0] = lx_ms() / 1000; v[4] = pmm_total_pages() * PAGE; v[5] = pmm_free_pages() * PAGE; int n = 0; for (q = lx_procs; q; q = q->next) n++; *(u16 *)&v[10] = n; *(u32 *)&v[13] = 1; return cout(a, v, 112); }
    case 98: v[0] = cur->cpu_ticks / 1000; v[1] = cur->cpu_ticks % 1000 * 1000; v[4] = p->mm->rss * 4; return cout(b, v, 128) || czero(b + 128, 16) ? LE_FAULT : 0; case 100: v[0] = cur->cpu_ticks / 10; if (a && cout(a, v, 32)) return LE_FAULT; return ticks / 10;
    case 97: return limits(a, b); case 160: return 0; case 302: return d ? limits(b, d) : 0;
    case 24: { __asm__("cli"); schedule(); __asm__("sti"); return 0; } case 203: return 0; case 204: if (b < 8) return LE_INVAL; v[0] = 1; return cout(c, v, 8) ? LE_FAULT : 8;
    case 142: case 144: case 141: case 148: case 314: return 0; case 143: return cout(b, v, 4); case 145: return 0; case 146: return a == 1 || a == 2 ? 99 : 0; case 147: return a == 1 || a == 2 ? 1 : 0; case 140: return 20; case 315: v[0] = 48; return cout(b, v, MIN(c, 48UL));
    case 157: switch (a) { case 15: { char n[17]; memset(n, 0, 17); long l = cstr(n, b, 16); if (l == LE_FAULT) return l; n[15] = 0; memcpy(t->comm, n, 16); strncpy0(cur->name, n, 32); if (t->tid == p->pid) memcpy(p->comm, n, 16); return 0; } case 16: return cout(b, t->comm, 16); case 1: if (b > 64) return LE_INVAL; p->pdeath = b; return 0; case 2: return cout(b, &p->pdeath, 4); case 3: return 1; case 4: case 38: case 29: case 36: case 0x59616d61: return 0; case 39: return 1; case 21: return t->sec ? 2 : 0; case 22: return b == 2 ? sec_set(0, c) : LE_INVAL; case 23: return b <= 40 ? 0 : LE_INVAL; case 30: return 50000; } return LE_INVAL;
    case 158: if (a == 0x1002) { if (b >= LX_USER_TOP) return LE_PERM; lx_fsbase(b); return 0; } if (a == 0x1003) return cout(b, &cur->fsb, 8); if (a == 0x1001) { if (b >= LX_USER_TOP) return LE_PERM; cur->segs = 1; cur->gsb = b; wrmsr(0xC0000101, b); return 0; } return LE_INVAL;
    case 318: { u8 x[256]; u64 o = 0; b = MIN(b, 1UL << 25); while (o < b) { u64 k = MIN(b - o, 256UL); lx_random(x, k); if (cout(a + o, x, k)) return o ? (long)o : LE_FAULT; o += k; } return o; }
    case 324: return a == 0 ? 8 | 16 : a == 8 || a == 16 ? 0 : LE_INVAL; case 309: if (a) cout(a, v, 4); if (b) cout(b, v, 4); return 0; case 125: { u32 h[2]; if (cin(h, a, 8)) return LE_FAULT; if (h[0] != 0x20080522) { h[0] = 0x20080522; cout(a, h, 8); return b ? LE_INVAL : 0; } return b ? cout(b, v, 24) : 0; } case 126: return 0; case 135: return 0; case 251: case 252: return 0;
    case 228: { u64 n; long x = clk(a, &n); if (x) return x; v[0] = n / 1000000000UL; v[1] = n % 1000000000UL; return cout(b, v, 16); } case 229: { u64 n; if (clk(a, &n)) return LE_INVAL; v[1] = a == 5 || a == 6 ? 1000000 : 1; return b ? cout(b, v, 16) : 0; } case 227: case 159: return LE_PERM;
    case 96: { u64 n = lx_real_ns(); v[0] = n / 1000000000UL; v[1] = n % 1000000000UL / 1000; if (a && cout(a, v, 16)) return LE_FAULT; return b ? czero(b, 8) : 0; } case 201: v[0] = lx_real_ns() / 1000000000UL; if (a && cout(a, v, 8)) return LE_FAULT; return v[0];
    case 35: { i64 s[2]; if (cin(s, a, 16)) return LE_FAULT; if (s[0] < 0 || (u64)s[1] >= 1000000000UL) return LE_INVAL; if (!s[0] && !s[1]) return 0; s[0] = MIN(s[0], 4000000000L); return nap(lx_ms() + s[0] * 1000 + (s[1] + 999999) / 1000000, b); }
    case 230: { i64 s[2]; if (cin(s, c, 16)) return LE_FAULT; if (s[0] < 0 || (u64)s[1] >= 1000000000UL) return LE_INVAL; if (b & 1) return nap(until_abs(MIN(s[0], 4000000000L) * 1000000000UL + s[1], a == 0), 0); s[0] = MIN(s[0], 4000000000L); return nap(lx_ms() + s[0] * 1000 + (s[1] + 999999) / 1000000, d); }
    case 37: { a = (u32)a; u64 now = lx_ns(), l = p->itimer > now ? (p->itimer - now + 999999999) / 1000000000UL : 0; p->itint = 0; p->itimer = a ? now + a * 1000000000UL : 0; if (a) lx_timer_kick(p->itimer); return l; }
    case 36: case 38: { if (a) return nr == 36 ? cout(b, v, 32) : 0; u64 o = nr == 36 ? b : c, now = lx_ns(), l = p->itimer > now ? p->itimer - now : 0; i64 n[4]; if (nr == 38 && cin(n, b, 32)) return LE_FAULT; if (nr == 38) for (int i = 0; i < 4; i++) { if (n[i] < 0 || (i & 1 && n[i] >= 1000000)) return LE_INVAL; if (!(i & 1)) n[i] = MIN(n[i], 4000000000L); } v[0] = p->itint / 1000000000UL; v[1] = p->itint % 1000000000UL / 1000; v[2] = l / 1000000000UL; v[3] = l % 1000000000UL / 1000; if (o && cout(o, v, 32)) return LE_FAULT; if (nr == 38) { p->itint = n[0] * 1000000000UL + n[1] * 1000; u64 x = n[2] * 1000000000UL + n[3] * 1000; p->itimer = x ? now + x : 0; if (x) lx_timer_kick(p->itimer); } return 0; }
    case 101: case 103: case 310: case 311: case 298: case 321: case 167: case 168: case 169: case 170: case 171: case 172: case 173: case 175: case 176: case 246: case 163: return LE_PERM; case 317: if (a == 1) return sec_set(b, c); if (a == 2) { u32 v; if (cin(&v, c, 4)) return LE_FAULT; return v == 0x80000000 || !v || v == 0x30000 || v == 0x50000 || v == 0x7FFC0000 || v == 0x7FFF0000 ? 0 : LE_OPNOTSUPP; } return LE_INVAL;
    }
    *hit = 0; return 0;
}
