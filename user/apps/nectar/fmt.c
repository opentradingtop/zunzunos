/* Nectar: printf, scanf y strtod a la manera de Microsoft (long de 32 bits, %I64d, %ls, %S...).
   Los argumentos llegan de dos formas: en 64 bits, una va_list de Windows (casillas de 8 bytes); en 32 bits, un
   puntero a la pila del programa (casillas de 4 bytes, double y __int64 ocupan dos). */
#include "nx.h"

typedef struct { int is32; u8 *p; __builtin_ms_va_list v; } nx_va;
static void va_from64(nx_va *a, __builtin_ms_va_list v) { a->is32 = 0; a->v = v; }
static void va_from32(nx_va *a, const u32 *p) { a->is32 = 1; a->p = (u8 *)p; }
static u32 va_u32(nx_va *a) { if (a->is32) { u32 v = *(u32 *)a->p; a->p += 4; return v; } return (u32)__builtin_va_arg(a->v, u64); }
static u64 va_u64(nx_va *a) { if (a->is32) { u64 v = *(u64 *)a->p; a->p += 8; return v; } return __builtin_va_arg(a->v, u64); }
static u64 va_ptr(nx_va *a) { return a->is32 ? va_u32(a) : va_u64(a); }
static double va_dbl(nx_va *a) { if (a->is32) { double v; memcpy(&v, a->p, 8); a->p += 8; return v; } return __builtin_va_arg(a->v, double); }

/* ---------- salida: bytes o unidades de UTF-16 ---------- */
typedef struct { u8 *b; long n, cap; int wide; long total; } nx_out;
static void out_u(nx_out *o, u32 c) {
    o->total++;
    if (o->n + 2 >= o->cap) { long nc = o->cap ? o->cap * 2 : 256; u8 *nb = nx_alloc(nc * (o->wide ? 2 : 1)); if (o->b) { memcpy(nb, o->b, o->n * (o->wide ? 2 : 1)); nx_free(o->b); } o->b = nb; o->cap = nc; }
    if (o->wide) ((u16 *)o->b)[o->n++] = c; else o->b[o->n++] = c;
}
static void out_s(nx_out *o, const char *s, int n) { for (int i = 0; i < n; i++) out_u(o, (u8)s[i]); }

