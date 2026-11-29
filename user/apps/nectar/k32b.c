/* Nectar: kernel32 (2): archivos, consola, sincronizacion, hora, textos, configuracion regional e INI. */
#include "nx.h"

/* ---------- archivos ---------- */
static u32 werr(int e) { return e == -2 ? 2 : e == -20 ? 3 : e == -13 || e == -21 ? 5 : e == -17 ? 80 : e == -28 ? 112 : e == -30 ? 19 : e == -39 ? 145 : 31; }
static int dir_exists(const char *z) { zdirent d; return !z_stat(z, &d) && d.is_dir; }
static void parent_of(const char *z, char *o, int cap) { strncpy0(o, z, cap); char *s = strrchr(o, '/'); if (s && s != o) *s = 0; else strcpy(o, "/"); }
static HANDLE create_file(const char *u, u32 acc, u32 share, u32 disp, u32 attrs) {
    if (!strcasecmp(u, "CONIN$")) return nx_hstdin; if (!strcasecmp(u, "CONOUT$")) return nx_hstdout;
    if (!strcasecmp(u, "NUL") || !strcasecmp(u, "\\\\.\\NUL")) { HANDLE h = nx_hnew(HT_FILE, 0); nx_hget(h, 0)->fd = -2; return h; }
    char z[320]; nx_path(u, z, 320); zdirent d; int ex = !z_stat(z, &d);
    if (ex && d.is_dir) { if (attrs & 0x02000000) { HANDLE h = nx_hnew(HT_FILE, 0); nx_obj *o = nx_hget(h, 0); o->fd = -3; o->name = nx_strdup(z); return h; } nx_setlast(5); return (HANDLE)-1; }
    int fl = 0;
    if (acc & (0x80000000u | 0x10000000u | 1 | 0x20000)) fl |= O_READ;
    if (acc & (0x40000000u | 0x10000000u | 2 | 4 | 0x100)) fl |= O_WRITE;
    if (!fl) fl = O_READ;
    switch (disp) {
    case 1: if (ex) { nx_setlast(80); return (HANDLE)-1; } fl |= O_CREATE | O_WRITE; break;
    case 2: fl |= O_CREATE | O_TRUNC | O_WRITE; break;
    case 3: if (!ex) { char p[320]; parent_of(z, p, 320); nx_setlast(dir_exists(p) ? 2 : 3); return (HANDLE)-1; } break;
    case 4: fl |= O_CREATE; break;
    case 5: if (!ex) { nx_setlast(2); return (HANDLE)-1; } fl |= O_TRUNC | O_WRITE; break;
    default: nx_setlast(87); return (HANDLE)-1;
    }
    int fd = z_open(z, fl);
    if (fd < 0) { nx_setlast(werr(fd)); nx_log("CreateFile %s: error %d", z, fd); return (HANDLE)-1; }
    HANDLE h = nx_hnew(HT_FILE, 0); nx_obj *o = nx_hget(h, 0); o->fd = fd; o->name = nx_strdup(z); o->b = fl;
    nx_setlast((disp == 2 || disp == 4) && ex ? 183 : 0);
    return h;
}
static HANDLE WINAPI k_CreateFileA(const char *n, u32 acc, u32 sh, void *sec, u32 disp, u32 fl, HANDLE tpl) { char u[600]; nx_a2u(n, -1, u, 600); return create_file(u, acc, sh, disp, fl); }
static HANDLE WINAPI k_CreateFileW(const WCHAR *n, u32 acc, u32 sh, void *sec, u32 disp, u32 fl, HANDLE tpl) { char u[600]; nx_w2u(n, -1, u, 600); return create_file(u, acc, sh, disp, fl); }
static HANDLE WINAPI k_CreateFile2(const WCHAR *n, u32 acc, u32 sh, u32 disp, void *p) { char u[600]; nx_w2u(n, -1, u, 600); return create_file(u, acc, sh, disp, 0); }
static BOOL WINAPI k_EnumSystemLocalesW(u64 cb, u32 f) { return 1; }
static u32 WINAPI k_GetCurrentProcessorNumber(void) { return 0; }
static BOOL WINAPI k_ReadFile(HANDLE h, void *b, u32 n, u32 *got, void *ovl) {
    nx_obj *o = nx_hget(h, 0); if (got) *got = 0; if (!o) { nx_setlast(6); return 0; }
    if (o->type == HT_CON_IN) { long r = con_read(b, n, 0); if (got) *got = r; return 1; }
    if (o->type != HT_FILE) { nx_setlast(6); return 0; } if (o->fd < 0) return 1;
    long r = z_read(o->fd, b, n); if (r < 0) { nx_setlast(werr(r)); return 0; } if (got) *got = r; return 1;
}
static BOOL WINAPI k_WriteFile(HANDLE h, const void *b, u32 n, u32 *put, void *ovl) {
    nx_obj *o = nx_hget(h, 0); if (put) *put = 0; if (!o) { nx_setlast(6); return 0; }
    if (o->type == HT_CON_OUT) { con_write(b, n, 0); if (put) *put = n; return 1; }
    if (o->type != HT_FILE) { nx_setlast(6); return 0; } if (o->fd < 0) { if (put) *put = n; return 1; }
    long r = z_write(o->fd, b, n); if (r < 0) { nx_setlast(werr(r)); return 0; } if (put) *put = r; return 1;
}
static i64 fseek_h(nx_obj *o, i64 off, int wh) { return z_seek(o->fd, off, wh); }
static u32 WINAPI k_SetFilePointer(HANDLE h, i32 lo, i32 *hi, u32 wh) {
    nx_obj *o = nx_hget(h, HT_FILE); if (!o || o->fd < 0) { nx_setlast(6); return 0xFFFFFFFF; }
    i64 off = hi ? ((i64)*hi << 32 | (u32)lo) : lo; i64 r = fseek_h(o, off, wh);
    if (r < 0) { nx_setlast(131); return 0xFFFFFFFF; } if (hi) *hi = (i32)(r >> 32); nx_setlast(0); return (u32)r;
}
static BOOL WINAPI k_SetFilePointerEx(HANDLE h, i64 off, i64 *np, u32 wh) {
    nx_obj *o = nx_hget(h, HT_FILE); if (!o || o->fd < 0) { nx_setlast(6); return 0; }
    i64 r = fseek_h(o, off, wh); if (r < 0) { nx_setlast(131); return 0; } if (np) *np = r; return 1;
}
static u64 w_SetFilePointerEx(u32 *a) { return k_SetFilePointerEx(a[0], (i64)((u64)a[2] << 32 | a[1]), (i64 *)(u64)a[3], a[4]); }
static i64 file_size(nx_obj *o) { i64 c = z_seek(o->fd, 0, 1), e = z_seek(o->fd, 0, 2); z_seek(o->fd, c, 0); return e; }
static u32 WINAPI k_GetFileSize(HANDLE h, u32 *hi) {
    nx_obj *o = nx_hget(h, HT_FILE); if (!o || o->fd < 0) { if (hi) *hi = 0; return o ? 0 : 0xFFFFFFFF; }
    i64 s = file_size(o); if (hi) *hi = (u32)(s >> 32); return (u32)s;
}
static BOOL WINAPI k_GetFileSizeEx(HANDLE h, i64 *s) { nx_obj *o = nx_hget(h, HT_FILE); if (!o) { nx_setlast(6); return 0; } *s = o->fd >= 0 ? file_size(o) : 0; return 1; }
static BOOL WINAPI k_SetEndOfFile(HANDLE h) {
    nx_obj *o = nx_hget(h, HT_FILE); if (!o || o->fd < 0) { nx_setlast(6); return 0; }
    i64 pos = z_seek(o->fd, 0, 1), sz = file_size(o); if (pos >= sz) return 1;
    if (pos > (64 << 20)) { nx_setlast(112); return 0; }
    u8 *keep = pos ? nx_alloc(pos) : 0; if (pos) { z_seek(o->fd, 0, 0); z_read(o->fd, keep, pos); }
    z_close(o->fd); o->fd = z_open(o->name, O_READ | O_WRITE | O_TRUNC); if (o->fd < 0) { nx_free(keep); nx_setlast(5); return 0; }
    if (pos) { z_write(o->fd, keep, pos); nx_free(keep); } return 1;
}
static BOOL WINAPI k_FlushFileBuffers(HANDLE h) { z_sync(); return 1; }
static u32 WINAPI k_GetFileType(HANDLE h) { nx_obj *o = nx_hget(h, 0); if (!o) { nx_setlast(6); return 0; } return o->type == HT_FILE ? (o->fd == -2 ? 2 : 1) : (o->type == HT_CON_IN || o->type == HT_CON_OUT) ? 2 : 0; }
static void put_ft(u8 *p, u64 ft) { memcpy(p, &ft, 8); }
static u64 file_ft(void) { static u64 t; if (!t) t = nx_now_ft(); return t; }   /* ZunzunOS no guarda la fecha: una fija */
static BOOL WINAPI k_GetFileTime(HANDLE h, u64 *c, u64 *a, u64 *w) { u64 t = file_ft(); if (c) *c = t; if (a) *a = t; if (w) *w = t; return 1; }
static BOOL WINAPI k_SetFileTime(HANDLE h, void *c, void *a, void *w) { return 1; }
static BOOL WINAPI k_GetFileInformationByHandle(HANDLE h, u8 *p) {
    nx_obj *o = nx_hget(h, HT_FILE); if (!o) { nx_setlast(6); return 0; } memset(p, 0, 52);
    *(u32 *)p = o->fd == -3 ? 0x10 : 0x20; u64 t = file_ft(); put_ft(p + 4, t); put_ft(p + 12, t); put_ft(p + 20, t); *(u32 *)(p + 28) = 0x5A554E5A;
    i64 s = o->fd >= 0 ? file_size(o) : 0; *(u32 *)(p + 32) = s >> 32; *(u32 *)(p + 36) = (u32)s; *(u32 *)(p + 40) = 1; *(u32 *)(p + 48) = (u32)h; return 1;
}
static u32 attrs_of(const char *u) {
    char z[320]; nx_path(u, z, 320); zdirent d; if (z_stat(z, &d)) { char p[320]; parent_of(z, p, 320); nx_setlast(dir_exists(p) ? 2 : 3); return 0xFFFFFFFF; }
    return d.is_dir ? 0x10 : 0x20;
}
static u32 WINAPI k_GetFileAttributesA(const char *n) { char u[600]; nx_a2u(n, -1, u, 600); return attrs_of(u); }
static u32 WINAPI k_GetFileAttributesW(const WCHAR *n) { char u[600]; nx_w2u(n, -1, u, 600); return attrs_of(u); }
static BOOL attrs_ex(const char *u, u8 *p) {
    char z[320]; nx_path(u, z, 320); zdirent d; if (z_stat(z, &d)) { nx_setlast(2); return 0; }
    *(u32 *)p = d.is_dir ? 0x10 : 0x20; u64 t = file_ft(); put_ft(p + 4, t); put_ft(p + 12, t); put_ft(p + 20, t); *(u32 *)(p + 28) = d.size >> 32; *(u32 *)(p + 32) = (u32)d.size; return 1;
}
static BOOL WINAPI k_GetFileAttributesExA(const char *n, int lvl, u8 *p) { char u[600]; nx_a2u(n, -1, u, 600); return attrs_ex(u, p); }
static BOOL WINAPI k_GetFileAttributesExW(const WCHAR *n, int lvl, u8 *p) { char u[600]; nx_w2u(n, -1, u, 600); return attrs_ex(u, p); }
static BOOL WINAPI k_SetFileAttributesA(const char *n, u32 a) { return 1; }
static BOOL zop(int r) { if (r < 0) { nx_setlast(werr(r)); return 0; } z_sync(); return 1; }
static BOOL del_file(const char *u) { char z[320]; nx_path(u, z, 320); zdirent d; if (z_stat(z, &d)) { nx_setlast(2); return 0; } if (d.is_dir) { nx_setlast(5); return 0; } return zop(z_unlink(z)); }
static BOOL WINAPI k_DeleteFileA(const char *n) { char u[600]; nx_a2u(n, -1, u, 600); return del_file(u); }
static BOOL WINAPI k_DeleteFileW(const WCHAR *n) { char u[600]; nx_w2u(n, -1, u, 600); return del_file(u); }
static BOOL mk_dir(const char *u) { char z[320]; nx_path(u, z, 320); if (dir_exists(z)) { nx_setlast(183); return 0; } return zop(z_mkdir(z)); }
static BOOL WINAPI k_CreateDirectoryA(const char *n, void *s) { char u[600]; nx_a2u(n, -1, u, 600); return mk_dir(u); }
static BOOL WINAPI k_CreateDirectoryW(const WCHAR *n, void *s) { char u[600]; nx_w2u(n, -1, u, 600); return mk_dir(u); }
static BOOL rm_dir(const char *u) { char z[320]; nx_path(u, z, 320); if (!dir_exists(z)) { nx_setlast(3); return 0; } return zop(z_unlink(z)); }
static BOOL WINAPI k_RemoveDirectoryA(const char *n) { char u[600]; nx_a2u(n, -1, u, 600); return rm_dir(u); }
static BOOL WINAPI k_RemoveDirectoryW(const WCHAR *n) { char u[600]; nx_w2u(n, -1, u, 600); return rm_dir(u); }
static BOOL move_file(const char *a, const char *b, u32 fl) {
    char za[320], zb[320]; nx_path(a, za, 320); nx_path(b, zb, 320); zdirent d;
    if (!z_stat(zb, &d)) { if (!(fl & 1)) { nx_setlast(183); return 0; } z_unlink(zb); }
    return zop(z_rename(za, zb));
}
static BOOL WINAPI k_MoveFileA(const char *a, const char *b) { char x[600], y[600]; nx_a2u(a, -1, x, 600); nx_a2u(b, -1, y, 600); return move_file(x, y, 0); }
static BOOL WINAPI k_MoveFileW(const WCHAR *a, const WCHAR *b) { char x[600], y[600]; nx_w2u(a, -1, x, 600); nx_w2u(b, -1, y, 600); return move_file(x, y, 0); }
static BOOL WINAPI k_MoveFileExA(const char *a, const char *b, u32 f) { char x[600], y[600]; nx_a2u(a, -1, x, 600); if (!b) return del_file(x); nx_a2u(b, -1, y, 600); return move_file(x, y, f); }
static BOOL WINAPI k_MoveFileExW(const WCHAR *a, const WCHAR *b, u32 f) { char x[600], y[600]; nx_w2u(a, -1, x, 600); if (!b) return del_file(x); nx_w2u(b, -1, y, 600); return move_file(x, y, f); }
static BOOL copy_file(const char *a, const char *b, int failex) {
    char za[320], zb[320]; nx_path(a, za, 320); nx_path(b, zb, 320); zdirent d;
    if (failex && !z_stat(zb, &d)) { nx_setlast(80); return 0; }
    long n; char *t = z_readfile(za, &n); if (!t) { nx_setlast(2); return 0; } int r = z_writefile(zb, t, n); free(t); return zop(r);
}
static BOOL WINAPI k_CopyFileA(const char *a, const char *b, BOOL f) { char x[600], y[600]; nx_a2u(a, -1, x, 600); nx_a2u(b, -1, y, 600); return copy_file(x, y, f); }
static BOOL WINAPI k_CopyFileW(const WCHAR *a, const WCHAR *b, BOOL f) { char x[600], y[600]; nx_w2u(a, -1, x, 600); nx_w2u(b, -1, y, 600); return copy_file(x, y, f); }
/* FindFirstFile: comodines * y ? sin distinguir mayusculas */
static int wild(const char *p, const char *s) {
    if (!strcmp(p, "*.*") || !strcmp(p, "*")) return 1;
    while (*p) { if (*p == '*') { p++; if (!*p) return 1; for (; *s; s++) if (wild(p, s)) return 1; return wild(p, s); }
        if (!*s) return !strcmp(p, ".") || !strcmp(p, "*"); if (*p != '?' && tolower(*p) != tolower(*s)) return 0; p++; s++; }
    return !*s;
}
typedef struct { char dir[320], pat[128]; int i, dots; } nx_find;
static int find_next(nx_find *f, u8 *out, int wide) {
    for (;;) {
        zdirent d; const char *name;
        if (f->dots < 2 && strcmp(f->dir, "/")) { name = f->dots ? ".." : "."; f->dots++; d.is_dir = 1; d.size = 0; }
        else { f->dots = 2; if (z_readdir(f->dir, f->i++, &d)) return 0; name = d.name; }
        if (!wild(f->pat, name)) continue;
        memset(out, 0, wide ? 592 : 320); *(u32 *)out = d.is_dir ? 0x10 : 0x20; u64 t = file_ft(); put_ft(out + 4, t); put_ft(out + 12, t); put_ft(out + 20, t);
        *(u32 *)(out + 28) = d.size >> 32; *(u32 *)(out + 32) = (u32)d.size;
        if (wide) nx_u2w(name, (WCHAR *)(out + 44), 260); else nx_u2a(name, (char *)(out + 44), 260);
        return 1;
    }
}
static HANDLE find_first(const char *u, u8 *out, int wide) {
    char z[320]; nx_path(u, z, 320); nx_find *f = nx_calloc(sizeof *f);
    char *s = strrchr(z, '/'); if (!s) { nx_free(f); nx_setlast(3); return (HANDLE)-1; }
    strncpy0(f->pat, s + 1, 128); if (s == z) strcpy(f->dir, "/"); else { *s = 0; strncpy0(f->dir, z, 320); }
    if (!f->pat[0]) strcpy(f->pat, "*");
    if (!dir_exists(f->dir)) { nx_free(f); nx_setlast(3); return (HANDLE)-1; }
    if (!find_next(f, out, wide)) { nx_free(f); nx_setlast(2); return (HANDLE)-1; }
    return nx_hnew(HT_FIND, f);
}
static HANDLE WINAPI k_FindFirstFileA(const char *n, u8 *o) { char u[600]; nx_a2u(n, -1, u, 600); return find_first(u, o, 0); }
static HANDLE WINAPI k_FindFirstFileW(const WCHAR *n, u8 *o) { char u[600]; nx_w2u(n, -1, u, 600); return find_first(u, o, 1); }
static HANDLE WINAPI k_FindFirstFileExA(const char *n, int l, u8 *o, int s, void *f, u32 fl) { return k_FindFirstFileA(n, o); }
static HANDLE WINAPI k_FindFirstFileExW(const WCHAR *n, int l, u8 *o, int s, void *f, u32 fl) { return k_FindFirstFileW(n, o); }
static BOOL WINAPI k_FindNextFileA(HANDLE h, u8 *o) { nx_obj *x = nx_hget(h, HT_FIND); if (!x) { nx_setlast(6); return 0; } if (!find_next(x->p, o, 0)) { nx_setlast(18); return 0; } return 1; }
static BOOL WINAPI k_FindNextFileW(HANDLE h, u8 *o) { nx_obj *x = nx_hget(h, HT_FIND); if (!x) { nx_setlast(6); return 0; } if (!find_next(x->p, o, 1)) { nx_setlast(18); return 0; } return 1; }
static BOOL WINAPI k_FindClose(HANDLE h) { return nx_hclose(h); }
static u32 WINAPI k_GetCurrentDirectoryA(u32 n, char *b) { u32 r = ret_str(nx_cdir, b, n, 0); return r; }
static u32 WINAPI k_GetCurrentDirectoryW(u32 n, WCHAR *b) { return ret_str(nx_cdir, b, n, 1); }
static BOOL set_cdir(const char *u) { char z[320]; nx_path(u, z, 320); if (!dir_exists(z)) { nx_setlast(3); return 0; } nx_winpath(z, nx_cdir, 300); return 1; }
static BOOL WINAPI k_SetCurrentDirectoryA(const char *n) { char u[600]; nx_a2u(n, -1, u, 600); return set_cdir(u); }
static BOOL WINAPI k_SetCurrentDirectoryW(const WCHAR *n) { char u[600]; nx_w2u(n, -1, u, 600); return set_cdir(u); }
static u32 full_path(const char *u, void *b, u32 n, u64 *part, int wide) {
    char z[320], w[320]; nx_path(u, z, 320); nx_winpath(z, w, 320);
    int l = strlen(u); if (l && (u[l - 1] == '\\' || u[l - 1] == '/') && strlen(w) > 3) strcat(w, "\\");
    u32 r = ret_str(w, b, n, wide);
    if (part && r < n) { int k = 0, last = -1; if (wide) { WCHAR *x = b; for (; x[k]; k++) if (x[k] == '\\') last = k; nx_putp(part, last >= 0 && x[last + 1] ? (u64)(x + last + 1) : 0); }
        else { char *x = b; for (; x[k]; k++) if (x[k] == '\\') last = k; nx_putp(part, last >= 0 && x[last + 1] ? (u64)(x + last + 1) : 0); } }
    return r;
}
static u32 WINAPI k_GetFullPathNameA(const char *s, u32 n, char *b, u64 *p) { char u[600]; nx_a2u(s, -1, u, 600); return full_path(u, b, n, p, 0); }
static u32 WINAPI k_GetFullPathNameW(const WCHAR *s, u32 n, WCHAR *b, u64 *p) { char u[600]; nx_w2u(s, -1, u, 600); return full_path(u, b, n, p, 1); }
static u32 WINAPI k_GetLongPathNameA(const char *s, char *b, u32 n) { char u[600]; nx_a2u(s, -1, u, 600); return ret_str(u, b, n, 0); }
static u32 WINAPI k_GetLongPathNameW(const WCHAR *s, WCHAR *b, u32 n) { char u[600]; nx_w2u(s, -1, u, 600); return ret_str(u, b, n, 1); }
static void ensure_dir(const char *win) { char z[320]; nx_path(win, z, 320); char t[320]; strncpy0(t, z, 320); for (char *p = t + 1; *p; p++) if (*p == '/') { *p = 0; if (!dir_exists(t)) z_mkdir(t); *p = '/'; } if (!dir_exists(t)) z_mkdir(t); }
static u32 WINAPI k_GetTempPathA(u32 n, char *b) { ensure_dir("C:\\windows\\temp"); return ret_str("C:\\windows\\temp\\", b, n, 0); }
static u32 WINAPI k_GetTempPathW(u32 n, WCHAR *b) { ensure_dir("C:\\windows\\temp"); return ret_str("C:\\windows\\temp\\", b, n, 1); }
static u32 temp_name(const char *dir, const char *pre, u32 uniq, void *out, int wide) {
    static u32 ctr; char p[320], z[320]; zdirent d; u32 v = uniq;
    for (int i = 0; i < 65535; i++) { if (!uniq) v = ((z_ms() + ++ctr) & 0xFFFF) ? ((z_ms() + ctr) & 0xFFFF) : 1;
        int l = strlen(dir); snprintf(p, 320, "%s%s%.3s%X.tmp", dir, l && dir[l - 1] == '\\' ? "" : "\\", pre ? pre : "", v); nx_path(p, z, 320);
        if (uniq || z_stat(z, &d)) break; }
    if (!uniq) { int fd = z_open(z, O_CREATE | O_WRITE); if (fd >= 0) z_close(fd); }
    if (wide) nx_u2w(p, out, 260); else nx_u2a(p, out, 260); return v;
}
static u32 WINAPI k_GetTempFileNameA(const char *d, const char *p, u32 u, char *o) { char a[300], b[40]; nx_a2u(d, -1, a, 300); nx_a2u(p, -1, b, 40); return temp_name(a, b, u, o, 0); }
static u32 WINAPI k_GetTempFileNameW(const WCHAR *d, const WCHAR *p, u32 u, WCHAR *o) { char a[300], b[40]; nx_w2u(d, -1, a, 300); nx_w2u(p, -1, b, 40); return temp_name(a, b, u, o, 1); }
static u32 WINAPI k_GetWindowsDirectoryA(char *b, u32 n) { return ret_str("C:\\windows", b, n, 0); }
static u32 WINAPI k_GetWindowsDirectoryW(WCHAR *b, u32 n) { return ret_str("C:\\windows", b, n, 1); }
static u32 WINAPI k_GetSystemDirectoryA(char *b, u32 n) { return ret_str("C:\\windows\\system32", b, n, 0); }
static u32 WINAPI k_GetSystemDirectoryW(WCHAR *b, u32 n) { return ret_str("C:\\windows\\system32", b, n, 1); }
static u32 drive_type(const char *u) { if (!u) return 3; int c = toupper(u[0]); return (c == 'C' || c == 'Z') ? 3 : 1; }
static u32 WINAPI k_GetDriveTypeA(const char *r) { char u[64]; nx_a2u(r, -1, u, 64); return drive_type(r ? u : 0); }
static u32 WINAPI k_GetDriveTypeW(const WCHAR *r) { char u[64]; nx_w2u(r, -1, u, 64); return drive_type(r ? u : 0); }
static u32 WINAPI k_GetLogicalDrives(void) { return 1 << 2 | 1 << 25; }
static u32 WINAPI k_GetLogicalDriveStringsA(u32 n, char *b) { static const char s[] = "C:\\\0Z:\\\0"; if (n < 9) return 9; memcpy(b, s, 9); return 8; }
static BOOL WINAPI k_GetDiskFreeSpaceA(const char *r, u32 *spc, u32 *bps, u32 *fc, u32 *tc) { if (spc) *spc = 8; if (bps) *bps = 512; if (fc) *fc = 262144; if (tc) *tc = 1048576; return 1; }
static BOOL WINAPI k_GetDiskFreeSpaceExA(const char *r, u64 *a, u64 *t, u64 *f) { if (a) *a = 1UL << 30; if (t) *t = 4UL << 30; if (f) *f = 1UL << 30; return 1; }
static BOOL vol_info(void *name, u32 nn, u32 *ser, u32 *maxc, u32 *fl, void *fs, u32 fn, int wide) {
    if (name && nn) ret_str("ZUNZUN", name, nn, wide); if (ser) *ser = 0x5A554E5A; if (maxc) *maxc = 255; if (fl) *fl = 0x2 | 0x4; if (fs && fn) ret_str("FAT32", fs, fn, wide); return 1;
}
static BOOL WINAPI k_GetVolumeInformationA(const char *r, char *n, u32 nn, u32 *s, u32 *m, u32 *f, char *fs, u32 fn) { return vol_info(n, nn, s, m, f, fs, fn, 0); }
static BOOL WINAPI k_GetVolumeInformationW(const WCHAR *r, WCHAR *n, u32 nn, u32 *s, u32 *m, u32 *f, WCHAR *fs, u32 fn) { return vol_info(n, nn, s, m, f, fs, fn, 1); }

