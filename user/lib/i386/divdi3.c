/* ZunzunOS - division de enteros de 64 bits en el PC de 32 bits (i686). El compilador llama a estas funciones por
   su cuenta cuando divide u64/i64; las usan el kernel y los programas. Division larga por desplazamientos. */
typedef unsigned long long u64; typedef long long i64; typedef unsigned int u32;
#define USED __attribute__((used))

static u64 udivmod(u64 n, u64 d, u64 *rem) {
    if (!d) { if (rem) *rem = n; return ~0ULL; }   /* el kernel nunca divide entre 0 a proposito: no se cuelga */
    if (!(n >> 32) && !(d >> 32)) { u32 q = (u32)n / (u32)d; if (rem) *rem = (u32)n - q * (u32)d; return q; }
    if (!(d >> 32)) {   /* divisor de 32 bits: dos divisiones de 64 entre 32 con divl */
        u32 dd = (u32)d, hi = (u32)(n >> 32), lo = (u32)n, qh = hi / dd, r = hi % dd, ql;
        __asm__("divl %4" : "=a"(ql), "=d"(r) : "0"(lo), "1"(r), "rm"(dd));
        if (rem) *rem = r; return (u64)qh << 32 | ql;
    }
    if (d > n) { if (rem) *rem = n; return 0; }
    int sh = __builtin_clzll(d) - __builtin_clzll(n); u64 q = 0; d <<= sh;
    for (; sh >= 0; sh--) { q <<= 1; if (n >= d) { n -= d; q |= 1; } d >>= 1; }
    if (rem) *rem = n; return q;
}
USED u64 __udivdi3(u64 n, u64 d) { return udivmod(n, d, 0); }
USED u64 __umoddi3(u64 n, u64 d) { u64 r; udivmod(n, d, &r); return r; }
USED u64 __udivmoddi4(u64 n, u64 d, u64 *r) { return udivmod(n, d, r); }
USED i64 __divdi3(i64 n, i64 d) {
    int neg = (n < 0) != (d < 0); u64 q = udivmod(n < 0 ? -(u64)n : (u64)n, d < 0 ? -(u64)d : (u64)d, 0);
    return neg ? -(i64)q : (i64)q;
}
USED i64 __moddi3(i64 n, i64 d) {
    u64 r; udivmod(n < 0 ? -(u64)n : (u64)n, d < 0 ? -(u64)d : (u64)d, &r);
    return n < 0 ? -(i64)r : (i64)r;
}
USED i64 __divmoddi4(i64 n, i64 d, i64 *rem) { i64 q = __divdi3(n, d); if (rem) *rem = n - q * d; return q; }