/* ---------- numeros reales ---------- */
static long double p10(int e) {   /* 10^e con potencias binarias en long double (64 bits de mantisa) */
    static const long double P[] = {1e1L, 1e2L, 1e4L, 1e8L, 1e16L, 1e32L, 1e64L, 1e128L, 1e256L, 1e512L, 1e1024L, 1e2048L, 1e4096L};
    long double r = 1; int neg = e < 0; if (neg) e = -e; for (int i = 0; e && i < 13; i++, e >>= 1) if (e & 1) r *= P[i]; return neg ? 1 / r : r;
}
/* nd cifras significativas de v (> 0): devuelve el exponente decimal de la primera */
static int sig_digits(double v, int nd, char *d) {
    long double x = v; int e = 0;
    if (x >= 10) { int k = 0; long double t = x; while (t >= 1e32L) { t /= 1e32L; k += 32; } while (t >= 10) { t /= 10; k++; } e = k; x = v / p10(k); }
    else if (x < 1) { int k = 0; long double t = x; while (t < 1e-32L) { t *= 1e32L; k += 32; } while (t < 1) { t *= 10; k++; } e = -k; x = (long double)v * p10(k); }
    if (x >= 10) { x /= 10; e++; } if (x < 1) { x *= 10; e--; }
    for (int i = 0; i < nd; i++) { int c = (int)x; if (c > 9) c = 9; if (c < 0) c = 0; d[i] = '0' + c; x = (x - c) * 10; }
    if (x >= 5) { int i = nd - 1; while (i >= 0 && d[i] == '9') d[i--] = '0'; if (i >= 0) d[i]++; else { memmove(d + 1, d, nd - 1); d[0] = '1'; e++; } }
    d[nd] = 0; return e;
}
static int fmt_f(char *o, double v, int prec) {   /* v >= 0, sin signo */
    int k = 0; if (prec > 300) prec = 300;
    if (v < 1e18 && prec <= 17 && v * (double)p10(prec) < 1.8e19) {
        long double s = (long double)v * p10(prec); u64 n = (u64)(s + 0.5L); char t[40]; int l = 0; u64 q = n;
        do { t[l++] = '0' + q % 10; q /= 10; } while (q); while (l <= prec) t[l++] = '0';
        for (int i = l - 1; i >= prec; i--) o[k++] = t[i]; if (prec) { o[k++] = '.'; for (int i = prec - 1; i >= 0; i--) o[k++] = t[i]; }
        o[k] = 0; return k;
    }
    if (v == 0) { o[k++] = '0'; if (prec) { o[k++] = '.'; while (prec--) o[k++] = '0'; } o[k] = 0; return k; }
    char d[64]; int e = sig_digits(v, 1, d); int nd = e + 1 + prec; if (nd > 40) nd = 40;
    if (nd <= 0) { o[k++] = '0'; if (prec) { o[k++] = '.'; while (prec--) o[k++] = '0'; } o[k] = 0; return k; }
    e = sig_digits(v, nd, d); if (e + 1 + prec > nd && nd < 40) { nd++; e = sig_digits(v, nd, d); }
    if (e < 0) o[k++] = '0'; for (int i = 0; i <= e; i++) o[k++] = i < nd ? d[i] : '0';
    if (prec) { o[k++] = '.'; for (int i = 0; i < prec; i++) { int j = e + 1 + i; o[k++] = j >= 0 && j < nd ? d[j] : '0'; } }
    o[k] = 0; return k;
}
static int fmt_e(char *o, double v, int prec, int up) {
    char d[64]; int nd = MIN(prec + 1, 40), e = v == 0 ? 0 : sig_digits(v, nd, d), k = 0; if (v == 0) memset(d, '0', nd);
    o[k++] = d[0]; if (prec) { o[k++] = '.'; for (int i = 1; i <= prec; i++) o[k++] = i < nd ? d[i] : '0'; }
    o[k++] = up ? 'E' : 'e'; o[k++] = e < 0 ? '-' : '+'; if (e < 0) e = -e; if (e >= 100) o[k++] = '0' + e / 100; o[k++] = '0' + e / 10 % 10; o[k++] = '0' + e % 10; o[k] = 0; return k;
}
static int fmt_g(char *o, double v, int prec, int up, int alt) {
    if (!prec) prec = 1; char d[64]; int x = v == 0 ? 0 : sig_digits(v, MIN(prec, 40), d), k;
    if (x < -4 || x >= prec) k = fmt_e(o, v, prec - 1, up); else k = fmt_f(o, v, prec - 1 - x);
    if (!alt && strchr(o, '.')) { char *ep = strchr(o, up ? 'E' : 'e'); char tail[16] = ""; if (ep) { strcpy(tail, ep); *ep = 0; } k = strlen(o); while (k && o[k - 1] == '0') k--; if (k && o[k - 1] == '.') k--; o[k] = 0; strcat(o, tail); k = strlen(o); }
    return k;
}