/* ---------- consola ---------- */
static HANDLE WINAPI k_GetStdHandle(u32 n) { i32 k = (i32)n; return k == -10 ? nx_hstdin : k == -11 ? nx_hstdout : k == -12 ? nx_hstderr : (HANDLE)-1; }
static BOOL WINAPI k_SetStdHandle(u32 n, HANDLE h) { i32 k = (i32)n; h = H(h); if (k == -10) nx_hstdin = h; else if (k == -11) nx_hstdout = h; else if (k == -12) nx_hstderr = h; else return 0; return 1; }
static BOOL WINAPI k_WriteConsoleA(HANDLE h, const void *b, u32 n, u32 *w, void *r) { con_write(b, n, 0); if (w) *w = n; return 1; }
static BOOL WINAPI k_WriteConsoleW(HANDLE h, const void *b, u32 n, u32 *w, void *r) { con_write(b, n, 1); if (w) *w = n; return 1; }
static BOOL WINAPI k_ReadConsoleA(HANDLE h, void *b, u32 n, u32 *got, void *c) { long r = con_read(b, n, 0); if (got) *got = r; return 1; }
static BOOL WINAPI k_ReadConsoleW(HANDLE h, void *b, u32 n, u32 *got, void *c) { long r = con_read(b, n, 1); if (got) *got = r; return 1; }
static BOOL WINAPI k_GetConsoleMode(HANDLE h, u32 *m) { nx_obj *o = nx_hget(h, 0); if (!o || (o->type != HT_CON_IN && o->type != HT_CON_OUT)) { nx_setlast(6); return 0; } *m = o->type == HT_CON_IN ? con_mode_in : con_mode_out; return 1; }
static BOOL WINAPI k_SetConsoleMode(HANDLE h, u32 m) { nx_obj *o = nx_hget(h, 0); if (!o) { nx_setlast(6); return 0; } if (o->type == HT_CON_IN) con_mode_in = m; else con_mode_out = m; return 1; }
static BOOL WINAPI k_SetConsoleTitleA(const char *t) { char u[300]; nx_a2u(t, -1, u, 300); con_title(u); return 1; }
static BOOL WINAPI k_SetConsoleTitleW(const WCHAR *t) { char u[300]; nx_w2u(t, -1, u, 300); con_title(u); return 1; }
static u32 WINAPI k_GetConsoleTitleA(char *b, u32 n) { return ret_str("Néctar", b, n, 0); }
static u32 WINAPI k_GetConsoleTitleW(WCHAR *b, u32 n) { return ret_str("Néctar", b, n, 1); }
static BOOL WINAPI k_SetConsoleTextAttribute(HANDLE h, u16 a) { con_set_attr(a); return 1; }
static BOOL WINAPI k_SetConsoleCursorPosition(HANDLE h, u32 c) { con_open(); con_goto((i16)(c & 0xFFFF), (i16)(c >> 16)); return 1; }
static BOOL WINAPI k_GetConsoleScreenBufferInfo(HANDLE h, u8 *p) {
    nx_obj *o = nx_hget(h, HT_CON_OUT); if (!o) { nx_setlast(6); return 0; }
    int w, hh, x, y; con_size(&w, &hh); con_where(&x, &y);
    i16 *q = (i16 *)p; q[0] = w; q[1] = hh; q[2] = x; q[3] = y; *(u16 *)(p + 8) = con_get_attr(); q[5] = 0; q[6] = 0; q[7] = w - 1; q[8] = hh - 1; q[9] = w; q[10] = hh; return 1;
}
static BOOL WINAPI k_GetConsoleScreenBufferInfoEx(HANDLE h, u8 *p) { return k_GetConsoleScreenBufferInfo(h, p + 4); }
static BOOL WINAPI k_FillConsoleOutputCharacterA(HANDLE h, u8 c, u32 n, u32 xy, u32 *w) { con_open(); con_cls_rect((i16)xy, (i16)(xy >> 16), n, cp_to_uni(con_cp_out, c), 0, 1, 0); if (w) *w = n; return 1; }
static BOOL WINAPI k_FillConsoleOutputCharacterW(HANDLE h, u16 c, u32 n, u32 xy, u32 *w) { con_open(); con_cls_rect((i16)xy, (i16)(xy >> 16), n, c, 0, 1, 0); if (w) *w = n; return 1; }
static BOOL WINAPI k_FillConsoleOutputAttribute(HANDLE h, u16 a, u32 n, u32 xy, u32 *w) { con_open(); con_cls_rect((i16)xy, (i16)(xy >> 16), n, 0, a, 0, 1); if (w) *w = n; return 1; }
static BOOL con_out(const u8 *ci, u32 size, u32 coord, i16 *rect, int wide) {   /* WriteConsoleOutput: CHAR_INFO de 4 bytes */
    con_open(); int bw = size & 0xFFFF, bh = size >> 16, cx = (i16)coord, cy = (i16)(coord >> 16);
    for (int y = rect[1]; y <= rect[3]; y++) for (int x = rect[0]; x <= rect[2]; x++) { int sx = cx + x - rect[0], sy = cy + y - rect[1]; if (sx < 0 || sy < 0 || sx >= bw || sy >= bh) continue;
        const u8 *c = ci + (sy * bw + sx) * 4; u32 ch = wide ? *(u16 *)c : cp_to_uni(con_cp_out, c[0]); con_put_cell(x, y, ch, *(u16 *)(c + 2)); }
    con_flush(); return 1;
}
static BOOL WINAPI k_WriteConsoleOutputA(HANDLE h, const u8 *ci, u32 s, u32 c, i16 *r) { return con_out(ci, s, c, r, 0); }
static BOOL WINAPI k_WriteConsoleOutputW(HANDLE h, const u8 *ci, u32 s, u32 c, i16 *r) { return con_out(ci, s, c, r, 1); }
static BOOL WINAPI k_ReadConsoleOutputA(HANDLE h, u8 *ci, u32 size, u32 coord, i16 *r) {
    int bw = size & 0xFFFF, cx = (i16)coord, cy = (i16)(coord >> 16);
    for (int y = r[1]; y <= r[3]; y++) for (int x = r[0]; x <= r[2]; x++) { u32 ch; u16 a; con_get_cell(x, y, &ch, &a); u8 *c = ci + ((cy + y - r[1]) * bw + cx + x - r[0]) * 4; c[0] = uni_to_cp(con_cp_out, ch); c[1] = 0; *(u16 *)(c + 2) = a; }
    return 1;
}
static BOOL wcoc(const void *s, u32 n, u32 xy, u32 *w, int wide) {
    con_open(); int x = (i16)xy, y = (i16)(xy >> 16), cw, ch; con_size(&cw, &ch);
    for (u32 i = 0; i < n; i++) { u32 c = wide ? ((const u16 *)s)[i] : cp_to_uni(con_cp_out, ((const u8 *)s)[i]); u32 oc; u16 a; con_get_cell(x, y, &oc, &a); con_put_cell(x, y, c, a); if (++x >= cw) { x = 0; if (++y >= ch) break; } }
    if (w) *w = n; con_flush(); return 1;
}
static BOOL WINAPI k_WriteConsoleOutputCharacterA(HANDLE h, const char *s, u32 n, u32 xy, u32 *w) { return wcoc(s, n, xy, w, 0); }
static BOOL WINAPI k_WriteConsoleOutputCharacterW(HANDLE h, const WCHAR *s, u32 n, u32 xy, u32 *w) { return wcoc(s, n, xy, w, 1); }
static BOOL WINAPI k_WriteConsoleOutputAttribute(HANDLE h, const u16 *a, u32 n, u32 xy, u32 *w) {
    con_open(); int x = (i16)xy, y = (i16)(xy >> 16), cw, ch; con_size(&cw, &ch);
    for (u32 i = 0; i < n; i++) { u32 c; u16 oa; con_get_cell(x, y, &c, &oa); con_put_cell(x, y, c, a[i]); if (++x >= cw) { x = 0; if (++y >= ch) break; } }
    if (w) *w = n; con_flush(); return 1;
}
static BOOL WINAPI k_GetConsoleCursorInfo(HANDLE h, u32 *ci) { ci[0] = 25; ci[1] = 1; return 1; }
static BOOL WINAPI k_SetConsoleCursorInfo(HANDLE h, const u32 *ci) { con_cursor(ci[1], ci[0]); return 1; }
static BOOL WINAPI k_AllocConsole(void) { con_open(); return 1; }
static BOOL WINAPI k_FreeConsole(void) { return 1; }
static BOOL WINAPI k_AttachConsole(u32 pid) { nx_setlast(6); return 0; }
static u32 WINAPI k_GetConsoleCP(void) { return con_cp_in; }
static u32 WINAPI k_GetConsoleOutputCP(void) { return con_cp_out; }
static BOOL WINAPI k_SetConsoleCP(u32 c) { con_cp_in = c; return 1; }
static BOOL WINAPI k_SetConsoleOutputCP(u32 c) { con_cp_out = c; return 1; }
static BOOL WINAPI k_SetConsoleCtrlHandler(u64 f, BOOL add) { return 1; }
static BOOL WINAPI k_FlushConsoleInputBuffer(HANDLE h) { con_key k; while (con_peek_key(&k, 1)) {} return 1; }
static BOOL con_input(u8 *rec, u32 n, u32 *got, int remove, int wide) {
    u32 k = 0; con_open(); if (remove) while (!con_peek_key(0, 0)) nx_pump(-1);
    while (k < n) { con_key c; if (!con_peek_key(&c, remove)) break; u8 *r = rec + k * 20; memset(r, 0, 20); *(u16 *)r = 1; *(u32 *)(r + 4) = c.down; *(u16 *)(r + 8) = 1; *(u16 *)(r + 10) = c.vk; *(u16 *)(r + 12) = c.sc;
        if (wide) *(u16 *)(r + 14) = c.ch; else r[14] = uni_to_cp(con_cp_in, c.ch); *(u32 *)(r + 16) = c.ctrl; k++; if (!remove) break; }
    if (got) *got = k; return 1;
}
static BOOL WINAPI k_ReadConsoleInputA(HANDLE h, u8 *r, u32 n, u32 *g) { return con_input(r, n, g, 1, 0); }
static BOOL WINAPI k_ReadConsoleInputW(HANDLE h, u8 *r, u32 n, u32 *g) { return con_input(r, n, g, 1, 1); }
static BOOL WINAPI k_PeekConsoleInputA(HANDLE h, u8 *r, u32 n, u32 *g) { con_open(); nx_pump(0); return con_input(r, n, g, 0, 0); }
static BOOL WINAPI k_PeekConsoleInputW(HANDLE h, u8 *r, u32 n, u32 *g) { con_open(); nx_pump(0); return con_input(r, n, g, 0, 1); }
static BOOL WINAPI k_GetNumberOfConsoleInputEvents(HANDLE h, u32 *n) { con_open(); nx_pump(0); *n = con_peek_key(0, 0); return 1; }
static u64 WINAPI k_GetConsoleWindow(void) { return con_used() ? 0x7FFE0 : 0; }
static BOOL WINAPI k_SetConsoleScreenBufferSize(HANDLE h, u32 s) { return 1; }
static BOOL WINAPI k_SetConsoleWindowInfo(HANDLE h, BOOL a, void *r) { return 1; }
static u32 WINAPI k_GetLargestConsoleWindowSize(HANDLE h) { int w, hh; con_size(&w, &hh); return w | hh << 16; }
static BOOL WINAPI k_ScrollConsoleScreenBufferA(HANDLE h, const i16 *sr, const i16 *clip, u32 dest, const u8 *fill) {
    con_open(); int dx = (i16)dest, dy = (i16)(dest >> 16), w = sr[2] - sr[0] + 1, hh = sr[3] - sr[1] + 1; if (w <= 0 || hh <= 0) return 1;
    u32 *ch = nx_alloc(w * hh * 4); u16 *at = nx_alloc(w * hh * 2);
    for (int y = 0; y < hh; y++) for (int x = 0; x < w; x++) con_get_cell(sr[0] + x, sr[1] + y, &ch[y * w + x], &at[y * w + x]);
    u32 fc = cp_to_uni(con_cp_out, fill[0]); u16 fa = *(u16 *)(fill + 2);
    for (int y = 0; y < hh; y++) for (int x = 0; x < w; x++) con_put_cell(sr[0] + x, sr[1] + y, fc, fa);
    for (int y = 0; y < hh; y++) for (int x = 0; x < w; x++) con_put_cell(dx + x, dy + y, ch[y * w + x], at[y * w + x]);
    nx_free(ch); nx_free(at); con_flush(); return 1;
}

