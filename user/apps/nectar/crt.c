/* Nectar: biblioteca de C de Microsoft (msvcrt.dll, msvcr*.dll, ucrtbase.dll y api-ms-win-crt-*.dll), parte 1:
   datos exportados, descriptores (_open...), flujos FILE y printf/scanf. */
#include "nx.h"

static void fret(double d) { __asm__ volatile("movsd %0, %%gs:0x1C08" : : "x"(d)); }   /* double devuelto a 32 bits (st0) */
#define VA64(last) __builtin_ms_va_list v_; __builtin_ms_va_start(v_, last); nx_va A_; va_from64(&A_, v_)
#define VAEND __builtin_ms_va_end(v_)

/* ---------- datos ---------- */
static int c_errno_v, c_doserrno_v, c_fmode_v, c_commode_v, c_mbcurmax_v = 1, c_argc_v, c_adjust_fdiv_v;
static u64 c_argv_v, c_wargv_v, c_environ_v, c_wenviron_v, c_acmdln_v, c_wcmdln_v, c_pctype_v, c_pwctype_v, c_initenv_v;
static u32 c_osver_v = 7601, c_winver_v = 0x601, c_winmajor_v = 6, c_winminor_v = 1;
static double c_huge_v = __builtin_inf();
static u16 ctype_tab[257];   /* _pctype: indice -1 = EOF */
static void ctype_init(void) {
    for (int c = 0; c < 256; c++) { u16 r = 0;
        if (c < 32 || c == 127) r |= 0x20; if (c == ' ' || (c >= 9 && c <= 13)) r |= 0x08; if (c == ' ') r |= 0x40;
        if (c >= '0' && c <= '9') r |= 0x04 | 0x80; if ((c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) r |= 0x80;
        if (c >= 'A' && c <= 'Z') r |= 0x01 | 0x100; if (c >= 'a' && c <= 'z') r |= 0x02 | 0x100;
        if (c > 32 && c < 127 && !(r & (0x04 | 0x100))) r |= 0x10;
        ctype_tab[c + 1] = r; }
    c_pctype_v = (u64)(ctype_tab + 1); c_pwctype_v = c_pctype_v;
}
static int *WINAPI c__errno(void) { return &c_errno_v; }
static int *WINAPI c___doserrno(void) { return &c_doserrno_v; }
static int *WINAPI c___p__fmode(void) { return &c_fmode_v; }
static int *WINAPI c___p__commode(void) { return &c_commode_v; }
static int *WINAPI c___p___argc(void) { return &c_argc_v; }
static u64 *WINAPI c___p___argv(void) { return &c_argv_v; }
static u64 *WINAPI c___p___wargv(void) { return &c_wargv_v; }
static u64 *WINAPI c___p__environ(void) { return &c_environ_v; }
static u64 *WINAPI c___p__wenviron(void) { return &c_wenviron_v; }
static u64 *WINAPI c___p__acmdln(void) { return &c_acmdln_v; }
static u64 *WINAPI c___p__wcmdln(void) { return &c_wcmdln_v; }
static u64 *WINAPI c___p___initenv(void) { return &c_initenv_v; }
static int *WINAPI c___p___mb_cur_max(void) { return &c_mbcurmax_v; }
static int WINAPI c____mb_cur_max_func(void) { return 1; }
static u64 WINAPI c___pctype_func(void) { return c_pctype_v; }
static u64 WINAPI c___pwctype_func(void) { return c_pwctype_v; }
static u32 WINAPI c____lc_codepage_func(void) { return 0; }
static int WINAPI c__set_errno(int e) { c_errno_v = e; return 0; }
static int WINAPI c__get_errno(int *e) { *e = c_errno_v; return 0; }

/* ---------- descriptores ---------- */
#define NFD 64
typedef struct { int used, text, append; HANDLE h; } nx_fd;
static nx_fd fdt[NFD];
static int fd_new(HANDLE h, int text, int app) { for (int i = 3; i < NFD; i++) if (!fdt[i].used) { fdt[i].used = 1; fdt[i].h = h; fdt[i].text = text; fdt[i].append = app; return i; } return -1; }
static nx_fd *fd_get(int fd) { if (fd < 0 || fd >= NFD || !fdt[fd].used) { c_errno_v = 9; return 0; } return &fdt[fd]; }
static long fd_write_raw(nx_fd *f, const u8 *b, long n) { u32 w = 0; if (f->append) k_SetFilePointer(f->h, 0, 0, 2); if (!k_WriteFile(f->h, b, n, &w, 0)) { c_errno_v = 28; return -1; } return w; }
static long fd_write(int fd, const void *buf, long n) {
    nx_fd *f = fd_get(fd); if (!f) return -1; const u8 *b = buf;
    if (!f->text) return fd_write_raw(f, b, n);
    u8 t[1024]; long k = 0, done = 0;
    for (long i = 0; i < n; i++) { if (b[i] == '\n') t[k++] = '\r'; t[k++] = b[i]; if (k >= 1020) { if (fd_write_raw(f, t, k) < 0) return -1; k = 0; } done++; }
    if (k && fd_write_raw(f, t, k) < 0) return -1; return done;
}
static long fd_read(int fd, void *buf, long n) {
    nx_fd *f = fd_get(fd); if (!f) return -1; u32 g = 0; if (!k_ReadFile(f->h, buf, n, &g, 0)) { c_errno_v = 5; return -1; }
    if (f->text) { u8 *b = buf; long k = 0; for (u32 i = 0; i < g; i++) { if (b[i] == '\r' && i + 1 < g && b[i + 1] == '\n') continue; if (b[i] == 0x1A && nx_hget(f->h, HT_CON_IN)) break; b[k++] = b[i]; } return k; }
    return g;
}
static int open_flags(int of, u32 *acc, u32 *disp) {
    int rw = of & 3; *acc = rw == 0 ? 0x80000000u : rw == 1 ? 0x40000000u : 0xC0000000u;
    if ((of & 0x100) && (of & 0x400)) *disp = 1; else if ((of & 0x100) && (of & 0x200)) *disp = 2; else if (of & 0x200) *disp = 5; else if (of & 0x100) *disp = 4; else *disp = 3;
    return !(of & 0x8000) && ((of & 0x4000) || !(c_fmode_v & 0x8000));
}
static int open_u(const char *u, int of) {
    u32 acc, disp; int text = open_flags(of, &acc, &disp);
    HANDLE h = create_file(u, acc, 3, disp, 0); if (h == (HANDLE)-1) { u32 e = nx_getlast(); c_errno_v = e == 2 || e == 3 ? 2 : e == 80 ? 17 : 13; return -1; }
    int fd = fd_new(h, text, (of & 8) != 0); if (fd < 0) { nx_hclose(h); c_errno_v = 24; } return fd;
}
static int WINAPI c__open(const char *n, int of, int pm) { char u[600]; nx_a2u(n, -1, u, 600); return open_u(u, of); }
static int WINAPI c__wopen(const WCHAR *n, int of, int pm) { char u[600]; nx_w2u(n, -1, u, 600); return open_u(u, of); }
static int WINAPI c__sopen(const char *n, int of, int sh, int pm) { return c__open(n, of, pm); }
static int WINAPI c__wsopen(const WCHAR *n, int of, int sh, int pm) { return c__wopen(n, of, pm); }
static int WINAPI c__sopen_s(int *fd, const char *n, int of, int sh, int pm) { *fd = c__open(n, of, pm); return *fd < 0 ? c_errno_v : 0; }
static int WINAPI c__wsopen_s(int *fd, const WCHAR *n, int of, int sh, int pm) { *fd = c__wopen(n, of, pm); return *fd < 0 ? c_errno_v : 0; }
static int WINAPI c__creat(const char *n, int pm) { return c__open(n, 0x301, pm); }
static int WINAPI c__close(int fd) { nx_fd *f = fd_get(fd); if (!f) return -1; if (fd > 2) nx_hclose(f->h); f->used = fd <= 2; return 0; }
static int WINAPI c__read(int fd, void *b, u32 n) { return fd_read(fd, b, n); }
static int WINAPI c__write(int fd, const void *b, u32 n) { return fd_write(fd, b, n); }
static i64 fd_seek(int fd, i64 o, int wh) { nx_fd *f = fd_get(fd); if (!f) return -1; nx_obj *x = nx_hget(f->h, HT_FILE); if (!x || x->fd < 0) { c_errno_v = 29; return -1; } i64 r = z_seek(x->fd, o, wh); if (r < 0) { c_errno_v = 22; return -1; } return r; }
static LONG WINAPI c__lseek(int fd, LONG o, int wh) { return (LONG)fd_seek(fd, o, wh); }
static i64 WINAPI c__lseeki64(int fd, i64 o, int wh) { return fd_seek(fd, o, wh); }
static u64 w__lseeki64(u32 *a) { return fd_seek(a[0], (i64)((u64)a[2] << 32 | a[1]), a[3]); }
static LONG WINAPI c__tell(int fd) { return (LONG)fd_seek(fd, 0, 1); }
static i64 WINAPI c__telli64(int fd) { return fd_seek(fd, 0, 1); }
static int WINAPI c__eof(int fd) { i64 c = fd_seek(fd, 0, 1), e = fd_seek(fd, 0, 2); fd_seek(fd, c, 0); return c >= e; }
static LONG WINAPI c__filelength(int fd) { i64 c = fd_seek(fd, 0, 1), e = fd_seek(fd, 0, 2); fd_seek(fd, c, 0); return (LONG)e; }
static i64 WINAPI c__filelengthi64(int fd) { i64 c = fd_seek(fd, 0, 1), e = fd_seek(fd, 0, 2); fd_seek(fd, c, 0); return e; }
static int WINAPI c__isatty(int fd) { nx_fd *f = fd_get(fd); if (!f) return 0; nx_obj *o = nx_hget(f->h, 0); return o && (o->type == HT_CON_IN || o->type == HT_CON_OUT); }
static int WINAPI c__setmode(int fd, int m) { nx_fd *f = fd_get(fd); if (!f) return -1; int old = f->text ? 0x4000 : 0x8000; f->text = !(m & 0x8000); return old; }
static u64 WINAPI c__get_osfhandle(int fd) { nx_fd *f = fd_get(fd); return f ? f->h : (u64)-1; }
static int WINAPI c__open_osfhandle(u64 h, int fl) { return fd_new(H(h), !(fl & 0x8000), (fl & 8) != 0); }
static int WINAPI c__dup(int fd) { nx_fd *f = fd_get(fd); if (!f) return -1; nx_obj *o = nx_hget(f->h, 0); if (o) o->refs++; return fd_new(f->h, f->text, f->append); }
static int WINAPI c__dup2(int a, int b) { nx_fd *f = fd_get(a); if (!f || b < 0 || b >= NFD) return -1; if (fdt[b].used && b > 2) nx_hclose(fdt[b].h); fdt[b] = *f; nx_obj *o = nx_hget(f->h, 0); if (o) o->refs++; return 0; }
static int WINAPI c__commit(int fd) { z_sync(); return 0; }
static int WINAPI c__chsize(int fd, LONG n) { nx_fd *f = fd_get(fd); if (!f) return -1; i64 c = fd_seek(fd, 0, 1); fd_seek(fd, n, 0); k_SetEndOfFile(f->h); fd_seek(fd, c, 0); return 0; }
static int WINAPI c__locking(int fd, int m, LONG n) { return 0; }

/* ---------- flujos FILE ---------- */
/* Las estructuras FILE que ve el programa estan en _iob (20) y despues en el monton; _cnt vale siempre 0, asi las
   macros getc/putc antiguas llaman a _filbuf/_flsbuf. */
#define NST 128
typedef struct { int used, fd, rd, wr, eof, err, ung, tmp; u8 *rb; int rn, rp; u8 *wb; int wn, wbuf; u8 *pub; volatile int lock; } nx_st;
static nx_st st[NST]; static u8 iob[20 * 48];
#define FSZ (nx_is32 ? 32 : 48)
static nx_st *st_of(u64 p) {
    if (p >= (u64)iob && p < (u64)iob + 20 * (u64)FSZ) { int i = (p - (u64)iob) / FSZ; return st[i].used ? &st[i] : 0; }
    for (int i = 20; i < NST; i++) if (st[i].used && (u64)st[i].pub == p) return &st[i];
    return 0;
}
static u64 st_pub(nx_st *s) { return (u64)s->pub; }
static void pub_fill(nx_st *s) { u8 *p = s->pub; int i = s - st; if (nx_is32) { *(u32 *)(p + 12) = (s->rd ? 1 : 0) | (s->wr ? 2 : 0); *(u32 *)(p + 16) = s->fd; } else { *(u32 *)(p + 24) = (s->rd ? 1 : 0) | (s->wr ? 2 : 0); *(u32 *)(p + 28) = s->fd; } (void)i; }
static nx_st *st_new(int fd, int rd, int wr) {
    for (int i = 3; i < NST; i++) if (!st[i].used) { nx_st *s = &st[i]; memset(s, 0, sizeof *s); s->used = 1; s->fd = fd; s->rd = rd; s->wr = wr; s->ung = -1; s->wbuf = 1;
        s->pub = i < 20 ? iob + i * FSZ : nx_calloc(48); memset(s->pub, 0, FSZ); pub_fill(s); return s; }
    return 0;
}
static void st_init(void) {
    for (int i = 0; i < 3; i++) { nx_st *s = &st[i]; memset(s, 0, sizeof *s); s->used = 1; s->fd = i; s->rd = i == 0; s->wr = i > 0; s->ung = -1; s->pub = iob + i * FSZ; pub_fill(s); }
    for (int i = 0; i < 3; i++) { fdt[i].used = 1; fdt[i].text = 1; fdt[i].h = i == 0 ? nx_hstdin : i == 1 ? nx_hstdout : nx_hstderr; }
}
static int st_flush(nx_st *s) { if (s->wn) { long r = fd_write(s->fd, s->wb, s->wn); s->wn = 0; if (r < 0) { s->err = 1; return -1; } } return 0; }
static long st_write(nx_st *s, const void *b, long n) {
    if (!s || !s->wr) { if (s) s->err = 1; c_errno_v = 9; return -1; }
    if (s->rn) { s->rn = s->rp = 0; }
    if (s->fd <= 2 || !s->wbuf) { long r = fd_write(s->fd, b, n); if (r < 0) s->err = 1; return r; }
    if (!s->wb) s->wb = nx_alloc(4096);
    const u8 *p = b; for (long i = 0; i < n; ) { long k = MIN(n - i, 4096 - s->wn); memcpy(s->wb + s->wn, p + i, k); s->wn += k; i += k; if (s->wn == 4096 && st_flush(s) < 0) return -1; }
    return n;
}
static int st_getc(nx_st *s) {
    if (!s || !s->rd) { if (s) s->err = 1; return -1; }
    if (s->ung >= 0) { int c = s->ung; s->ung = -1; return c; }
    if (s->wn) st_flush(s);
    if (s->rp >= s->rn) { if (s->eof) return -1; if (!s->rb) s->rb = nx_alloc(4096);
        long r = fd_read(s->fd, s->rb, s->fd == 0 ? 1024 : 4096); if (r <= 0) { if (r < 0) s->err = 1; else s->eof = 1; s->rn = s->rp = 0; return -1; } s->rn = r; s->rp = 0; }
    return s->rb[s->rp++];
}
static int st_ungetc(nx_st *s, int c) { if (!s || c < 0) return -1; s->ung = (u8)c; s->eof = 0; return (u8)c; }
static int st_close(nx_st *s) {
    if (!s) return -1; st_flush(s); int r = 0; if (s - st > 2) { r = c__close(s->fd); if (s->pub && s - st >= 20) nx_free(s->pub); s->used = 0; }
    if (s->rb) nx_free(s->rb); if (s->wb) nx_free(s->wb); s->rb = s->wb = 0; return r;
}
void nx_crt_flush(void) { for (int i = 0; i < NST; i++) if (st[i].used) st_flush(&st[i]); }
static u64 WINAPI c___iob_func(void) { return (u64)iob; }
static u64 WINAPI c___acrt_iob_func(u32 i) { return (u64)iob + i * FSZ; }
static nx_st *fopen_u(const char *u, const char *mode) {
    int of = 0, plus = strchr(mode, '+') != 0, bin = strchr(mode, 'b') != 0, txt = strchr(mode, 't') != 0;
    if (mode[0] == 'r') of = plus ? 2 : 0; else if (mode[0] == 'w') of = (plus ? 2 : 1) | 0x100 | 0x200; else if (mode[0] == 'a') of = (plus ? 2 : 1) | 0x100 | 8; else { c_errno_v = 22; return 0; }
    if (strchr(mode, 'x')) of |= 0x400;
    of |= bin ? 0x8000 : txt ? 0x4000 : 0;
    int fd = open_u(u, of); if (fd < 0) return 0;
    nx_st *s = st_new(fd, mode[0] == 'r' || plus, mode[0] != 'r' || plus); if (!s) { c__close(fd); c_errno_v = 24; } return s;
}
static u64 WINAPI c_fopen(const char *n, const char *m) { char u[600]; nx_a2u(n, -1, u, 600); nx_st *s = fopen_u(u, m); nx_log("fopen %s %s: %s", u, m, s ? "bien" : "error"); return s ? st_pub(s) : 0; }
static u64 WINAPI c__wfopen(const WCHAR *n, const WCHAR *m) { char u[600], mm[16]; nx_w2u(n, -1, u, 600); nx_w2u(m, -1, mm, 16); nx_st *s = fopen_u(u, mm); return s ? st_pub(s) : 0; }
static int WINAPI c_fopen_s(u64 *f, const char *n, const char *m) { u64 r = c_fopen(n, m); nx_putp(f, r); return r ? 0 : c_errno_v; }
static int WINAPI c__wfopen_s(u64 *f, const WCHAR *n, const WCHAR *m) { u64 r = c__wfopen(n, m); nx_putp(f, r); return r ? 0 : c_errno_v; }
static u64 WINAPI c__fsopen(const char *n, const char *m, int sh) { return c_fopen(n, m); }
static u64 WINAPI c__wfsopen(const WCHAR *n, const WCHAR *m, int sh) { return c__wfopen(n, m); }
static u64 WINAPI c__fdopen(int fd, const char *m) { if (!fd_get(fd)) return 0; nx_st *s = st_new(fd, m[0] == 'r' || strchr(m, '+'), m[0] != 'r' || strchr(m, '+')); return s ? st_pub(s) : 0; }
static u64 WINAPI c_freopen(const char *n, const char *m, u64 f) { nx_st *s = st_of(f); if (s && s - st > 2) st_close(s); u64 r = c_fopen(n, m); return r; }
static int WINAPI c_fclose(u64 f) { return st_close(st_of(f)); }
static int WINAPI c__fcloseall(void) { int n = 0; for (int i = 3; i < NST; i++) if (st[i].used) { st_close(&st[i]); n++; } return n; }
static int WINAPI c_fflush(u64 f) { if (!f) { nx_crt_flush(); return 0; } return st_flush(st_of(f)); }
static int WINAPI c__flushall(void) { nx_crt_flush(); return 0; }
static u64 WINAPI c_fread(void *b, u64 sz, u64 n, u64 f) {
    if (nx_is32) { sz = (u32)sz; n = (u32)n; } nx_st *s = st_of(f); if (!s || !sz || !n) return 0; u8 *p = b; u64 tot = sz * n, k = 0;
    while (k < tot) { if (s->ung >= 0 || s->rp < s->rn) { int c = st_getc(s); p[k++] = c; continue; }
        nx_fd *fd = fd_get(s->fd); if (fd && !fd->text && tot - k >= 4096) { long r = fd_read(s->fd, p + k, tot - k); if (r <= 0) { if (r < 0) s->err = 1; else s->eof = 1; break; } k += r; continue; }
        int c = st_getc(s); if (c < 0) break; p[k++] = c; }
    return k / sz;
}
static u64 WINAPI c_fwrite(const void *b, u64 sz, u64 n, u64 f) { if (nx_is32) { sz = (u32)sz; n = (u32)n; } if (!sz || !n) return 0; long r = st_write(st_of(f), b, sz * n); return r < 0 ? 0 : (u64)r / sz; }
static int WINAPI c_fgetc(u64 f) { return st_getc(st_of(f)); }
static int WINAPI c_getc(u64 f) { return st_getc(st_of(f)); }
static int WINAPI c__fgetc_nolock(u64 f) { return st_getc(st_of(f)); }
static int WINAPI c_getchar(void) { return st_getc(&st[0]); }
static int WINAPI c_ungetc(int c, u64 f) { return st_ungetc(st_of(f), c); }
static int WINAPI c_fputc(int c, u64 f) { u8 b = c; return st_write(st_of(f), &b, 1) == 1 ? (u8)c : -1; }
static int WINAPI c_putchar(int c) { u8 b = c; return st_write(&st[1], &b, 1) == 1 ? (u8)c : -1; }
static int WINAPI c__filbuf(u64 f) { return st_getc(st_of(f)); }
static int WINAPI c__flsbuf(int c, u64 f) { return c_fputc(c, f); }
static int WINAPI c_fputs(const char *s, u64 f) { long n = strlen(s); return st_write(st_of(f), s, n) == n ? 0 : -1; }
static int WINAPI c_puts(const char *s) { long n = strlen(s); if (st_write(&st[1], s, n) != n) return -1; return st_write(&st[1], "\n", 1) == 1 ? 0 : -1; }
static u64 WINAPI c_fgets(char *b, int n, u64 f) {
    nx_st *s = st_of(f); if (!s || n <= 0) return 0; int k = 0;
    while (k < n - 1) { int c = st_getc(s); if (c < 0) break; b[k++] = c; if (c == '\n') break; }
    if (!k) return 0; b[k] = 0; return (u64)b;
}
static u64 WINAPI c_gets(char *b) { nx_st *s = &st[0]; int k = 0, c; while ((c = st_getc(s)) >= 0 && c != '\n') b[k++] = c; if (c < 0 && !k) return 0; b[k] = 0; return (u64)b; }
static u64 WINAPI c_gets_s(char *b, u64 n) { if (nx_is32) n = (u32)n; nx_st *s = &st[0]; u64 k = 0; int c; while ((c = st_getc(s)) >= 0 && c != '\n') if (k + 1 < n) b[k++] = c; if (c < 0 && !k) return 0; b[k] = 0; return (u64)b; }
static int WINAPI c_fseek(u64 f, LONG o, int wh) { nx_st *s = st_of(f); if (!s) return -1; st_flush(s); if (wh == 1) o -= (s->rn - s->rp) + (s->ung >= 0); s->rn = s->rp = 0; s->ung = -1; s->eof = 0; return fd_seek(s->fd, o, wh) < 0 ? -1 : 0; }
static int WINAPI c__fseeki64(u64 f, i64 o, int wh) { nx_st *s = st_of(f); if (!s) return -1; st_flush(s); if (wh == 1) o -= (s->rn - s->rp) + (s->ung >= 0); s->rn = s->rp = 0; s->ung = -1; s->eof = 0; return fd_seek(s->fd, o, wh) < 0 ? -1 : 0; }
static u64 w__fseeki64(u32 *a) { return (u32)c__fseeki64(a[0], (i64)((u64)a[2] << 32 | a[1]), a[3]); }
static i64 st_tell(nx_st *s) { if (!s) return -1; i64 p = fd_seek(s->fd, 0, 1); if (p < 0) return -1; return p - (s->rn - s->rp) - (s->ung >= 0) + s->wn; }
static LONG WINAPI c_ftell(u64 f) { return (LONG)st_tell(st_of(f)); }
static i64 WINAPI c__ftelli64(u64 f) { return st_tell(st_of(f)); }
static void WINAPI c_rewind(u64 f) { c_fseek(f, 0, 0); nx_st *s = st_of(f); if (s) s->err = 0; }
static int WINAPI c_fgetpos(u64 f, i64 *p) { *p = st_tell(st_of(f)); return *p < 0 ? -1 : 0; }
static int WINAPI c_fsetpos(u64 f, const i64 *p) { return c__fseeki64(f, *p, 0); }
static int WINAPI c_feof(u64 f) { nx_st *s = st_of(f); return s ? s->eof && s->ung < 0 && s->rp >= s->rn : 0; }
static int WINAPI c_ferror(u64 f) { nx_st *s = st_of(f); return s ? s->err : 0; }
static void WINAPI c_clearerr(u64 f) { nx_st *s = st_of(f); if (s) s->err = s->eof = 0; }
static int WINAPI c__fileno(u64 f) { nx_st *s = st_of(f); return s ? s->fd : -1; }
static int WINAPI c_setvbuf(u64 f, char *b, int m, u64 sz) { nx_st *s = st_of(f); if (s) s->wbuf = m != 4; return 0; }
static void WINAPI c_setbuf(u64 f, char *b) { nx_st *s = st_of(f); if (s) s->wbuf = b != 0; }
static void WINAPI c__lock_file(u64 f) { }
static u64 WINAPI c_tmpfile(void) { static int n; char p[64]; snprintf(p, 64, "C:\\windows\\temp\\nx%d.tmp", ++n); ensure_dir("C:\\windows\\temp"); nx_st *s = fopen_u(p, "w+b"); return s ? st_pub(s) : 0; }
static u64 WINAPI c_tmpnam(char *b) { static char t[64]; static int n; snprintf(t, 64, "C:\\windows\\temp\\nx%d.tmp", ++n); if (b) { strcpy(b, t); return (u64)b; } return (u64)t; }
static int WINAPI c__getw(u64 f) { int v = 0; c_fread(&v, 4, 1, f); return v; }
static int WINAPI c__putw(int v, u64 f) { return c_fwrite(&v, 4, 1, f) == 1 ? v : -1; }
static u32 WINAPI c_fputwc(u32 c, u64 f) { nx_st *s = st_of(f); if (s && s->fd <= 2) { u16 w = c; con_write((u8 *)&w, 2, 1); return c; } char b = uni_to_cp(nx_acp, c); return st_write(s, &b, 1) == 1 ? c : 0xFFFF; }
static u32 WINAPI c_putwchar(u32 c) { return c_fputwc(c, (u64)iob + FSZ); }
static int WINAPI c_fputws(const WCHAR *w, u64 f) { for (int i = 0; w[i]; i++) c_fputwc(w[i], f); return 0; }
static int WINAPI c__putws(const WCHAR *w) { c_fputws(w, (u64)iob + FSZ); c_putwchar('\n'); return 0; }
static u32 WINAPI c_fgetwc(u64 f) { int c = st_getc(st_of(f)); return c < 0 ? 0xFFFF : cp_to_uni(nx_acp, c); }
static u32 WINAPI c_getwchar(void) { return c_fgetwc((u64)iob); }
static u64 WINAPI c_fgetws(WCHAR *b, int n, u64 f) { char t[2048]; if (n > 2048) n = 2048; if (!c_fgets(t, n, f)) return 0; int i = 0; for (; t[i]; i++) b[i] = cp_to_uni(nx_acp, t[i]); b[i] = 0; return (u64)b; }
static u32 WINAPI c_ungetwc(u32 c, u64 f) { return st_ungetc(st_of(f), uni_to_cp(nx_acp, c)) < 0 ? 0xFFFF : c; }

/* ---------- printf ---------- */
static long to_stream(nx_st *s, const void *f, int wide, nx_va *a, int legacy) {
    if (!s || !f) { c_errno_v = 22; return -1; }
    nx_out o = {0}; nx_vformat(&o, f, wide, a, legacy); long r = o.total;
    if (wide) { if (s->fd <= 2 && fd_get(s->fd) && nx_hget(fdt[s->fd].h, HT_CON_OUT)) { st_flush(s); con_write(o.b, o.n * 2, 1); }
        else { char *t = nx_alloc(o.n + 1); for (long i = 0; i < o.n; i++) t[i] = uni_to_cp(nx_acp, ((u16 *)o.b)[i]); if (st_write(s, t, o.n) < 0) r = -1; nx_free(t); } }
    else if (o.n && st_write(s, o.b, o.n) < 0) r = -1;
    nx_free(o.b); return r;
}
/* modo: 0 sprintf (sin limite), 1 _snprintf (-1 si no cabe, sin 0 si llena), 2 snprintf C99, 3 _s (vacia si no cabe) */
static long to_buf(void *buf, u64 n, int mode, const void *f, int wide, nx_va *a, int legacy) {
    nx_out o = {0}; nx_vformat(&o, f, wide, a, legacy); long len = o.n, r = len; int cs = wide ? 2 : 1;
    if (mode == 0) { if (buf) { memcpy(buf, o.b, len * cs); memset((u8 *)buf + len * cs, 0, cs); } }
    else if (!buf || !n) { r = mode == 2 ? len : (mode == 1 && len) ? -1 : len; }
    else if ((u64)len < n) { memcpy(buf, o.b, len * cs); memset((u8 *)buf + len * cs, 0, cs); }
    else if (mode == 1) { memcpy(buf, o.b, n * cs); r = (u64)len == n ? len : -1; }
    else if (mode == 2) { memcpy(buf, o.b, (n - 1) * cs); memset((u8 *)buf + (n - 1) * cs, 0, cs); }
    else { memset(buf, 0, cs); r = -1; }
    nx_free(o.b); return r;
}
#define ST1 (&st[1])
static int WINAPI c_printf(const char *f, ...) { VA64(f); long r = to_stream(ST1, f, 0, &A_, 1); VAEND; return r; }
static int WINAPI c_wprintf(const WCHAR *f, ...) { VA64(f); long r = to_stream(ST1, f, 1, &A_, 1); VAEND; return r; }
static int WINAPI c_fprintf(u64 s, const char *f, ...) { VA64(f); long r = to_stream(st_of(s), f, 0, &A_, 1); VAEND; return r; }
static int WINAPI c_fwprintf(u64 s, const WCHAR *f, ...) { VA64(f); long r = to_stream(st_of(s), f, 1, &A_, 1); VAEND; return r; }
static int WINAPI c_sprintf(char *b, const char *f, ...) { VA64(f); long r = to_buf(b, 0, 0, f, 0, &A_, 1); VAEND; return r; }
static int WINAPI c_swprintf(WCHAR *b, const WCHAR *f, ...) { VA64(f); long r = to_buf(b, 0, 0, f, 1, &A_, 1); VAEND; return r; }
static int WINAPI c__swprintf(WCHAR *b, const WCHAR *f, ...) { VA64(f); long r = to_buf(b, 0, 0, f, 1, &A_, 1); VAEND; return r; }
static int WINAPI c__snprintf(char *b, u64 n, const char *f, ...) { VA64(f); long r = to_buf(b, n, 1, f, 0, &A_, 1); VAEND; return r; }
static int WINAPI c_snprintf(char *b, u64 n, const char *f, ...) { VA64(f); long r = to_buf(b, n, 2, f, 0, &A_, 1); VAEND; return r; }
static int WINAPI c__snwprintf(WCHAR *b, u64 n, const WCHAR *f, ...) { VA64(f); long r = to_buf(b, n, 1, f, 1, &A_, 1); VAEND; return r; }
static int WINAPI c_sprintf_s(char *b, u64 n, const char *f, ...) { VA64(f); long r = to_buf(b, n, 3, f, 0, &A_, 1); VAEND; return r; }
static int WINAPI c_swprintf_s(WCHAR *b, u64 n, const WCHAR *f, ...) { VA64(f); long r = to_buf(b, n, 3, f, 1, &A_, 1); VAEND; return r; }
static int WINAPI c__snprintf_s(char *b, u64 n, u64 c, const char *f, ...) { VA64(f); long r = to_buf(b, MIN(n, c == (u64)-1 ? n : c + 1), (i64)c == -1 ? 2 : 3, f, 0, &A_, 1); VAEND; if ((i64)c == -1 && r >= (long)n) r = -1; return r; }
static int WINAPI c__scprintf(const char *f, ...) { VA64(f); long r = to_buf(0, 0, 2, f, 0, &A_, 1); VAEND; return r; }
static int WINAPI c__scwprintf(const WCHAR *f, ...) { VA64(f); long r = to_buf(0, 0, 2, f, 1, &A_, 1); VAEND; return r; }
static int WINAPI c_vprintf(const char *f, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return to_stream(ST1, f, 0, &a, 1); }
static int WINAPI c_vwprintf(const WCHAR *f, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return to_stream(ST1, f, 1, &a, 1); }
static int WINAPI c_vfprintf(u64 s, const char *f, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return to_stream(st_of(s), f, 0, &a, 1); }
static int WINAPI c_vfwprintf(u64 s, const WCHAR *f, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return to_stream(st_of(s), f, 1, &a, 1); }
static int WINAPI c_vsprintf(char *b, const char *f, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return to_buf(b, 0, 0, f, 0, &a, 1); }
static int WINAPI c_vswprintf(WCHAR *b, const WCHAR *f, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return to_buf(b, 0, 0, f, 1, &a, 1); }
static int WINAPI c__vsnprintf(char *b, u64 n, const char *f, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return to_buf(b, n, 1, f, 0, &a, 1); }
static int WINAPI c_vsnprintf(char *b, u64 n, const char *f, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return to_buf(b, n, 2, f, 0, &a, 1); }
static int WINAPI c__vsnwprintf(WCHAR *b, u64 n, const WCHAR *f, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return to_buf(b, n, 1, f, 1, &a, 1); }
static int WINAPI c_vsprintf_s(char *b, u64 n, const char *f, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return to_buf(b, n, 3, f, 0, &a, 1); }
static int WINAPI c__vscprintf(const char *f, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return to_buf(0, 0, 2, f, 0, &a, 1); }
/* ucrt: __stdio_common_*(opciones de 64 bits, ...) */
static int WINAPI c___stdio_common_vfprintf(u64 opt, u64 s, const char *f, u64 loc, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return to_stream(st_of(s), f, 0, &a, 1); }
static int WINAPI c___stdio_common_vfwprintf(u64 opt, u64 s, const WCHAR *f, u64 loc, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return to_stream(st_of(s), f, 1, &a, (opt & 4) != 0); }
static int WINAPI c___stdio_common_vsprintf(u64 opt, char *b, u64 n, const char *f, u64 loc, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return to_buf(b, n, (opt & 2) ? 2 : 1, f, 0, &a, 1); }
static int WINAPI c___stdio_common_vswprintf(u64 opt, WCHAR *b, u64 n, const WCHAR *f, u64 loc, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return to_buf(b, n, (opt & 2) ? 2 : 1, f, 1, &a, (opt & 4) != 0); }
static int WINAPI c___stdio_common_vsprintf_s(u64 opt, char *b, u64 n, const char *f, u64 loc, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return to_buf(b, n, 3, f, 0, &a, 1); }
static int WINAPI c___stdio_common_vsnprintf_s(u64 opt, char *b, u64 n, u64 c, const char *f, u64 loc, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return to_buf(b, (i64)c == -1 ? n : MIN(n, c + 1), (i64)c == -1 ? 2 : 3, f, 0, &a, 1); }
/* versiones de 32 bits: a[] son los argumentos en la pila */
#define P(i) ((void *)(u64)a[i])
static u64 w_printf(u32 *a) { nx_va x; va_from32(&x, a + 1); return to_stream(ST1, P(0), 0, &x, 1); }
static u64 w_wprintf(u32 *a) { nx_va x; va_from32(&x, a + 1); return to_stream(ST1, P(0), 1, &x, 1); }
static u64 w_fprintf(u32 *a) { nx_va x; va_from32(&x, a + 2); return to_stream(st_of(a[0]), P(1), 0, &x, 1); }
static u64 w_fwprintf(u32 *a) { nx_va x; va_from32(&x, a + 2); return to_stream(st_of(a[0]), P(1), 1, &x, 1); }
static u64 w_sprintf(u32 *a) { nx_va x; va_from32(&x, a + 2); return to_buf(P(0), 0, 0, P(1), 0, &x, 1); }
static u64 w_swprintf(u32 *a) { nx_va x; va_from32(&x, a + 2); return to_buf(P(0), 0, 0, P(1), 1, &x, 1); }
static u64 w__snprintf(u32 *a) { nx_va x; va_from32(&x, a + 3); return to_buf(P(0), a[1], 1, P(2), 0, &x, 1); }
static u64 w_snprintf(u32 *a) { nx_va x; va_from32(&x, a + 3); return to_buf(P(0), a[1], 2, P(2), 0, &x, 1); }
static u64 w__snwprintf(u32 *a) { nx_va x; va_from32(&x, a + 3); return to_buf(P(0), a[1], 1, P(2), 1, &x, 1); }
static u64 w_sprintf_s(u32 *a) { nx_va x; va_from32(&x, a + 3); return to_buf(P(0), a[1], 3, P(2), 0, &x, 1); }
static u64 w_swprintf_s(u32 *a) { nx_va x; va_from32(&x, a + 3); return to_buf(P(0), a[1], 3, P(2), 1, &x, 1); }
static u64 w__snprintf_s(u32 *a) { nx_va x; va_from32(&x, a + 4); i32 c = a[2]; return to_buf(P(0), c == -1 ? a[1] : MIN(a[1], (u32)c + 1), c == -1 ? 2 : 3, P(3), 0, &x, 1); }
static u64 w__scprintf(u32 *a) { nx_va x; va_from32(&x, a + 1); return to_buf(0, 0, 2, P(0), 0, &x, 1); }
static u64 w_vprintf(u32 *a) { nx_va x; va_from32(&x, P(1)); return to_stream(ST1, P(0), 0, &x, 1); }
static u64 w_vwprintf(u32 *a) { nx_va x; va_from32(&x, P(1)); return to_stream(ST1, P(0), 1, &x, 1); }
static u64 w_vfprintf(u32 *a) { nx_va x; va_from32(&x, P(2)); return to_stream(st_of(a[0]), P(1), 0, &x, 1); }
static u64 w_vfwprintf(u32 *a) { nx_va x; va_from32(&x, P(2)); return to_stream(st_of(a[0]), P(1), 1, &x, 1); }
static u64 w_vsprintf(u32 *a) { nx_va x; va_from32(&x, P(2)); return to_buf(P(0), 0, 0, P(1), 0, &x, 1); }
static u64 w_vswprintf(u32 *a) { nx_va x; va_from32(&x, P(2)); return to_buf(P(0), 0, 0, P(1), 1, &x, 1); }
static u64 w__vsnprintf(u32 *a) { nx_va x; va_from32(&x, P(3)); return to_buf(P(0), a[1], 1, P(2), 0, &x, 1); }
static u64 w_vsnprintf(u32 *a) { nx_va x; va_from32(&x, P(3)); return to_buf(P(0), a[1], 2, P(2), 0, &x, 1); }
static u64 w__vsnwprintf(u32 *a) { nx_va x; va_from32(&x, P(3)); return to_buf(P(0), a[1], 1, P(2), 1, &x, 1); }
static u64 w_vsprintf_s(u32 *a) { nx_va x; va_from32(&x, P(3)); return to_buf(P(0), a[1], 3, P(2), 0, &x, 1); }
static u64 w__vscprintf(u32 *a) { nx_va x; va_from32(&x, P(1)); return to_buf(0, 0, 2, P(0), 0, &x, 1); }
/* ucrt en 32 bits: las opciones ocupan dos casillas (a[0], a[1]) */
static u64 w___stdio_common_vfprintf(u32 *a) { nx_va x; va_from32(&x, P(5)); return to_stream(st_of(a[2]), P(3), 0, &x, 1); }
static u64 w___stdio_common_vfwprintf(u32 *a) { nx_va x; va_from32(&x, P(5)); return to_stream(st_of(a[2]), P(3), 1, &x, (a[0] & 4) != 0); }
static u64 w___stdio_common_vsprintf(u32 *a) { nx_va x; va_from32(&x, P(6)); return to_buf(P(2), a[3], (a[0] & 2) ? 2 : 1, P(4), 0, &x, 1); }
static u64 w___stdio_common_vswprintf(u32 *a) { nx_va x; va_from32(&x, P(6)); return to_buf(P(2), a[3], (a[0] & 2) ? 2 : 1, P(4), 1, &x, (a[0] & 4) != 0); }
static u64 w___stdio_common_vsprintf_s(u32 *a) { nx_va x; va_from32(&x, P(6)); return to_buf(P(2), a[3], 3, P(4), 0, &x, 1); }
static u64 w___stdio_common_vsnprintf_s(u32 *a) { nx_va x; va_from32(&x, P(7)); i32 c = a[4]; return to_buf(P(2), c == -1 ? a[3] : MIN(a[3], (u32)c + 1), c == -1 ? 2 : 3, P(5), 0, &x, 1); }

/* ---------- scanf ---------- */
static int sti_get(void *x) { return st_getc(x); }
static void sti_unget(void *x, int c) { st_ungetc(x, c); }
static long scan_stream(nx_st *s, const char *f, nx_va *a) { if (!s) return -1; nx_in in = {sti_get, sti_unget, s, 0}; return nx_vscan(&in, f, a); }
static int WINAPI c_sscanf(const char *s, const char *f, ...) { VA64(f); long r = nx_sscan(s, f, &A_); VAEND; return r; }
static int WINAPI c_scanf(const char *f, ...) { VA64(f); long r = scan_stream(&st[0], f, &A_); VAEND; return r; }
static int WINAPI c_fscanf(u64 s, const char *f, ...) { VA64(f); long r = scan_stream(st_of(s), f, &A_); VAEND; return r; }
static int WINAPI c_vsscanf(const char *s, const char *f, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return nx_sscan(s, f, &a); }
static int WINAPI c___stdio_common_vsscanf(u64 opt, const char *s, u64 n, const char *f, u64 loc, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return nx_sscan(s, f, &a); }
static int WINAPI c___stdio_common_vfscanf(u64 opt, u64 s, const char *f, u64 loc, __builtin_ms_va_list v) { nx_va a; va_from64(&a, v); return scan_stream(st_of(s), f, &a); }
static u64 w_sscanf(u32 *a) { nx_va x; va_from32(&x, a + 2); return nx_sscan(P(0), P(1), &x); }
static u64 w_scanf(u32 *a) { nx_va x; va_from32(&x, a + 1); return scan_stream(&st[0], P(0), &x); }
static u64 w_fscanf(u32 *a) { nx_va x; va_from32(&x, a + 2); return scan_stream(st_of(a[0]), P(1), &x); }
static u64 w_vsscanf(u32 *a) { nx_va x; va_from32(&x, P(2)); return nx_sscan(P(0), P(1), &x); }
static u64 w___stdio_common_vsscanf(u32 *a) { nx_va x; va_from32(&x, P(6)); return nx_sscan(P(2), P(4), &x); }
static u64 w___stdio_common_vfscanf(u32 *a) { nx_va x; va_from32(&x, P(5)); return scan_stream(st_of(a[2]), P(3), &x); }