/* ---------- printf ---------- */
#define FMINUS 1
#define FPLUS 2
#define FSPACE 4
#define FHASH 8
#define FZERO 16
static void pad(nx_out *o, int n, u32 c) { while (n-- > 0) out_u(o, c); }
int nx_printf_legacy_wide = 1;
/* fmt en bytes (wide = 0) o en UTF-16 (wide = 1); la salida va en la misma forma */
long nx_vformat(nx_out *o, const void *fmt, int wide, nx_va *ap, int legacy_wide) {
    const u8 *f8 = fmt; const u16 *f16 = fmt; long i = 0;
    #define FC(j) (wide ? (u32)f16[j] : (u32)f8[j])
    o->wide = wide;
    for (;;) {
        u32 c = FC(i); if (!c) break;
        if (c != '%') { out_u(o, c); i++; continue; }
        i++; int fl = 0, w = -1, pr = -1;
        for (;;) { c = FC(i); if (c == '-') fl |= FMINUS; else if (c == '+') fl |= FPLUS; else if (c == ' ') fl |= FSPACE; else if (c == '#') fl |= FHASH; else if (c == '0') fl |= FZERO; else break; i++; }
        if (FC(i) == '*') { w = (i32)va_u32(ap); if (w < 0) { fl |= FMINUS; w = -w; } i++; } else { while (FC(i) >= '0' && FC(i) <= '9') { w = (w < 0 ? 0 : w * 10) + FC(i) - '0'; i++; } }
        if (FC(i) == '.') { i++; pr = 0; if (FC(i) == '*') { pr = (i32)va_u32(ap); if (pr < 0) pr = -1; i++; } else while (FC(i) >= '0' && FC(i) <= '9') { pr = pr * 10 + FC(i) - '0'; i++; } }
        int sz = 0;   /* 0 int, 1 short, 2 char, 3 long (32), 4 int64, 5 puntero; ancho de texto: 0 propio, 1 corto, 2 ancho */
        int tw = 0;
        for (;;) { c = FC(i);
            if (c == 'h') { sz = sz == 1 ? 2 : 1; tw = 1; i++; } else if (c == 'l') { sz = sz == 3 ? 4 : 3; tw = 2; i++; } else if (c == 'L' || c == 'q') { sz = 4; i++; }
            else if (c == 'w') { tw = 2; i++; } else if (c == 'z' || c == 't') { sz = 5; i++; } else if (c == 'j') { sz = 4; i++; }
            else if (c == 'I') { if (FC(i + 1) == '6' && FC(i + 2) == '4') { sz = 4; i += 3; } else if (FC(i + 1) == '3' && FC(i + 2) == '2') { sz = 3; i += 3; } else { sz = 5; i++; } }
            else break; }
        c = FC(i++); if (!c) break;
        char nb[400]; int nl = 0; const char *pre = "";
        switch (c) {
        case 'd': case 'i': case 'u': case 'x': case 'X': case 'o': case 'p': {
            u64 v; int sgn = c == 'd' || c == 'i';
            if (c == 'p') { v = va_ptr(ap); sz = 5; }
            else if (sz == 4) v = va_u64(ap); else if (sz == 5) v = va_ptr(ap); else v = va_u32(ap);
            if (sgn) { i64 s = sz == 4 ? (i64)v : sz == 5 ? (ap->is32 ? (i64)(i32)v : (i64)v) : sz == 1 ? (i64)(i16)v : sz == 2 ? (i64)(i8)v : (i64)(i32)v;
                if (s < 0) { pre = "-"; v = -(u64)s; } else { v = s; pre = fl & FPLUS ? "+" : fl & FSPACE ? " " : ""; } }
            else if (sz == 1) v = (u16)v; else if (sz == 2) v = (u8)v; else if (sz == 0 || sz == 3) v = (u32)v; else if (sz == 5 && ap->is32) v = (u32)v;
            int base = c == 'o' ? 8 : (c == 'x' || c == 'X' || c == 'p') ? 16 : 10; const char *dg = c == 'x' ? "0123456789abcdef" : "0123456789ABCDEF";
            char t[70]; int tl = 0; if (c == 'p' && pr < 0) pr = ap->is32 ? 8 : 16;
            while (v) { t[tl++] = dg[v % base]; v /= base; }
            if (pr < 0) pr = 1; while (tl < pr) t[tl++] = '0';
            if ((fl & FHASH) && c == 'o' && t[tl - 1] != '0') t[tl++] = '0';
            if ((fl & FHASH) && (c == 'x' || c == 'X') && tl && !(tl == 1 && t[0] == '0')) pre = c == 'x' ? "0x" : "0X";
            for (int k = tl - 1; k >= 0; k--) nb[nl++] = t[k];
            int pl = strlen(pre), tot = pl + nl;
            if (!(fl & FMINUS) && !((fl & FZERO) && FC(i - 1) != 'p' && pr <= 1)) pad(o, w - tot, ' ');
            out_s(o, pre, pl);
            if (!(fl & FMINUS) && (fl & FZERO) && pr <= 1) pad(o, w - tot, '0');
            out_s(o, nb, nl); if (fl & FMINUS) pad(o, w - tot, ' ');
            break; }
        case 'f': case 'F': case 'e': case 'E': case 'g': case 'G': case 'a': case 'A': {
            double v = va_dbl(ap); if (pr < 0) pr = 6; int up = c == 'F' || c == 'E' || c == 'G' || c == 'A';
            u64 bits; memcpy(&bits, &v, 8); int neg = bits >> 63; if (neg) v = -v;
            pre = neg ? "-" : fl & FPLUS ? "+" : fl & FSPACE ? " " : "";
            if (v != v) { strcpy(nb, up ? "NAN" : "nan"); nl = 3; fl &= ~FZERO; }
            else if (v > 1.7976931348623157e308) { strcpy(nb, up ? "INF" : "inf"); nl = 3; fl &= ~FZERO; }
            else if (c == 'f' || c == 'F') nl = fmt_f(nb, v, MIN(pr, 350));
            else if (c == 'e' || c == 'E') nl = fmt_e(nb, v, MIN(pr, 350), up);
            else if (c == 'g' || c == 'G') nl = fmt_g(nb, v, MIN(pr, 350), up, fl & FHASH);
            else { nl = fmt_e(nb, v, MIN(pr, 13), up); }
            if ((fl & FHASH) && !strchr(nb, '.') && (c == 'f' || c == 'F')) nb[nl++] = '.';
            int pl = strlen(pre), tot = pl + nl;
            if (!(fl & FMINUS) && !(fl & FZERO)) pad(o, w - tot, ' ');
            out_s(o, pre, pl); if (!(fl & FMINUS) && (fl & FZERO)) pad(o, w - tot, '0');
            out_s(o, nb, nl); if (fl & FMINUS) pad(o, w - tot, ' ');
            break; }
        case 'c': case 'C': {
            u32 ch = va_u32(ap); int iswide = c == 'C' ? !wide : wide; if (tw == 1) iswide = 0; if (tw == 2) iswide = 1;
            if (iswide) ch = (u16)ch; else ch = cp_to_uni(nx_acp, (u8)ch);
            if (!(fl & FMINUS)) pad(o, w - 1, ' ');
            out_u(o, wide ? ch : (u32)uni_to_cp(nx_acp, ch)); if (fl & FMINUS) pad(o, w - 1, ' ');
            break; }
        case 's': case 'S': case 'Z': {
            u64 p = va_ptr(ap); int iswide = c == 'S' ? !wide : (wide && legacy_wide); if (tw == 1) iswide = 0; if (tw == 2) iswide = 1;
            if (c == 'Z') { if (!p) { iswide = 0; } else { u16 len = *(u16 *)p; u64 buf = nx_is32 ? *(u32 *)(p + 4) : *(u64 *)(p + 8); (void)len; p = buf; } }
            static const char nul[] = "(null)"; int n;
            if (!p) { n = 6; if (pr >= 0 && n > pr) n = pr; if (!(fl & FMINUS)) pad(o, w - n, ' '); out_s(o, nul, n); if (fl & FMINUS) pad(o, w - n, ' '); break; }
            if (iswide) { const u16 *s = (const u16 *)p; n = 0; while (s[n] && (pr < 0 || n < pr)) n++;
                if (!(fl & FMINUS)) pad(o, w - n, ' '); for (int k = 0; k < n; k++) out_u(o, wide ? s[k] : (u32)uni_to_cp(nx_acp, s[k])); }
            else { const u8 *s = (const u8 *)p; n = 0; while (s[n] && (pr < 0 || n < pr)) n++;
                if (!(fl & FMINUS)) pad(o, w - n, ' '); for (int k = 0; k < n; k++) out_u(o, wide ? cp_to_uni(nx_acp, s[k]) : s[k]); }
            if (fl & FMINUS) pad(o, w - n, ' ');
            break; }
        case 'n': { u64 p = va_ptr(ap); if (p) { if (sz == 1) *(i16 *)p = o->total; else if (sz == 4) *(i64 *)p = o->total; else *(i32 *)p = o->total; } break; }
        case '%': out_u(o, '%'); break;
        default: out_u(o, '%'); out_u(o, c); break;
        }
    }
    return o->total;
    #undef FC
}