/* ---------- espera y sincronizacion ---------- */
typedef struct { volatile int state, manual, count, max; volatile u32 owner; int rec; } nx_sync;
static HANDLE sync_new(int type, int manual, int state, int max, const void *name, int wide) {
    char u[200] = ""; if (name) { if (wide) nx_w2u(name, -1, u, 200); else nx_a2u(name, -1, u, 200); }
    if (u[0]) for (int i = 1; i < MAXH; i++) if (ho[i].type == type && ho[i].name && !strcmp(ho[i].name, u)) { ho[i].refs++; nx_setlast(183); return (HANDLE)(i * 4); }
    nx_sync *s = nx_calloc(sizeof *s); s->manual = manual; s->state = state; s->count = state; s->max = max;
    HANDLE h = nx_hnew(type, s); if (u[0]) nx_hget(h, 0)->name = nx_strdup(u); nx_setlast(0); return h;
}
static HANDLE WINAPI k_CreateEventA(void *sa, BOOL man, BOOL init, const char *n) { return sync_new(HT_EVENT, man, init, 0, n, 0); }
static HANDLE WINAPI k_CreateEventW(void *sa, BOOL man, BOOL init, const WCHAR *n) { return sync_new(HT_EVENT, man, init, 0, n, 1); }
static HANDLE WINAPI k_CreateEventExW(void *sa, const WCHAR *n, u32 fl, u32 acc) { return sync_new(HT_EVENT, fl & 1, (fl & 2) != 0, 0, n, 1); }
static BOOL WINAPI k_SetEvent(HANDLE h) { nx_obj *o = nx_hget(h, HT_EVENT); if (!o) { nx_setlast(6); return 0; } ((nx_sync *)o->p)->state = 1; return 1; }
static BOOL WINAPI k_ResetEvent(HANDLE h) { nx_obj *o = nx_hget(h, HT_EVENT); if (!o) { nx_setlast(6); return 0; } ((nx_sync *)o->p)->state = 0; return 1; }
static BOOL WINAPI k_PulseEvent(HANDLE h) { k_SetEvent(h); z_yield(); return k_ResetEvent(h); }
static HANDLE WINAPI k_CreateMutexA(void *sa, BOOL own, const char *n) { HANDLE h = sync_new(HT_MUTEX, 0, 0, 0, n, 0); u32 e = nx_getlast(); if (own && e != 183) { nx_sync *s = nx_hget(h, 0)->p; s->owner = nx_tid(); s->rec = 1; } nx_setlast(e); return h; }
static HANDLE WINAPI k_CreateMutexW(void *sa, BOOL own, const WCHAR *n) { HANDLE h = sync_new(HT_MUTEX, 0, 0, 0, n, 1); u32 e = nx_getlast(); if (own && e != 183) { nx_sync *s = nx_hget(h, 0)->p; s->owner = nx_tid(); s->rec = 1; } nx_setlast(e); return h; }
static HANDLE WINAPI k_CreateMutexExW(void *sa, const WCHAR *n, u32 fl, u32 acc) { return k_CreateMutexW(sa, fl & 1, n); }
static HANDLE WINAPI k_CreateSemaphoreExW(void *sa, LONG init, LONG max, const WCHAR *n, u32 fl, u32 acc) { return sync_new(HT_SEMA, 0, init, max, n, 1); }
static BOOL WINAPI k_ReleaseMutex(HANDLE h) { nx_obj *o = nx_hget(h, HT_MUTEX); if (!o) { nx_setlast(6); return 0; } nx_sync *s = o->p; if (s->owner != nx_tid()) { nx_setlast(288); return 0; } if (--s->rec <= 0) { s->rec = 0; s->owner = 0; } return 1; }
static HANDLE WINAPI k_CreateSemaphoreA(void *sa, LONG init, LONG max, const char *n) { return sync_new(HT_SEMA, 0, init, max, n, 0); }
static HANDLE WINAPI k_CreateSemaphoreW(void *sa, LONG init, LONG max, const WCHAR *n) { return sync_new(HT_SEMA, 0, init, max, n, 1); }
static BOOL WINAPI k_ReleaseSemaphore(HANDLE h, LONG n, LONG *prev) { nx_obj *o = nx_hget(h, HT_SEMA); if (!o) { nx_setlast(6); return 0; } nx_sync *s = o->p; if (prev) *prev = s->count; if (s->count + n > s->max) { nx_setlast(298); return 0; } __atomic_add_fetch(&s->count, n, __ATOMIC_SEQ_CST); return 1; }
static HANDLE open_named(int type, const void *n, int wide) { char u[200]; if (wide) nx_w2u(n, -1, u, 200); else nx_a2u(n, -1, u, 200); for (int i = 1; i < MAXH; i++) if (ho[i].type == type && ho[i].name && !strcmp(ho[i].name, u)) { ho[i].refs++; return (HANDLE)(i * 4); } nx_setlast(2); return 0; }
static HANDLE WINAPI k_OpenEventA(u32 a, BOOL i, const char *n) { return open_named(HT_EVENT, n, 0); }
static HANDLE WINAPI k_OpenEventW(u32 a, BOOL i, const WCHAR *n) { return open_named(HT_EVENT, n, 1); }
static HANDLE WINAPI k_OpenMutexA(u32 a, BOOL i, const char *n) { return open_named(HT_MUTEX, n, 0); }
static HANDLE WINAPI k_OpenMutexW(u32 a, BOOL i, const WCHAR *n) { return open_named(HT_MUTEX, n, 1); }
static int signaled(HANDLE h, int take) {   /* 1 si esta senalado (y lo toma); -1 si no es un objeto de espera */
    if (H(h) == (HANDLE)-1) return 0;
    nx_obj *o = nx_hget(h, 0); if (!o) return -1;
    if (o->type == HT_THREAD) return ((nx_thread *)o->p)->done;
    nx_sync *s = o->p;
    if (o->type == HT_EVENT) { if (!s->state) return 0; if (take && !s->manual) s->state = 0; return 1; }
    if (o->type == HT_MUTEX) { u32 me = nx_tid(); if (s->owner == me) { if (take) s->rec++; return 1; } if (s->owner) return 0; if (take) { if (!__atomic_compare_exchange_n(&s->owner, &(u32){0}, me, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return 0; s->rec = 1; } return 1; }
    if (o->type == HT_SEMA) { int c = s->count; if (c <= 0) return 0; if (take && !__atomic_compare_exchange_n(&s->count, &c, c - 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return 0; return 1; }
    if (o->type == HT_CON_IN) { nx_pump(0); return con_peek_key(0, 0) > 0; }
    return 1;
}
u32 nx_wait(u32 n, const HANDLE *hs, int psz, BOOL all, u32 ms, int msgs) {
    if (ms) { con_flush(); u32_present_all(); }
    u64 end = ms == 0xFFFFFFFF ? (u64)-1 : z_ms() + ms;
    for (;;) {
        int ok = 0, first = -1;
        for (u32 i = 0; i < n; i++) { HANDLE h = psz == 4 ? ((u32 *)hs)[i] : hs[i]; int s = signaled(h, 0); if (s < 0) { nx_setlast(6); return 0xFFFFFFFF; } if (s) { ok++; if (first < 0) first = i; } }
        if (all ? ok == (int)n : ok > 0) {
            if (all) { for (u32 i = 0; i < n; i++) signaled(psz == 4 ? ((u32 *)hs)[i] : hs[i], 1); return 0; }
            if (signaled(psz == 4 ? ((u32 *)hs)[first] : hs[first], 1)) return first;
            continue;
        }
        if (msgs) { extern int u32_has_input(u32 mask); if (u32_has_input(msgs)) return n; }
        if (z_ms() >= end) return 258;
        if (msgs) nx_pump(5); else z_sleep(1);
    }
}
static u32 WINAPI k_WaitForSingleObject(HANDLE h, u32 ms) { HANDLE x = H(h); return nx_wait(1, &x, 8, 0, ms, 0); }
static u32 WINAPI k_WaitForSingleObjectEx(HANDLE h, u32 ms, BOOL al) { return k_WaitForSingleObject(h, ms); }
static u32 WINAPI k_WaitForMultipleObjects(u32 n, const HANDLE *hs, BOOL all, u32 ms) { return nx_wait(n, hs, PSZ, all, ms, 0); }
static u32 WINAPI k_WaitForMultipleObjectsEx(u32 n, const HANDLE *hs, BOOL all, u32 ms, BOOL al) { return nx_wait(n, hs, PSZ, all, ms, 0); }
static u32 WINAPI k_SignalObjectAndWait(HANDLE s, HANDLE w, u32 ms, BOOL al) { nx_obj *o = nx_hget(s, 0); if (o && o->type == HT_EVENT) k_SetEvent(s); else if (o && o->type == HT_MUTEX) k_ReleaseMutex(s); else if (o && o->type == HT_SEMA) k_ReleaseSemaphore(s, 1, 0); return k_WaitForSingleObject(w, ms); }
static void WINAPI k_Sleep(u32 ms) { con_flush(); u32_present_all(); if (ms) z_sleep(ms == 0xFFFFFFFF ? 0x7FFFFFFF : ms); else z_yield(); }   /* lo pendiente se ve antes de dormir */
static u32 WINAPI k_SleepEx(u32 ms, BOOL a) { k_Sleep(ms); return 0; }
/* secciones criticas: el campo OwningThread hace de cerrojo */
#define CS_OWN(c) (nx_is32 ? (void *)((u8 *)(c) + 12) : (void *)((u8 *)(c) + 16))
#define CS_REC(c) (nx_is32 ? (i32 *)((u8 *)(c) + 8) : (i32 *)((u8 *)(c) + 12))
#define CS_LCK(c) (nx_is32 ? (i32 *)((u8 *)(c) + 4) : (i32 *)((u8 *)(c) + 8))
static int cs_try(void *c, u32 me) {
    if (nx_is32) { u32 z = 0; return __atomic_compare_exchange_n((u32 *)CS_OWN(c), &z, me, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED); }
    u64 z = 0; return __atomic_compare_exchange_n((u64 *)CS_OWN(c), &z, (u64)me, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED);
}
static u64 cs_owner(void *c) { return nx_is32 ? *(volatile u32 *)CS_OWN(c) : *(volatile u64 *)CS_OWN(c); }
static void WINAPI k_InitializeCriticalSection(void *c) { memset(c, 0, nx_is32 ? 24 : 40); *CS_LCK(c) = -1; }
static BOOL WINAPI k_InitializeCriticalSectionAndSpinCount(void *c, u32 s) { k_InitializeCriticalSection(c); return 1; }
static BOOL WINAPI k_InitializeCriticalSectionEx(void *c, u32 s, u32 f) { k_InitializeCriticalSection(c); return 1; }
static void WINAPI k_EnterCriticalSection(void *c) { u32 me = nx_tid(); if (cs_owner(c) == me) { ++*CS_REC(c); return; } while (!cs_try(c, me)) z_yield(); *CS_REC(c) = 1; *CS_LCK(c) = 0; }
static BOOL WINAPI k_TryEnterCriticalSection(void *c) { u32 me = nx_tid(); if (cs_owner(c) == me) { ++*CS_REC(c); return 1; } if (!cs_try(c, me)) return 0; *CS_REC(c) = 1; *CS_LCK(c) = 0; return 1; }
static void WINAPI k_LeaveCriticalSection(void *c) { if (--*CS_REC(c) <= 0) { *CS_REC(c) = 0; *CS_LCK(c) = -1; if (nx_is32) __atomic_store_n((u32 *)CS_OWN(c), 0, __ATOMIC_RELEASE); else __atomic_store_n((u64 *)CS_OWN(c), 0, __ATOMIC_RELEASE); } }
static void WINAPI k_DeleteCriticalSection(void *c) { }
static u32 WINAPI k_SetCriticalSectionSpinCount(void *c, u32 s) { return 0; }
/* SRW: 0 libre, 1 exclusivo, 2k = k lectores. Variables de condicion: un contador de avisos */
static u64 ld_p(void *p) { return nx_is32 ? __atomic_load_n((u32 *)p, __ATOMIC_ACQUIRE) : __atomic_load_n((u64 *)p, __ATOMIC_ACQUIRE); }
static int cas_p(void *p, u64 o, u64 n) { if (nx_is32) { u32 x = o; return __atomic_compare_exchange_n((u32 *)p, &x, (u32)n, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED); } return __atomic_compare_exchange_n((u64 *)p, &o, n, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED); }
static void WINAPI k_InitializeSRWLock(void *l) { nx_putp(l, 0); }
static void WINAPI k_AcquireSRWLockExclusive(void *l) { while (!cas_p(l, 0, 1)) z_yield(); }
static BOOL WINAPI k_TryAcquireSRWLockExclusive(void *l) { return cas_p(l, 0, 1); }
static void WINAPI k_ReleaseSRWLockExclusive(void *l) { if (nx_is32) __atomic_store_n((u32 *)l, 0, __ATOMIC_RELEASE); else __atomic_store_n((u64 *)l, 0, __ATOMIC_RELEASE); }
static void WINAPI k_AcquireSRWLockShared(void *l) { for (;;) { u64 v = ld_p(l); if (!(v & 1) && cas_p(l, v, v + 2)) return; z_yield(); } }
static BOOL WINAPI k_TryAcquireSRWLockShared(void *l) { u64 v = ld_p(l); return !(v & 1) && cas_p(l, v, v + 2); }
static void WINAPI k_ReleaseSRWLockShared(void *l) { for (;;) { u64 v = ld_p(l); if (cas_p(l, v, v >= 2 ? v - 2 : 0)) return; } }
static void WINAPI k_InitializeConditionVariable(void *c) { nx_putp(c, 0); }
static void WINAPI k_WakeConditionVariable(void *c) { for (;;) { u64 v = ld_p(c); if (cas_p(c, v, v + 1)) return; } }
static BOOL cv_wait(void *c, u32 ms) { u64 g = ld_p(c), end = ms == 0xFFFFFFFF ? (u64)-1 : z_ms() + ms; while (ld_p(c) == g) { if (z_ms() >= end) { nx_setlast(1460); return 0; } z_sleep(1); } return 1; }
static BOOL WINAPI k_SleepConditionVariableCS(void *c, void *cs, u32 ms) { int rec = *CS_REC(cs); *CS_REC(cs) = 1; k_LeaveCriticalSection(cs); BOOL r = cv_wait(c, ms); k_EnterCriticalSection(cs); *CS_REC(cs) = rec; return r; }
static BOOL WINAPI k_SleepConditionVariableSRW(void *c, void *l, u32 ms, u32 fl) {
    if (fl & 1) k_ReleaseSRWLockShared(l); else k_ReleaseSRWLockExclusive(l);
    BOOL r = cv_wait(c, ms); if (fl & 1) k_AcquireSRWLockShared(l); else k_AcquireSRWLockExclusive(l); return r;
}
static BOOL WINAPI k_InitOnceBeginInitialize(void *o, u32 fl, BOOL *pend, u64 *ctx) {
    for (;;) { u64 v = ld_p(o); if (v == 2) { if (pend) *pend = 0; return 1; } if (fl & 2) { if (pend) *pend = v == 0; return 1; }
        if (v == 0 && cas_p(o, 0, 1)) { if (pend) *pend = 1; return 1; } z_yield(); }
}
static BOOL WINAPI k_InitOnceComplete(void *o, u32 fl, void *ctx) { nx_putp(o, (fl & 4) ? 0 : 2); return 1; }
static BOOL WINAPI k_InitOnceExecuteOnce(void *o, u64 fn, u64 p, u64 ctx) {
    BOOL pend; k_InitOnceBeginInitialize(o, 0, &pend, 0); if (!pend) return 1;
    BOOL r = (u32)nx_call(nx_is32 ? (u32)fn : fn, 3, (u64)o, p, ctx); nx_putp(o, r ? 2 : 0); return r;
}
static void WINAPI k_InitOnceInitialize(void *o) { nx_putp(o, 0); }
/* Interlocked (en 32 bits son funciones de kernel32) */
static LONG WINAPI k_InterlockedIncrement(LONG *p) { return __atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST); }
static LONG WINAPI k_InterlockedDecrement(LONG *p) { return __atomic_sub_fetch(p, 1, __ATOMIC_SEQ_CST); }
static LONG WINAPI k_InterlockedExchange(LONG *p, LONG v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }
static LONG WINAPI k_InterlockedExchangeAdd(LONG *p, LONG v) { return __atomic_fetch_add(p, v, __ATOMIC_SEQ_CST); }
static LONG WINAPI k_InterlockedCompareExchange(LONG *p, LONG x, LONG c) { __atomic_compare_exchange_n(p, &c, x, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST); return c; }
static u64 w_InterlockedCompareExchange64(u32 *a) { i64 *p = (i64 *)(u64)a[0]; i64 x = (i64)((u64)a[2] << 32 | a[1]), c = (i64)((u64)a[4] << 32 | a[3]); __atomic_compare_exchange_n(p, &c, x, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST); return (u64)c; }
static volatile int sll;
static void WINAPI k_InitializeSListHead(void *h) { memset(h, 0, nx_is32 ? 8 : 16); }
static u64 WINAPI k_InterlockedPushEntrySList(void *h, void *e) { nx_lock(&sll); u64 o = nx_getp(h); nx_putp(e, o); nx_putp(h, (u64)e); u16 *d = (u16 *)((u8 *)h + PSZ); (*d)++; nx_unlock(&sll); return o; }
static u64 WINAPI k_InterlockedPopEntrySList(void *h) { nx_lock(&sll); u64 o = nx_getp(h); if (o) { nx_putp(h, nx_getp((void *)o)); u16 *d = (u16 *)((u8 *)h + PSZ); (*d)--; } nx_unlock(&sll); return o; }
static u64 WINAPI k_InterlockedFlushSList(void *h) { nx_lock(&sll); u64 o = nx_getp(h); nx_putp(h, 0); *(u16 *)((u8 *)h + PSZ) = 0; nx_unlock(&sll); return o; }
static u16 WINAPI k_QueryDepthSList(void *h) { return *(u16 *)((u8 *)h + PSZ); }

/* ---------- hora ---------- */
static u64 tsc_khz;
static u32 WINAPI k_GetTickCount(void) { return (u32)z_ms(); }
static u64 WINAPI k_GetTickCount64(void) { return z_ms(); }
static BOOL WINAPI k_QueryPerformanceFrequency(i64 *f) { *f = 1000000; return 1; }
static BOOL WINAPI k_QueryPerformanceCounter(i64 *c) {
    if (!tsc_khz) { zsys s; z_sysinfo(&s); tsc_khz = s.tsc_khz ? s.tsc_khz : 1; }
    u64 t = z_cycles(); *c = (i64)((t / tsc_khz) * 1000 + (t % tsc_khz) * 1000 / tsc_khz); return 1;
}
static void ft_to_st(u64 ft, u16 *st) {
    u64 t = (ft - FT_EPOCH) / 10000; i64 s = t / 1000, d = s / 86400; int y, m, dd; nx_civil(d, &y, &m, &dd); int r = s % 86400;
    st[0] = y; st[1] = m; st[2] = (d + 4) % 7; st[3] = dd; st[4] = r / 3600; st[5] = r / 60 % 60; st[6] = r % 60; st[7] = t % 1000;
}
static u64 st_to_ft(const u16 *st) { i64 s = nx_days(st[0], st[1], st[3]) * 86400 + st[4] * 3600 + st[5] * 60 + st[6]; return (u64)s * 10000000ULL + st[7] * 10000ULL + FT_EPOCH; }
static void WINAPI k_GetLocalTime(u16 *st) { ft_to_st(nx_now_ft(), st); }
static void WINAPI k_GetSystemTime(u16 *st) { ft_to_st(nx_now_ft(), st); }
static void WINAPI k_GetSystemTimeAsFileTime(u64 *ft) { *ft = nx_now_ft(); }
static BOOL WINAPI k_FileTimeToSystemTime(const u64 *ft, u16 *st) { ft_to_st(*ft, st); return 1; }
static BOOL WINAPI k_SystemTimeToFileTime(const u16 *st, u64 *ft) { *ft = st_to_ft(st); return 1; }
static BOOL WINAPI k_FileTimeToLocalFileTime(const u64 *a, u64 *b) { *b = *a; return 1; }
static BOOL WINAPI k_LocalFileTimeToFileTime(const u64 *a, u64 *b) { *b = *a; return 1; }
static BOOL WINAPI k_SystemTimeToTzSpecificLocalTime(void *tz, const u16 *a, u16 *b) { memcpy(b, a, 16); return 1; }
static LONG WINAPI k_CompareFileTime(const u64 *a, const u64 *b) { return *a < *b ? -1 : *a > *b; }
static u32 WINAPI k_GetTimeZoneInformation(u8 *tz) { memset(tz, 0, 172); nx_u2w("ZunzunOS", (WCHAR *)(tz + 4), 32); nx_u2w("ZunzunOS", (WCHAR *)(tz + 88), 32); return 0; }
static BOOL WINAPI k_FileTimeToDosDateTime(const u64 *ft, u16 *d, u16 *t) { u16 st[8]; ft_to_st(*ft, st); *d = (st[0] - 1980) << 9 | st[1] << 5 | st[3]; *t = st[4] << 11 | st[5] << 5 | st[6] / 2; return 1; }
static BOOL WINAPI k_DosDateTimeToFileTime(u16 d, u16 t, u64 *ft) { u16 st[8] = {(u16)((d >> 9) + 1980), (u16)(d >> 5 & 15), 0, (u16)(d & 31), (u16)(t >> 11), (u16)(t >> 5 & 63), (u16)((t & 31) * 2), 0}; *ft = st_to_ft(st); return 1; }

/* ---------- textos ---------- */
static int WINAPI k_lstrlenA(const char *s) { return s ? strlen(s) : 0; }
static int WINAPI k_lstrlenW(const WCHAR *s) { return wlen(s); }
static char *WINAPI k_lstrcpyA(char *d, const char *s) { return strcpy(d, s); }
static WCHAR *WINAPI k_lstrcpyW(WCHAR *d, const WCHAR *s) { int i = 0; do d[i] = s[i]; while (s[i++]); return d; }
static char *WINAPI k_lstrcpynA(char *d, const char *s, int n) { if (n <= 0) return d; int i = 0; for (; i < n - 1 && s[i]; i++) d[i] = s[i]; d[i] = 0; return d; }
static WCHAR *WINAPI k_lstrcpynW(WCHAR *d, const WCHAR *s, int n) { if (n <= 0) return d; int i = 0; for (; i < n - 1 && s[i]; i++) d[i] = s[i]; d[i] = 0; return d; }
static char *WINAPI k_lstrcatA(char *d, const char *s) { return strcat(d, s); }
static WCHAR *WINAPI k_lstrcatW(WCHAR *d, const WCHAR *s) { k_lstrcpyW(d + wlen(d), s); return d; }
u32 nx_wupper(u32 c) { if (c >= 'a' && c <= 'z') return c - 32; if (c >= 0xE0 && c <= 0xFE && c != 0xF7) return c - 32; if (c == 0xFF) return 0x178; if (c >= 0x100 && c < 0x180 && (c & 1)) return c - 1; return c; }
u32 nx_wlower(u32 c) { if (c >= 'A' && c <= 'Z') return c + 32; if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32; if (c == 0x178) return 0xFF; if (c >= 0x100 && c < 0x180 && !(c & 1)) return c + 1; return c; }
static int cmpw(const WCHAR *a, int na, const WCHAR *b, int nb, int icase) {
    if (na < 0) na = wlen(a); if (nb < 0) nb = wlen(b);
    for (int i = 0; ; i++) { u32 x = i < na ? a[i] : 0, y = i < nb ? b[i] : 0; if (icase) { x = nx_wlower(x); y = nx_wlower(y); } if (x != y) return x < y ? -1 : 1; if (!x) return 0; }
}
static int cmpa(const char *a, int na, const char *b, int nb, int icase) {
    WCHAR x[1024], y[1024]; int i = 0, j = 0; if (na < 0) na = strlen(a); if (nb < 0) nb = strlen(b);
    for (; i < na && i < 1023; i++) x[i] = cp_to_uni(nx_acp, a[i]); x[i] = 0; for (; j < nb && j < 1023; j++) y[j] = cp_to_uni(nx_acp, b[j]); y[j] = 0;
    return cmpw(x, i, y, j, icase);
}
static int WINAPI k_lstrcmpA(const char *a, const char *b) { return cmpa(a, -1, b, -1, 0); }
static int WINAPI k_lstrcmpiA(const char *a, const char *b) { return cmpa(a, -1, b, -1, 1); }
static int WINAPI k_lstrcmpW(const WCHAR *a, const WCHAR *b) { return cmpw(a, -1, b, -1, 0); }
static int WINAPI k_lstrcmpiW(const WCHAR *a, const WCHAR *b) { return cmpw(a, -1, b, -1, 1); }
static int WINAPI k_CompareStringA(u32 lc, u32 fl, const char *a, int na, const char *b, int nb) { return cmpa(a, na, b, nb, fl & 1) + 2; }
static int WINAPI k_CompareStringW(u32 lc, u32 fl, const WCHAR *a, int na, const WCHAR *b, int nb) { return cmpw(a, na, b, nb, fl & 1) + 2; }
static int WINAPI k_CompareStringEx(const WCHAR *ln, u32 fl, const WCHAR *a, int na, const WCHAR *b, int nb, void *v, void *r, u64 h) { return cmpw(a, na, b, nb, fl & 1) + 2; }
static int WINAPI k_CompareStringOrdinal(const WCHAR *a, int na, const WCHAR *b, int nb, BOOL ic) { return cmpw(a, na, b, nb, ic) + 2; }
static int cp_of(u32 cp) { return cp == 0 || cp == 3 ? nx_acp : cp == 1 ? 850 : cp == 2 ? 1252 : (int)cp; }
static int WINAPI k_MultiByteToWideChar(u32 cp, u32 fl, const char *s, int n, WCHAR *d, int dn) {
    if (!s) { nx_setlast(87); return 0; } int c = cp_of(cp); if (n < 0) n = strlen(s) + 1; int k = 0;
    if (c == 65001) { for (int i = 0; i < n; ) { const char *p = s + i; u32 u; const u8 *q = (const u8 *)p; int l = q[0] < 0x80 ? 1 : q[0] >= 0xF0 ? 4 : q[0] >= 0xE0 ? 3 : q[0] >= 0xC0 ? 2 : 1;
            if (i + l > n) l = 1; if (l == 1) u = q[0] < 0x80 ? q[0] : 0xFFFD; else { char t[5] = {0}; memcpy(t, p, l); const char *tp = t; u = utf8_next(&tp); if (l == 4) { u = (q[0] & 7) << 18 | (q[1] & 63) << 12 | (q[2] & 63) << 6 | (q[3] & 63); } }
            i += l; int need = u >= 0x10000 ? 2 : 1;
            if (dn) { if (k + need > dn) { nx_setlast(122); return 0; } if (need == 2) { d[k] = 0xD800 + ((u - 0x10000) >> 10); d[k + 1] = 0xDC00 + ((u - 0x10000) & 1023); } else d[k] = u; } k += need; } return k; }
    if (dn && n > dn) { nx_setlast(122); return 0; }
    if (dn) for (int i = 0; i < n; i++) d[i] = cp_to_uni(c, s[i]);
    return n;
}
static int WINAPI k_WideCharToMultiByte(u32 cp, u32 fl, const WCHAR *s, int n, char *d, int dn, const char *def, BOOL *used) {
    if (!s) { nx_setlast(87); return 0; } int c = cp_of(cp); if (n < 0) n = wlen(s) + 1; int k = 0; if (used) *used = 0;
    if (c == 65001) { for (int i = 0; i < n; i++) { u32 u = s[i]; if (u >= 0xD800 && u < 0xDC00 && i + 1 < n) { u = 0x10000 + ((u - 0xD800) << 10) + (s[i + 1] - 0xDC00); i++; }
            char t[4]; int l = u < 0x80 ? 1 : u < 0x800 ? 2 : u < 0x10000 ? 3 : 4; if (l == 4) { t[0] = 0xF0 | u >> 18; t[1] = 0x80 | (u >> 12 & 63); t[2] = 0x80 | (u >> 6 & 63); t[3] = 0x80 | (u & 63); } else utf8_put(u, t);
            if (dn) { if (k + l > dn) { nx_setlast(122); return 0; } memcpy(d + k, t, l); } k += l; } return k; }
    if (dn && n > dn) { nx_setlast(122); return 0; }
    for (int i = 0; i < n; i++) { int b = uni_to_cp(c, s[i]); if (b == '?' && s[i] != '?') { if (used) *used = 1; if (def) b = *def; } if (dn) d[i] = b; }
    return n;
}
static u32 WINAPI k_GetACP(void) { return nx_acp; }
static u32 WINAPI k_GetOEMCP(void) { return 850; }
static BOOL WINAPI k_IsValidCodePage(u32 cp) { return cp == 1252 || cp == 850 || cp == 437 || cp == 65001 || cp == 28591 || cp == 20127; }
static BOOL WINAPI k_GetCPInfo(u32 cp, u8 *p) { memset(p, 0, 18); *(u32 *)p = cp_of(cp) == 65001 ? 4 : 1; p[4] = '?'; return 1; }
static BOOL WINAPI k_GetCPInfoExA(u32 cp, u32 f, u8 *p) { k_GetCPInfo(cp, p); *(u16 *)(p + 18) = '?'; *(u32 *)(p + 20) = cp_of(cp); return 1; }
static BOOL WINAPI k_GetCPInfoExW(u32 cp, u32 f, u8 *p) { k_GetCPInfo(cp, p); *(u16 *)(p + 18) = '?'; *(u32 *)(p + 20) = cp_of(cp); return 1; }
static BOOL WINAPI k_IsDBCSLeadByte(u8 c) { return 0; }
static BOOL WINAPI k_IsDBCSLeadByteEx(u32 cp, u8 c) { return 0; }
static u16 ctype1(u32 c) {
    u16 r = 0; if (c < 0x20 || (c >= 0x7F && c < 0xA0)) r |= 32; if (c == ' ' || (c >= 9 && c <= 13) || c == 0xA0) r |= 8; if (c == ' ' || c == 9 || c == 0xA0) r |= 64;
    if (c >= '0' && c <= '9') r |= 4 | 128; if ((c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) r |= 128;
    int al = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0x24F && c != 0xD7 && c != 0xF7) || (c >= 0x370 && c < 0x530);
    if (al) { r |= 256; if (nx_wupper(c) == c && nx_wlower(c) != c) r |= 1; else if (nx_wlower(c) == c && nx_wupper(c) != c) r |= 2; }
    if (!al && !(r & (4 | 8 | 32)) && c > ' ') r |= 16;
    return r | 512;
}
static BOOL WINAPI k_GetStringTypeW(u32 t, const WCHAR *s, int n, u16 *o) { if (n < 0) n = wlen(s) + 1; for (int i = 0; i < n; i++) o[i] = t == 1 ? ctype1(s[i]) : 0; return 1; }
static BOOL WINAPI k_GetStringTypeA(u32 lc, u32 t, const char *s, int n, u16 *o) { if (n < 0) n = strlen(s) + 1; for (int i = 0; i < n; i++) o[i] = t == 1 ? ctype1(cp_to_uni(nx_acp, s[i])) : 0; return 1; }
static BOOL WINAPI k_GetStringTypeExW(u32 lc, u32 t, const WCHAR *s, int n, u16 *o) { return k_GetStringTypeW(t, s, n, o); }
static BOOL WINAPI k_GetStringTypeExA(u32 lc, u32 t, const char *s, int n, u16 *o) { return k_GetStringTypeA(lc, t, s, n, o); }
static int WINAPI k_LCMapStringW(u32 lc, u32 fl, const WCHAR *s, int n, WCHAR *d, int dn) {
    if (n < 0) n = wlen(s) + 1; if (!dn) return n; if (dn < n) { nx_setlast(122); return 0; }
    for (int i = 0; i < n; i++) d[i] = (fl & 0x100) ? nx_wlower(s[i]) : (fl & 0x200) ? nx_wupper(s[i]) : s[i]; return n;
}
static int WINAPI k_LCMapStringEx(const WCHAR *ln, u32 fl, const WCHAR *s, int n, WCHAR *d, int dn, void *v, void *r, u64 h) { return k_LCMapStringW(0, fl, s, n, d, dn); }
static int WINAPI k_LCMapStringA(u32 lc, u32 fl, const char *s, int n, char *d, int dn) {
    if (n < 0) n = strlen(s) + 1; if (!dn) return n; if (dn < n) { nx_setlast(122); return 0; }
    for (int i = 0; i < n; i++) { u32 u = cp_to_uni(nx_acp, s[i]); u = (fl & 0x100) ? nx_wlower(u) : (fl & 0x200) ? nx_wupper(u) : u; d[i] = uni_to_cp(nx_acp, u); } return n;
}
/* configuracion regional: espanol de Espana o ingles de EE. UU., segun el idioma de ZunzunOS */
static int lang_en(void) { return TH.lang != 0; }
static u32 WINAPI k_GetUserDefaultLCID(void) { return lang_en() ? 0x409 : 0xC0A; }
static u16 WINAPI k_GetUserDefaultLangID(void) { return lang_en() ? 0x409 : 0xC0A; }
static BOOL WINAPI k_SetThreadLocale(u32 l) { return 1; }
static BOOL WINAPI k_IsValidLocale(u32 l, u32 f) { return 1; }
static const char *locale_str(u32 t) {
    int en = lang_en();
    switch (t & 0xFFFF) {
    case 0x01: return en ? "0409" : "0c0a"; case 0x02: return en ? "English (United States)" : "Español (España)"; case 0x03: return en ? "ENU" : "ESN";
    case 0x04: return en ? "English" : "español"; case 0x05: return en ? "1" : "34"; case 0x06: return en ? "United States" : "España"; case 0x07: return en ? "USA" : "ESP";
    case 0x0B: return en ? "437" : "850"; case 0x0C: return en ? "," : ";"; case 0x0D: return en ? "1" : "0"; case 0x0E: return en ? "." : ","; case 0x0F: return en ? "," : ".";
    case 0x10: return "3;0"; case 0x11: return "2"; case 0x14: return en ? "$" : "€"; case 0x15: return en ? "USD" : "EUR"; case 0x16: return en ? "." : ","; case 0x17: return en ? "," : ".";
    case 0x18: return "3;0"; case 0x19: return "2"; case 0x1A: return "2"; case 0x1B: return en ? "0" : "3"; case 0x1C: return en ? "0" : "8";
    case 0x1D: return "/"; case 0x1E: return ":"; case 0x1F: return en ? "M/d/yyyy" : "dd/MM/yyyy"; case 0x20: return en ? "dddd, MMMM d, yyyy" : "dddd, d' de 'MMMM' de 'yyyy";
    case 0x21: return en ? "0" : "1"; case 0x23: return en ? "0" : "1"; case 0x25: return en ? "0" : "1"; case 0x28: return en ? "AM" : ""; case 0x29: return en ? "PM" : "";
    case 0x1001: return en ? "English" : "Spanish"; case 0x1002: return en ? "United States" : "Spain"; case 0x1003: return en ? "h:mm:ss tt" : "H:mm:ss";
    case 0x1004: return "1252"; case 0x1009: return en ? "6" : "0"; case 0x100C: return en ? "1" : "0";
    case 0x59: return en ? "en" : "es"; case 0x5A: return en ? "US" : "ES"; case 0x5C: return en ? "en-US" : "es-ES";
    case 0x2A: return en ? "Monday" : "lunes"; case 0x2B: return en ? "Tuesday" : "martes"; case 0x2C: return en ? "Wednesday" : "miércoles"; case 0x2D: return en ? "Thursday" : "jueves";
    case 0x2E: return en ? "Friday" : "viernes"; case 0x2F: return en ? "Saturday" : "sábado"; case 0x30: return en ? "Sunday" : "domingo";
    }
    if ((t & 0xFFFF) >= 0x38 && (t & 0xFFFF) <= 0x43) { static const char *M[2][12] = {{"enero","febrero","marzo","abril","mayo","junio","julio","agosto","septiembre","octubre","noviembre","diciembre"},{"January","February","March","April","May","June","July","August","September","October","November","December"}}; return M[en][(t & 0xFFFF) - 0x38]; }
    return 0;
}
static int locale_info(u32 t, void *b, int n, int wide) {
    const char *s = locale_str(t); if (!s) { nx_setlast(1004); return 0; }
    if (t & 0x20000000) { if (n < (wide ? 2 : 4)) return wide ? 2 : 4; u32 v = atoi(s); if (wide) memcpy(b, &v, 4); else memcpy(b, &v, 4); return wide ? 2 : 4; }
    u32 r = ret_str(s, b, n, wide); return r < (u32)n ? (int)r + 1 : (n ? (nx_setlast(122), 0) : (int)r);
}
static int WINAPI k_GetLocaleInfoA(u32 lc, u32 t, char *b, int n) { return locale_info(t, b, n, 0); }
static int WINAPI k_GetLocaleInfoW(u32 lc, u32 t, WCHAR *b, int n) { return locale_info(t, b, n, 1); }
static int WINAPI k_GetLocaleInfoEx(const WCHAR *ln, u32 t, WCHAR *b, int n) { return locale_info(t, b, n, 1); }
static int WINAPI k_GetUserDefaultLocaleName(WCHAR *b, int n) { return locale_info(0x5C, b, n, 1); }
static u32 WINAPI k_LocaleNameToLCID(const WCHAR *n, u32 f) { return k_GetUserDefaultLCID(); }
static int WINAPI k_LCIDToLocaleName(u32 l, WCHAR *b, int n, u32 f) { return locale_info(0x5C, b, n, 1); }
static BOOL WINAPI k_IsValidLocaleName(const WCHAR *n) { return 1; }
static int fmt_date(const u16 *st, const char *pic, char *o, int cap, int time) {
    int en = lang_en(), k = 0; char t[400]; const char *p = pic ? pic : time ? (en ? "h:mm:ss tt" : "H:mm:ss") : (en ? "M/d/yyyy" : "dd/MM/yyyy");
    while (*p && k < 380) {
        if (*p == '\'') { p++; while (*p && *p != '\'') t[k++] = *p++; if (*p) p++; continue; }
        char c = *p; int n = 0; while (p[n] == c) n++; if (!strchr("dMyHhmst", c)) { t[k++] = *p++; continue; }
        p += n; int v = 0; const char *str = 0;
        switch (c) { case 'd': if (n >= 3) { str = locale_str(0x2A + (st[2] + 6) % 7); } else v = st[3]; break;
            case 'M': if (n >= 3) str = locale_str(0x38 + st[1] - 1); else v = st[1]; break;
            case 'y': v = n <= 2 ? st[0] % 100 : st[0]; if (n == 1) n = 1; else if (n <= 2) n = 2; else n = 4; break;
            case 'H': v = st[4]; break; case 'h': v = st[4] % 12 ? st[4] % 12 : 12; break; case 'm': v = st[5]; break; case 's': v = st[6]; break;
            case 't': str = st[4] < 12 ? (en ? "AM" : "") : (en ? "PM" : ""); break; }
        if (str) { int l = strlen(str); if (c == 'd' && n == 3 && l > 3) l = 3; if (c == 'M' && n == 3 && l > 3) l = 3; if (c == 't' && n == 1 && l > 1) l = 1; memcpy(t + k, str, l); k += l; }
        else k += snprintf(t + k, sizeof t - k, n >= 2 ? (c == 'y' && n == 4 ? "%04d" : "%02d") : "%d", v);
    }
    t[k] = 0; strncpy0(o, t, cap); return k;
}
static int date_api(const u16 *st, const void *pic, void *b, int n, int wide, int time) {
    u16 now[8]; if (!st) { k_GetLocalTime(now); st = now; } char pu[200], o[400]; if (pic) { if (wide) nx_w2u(pic, -1, pu, 200); else nx_a2u(pic, -1, pu, 200); }
    fmt_date(st, pic ? pu : 0, o, 400, time); u32 r = ret_str(o, b, n, wide); return r < (u32)n ? (int)r + 1 : n ? 0 : (int)r;
}
static int WINAPI k_GetDateFormatA(u32 lc, u32 fl, const u16 *st, const char *f, char *b, int n) { return date_api(st, f, b, n, 0, 0); }
static int WINAPI k_GetDateFormatW(u32 lc, u32 fl, const u16 *st, const WCHAR *f, WCHAR *b, int n) { return date_api(st, f, b, n, 1, 0); }
static int WINAPI k_GetTimeFormatA(u32 lc, u32 fl, const u16 *st, const char *f, char *b, int n) { return date_api(st, f, b, n, 0, 1); }
static int WINAPI k_GetTimeFormatW(u32 lc, u32 fl, const u16 *st, const WCHAR *f, WCHAR *b, int n) { return date_api(st, f, b, n, 1, 1); }
static int WINAPI k_GetNumberFormatA(u32 lc, u32 fl, const char *v, void *f, char *b, int n) { char u[100]; nx_a2u(v, -1, u, 100); u32 r = ret_str(u, b, n, 0); return r < (u32)n ? (int)r + 1 : (int)r; }
static int WINAPI k_GetNumberFormatW(u32 lc, u32 fl, const WCHAR *v, void *f, WCHAR *b, int n) { char u[100]; nx_w2u(v, -1, u, 100); u32 r = ret_str(u, b, n, 1); return r < (u32)n ? (int)r + 1 : (int)r; }
/* FormatMessage: mensajes del sistema mas comunes y textos con %1 %2... */
static const char *sys_msg(u32 id) {
    int en = lang_en();
    switch (id) { case 0: return en ? "The operation completed successfully." : "La operación se completó correctamente.";
    case 2: return en ? "The system cannot find the file specified." : "El sistema no puede encontrar el archivo especificado.";
    case 3: return en ? "The system cannot find the path specified." : "El sistema no puede encontrar la ruta especificada.";
    case 5: return en ? "Access is denied." : "Acceso denegado."; case 6: return en ? "The handle is invalid." : "Identificador no válido.";
    case 8: return en ? "Not enough memory resources are available to process this command." : "No hay suficientes recursos de memoria disponibles para procesar este comando.";
    case 80: return en ? "The file exists." : "El archivo existe."; case 87: return en ? "The parameter is incorrect." : "El parámetro no es correcto.";
    case 112: return en ? "There is not enough space on the disk." : "No hay espacio suficiente en el disco."; case 120: return en ? "This function is not supported on this system." : "Esta función no se admite en este sistema.";
    case 122: return en ? "The data area passed to a system call is too small." : "El área de datos transferida a una llamada del sistema es demasiado pequeña.";
    case 126: return en ? "The specified module could not be found." : "No se puede encontrar el módulo especificado."; case 127: return en ? "The specified procedure could not be found." : "No se encontró el proceso especificado.";
    case 183: return en ? "Cannot create a file when that file already exists." : "No se puede crear un archivo que ya existe."; }
    return 0;
}
static u32 format_msg(u32 fl, const void *src, u32 id, void *buf, u32 n, const u64 *args, int wide) {
    char f[2048], o[4096]; int k = 0;
    if (fl & 0x400) { if (wide) nx_w2u(src, -1, f, 2048); else nx_a2u(src, -1, f, 2048); }
    else if (fl & 0x1000) { const char *m = sys_msg(id); if (!m) { nx_setlast(317); return 0; } snprintf(f, sizeof f, "%s\r\n", m); }
    else if (fl & 0x800) { nx_setlast(317); return 0; }
    else { nx_setlast(87); return 0; }
    for (const char *p = f; *p && k < 4000; ) {
        if (*p == '%' && !(fl & 0x200)) { p++;
            if (*p >= '1' && *p <= '9') { int i = *p++ - '0'; if (*p >= '0' && *p <= '9') i = i * 10 + (*p++ - '0'); char spec[16] = "s";
                if (*p == '!') { p++; int j = 0; while (*p && *p != '!' && j < 15) spec[j++] = *p++; spec[j] = 0; if (*p == '!') p++; }
                u64 v = args ? (nx_is32 && !(fl & 0x2000) ? ((const u32 *)args)[i - 1] : (nx_is32 ? ((const u32 *)args)[i - 1] : args[i - 1])) : 0;
                if (spec[0] == 's' || spec[strlen(spec) - 1] == 's') { char u[1024]; if (wide && spec[0] != 'S') nx_w2u((const WCHAR *)v, -1, u, 1024); else nx_a2u((const char *)v, -1, u, 1024); k += snprintf(o + k, sizeof o - k, "%s", v ? u : "(null)"); }
                else if (strchr(spec, 'x')) k += snprintf(o + k, sizeof o - k, "%x", (u32)v); else if (strchr(spec, 'X')) k += snprintf(o + k, sizeof o - k, "%X", (u32)v);
                else if (strchr(spec, 'u')) k += snprintf(o + k, sizeof o - k, "%u", (u32)v); else k += snprintf(o + k, sizeof o - k, "%d", (i32)v);
                continue; }
            if (*p == 'n') { o[k++] = '\r'; o[k++] = '\n'; p++; continue; }
            if (*p == '0') break;
            o[k++] = *p ? *p++ : '%'; continue; }
        o[k++] = *p++;
    }
    o[k] = 0;
    if (fl & 0x100) { int need = (wide ? 2 : 1) * (k * 3 + 2); void *m = nx_alloc(MAX(need, (int)n * (wide ? 2 : 1))); u32 r = ret_str(o, m, k * 3 + 2, wide); nx_putp(buf, (u64)m); return r; }
    u32 r = ret_str(o, buf, n, wide); if (r >= n) { nx_setlast(122); return 0; } return r;
}
static u32 WINAPI k_FormatMessageA(u32 fl, const void *s, u32 id, u32 l, char *b, u32 n, const u64 *a) { return format_msg(fl, s, id, b, n, a, 0); }
static u32 WINAPI k_FormatMessageW(u32 fl, const void *s, u32 id, u32 l, WCHAR *b, u32 n, const u64 *a) { return format_msg(fl, s, id, b, n, a, 1); }
static BOOL WINAPI k_GetComputerNameA(char *b, u32 *n) { if (*n < 7) { *n = 7; nx_setlast(111); return 0; } strcpy(b, "ZUNZUN"); *n = 6; return 1; }
static BOOL WINAPI k_GetComputerNameW(WCHAR *b, u32 *n) { if (*n < 7) { *n = 7; nx_setlast(111); return 0; } nx_u2w("ZUNZUN", b, 7); *n = 6; return 1; }
static BOOL WINAPI k_GetComputerNameExW(int t, WCHAR *b, u32 *n) { return k_GetComputerNameW(b, n); }
static BOOL WINAPI k_GetUserNameA(char *b, u32 *n) { if (*n < 7) { *n = 7; nx_setlast(122); return 0; } strcpy(b, "zunzun"); *n = 7; return 1; }
static BOOL WINAPI k_GetUserNameW(WCHAR *b, u32 *n) { if (*n < 7) { *n = 7; nx_setlast(122); return 0; } nx_u2w("zunzun", b, 7); *n = 7; return 1; }

/* ---------- archivos INI ---------- */
static void ini_path(const char *u, char *z) { char w[400]; if (!strchr(u, '\\') && !strchr(u, '/')) snprintf(w, 400, "C:\\windows\\%s", u); else strncpy0(w, u, 400); nx_path(w, z, 320); }
static char *ini_load(const char *z) {
    long n; u8 *t = z_readfile(z, &n); if (!t) return nx_strdup("");
    char *o; if (n >= 2 && t[0] == 0xFF && t[1] == 0xFE) { o = nx_alloc(n * 2 + 4); nx_w2u((WCHAR *)(t + 2), (n - 2) / 2, o, n * 2 + 4); }
    else if (n >= 3 && t[0] == 0xEF && t[1] == 0xBB && t[2] == 0xBF) { o = nx_alloc(n); memcpy(o, t + 3, n - 3); o[n - 3] = 0; }
    else { o = nx_alloc(n * 3 + 1); nx_a2u((char *)t, n, o, n * 3 + 1); }
    free(t); return o;
}
static char *trim(char *s) { while (*s == ' ' || *s == '\t') s++; int l = strlen(s); while (l && (s[l - 1] == ' ' || s[l - 1] == '\t' || s[l - 1] == '\r')) s[--l] = 0; return s; }
/* recorre las lineas: cb(sec, key, val) con key = 0 en las cabeceras de seccion */
static int ini_get(const char *text, const char *sec, const char *key, char *out, int cap) {
    char *t = nx_strdup(text), cur[200] = ""; int k = 0, found = 0; out[0] = 0;
    for (char *l = t; l && *l; ) { char *e = strchr(l, '\n'); if (e) *e = 0; char *s = trim(l);
        if (*s == '[') { char *c = strchr(s, ']'); if (c) *c = 0; strncpy0(cur, trim(s + 1), 200); if (!sec && k + (int)strlen(cur) + 2 < cap) { strcpy(out + k, cur); k += strlen(cur) + 1; } }
        else if (*s && *s != ';' && sec && !strcasecmp(cur, sec)) { char *q = strchr(s, '='); if (q) { *q = 0; char *kk = trim(s), *v = trim(q + 1);
                if (!key) { if (k + (int)strlen(kk) + 2 < cap) { strcpy(out + k, kk); k += strlen(kk) + 1; } }
                else if (!strcasecmp(kk, key)) { int vl = strlen(v); if (vl >= 2 && (v[0] == '"' || v[0] == '\'') && v[vl - 1] == v[0]) { v[vl - 1] = 0; v++; } strncpy0(out, v, cap); found = 1; break; } } }
        l = e ? e + 1 : 0; }
    nx_free(t); if (!key || !sec) { out[k] = 0; return k; } return found ? (int)strlen(out) : -1;
}
static u32 profile_get(const char *sec, const char *key, const char *def, void *buf, u32 n, const char *file, int wide) {
    if (!n) return 0; char z[320]; ini_path(file ? file : "win.ini", z); char *t = ini_load(z), v[4096]; int r = ini_get(t, sec, key, v, 4096); nx_free(t);
    if (!sec || !key) {   /* lista con ceros entre elementos y dos ceros al final */
        u32 k = 0; for (char *p = v; *p; p += strlen(p) + 1) { WCHAR w[300]; char a[300]; int l = wide ? nx_u2w(p, w, 300) : nx_u2a(p, a, 300); if (k + l + 2 > n) break;
            if (wide) memcpy((WCHAR *)buf + k, w, (l + 1) * 2); else memcpy((char *)buf + k, a, l + 1); k += l + 1; }
        if (wide) { ((WCHAR *)buf)[k] = 0; if (!k && n > 1) ((WCHAR *)buf)[1] = 0; } else { ((char *)buf)[k] = 0; if (!k && n > 1) ((char *)buf)[1] = 0; }
        return k ? k : 0; }
    const char *s = r >= 0 ? v : def ? def : "";
    if (wide) { WCHAR w[4096]; int l = nx_u2w(s, w, 4096); if ((u32)l >= n) l = n - 1; memcpy(buf, w, l * 2); ((WCHAR *)buf)[l] = 0; return l; }
    char a[4096]; int l = nx_u2a(s, a, 4096); if ((u32)l >= n) l = n - 1; memcpy(buf, a, l); ((char *)buf)[l] = 0; return l;
}
static u32 WINAPI k_GetPrivateProfileStringA(const char *s, const char *k, const char *d, char *b, u32 n, const char *f) {
    char su[200], ku[200], du[1024], fu[300]; return profile_get(s ? (nx_a2u(s, -1, su, 200), su) : 0, k ? (nx_a2u(k, -1, ku, 200), ku) : 0, d ? (nx_a2u(d, -1, du, 1024), du) : 0, b, n, f ? (nx_a2u(f, -1, fu, 300), fu) : 0, 0); }
static u32 WINAPI k_GetPrivateProfileStringW(const WCHAR *s, const WCHAR *k, const WCHAR *d, WCHAR *b, u32 n, const WCHAR *f) {
    char su[200], ku[200], du[1024], fu[300]; return profile_get(s ? (nx_w2u(s, -1, su, 200), su) : 0, k ? (nx_w2u(k, -1, ku, 200), ku) : 0, d ? (nx_w2u(d, -1, du, 1024), du) : 0, b, n, f ? (nx_w2u(f, -1, fu, 300), fu) : 0, 1); }
static u32 WINAPI k_GetProfileStringA(const char *s, const char *k, const char *d, char *b, u32 n) { return k_GetPrivateProfileStringA(s, k, d, b, n, "win.ini"); }
static u32 WINAPI k_GetPrivateProfileIntA(const char *s, const char *k, int d, const char *f) { char b[64]; u32 n = k_GetPrivateProfileStringA(s, k, "", b, 64, f); return n ? (u32)atoi(b) : (u32)d; }
static u32 WINAPI k_GetPrivateProfileIntW(const WCHAR *s, const WCHAR *k, int d, const WCHAR *f) { WCHAR b[64]; u32 n = k_GetPrivateProfileStringW(s, k, 0, b, 64, f); if (!n) return d; char u[64]; nx_w2u(b, -1, u, 64); return atoi(u); }
static u32 WINAPI k_GetProfileIntA(const char *s, const char *k, int d) { return k_GetPrivateProfileIntA(s, k, d, "win.ini"); }
static BOOL profile_put(const char *sec, const char *key, const char *val, const char *file) {
    char z[320]; ini_path(file ? file : "win.ini", z); char *t = ini_load(z); sb_t o = {0}; char cur[200] = ""; int insec = 0, done = 0, seen = 0;
    char *c = nx_strdup(t);
    for (char *l = c; l && *l; ) { char *e = strchr(l, '\n'); if (e) *e = 0; char line[1024]; strncpy0(line, l, 1024); char *s = trim(line);
        if (*s == '[') { if (insec && !done && key && val) { sb_f(&o, "%s=%s\r\n", key, val); done = 1; } char *q = strchr(s, ']'); if (q) *q = 0; strncpy0(cur, trim(s + 1), 200); insec = !strcasecmp(cur, sec); if (insec) seen = 1;
            if (!(insec && !key)) { int ll = strlen(l); if (ll && l[ll - 1] == '\r') l[ll - 1] = 0; sb_f(&o, "%s\r\n", l); } }
        else if (insec) { if (!key) {} else { char *q = strchr(s, '='); if (q) { *q = 0; if (!strcasecmp(trim(s), key)) { if (val && !done) { sb_f(&o, "%s=%s\r\n", key, val); done = 1; } goto next; } }
                if (*trim(l)) { int ll = strlen(l); if (ll && l[ll - 1] == '\r') l[ll - 1] = 0; sb_f(&o, "%s\r\n", l); } } }
        else if (*trim(line) || e) { int ll = strlen(l); if (ll && l[ll - 1] == '\r') l[ll - 1] = 0; if (ll || e) sb_f(&o, "%s\r\n", l); }
    next: l = e ? e + 1 : 0; }
    if (key && val && !done) { if (!seen) sb_f(&o, "[%s]\r\n", sec); sb_f(&o, "%s=%s\r\n", key, val); }
    char *a = nx_alloc(o.n * 2 + 2); int an = nx_u2a(o.p ? o.p : "", a, o.n * 2 + 2);
    char d[320]; strncpy0(d, z, 320); char *sl = strrchr(d, '/'); if (sl && sl != d) { *sl = 0; if (!dir_exists(d)) { char w[320]; nx_winpath(d, w, 320); ensure_dir(w); } }
    int r = z_writefile(z, a, an); z_sync(); nx_free(a); free(o.p); nx_free(c); nx_free(t); return r >= 0;
}
static BOOL WINAPI k_WritePrivateProfileStringA(const char *s, const char *k, const char *v, const char *f) {
    char su[200], ku[200], vu[1024], fu[300]; if (!s) return 1; nx_a2u(s, -1, su, 200); if (k) nx_a2u(k, -1, ku, 200); if (v) nx_a2u(v, -1, vu, 1024); if (f) nx_a2u(f, -1, fu, 300);
    return profile_put(su, k ? ku : 0, v ? vu : 0, f ? fu : 0); }
static BOOL WINAPI k_WritePrivateProfileStringW(const WCHAR *s, const WCHAR *k, const WCHAR *v, const WCHAR *f) {
    char su[200], ku[200], vu[1024], fu[300]; if (!s) return 1; nx_w2u(s, -1, su, 200); if (k) nx_w2u(k, -1, ku, 200); if (v) nx_w2u(v, -1, vu, 1024); if (f) nx_w2u(f, -1, fu, 300);
    return profile_put(su, k ? ku : 0, v ? vu : 0, f ? fu : 0); }
static BOOL WINAPI k_WriteProfileStringA(const char *s, const char *k, const char *v) { return k_WritePrivateProfileStringA(s, k, v, "win.ini"); }
static u32 WINAPI k_GetPrivateProfileSectionA(const char *s, char *b, u32 n, const char *f) {
    char su[200], fu[300], z[320]; nx_a2u(s, -1, su, 200); ini_path(f ? (nx_a2u(f, -1, fu, 300), fu) : "win.ini", z); char *t = ini_load(z); char keys[4096]; ini_get(t, su, 0, keys, 4096);
    u32 k = 0; for (char *p = keys; *p; p += strlen(p) + 1) { char v[1024], line[1300], a[1300]; ini_get(t, su, p, v, 1024); snprintf(line, sizeof line, "%s=%s", p, v); int l = nx_u2a(line, a, 1300); if (k + l + 2 > n) break; memcpy(b + k, a, l + 1); k += l + 1; }
    b[k] = 0; nx_free(t); return k;
}
