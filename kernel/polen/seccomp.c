/* Polen: filtros de llamadas (seccomp-bpf). Firefox encierra con ellos a los procesos que tratan las paginas: no pueden abrir
   archivos, ni conexiones, ni lanzar programas; lo que necesitan se lo piden al proceso principal, que decide.
   Un filtro es un programa BPF clasico que recibe {numero, arquitectura, direccion, 6 argumentos} y devuelve que hacer. Se
   heredan al crear hilos y procesos, no se pueden quitar y, si hay varios, gana la respuesta mas severa. */
#include "polen.h"
typedef struct { u16 code; u8 jt, jf; u32 k; } ins_t;
struct lxsec { struct lxsec *prev; int refs, n; u32 ok[16]; ins_t f[]; };   /* ok: llamadas que se permiten siempre, sin mirar los argumentos */
#define ALLOW 0x7FFF0000u
static void sec_ref(lxsec_t *s) { if (s) s->refs++; }
void sec_put(lxsec_t *s) { while (s && !--s->refs) { lxsec_t *p = s->prev; kfree(s); s = p; } }
void sec_inherit(lxt_t *to, lxt_t *from) { to->sec = from->sec; sec_ref(to->sec); }
/* d: los 64 bytes de seccomp_data; *arg = 1 si el programa mira algo mas que el numero y la arquitectura */
static u32 run(lxsec_t *s, const u32 *d, int *arg) {
    u32 A = 0, X = 0, M[16] = {0};
    for (int pc = 0; pc < s->n; pc++) {
        ins_t *i = &s->f[pc]; u32 k = i->k, v = i->code & 8 ? X : k;
        switch (i->code) {
        case 0x20: A = d[k / 4]; if (k >= 8) *arg = 1; break; case 0x00: A = k; break; case 0x01: X = k; break; case 0x60: A = M[k]; break; case 0x61: X = M[k]; break; case 0x02: M[k] = A; break; case 0x03: M[k] = X; break; case 0x80: A = 64; break; case 0x81: X = 64; break;
        case 0x04: case 0x0C: A += v; break; case 0x14: case 0x1C: A -= v; break; case 0x24: case 0x2C: A *= v; break; case 0x34: case 0x3C: if (!v) return 0; A /= v; break; case 0x44: case 0x4C: A |= v; break; case 0x54: case 0x5C: A &= v; break; case 0x64: case 0x6C: A = v < 32 ? A << v : 0; break; case 0x74: case 0x7C: A = v < 32 ? A >> v : 0; break; case 0x84: A = -A; break; case 0x94: case 0x9C: if (!v) return 0; A %= v; break; case 0xA4: case 0xAC: A ^= v; break;
        case 0x05: pc += k; break; case 0x15: case 0x1D: pc += A == v ? i->jt : i->jf; break; case 0x25: case 0x2D: pc += A > v ? i->jt : i->jf; break; case 0x35: case 0x3D: pc += A >= v ? i->jt : i->jf; break; case 0x45: case 0x4D: pc += A & v ? i->jt : i->jf; break;
        case 0x06: return k; case 0x16: return A; case 0x07: X = A; break; case 0x87: A = X; break; default: return 0;
        }
    }
    return 0;
}
static int valid(const ins_t *f, int n) {
    for (int i = 0; i < n; i++) { u16 c = f[i].code; u32 k = f[i].k; static const u8 OK[] = {0x20, 0, 1, 0x60, 0x61, 2, 3, 0x80, 0x81, 4, 0x0C, 0x14, 0x1C, 0x24, 0x2C, 0x34, 0x3C, 0x44, 0x4C, 0x54, 0x5C, 0x64, 0x6C, 0x74, 0x7C, 0x84, 0x94, 0x9C, 0xA4, 0xAC, 5, 0x15, 0x1D, 0x25, 0x2D, 0x35, 0x3D, 0x45, 0x4D, 6, 0x16, 7, 0x87}; int g = 0; for (unsigned j = 0; j < sizeof OK; j++) if (OK[j] == c) g = 1; if (!g) return 0;
        if (c == 0x20 && (k >= 64 || k & 3)) return 0; if ((c == 0x60 || c == 0x61 || c == 2 || c == 3) && k > 15) return 0; if ((c == 0x34 || c == 0x94) && !k) return 0; if (c == 5 && k >= (u32)(n - i - 1)) return 0; if ((c & 7) == 5 && c != 5 && (i + 1 + f[i].jt >= n || i + 1 + f[i].jf >= n)) return 0; }
    return f[n - 1].code == 6 || f[n - 1].code == 0x16;
}
static void sync(task_t *t, void *a) { if (t->lx && t->lx->sec != a) { sec_ref(a); sec_put(t->lx->sec); t->lx->sec = a; } }
long sec_set(u64 fl, u64 up) {
    struct { u16 n; u16 pad[3]; u64 f; } h; if (fl & ~0x17UL) return LE_INVAL; if (cin(&h, up, 16)) return LE_FAULT; if (!h.n || h.n > 4096) return LE_INVAL;
    lxsec_t *s = kzalloc(sizeof *s + h.n * sizeof(ins_t)); if (!s) return LE_NOMEM; s->n = h.n; s->refs = 1; if (cin(s->f, h.f, h.n * sizeof(ins_t))) { kfree(s); return LE_FAULT; } if (!valid(s->f, s->n)) { kfree(s); return LE_INVAL; }
    lxt_t *t = LT; s->prev = t->sec; for (int nr = 0; nr < 512; nr++) { u32 d[16] = {nr, 0xC000003E}; int arg = 0; if ((!s->prev || s->prev->ok[nr / 32] >> nr % 32 & 1) && run(s, d, &arg) == ALLOW && !arg) s->ok[nr / 32] |= 1u << nr % 32; }
    t->sec = s; if (fl & 1) lx_tasks(cur->proc, sync, s); return 0;
}
/* 1: la llamada queda resuelta aqui (denegada, o con una senal SIGSYS para que el programa la atienda) */
int sec_check(regs_t *r, long nr) {
    lxt_t *t = LT; lxsec_t *s = t->sec; if (nr >= 0 && nr < 512 && s->ok[nr / 32] >> nr % 32 & 1) return 0;
    struct { u32 nr, arch; u64 ip, a[6]; } d = {(u32)nr, 0xC000003E, r->rip, {r->rdi, r->rsi, r->rdx, r->r10, r->r8, r->r9}}; u32 w = ALLOW; int arg = 0; for (; s; s = s->prev) { u32 v = run(s, (u32 *)&d, &arg); if ((int)(v & 0xFFFF0000) < (int)(w & 0xFFFF0000)) w = v; }
    u32 act = w & 0xFFFF0000; if (act == ALLOW || act == 0x7FFC0000) return 0; if (act == 0x50000) { r->rax = -(i64)MIN(w & 0xFFFF, 4095u); return 1; } if (act == 0x7FF00000) { r->rax = LE_NOSYS; return 1; }
    if (act == 0x30000 && LP->sa[31].h > 1 && !(t->mask & 1UL << 30)) { r->rax = nr; t->fsig = 31; t->fcode = 1; t->faddr = r->rip; t->fnr = nr; t->fdata = w & 0xFFFF; t->pend |= 1UL << 30; return 1; }
    kprintf("polen: %s (%d) pide la llamada %ld, prohibida por su filtro\n", LP->comm, LP->pid, nr); lx_exit_group(31);
}