/* ---------- scanf ---------- */
typedef struct { int (*get)(void *ctx); void (*unget)(void *ctx, int c); void *ctx; long count; } nx_in;
static int in_get(nx_in *s) { int c = s->get(s->ctx); if (c >= 0) s->count++; return c; }
static void in_unget(nx_in *s, int c) { if (c >= 0) { s->unget(s->ctx, c); s->count--; } }
long nx_vscan(nx_in *in, const char *f, nx_va *ap) {
    long got = 0; int c, first = 1;
    for (; *f; f++) {
        if (isspace((u8)*f)) { do c = in_get(in); while (c >= 0 && isspace(c)); in_unget(in, c); continue; }
        if (*f != '%' || f[1] == '%') { if (*f == '%') f++; c = in_get(in); if (c != (u8)*f) { in_unget(in, c); break; } continue; }
        f++; int skip = 0, w = 0, sz = 0; if (*f == '*') { skip = 1; f++; } while (*f >= '0' && *f <= '9') w = w * 10 + *f++ - '0';
        for (;;) { if (*f == 'h') { sz = sz == 1 ? 2 : 1; f++; } else if (*f == 'l') { sz = sz == 3 ? 4 : 3; f++; } else if (*f == 'L' || *f == 'q' || *f == 'j') { sz = 4; f++; }
            else if (*f == 'z' || *f == 't') { sz = 5; f++; } else if (*f == 'I' && f[1] == '6' && f[2] == '4') { sz = 4; f += 3; } else if (*f == 'I' && f[1] == '3' && f[2] == '2') { sz = 3; f += 3; } else if (*f == 'w') { f++; } else break; }
        char cv = *f; if (!cv) break;
        if (cv != 'c' && cv != '[' && cv != 'n') { do c = in_get(in); while (c >= 0 && isspace(c)); in_unget(in, c); }
        if (cv == 'n') { if (!skip) { u64 p = va_ptr(ap); if (sz == 4) *(i64 *)p = in->count; else *(i32 *)p = in->count; } continue; }
        if (!w) w = cv == 'c' ? 1 : 0x7FFFFFFF;
        if (cv == 'd' || cv == 'i' || cv == 'u' || cv == 'x' || cv == 'X' || cv == 'o' || cv == 'p') {
            char t[80]; int k = 0, base = cv == 'x' || cv == 'X' || cv == 'p' ? 16 : cv == 'o' ? 8 : cv == 'i' ? 0 : 10;
            c = in_get(in); if ((c == '-' || c == '+') && k < w) { t[k++] = c; c = in_get(in); }
            if (base == 0 || base == 16) { if (c == '0' && k < w) { t[k++] = c; c = in_get(in); if ((c == 'x' || c == 'X') && k < w) { base = 16; t[k++] = c; c = in_get(in); } else if (base == 0) base = 8; } else if (base == 0) base = 10; }
            while (c >= 0 && k < w && k < 78) { int dv = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'z' ? c - 'a' + 10 : c >= 'A' && c <= 'Z' ? c - 'A' + 10 : 99; if (dv >= base) break; t[k++] = c; c = in_get(in); }
            in_unget(in, c); t[k] = 0;
            int digits = 0; for (int j = 0; j < k; j++) if (t[j] != '-' && t[j] != '+' && t[j] != 'x' && t[j] != 'X') digits++;
            if (!digits && !(k && t[k - 1] == '0')) { if (c < 0 && first) return -1; break; }
            const char *q = t; int neg = 0; if (*q == '-' || *q == '+') neg = *q++ == '-'; if (base == 16 && q[0] == '0' && (q[1] == 'x' || q[1] == 'X')) q += 2;
            u64 v = 0; for (; *q; q++) v = v * base + (*q >= 'a' ? *q - 'a' + 10 : *q >= 'A' ? *q - 'A' + 10 : *q - '0'); if (neg) v = -v;
            if (!skip) { u64 p = va_ptr(ap); if (sz == 2) *(u8 *)p = v; else if (sz == 1) *(u16 *)p = v; else if (sz == 4 || (sz == 5 && !nx_is32) || (cv == 'p' && !nx_is32)) *(u64 *)p = v; else *(u32 *)p = v; got++; }
        } else if (cv == 'f' || cv == 'e' || cv == 'g' || cv == 'E' || cv == 'G' || cv == 'a') {
            char t[128]; int k = 0; c = in_get(in);
            while (c >= 0 && k < w && k < 126 && (isdigit(c) || c == '.' || c == '-' || c == '+' || c == 'e' || c == 'E' || c == 'x' || c == 'X' || (c >= 'a' && c <= 'f') || c == 'i' || c == 'n' || c == 'I' || c == 'N')) {
                if ((c == '-' || c == '+') && k && t[k - 1] != 'e' && t[k - 1] != 'E') break; t[k++] = c; c = in_get(in); }
            in_unget(in, c); t[k] = 0; char *e; double v = nx_strtod(t, &e); if (e == t) { if (c < 0 && first) return -1; break; }
            if (!skip) { u64 p = va_ptr(ap); if (sz == 3 || sz == 4) *(double *)p = v; else *(float *)p = (float)v; got++; }
        } else if (cv == 's' || cv == 'c' || cv == '[') {
            u8 set[256]; int inv = 0;
            if (cv == '[') { f++; if (*f == '^') { inv = 1; f++; } memset(set, 0, 256); if (*f == ']') { set[']'] = 1; f++; }
                while (*f && *f != ']') { if (f[1] == '-' && f[2] && f[2] != ']') { for (int k = (u8)f[0]; k <= (u8)f[2]; k++) set[k] = 1; f += 3; } else set[(u8)*f++] = 1; }
                if (inv) for (int k = 0; k < 256; k++) set[k] = !set[k]; }
            u64 p = skip ? 0 : va_ptr(ap); int k = 0; c = in_get(in);
            if (c < 0) { if (first) return -1; break; }
            while (c >= 0 && k < w) { if (cv == 's' && isspace(c)) break; if (cv == '[' && !set[c]) break; if (p) { if (sz == 3) ((u16 *)p)[k] = cp_to_uni(nx_acp, c); else ((u8 *)p)[k] = c; } k++; if (k < w) c = in_get(in); else c = -2; }
            if (c != -2) in_unget(in, c);
            if (!k) break;
            if (p && cv != 'c') { if (sz == 3) ((u16 *)p)[k] = 0; else ((u8 *)p)[k] = 0; }
            if (p) got++;
        } else break;
        first = 0;
    }
    return got;
}
typedef struct { const u8 *s; long i; } str_in;
static int sget(void *x) { str_in *s = x; return s->s[s->i] ? s->s[s->i++] : -1; }
static void sunget(void *x, int c) { str_in *s = x; if (s->i) s->i--; }
long nx_sscan(const char *s, const char *f, nx_va *ap) { str_in si = {(const u8 *)s, 0}; nx_in in = {sget, sunget, &si, 0}; return nx_vscan(&in, f, ap); }

