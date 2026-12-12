/* vDSO de Polen: la hora sin entrar en el kernel (Firefox la pide decenas de miles de veces por segundo). Se enlaza como una
   biblioteca de una pagina que el kernel copia en cada programa de Linux; la pagina siguiente lleva {tsc0, tsc_khz, real0}.
   La cuenta es la misma que la de lx_ns (proc.c), para que la hora no retroceda entre una via y la otra. */
typedef unsigned long u64; typedef struct { long s, n; } ts_t;
extern const char __ehdr_start[] __attribute__((visibility("hidden")));
#define V ((const volatile u64 *)(__ehdr_start + 4096))
#define API __attribute__((visibility("default")))
static inline u64 mono(void) { unsigned a, d; __asm__ volatile("lfence; rdtsc" : "=a"(a), "=d"(d)); u64 t = ((u64)d << 32 | a) - V[0], k = V[1]; return t / k * 1000000 + t % k * 1000000 / k; }
static long sys2(long n, long a, long b) { long r; __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b) : "rcx", "r11", "memory"); return r; }
API int __vdso_clock_gettime(int id, ts_t *t) { u64 n; if (id == 1 || id == 4 || id == 6 || id == 7) n = mono(); else if (id == 0 || id == 5) n = V[2] + mono(); else return sys2(228, id, (long)t); t->s = n / 1000000000; t->n = n % 1000000000; return 0; }
API int __vdso_gettimeofday(ts_t *t, int *z) { if (t) { u64 n = V[2] + mono(); t->s = n / 1000000000; t->n = n % 1000000000 / 1000; } if (z) z[0] = z[1] = 0; return 0; }
API long __vdso_time(long *t) { long s = (V[2] + mono()) / 1000000000; if (t) *t = s; return s; }