/* ---------- strtod ---------- */
double nx_strtod(const char *s, char **end) {
    const char *p = s; while (isspace((u8)*p)) p++; int neg = 0; if (*p == '-' || *p == '+') neg = *p++ == '-';
    if (!strncasecmp(p, "inf", 3)) { p += 3; if (!strncasecmp(p, "inity", 5)) p += 5; if (end) *end = (char *)p; return neg ? -__builtin_inf() : __builtin_inf(); }
    if (!strncasecmp(p, "nan", 3)) { p += 3; if (end) *end = (char *)p; return __builtin_nan(""); }
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        p += 2; long double v = 0; int any = 0, ex = 0;
        for (; (*p >= '0' && *p <= '9') || (tolower(*p) >= 'a' && tolower(*p) <= 'f'); p++) { v = v * 16 + (*p <= '9' ? *p - '0' : tolower(*p) - 'a' + 10); any = 1; }
        if (*p == '.') { p++; for (; (*p >= '0' && *p <= '9') || (tolower(*p) >= 'a' && tolower(*p) <= 'f'); p++) { v = v * 16 + (*p <= '9' ? *p - '0' : tolower(*p) - 'a' + 10); ex -= 4; any = 1; } }
        if (!any) { if (end) *end = (char *)s; return 0; }
        if (*p == 'p' || *p == 'P') { p++; int en = 0, e2 = 0; if (*p == '-' || *p == '+') en = *p++ == '-'; while (*p >= '0' && *p <= '9') e2 = e2 * 10 + *p++ - '0'; ex += en ? -e2 : e2; }
        while (ex > 0) { v *= 2; ex--; } while (ex < 0) { v /= 2; ex++; }
        if (end) *end = (char *)p; return neg ? -(double)v : (double)v;
    }
    u64 m = 0; int nd = 0, dexp = 0, any = 0;
    for (; *p >= '0' && *p <= '9'; p++) { any = 1; if (nd < 19) { m = m * 10 + *p - '0'; if (m) nd++; } else dexp++; }
    if (*p == '.') { p++; for (; *p >= '0' && *p <= '9'; p++) { any = 1; if (nd < 19) { m = m * 10 + *p - '0'; if (m) nd++; dexp--; } } }
    if (!any) { if (end) *end = (char *)s; return 0; }
    if (*p == 'e' || *p == 'E') { const char *q = p + 1; int en = 0, e = 0; if (*q == '-' || *q == '+') en = *q++ == '-'; if (*q >= '0' && *q <= '9') { while (*q >= '0' && *q <= '9') { if (e < 100000) e = e * 10 + *q - '0'; q++; } dexp += en ? -e : e; p = q; } }
    if (end) *end = (char *)p;
    long double v = m; if (dexp) v = dexp > 0 ? v * p10(dexp) : v / p10(-dexp);
    return neg ? -(double)v : (double)v;
}
