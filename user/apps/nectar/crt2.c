/* Nectar: biblioteca de C de Microsoft, parte 2: memoria, cadenas, conversiones, matematicas, hora, arranque del CRT
   (MinGW: __getmainargs; Visual C++ 2015 y posteriores: ucrt) y el resto. */
#include "nx.h"

/* ---------- memoria ---------- */
static u64 WINAPI c_malloc(u64 n) { if (nx_is32) n = (u32)n; void *p = nx_alloc(n ? n : 1); if (!p) c_errno_v = 12; return (u64)p; }
static u64 WINAPI c_calloc(u64 a, u64 b) { if (nx_is32) { a = (u32)a; b = (u32)b; } void *p = nx_calloc(a * b ? a * b : 1); if (!p) c_errno_v = 12; return (u64)p; }
static u64 WINAPI c_realloc(void *p, u64 n) { if (nx_is32) n = (u32)n; if (!p) return c_malloc(n); if (!n) { nx_free(p); return 0; } return (u64)nx_realloc(p, n); }
static void WINAPI c_free(void *p) { nx_free(p); }
static u64 WINAPI c__msize(void *p) { return nx_size(p); }
static u64 WINAPI c__recalloc(void *p, u64 a, u64 b) { if (nx_is32) { a = (u32)a; b = (u32)b; } u64 o = nx_size(p), n = a * b; u8 *q = nx_realloc(p, n ? n : 1); if (q && n > o) memset(q + o, 0, n - o); return (u64)q; }
static u64 WINAPI c__expand(void *p, u64 n) { return nx_size(p) >= (nx_is32 ? (u32)n : n) ? (u64)p : 0; }
static u64 WINAPI c__aligned_malloc(u64 n, u64 al) { if (nx_is32) { n = (u32)n; al = (u32)al; } if (al < 16) al = 16; u8 *r = nx_alloc(n + al + 16); if (!r) return 0; u64 p = ALIGN((u64)r + 16, al); ((u64 *)p)[-1] = (u64)r; return p; }
static void WINAPI c__aligned_free(void *p) { if (p) nx_free((void *)((u64 *)p)[-1]); }
static u64 WINAPI c__aligned_realloc(void *p, u64 n, u64 al) { if (!p) return c__aligned_malloc(n, al); u64 q = c__aligned_malloc(n, al); if (q) { u8 *r = (u8 *)((u64 *)p)[-1]; u64 old = nx_size(r) - ((u8 *)p - r); memcpy((void *)q, p, MIN(old, nx_is32 ? (u32)n : n)); c__aligned_free(p); } return q; }
static int WINAPI c__heapchk(void) { return -2; }
static int WINAPI c__heapmin(void) { return 0; }
static int WINAPI c__set_new_mode(int m) { return 0; }
static int WINAPI c__query_new_mode(void) { return 0; }
static u64 WINAPI c__get_heap_handle(void) { return k_GetProcessHeap(); }

/* ---------- cadenas ---------- */
static u64 strnlen(const char *s, u64 n) { u64 i = 0; while (i < n && s[i]) i++; return i; }
static u64 WINAPI c_memcpy(void *d, const void *s, u64 n) { return (u64)memmove(d, s, nx_is32 ? (u32)n : n); }
static u64 WINAPI c_memmove(void *d, const void *s, u64 n) { return (u64)memmove(d, s, nx_is32 ? (u32)n : n); }
static u64 WINAPI c_memset(void *d, int c, u64 n) { return (u64)memset(d, c, nx_is32 ? (u32)n : n); }
static int WINAPI c_memcmp(const void *a, const void *b, u64 n) { return memcmp(a, b, nx_is32 ? (u32)n : n); }
static u64 WINAPI c_memchr(const void *s, int c, u64 n) { if (nx_is32) n = (u32)n; const u8 *p = s; for (u64 i = 0; i < n; i++) if (p[i] == (u8)c) return (u64)(p + i); return 0; }
static int WINAPI c__memicmp(const void *a, const void *b, u64 n) { if (nx_is32) n = (u32)n; const u8 *x = a, *y = b; for (u64 i = 0; i < n; i++) { int d = tolower(x[i]) - tolower(y[i]); if (d) return d; } return 0; }
static u64 WINAPI c__memccpy(void *d, const void *s, int c, u64 n) { if (nx_is32) n = (u32)n; u8 *dd = d; const u8 *ss = s; for (u64 i = 0; i < n; i++) { dd[i] = ss[i]; if (ss[i] == (u8)c) return (u64)(dd + i + 1); } return 0; }
static int WINAPI c_memcpy_s(void *d, u64 dn, const void *s, u64 n) { if (nx_is32) { dn = (u32)dn; n = (u32)n; } if (n > dn) { memset(d, 0, dn); return 34; } memmove(d, s, n); return 0; }
static int WINAPI c_memmove_s(void *d, u64 dn, const void *s, u64 n) { return c_memcpy_s(d, dn, s, n); }
static u64 WINAPI c_strlen(const char *s) { return strlen(s); }
static u64 WINAPI c_strnlen(const char *s, u64 n) { if (nx_is32) n = (u32)n; u64 i = 0; while (i < n && s[i]) i++; return i; }
static u64 WINAPI c_strcpy(char *d, const char *s) { return (u64)strcpy(d, s); }
static u64 WINAPI c_strncpy(char *d, const char *s, u64 n) { if (nx_is32) n = (u32)n; u64 i = 0; for (; i < n && s[i]; i++) d[i] = s[i]; for (; i < n; i++) d[i] = 0; return (u64)d; }
static u64 WINAPI c_strcat(char *d, const char *s) { return (u64)strcat(d, s); }
static u64 WINAPI c_strncat(char *d, const char *s, u64 n) { if (nx_is32) n = (u32)n; char *e = d + strlen(d); u64 i = 0; for (; i < n && s[i]; i++) e[i] = s[i]; e[i] = 0; return (u64)d; }
static int WINAPI c_strcmp(const char *a, const char *b) { return strcmp(a, b); }
static int WINAPI c_strncmp(const char *a, const char *b, u64 n) { return strncmp(a, b, nx_is32 ? (u32)n : n); }
static int WINAPI c__stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
static int WINAPI c__strnicmp(const char *a, const char *b, u64 n) { return strncasecmp(a, b, nx_is32 ? (u32)n : n); }
static int WINAPI c_strcoll(const char *a, const char *b) { return strcmp(a, b); }
static u64 WINAPI c_strxfrm(char *d, const char *s, u64 n) { u64 l = strlen(s); if (nx_is32) n = (u32)n; if (l < n) strcpy(d, s); return l; }
static u64 WINAPI c_strchr(const char *s, int c) { return (u64)strchr(s, c); }
static u64 WINAPI c_strrchr(const char *s, int c) { return (u64)strrchr(s, c); }
static u64 WINAPI c_strstr(const char *a, const char *b) { return (u64)strstr(a, b); }
static u64 WINAPI c_strspn(const char *s, const char *a) { u64 i = 0; while (s[i] && strchr(a, s[i])) i++; return i; }
static u64 WINAPI c_strcspn(const char *s, const char *a) { u64 i = 0; while (s[i] && !strchr(a, s[i])) i++; return i; }
static u64 WINAPI c_strpbrk(const char *s, const char *a) { for (; *s; s++) if (strchr(a, *s)) return (u64)s; return 0; }
static char *tok_save;
static u64 WINAPI c_strtok_s(char *s, const char *d, u64 *ctx) {
    char *p = s ? s : (char *)nx_getp(ctx); if (!p) return 0; while (*p && strchr(d, *p)) p++; if (!*p) { nx_putp(ctx, 0); return 0; }
    char *t = p; while (*p && !strchr(d, *p)) p++; if (*p) *p++ = 0; nx_putp(ctx, (u64)p); return (u64)t;
}
static u64 WINAPI c_strtok(char *s, const char *d) { u64 c = (u64)tok_save; u64 r = c_strtok_s(s, d, &c); tok_save = (char *)c; return r; }
static u64 WINAPI c__strdup(const char *s) { return s ? (u64)nx_strdup(s) : 0; }
static u64 WINAPI c__strlwr(char *s) { for (char *p = s; *p; p++) *p = tolower(*p); return (u64)s; }
static u64 WINAPI c__strupr(char *s) { for (char *p = s; *p; p++) *p = toupper(*p); return (u64)s; }
static u64 WINAPI c__strrev(char *s) { int n = strlen(s); for (int i = 0; i < n / 2; i++) { char t = s[i]; s[i] = s[n - 1 - i]; s[n - 1 - i] = t; } return (u64)s; }
static u64 WINAPI c__strset(char *s, int c) { for (char *p = s; *p; p++) *p = c; return (u64)s; }
static int WINAPI c_strcpy_s(char *d, u64 n, const char *s) { if (nx_is32) n = (u32)n; u64 l = strlen(s); if (!d || l >= n) { if (d && n) d[0] = 0; return 34; } memcpy(d, s, l + 1); return 0; }
static int WINAPI c_strcat_s(char *d, u64 n, const char *s) { if (nx_is32) n = (u32)n; u64 a = strnlen(d, n), l = strlen(s); if (a + l >= n) { if (n) d[0] = 0; return 34; } memcpy(d + a, s, l + 1); return 0; }
static int WINAPI c_strncpy_s(char *d, u64 n, const char *s, u64 c) { if (nx_is32) { n = (u32)n; c = (u32)c; } u64 l = 0; while (l < c && s[l]) l++; if ((i64)c == -1 || (nx_is32 && c == 0xFFFFFFFF)) { l = strnlen(s, n - 1); } if (l >= n) { if (n) d[0] = 0; return 34; } memcpy(d, s, l); d[l] = 0; return 0; }
static int WINAPI c_strncat_s(char *d, u64 n, const char *s, u64 c) { if (nx_is32) { n = (u32)n; c = (u32)c; } u64 a = strnlen(d, n), l = 0; while (l < c && s[l]) l++; if (a + l >= n) { if (n) d[0] = 0; return 34; } memcpy(d + a, s, l); d[a + l] = 0; return 0; }
static const char *const errs[] = {"No error", "Operation not permitted", "No such file or directory", "No such process", "Interrupted function call", "Input/output error", "No such device or address", "Arg list too long", "Exec format error", "Bad file descriptor", "No child processes", "Resource temporarily unavailable", "Not enough space", "Permission denied", "Bad address", "Unknown error", "Resource device", "File exists", "Improper link", "No such device", "Not a directory", "Is a directory", "Invalid argument", "Too many open files in system", "Too many open files", "Inappropriate I/O control operation", "Unknown error", "File too large", "No space left on device", "Invalid seek", "Read-only file system", "Too many links", "Broken pipe", "Domain error", "Result too large"};
static u64 WINAPI c_strerror(int e) { return (u64)(e >= 0 && e < 35 ? errs[e] : "Unknown error"); }
static u64 WINAPI c__strerror(const char *m) { static char b[300]; snprintf(b, 300, "%s%s%s\n", m ? m : "", m ? ": " : "", errs[c_errno_v < 35 ? c_errno_v : 15]); return (u64)b; }
static int WINAPI c_strerror_s(char *b, u64 n, int e) { strncpy0(b, (const char *)c_strerror(e), nx_is32 ? (u32)n : n); return 0; }
static void WINAPI c_perror(const char *m) { char b[300]; snprintf(b, 300, "%s%s%s\n", m && *m ? m : "", m && *m ? ": " : "", errs[c_errno_v < 35 ? c_errno_v : 15]); st_write(&st[2], b, strlen(b)); }
/* anchas */
static u64 WINAPI c_wcslen(const WCHAR *s) { return wlen(s); }
static u64 WINAPI c_wcsnlen(const WCHAR *s, u64 n) { if (nx_is32) n = (u32)n; u64 i = 0; while (i < n && s[i]) i++; return i; }
static u64 WINAPI c_wcscpy(WCHAR *d, const WCHAR *s) { int i = 0; do d[i] = s[i]; while (s[i++]); return (u64)d; }
static u64 WINAPI c_wcsncpy(WCHAR *d, const WCHAR *s, u64 n) { if (nx_is32) n = (u32)n; u64 i = 0; for (; i < n && s[i]; i++) d[i] = s[i]; for (; i < n; i++) d[i] = 0; return (u64)d; }
static u64 WINAPI c_wcscat(WCHAR *d, const WCHAR *s) { c_wcscpy(d + wlen(d), s); return (u64)d; }
static u64 WINAPI c_wcsncat(WCHAR *d, const WCHAR *s, u64 n) { if (nx_is32) n = (u32)n; WCHAR *e = d + wlen(d); u64 i = 0; for (; i < n && s[i]; i++) e[i] = s[i]; e[i] = 0; return (u64)d; }
static int WINAPI c_wcscmp(const WCHAR *a, const WCHAR *b) { return cmpw(a, -1, b, -1, 0); }
static int WINAPI c_wcsncmp(const WCHAR *a, const WCHAR *b, u64 n) { if (nx_is32) n = (u32)n; for (u64 i = 0; i < n; i++) { if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1; if (!a[i]) return 0; } return 0; }
static int WINAPI c__wcsicmp(const WCHAR *a, const WCHAR *b) { return cmpw(a, -1, b, -1, 1); }
static int WINAPI c__wcsnicmp(const WCHAR *a, const WCHAR *b, u64 n) { if (nx_is32) n = (u32)n; for (u64 i = 0; i < n; i++) { u32 x = nx_wlower(a[i]), y = nx_wlower(b[i]); if (x != y) return x < y ? -1 : 1; if (!x) return 0; } return 0; }
static u64 WINAPI c_wcschr(const WCHAR *s, u32 c) { for (;; s++) { if (*s == (WCHAR)c) return (u64)s; if (!*s) return 0; } }
static u64 WINAPI c_wcsrchr(const WCHAR *s, u32 c) { const WCHAR *r = 0; for (;; s++) { if (*s == (WCHAR)c) r = s; if (!*s) return (u64)r; } }
static u64 WINAPI c_wcsstr(const WCHAR *a, const WCHAR *b) { int n = wlen(b); if (!n) return (u64)a; for (; *a; a++) if (!memcmp(a, b, n * 2)) return (u64)a; return 0; }
static u64 WINAPI c_wcsspn(const WCHAR *s, const WCHAR *a) { u64 i = 0; while (s[i] && c_wcschr(a, s[i])) i++; return i; }
static u64 WINAPI c_wcscspn(const WCHAR *s, const WCHAR *a) { u64 i = 0; while (s[i] && !c_wcschr(a, s[i])) i++; return i; }
static u64 WINAPI c_wcspbrk(const WCHAR *s, const WCHAR *a) { for (; *s; s++) if (c_wcschr(a, *s)) return (u64)s; return 0; }
static u64 WINAPI c__wcsdup(const WCHAR *s) { if (!s) return 0; int n = wlen(s); WCHAR *d = nx_alloc((n + 1) * 2); memcpy(d, s, (n + 1) * 2); return (u64)d; }
static u64 WINAPI c__wcslwr(WCHAR *s) { for (WCHAR *p = s; *p; p++) *p = nx_wlower(*p); return (u64)s; }
static u64 WINAPI c__wcsupr(WCHAR *s) { for (WCHAR *p = s; *p; p++) *p = nx_wupper(*p); return (u64)s; }
static u64 WINAPI c_wcstok(WCHAR *s, const WCHAR *d, u64 *ctx) { static u64 sv; u64 *c = ctx ? ctx : &sv; WCHAR *p = s ? s : (WCHAR *)(ctx ? nx_getp(c) : sv); if (!p) return 0; while (*p && c_wcschr(d, *p)) p++; if (!*p) { if (ctx) nx_putp(c, 0); else sv = 0; return 0; }
    WCHAR *t = p; while (*p && !c_wcschr(d, *p)) p++; if (*p) *p++ = 0; if (ctx) nx_putp(c, (u64)p); else sv = (u64)p; return (u64)t; }
static int WINAPI c_wcscpy_s(WCHAR *d, u64 n, const WCHAR *s) { if (nx_is32) n = (u32)n; u64 l = wlen(s); if (l >= n) { if (n) d[0] = 0; return 34; } memcpy(d, s, (l + 1) * 2); return 0; }
static int WINAPI c_wcscat_s(WCHAR *d, u64 n, const WCHAR *s) { if (nx_is32) n = (u32)n; u64 a = wlen(d), l = wlen(s); if (a + l >= n) { if (n) d[0] = 0; return 34; } memcpy(d + a, s, (l + 1) * 2); return 0; }
static int WINAPI c_wcsncpy_s(WCHAR *d, u64 n, const WCHAR *s, u64 c) { if (nx_is32) { n = (u32)n; c = (u32)c; } u64 l = 0; while (l < c && s[l]) l++; if (l >= n) { if (n) d[0] = 0; return 34; } memcpy(d, s, l * 2); d[l] = 0; return 0; }
static int WINAPI c_wcscoll(const WCHAR *a, const WCHAR *b) { return cmpw(a, -1, b, -1, 0); }
static u64 WINAPI c_wmemcpy(WCHAR *d, const WCHAR *s, u64 n) { return (u64)memmove(d, s, (nx_is32 ? (u32)n : n) * 2); }
static u64 WINAPI c_wmemset(WCHAR *d, u32 c, u64 n) { if (nx_is32) n = (u32)n; for (u64 i = 0; i < n; i++) d[i] = c; return (u64)d; }
/* caracteres */
static int WINAPI c_isalpha(int c) { return c >= -1 && c < 256 && (ctype_tab[c + 1] & 0x100); }
static int WINAPI c_isdigit(int c) { return c >= '0' && c <= '9'; }
static int WINAPI c_isalnum(int c) { return c_isalpha(c) || c_isdigit(c); }
static int WINAPI c_isspace(int c) { return c == ' ' || (c >= 9 && c <= 13); }
static int WINAPI c_isupper(int c) { return c >= 'A' && c <= 'Z'; }
static int WINAPI c_islower(int c) { return c >= 'a' && c <= 'z'; }
static int WINAPI c_isxdigit(int c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
static int WINAPI c_ispunct(int c) { return c > 32 && c < 127 && !c_isalnum(c); }
static int WINAPI c_isprint(int c) { return c >= 32 && c < 127; }
static int WINAPI c_isgraph(int c) { return c > 32 && c < 127; }
static int WINAPI c_iscntrl(int c) { return (c >= 0 && c < 32) || c == 127; }
static int WINAPI c_isblank(int c) { return c == ' ' || c == '\t'; }
static int WINAPI c_toupper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static int WINAPI c_tolower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int WINAPI c__isctype(int c, int m) { return c >= -1 && c < 256 ? ctype_tab[c + 1] & m : 0; }
static int WINAPI c___isascii(int c) { return (u32)c < 128; }
static int WINAPI c___toascii(int c) { return c & 0x7F; }
static int WINAPI c_iswctype(u32 c, u32 m) { return ctype1(c) & m; }
static int WINAPI c_iswalpha(u32 c) { return (ctype1(c) & 0x100) != 0; }
static int WINAPI c_iswdigit(u32 c) { return c >= '0' && c <= '9'; }
static int WINAPI c_iswalnum(u32 c) { return (ctype1(c) & 0x104) != 0; }
static int WINAPI c_iswspace(u32 c) { return (ctype1(c) & 8) != 0; }
static int WINAPI c_iswupper(u32 c) { return (ctype1(c) & 1) != 0; }
static int WINAPI c_iswlower(u32 c) { return (ctype1(c) & 2) != 0; }
static int WINAPI c_iswpunct(u32 c) { return (ctype1(c) & 16) != 0; }
static int WINAPI c_iswxdigit(u32 c) { return (ctype1(c) & 128) != 0; }
static int WINAPI c_iswprint(u32 c) { return c >= 32 && !(ctype1(c) & 32); }
static int WINAPI c_iswcntrl(u32 c) { return (ctype1(c) & 32) != 0; }
static u32 WINAPI c_towupper(u32 c) { return nx_wupper(c & 0xFFFF); }
static u32 WINAPI c_towlower(u32 c) { return nx_wlower(c & 0xFFFF); }
/* conversiones */
static i64 str2i(const char *s, char **e, int base, int uns) {
    const char *p = s; while (isspace((u8)*p)) p++; int neg = 0; if (*p == '-' || *p == '+') neg = *p++ == '-';
    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) { p += 2; base = 16; } else if (base == 0) base = *p == '0' ? 8 : 10;
    u64 v = 0; const char *st0 = p;
    for (; *p; p++) { int d = *p >= '0' && *p <= '9' ? *p - '0' : *p >= 'a' && *p <= 'z' ? *p - 'a' + 10 : *p >= 'A' && *p <= 'Z' ? *p - 'A' + 10 : 99; if (d >= base) break; v = v * base + d; }
    if (e) *e = (char *)(p == st0 ? s : p); return neg ? -(i64)v : (i64)v;
}
static LONG clamp32(i64 v) { return v > 0x7FFFFFFF ? 0x7FFFFFFF : v < -0x80000000LL ? (LONG)0x80000000 : (LONG)v; }
static int WINAPI c_atoi(const char *s) { return (int)str2i(s, 0, 10, 0); }
static LONG WINAPI c_atol(const char *s) { return (LONG)str2i(s, 0, 10, 0); }
static i64 WINAPI c__atoi64(const char *s) { return str2i(s, 0, 10, 0); }
static double WINAPI c_atof(const char *s) { return nx_strtod(s, 0); }
static LONG WINAPI c_strtol(const char *s, u64 *e, int b) { char *x; i64 v = str2i(s, &x, b, 0); if (e) nx_putp(e, (u64)x); LONG r = clamp32(v); if (r != v) c_errno_v = 34; return r; }
static u32 WINAPI c_strtoul(const char *s, u64 *e, int b) { char *x; i64 v = str2i(s, &x, b, 1); if (e) nx_putp(e, (u64)x); return (u32)v; }
static i64 WINAPI c__strtoi64(const char *s, u64 *e, int b) { char *x; i64 v = str2i(s, &x, b, 0); if (e) nx_putp(e, (u64)x); return v; }
static double WINAPI c_strtod(const char *s, u64 *e) { char *x; double v = nx_strtod(s, &x); if (e) nx_putp(e, (u64)x); return v; }
static float WINAPI c_strtof(const char *s, u64 *e) { return (float)c_strtod(s, e); }
static char *wto8(const WCHAR *w, char *o, int cap) { int i = 0; for (; w[i] && i < cap - 1; i++) o[i] = w[i] < 128 ? w[i] : '?'; o[i] = 0; return o; }
static LONG WINAPI c_wcstol(const WCHAR *s, u64 *e, int b) { char t[128], *x; wto8(s, t, 128); i64 v = str2i(t, &x, b, 0); if (e) nx_putp(e, (u64)(s + (x - t))); return clamp32(v); }
static u32 WINAPI c_wcstoul(const WCHAR *s, u64 *e, int b) { char t[128], *x; wto8(s, t, 128); i64 v = str2i(t, &x, b, 1); if (e) nx_putp(e, (u64)(s + (x - t))); return (u32)v; }
static i64 WINAPI c__wcstoi64(const WCHAR *s, u64 *e, int b) { char t[128], *x; wto8(s, t, 128); i64 v = str2i(t, &x, b, 0); if (e) nx_putp(e, (u64)(s + (x - t))); return v; }
static double WINAPI c_wcstod(const WCHAR *s, u64 *e) { char t[128], *x; wto8(s, t, 128); double v = nx_strtod(t, &x); if (e) nx_putp(e, (u64)(s + (x - t))); return v; }
static int WINAPI c__wtoi(const WCHAR *s) { char t[64]; return (int)str2i(wto8(s, t, 64), 0, 10, 0); }
static i64 WINAPI c__wtoi64(const WCHAR *s) { char t[64]; return str2i(wto8(s, t, 64), 0, 10, 0); }
static double WINAPI c__wtof(const WCHAR *s) { char t[128]; return nx_strtod(wto8(s, t, 128), 0); }
static int u2s(u64 v, int neg, char *b, int base) { char t[70]; int n = 0; do { int d = v % base; t[n++] = d < 10 ? '0' + d : 'a' + d - 10; v /= base; } while (v); int k = 0; if (neg) b[k++] = '-'; while (n) b[k++] = t[--n]; b[k] = 0; return k; }
static u64 WINAPI c__itoa(int v, char *b, int base) { u2s(base == 10 && v < 0 ? -(i64)v : (u32)v, base == 10 && v < 0, b, base); return (u64)b; }
static u64 WINAPI c__ltoa(LONG v, char *b, int base) { return c__itoa(v, b, base); }
static u64 WINAPI c__ultoa(u32 v, char *b, int base) { u2s(v, 0, b, base); return (u64)b; }
static u64 WINAPI c__i64toa(i64 v, char *b, int base) { u2s(base == 10 && v < 0 ? -(u64)v : (u64)v, base == 10 && v < 0, b, base); return (u64)b; }
static u64 WINAPI c__ui64toa(u64 v, char *b, int base) { u2s(v, 0, b, base); return (u64)b; }
static u64 w__i64toa(u32 *a) { return c__i64toa((i64)((u64)a[1] << 32 | a[0]), P(2), a[3]); }
static u64 w__ui64toa(u32 *a) { return c__ui64toa((u64)a[1] << 32 | a[0], P(2), a[3]); }
static int WINAPI c__itoa_s(int v, char *b, u64 n, int base) { char t[40]; c__itoa(v, t, base); return c_strcpy_s(b, n, t); }
static u64 WINAPI c__itow(int v, WCHAR *b, int base) { char t[40]; c__itoa(v, t, base); int i = 0; for (; t[i]; i++) b[i] = t[i]; b[i] = 0; return (u64)b; }
static u64 WINAPI c__ltow(LONG v, WCHAR *b, int base) { return c__itow(v, b, base); }
static u64 WINAPI c__gcvt(double v, int nd, char *b) { nx_out o = {0}; char f[16]; snprintf(f, 16, "%%.%dg", nd); u64 bits; memcpy(&bits, &v, 8); u32 a[2] = {(u32)bits, (u32)(bits >> 32)}; nx_va x; va_from32(&x, a); nx_vformat(&o, f, 0, &x, 1); memcpy(b, o.b, o.n); b[o.n] = 0; nx_free(o.b); return (u64)b; }
/* varios de stdlib */
static int WINAPI c_abs(int v) { return v < 0 ? -v : v; }
static LONG WINAPI c_labs(LONG v) { return v < 0 ? -v : v; }
static i64 WINAPI c__abs64(i64 v) { return v < 0 ? -v : v; }
static i64 WINAPI c_llabs(i64 v) { return v < 0 ? -v : v; }
static u64 WINAPI c_div(int a, int b) { u32 q = a / b, r = a % b; return (u64)r << 32 | q; }
static u32 rnd_state = 1;
static void WINAPI c_srand(u32 s) { rnd_state = s; }
static int WINAPI c_rand(void) { rnd_state = rnd_state * 214013 + 2531011; return (rnd_state >> 16) & 0x7FFF; }
static int WINAPI c_rand_s(u32 *v) { *v = rnd() ^ (u32)z_cycles(); return 0; }
static void swap_b(u8 *a, u8 *b, u64 n) { while (n--) { u8 t = *a; *a++ = *b; *b++ = t; } }
static int cmpcb(u64 cmp, void *a, void *b) { return (int)(u32)nx_call(cmp, 2, (u64)a, (u64)b); }
static void qs(u8 *b, u64 n, u64 sz, u64 cmp) {
    while (n > 1) {
        if (n < 8) { for (u64 i = 1; i < n; i++) for (u64 j = i; j > 0 && cmpcb(cmp, b + (j - 1) * sz, b + j * sz) > 0; j--) swap_b(b + (j - 1) * sz, b + j * sz, sz); return; }
        swap_b(b, b + (n / 2) * sz, sz); u64 last = 0;
        for (u64 i = 1; i < n; i++) if (cmpcb(cmp, b + i * sz, b) < 0) swap_b(b + ++last * sz, b + i * sz, sz);
        swap_b(b, b + last * sz, sz);
        if (last < n - last - 1) { qs(b, last, sz, cmp); b += (last + 1) * sz; n -= last + 1; } else { qs(b + (last + 1) * sz, n - last - 1, sz, cmp); n = last; }
    }
}
static void WINAPI c_qsort(void *b, u64 n, u64 sz, u64 cmp) { if (nx_is32) { n = (u32)n; sz = (u32)sz; cmp = (u32)cmp; } qs(b, n, sz, cmp); }
static u64 WINAPI c_bsearch(const void *k, const void *b, u64 n, u64 sz, u64 cmp) {
    if (nx_is32) { n = (u32)n; sz = (u32)sz; cmp = (u32)cmp; } u64 lo = 0, hi = n;
    while (lo < hi) { u64 m = (lo + hi) / 2; int c = cmpcb(cmp, (void *)k, (u8 *)b + m * sz); if (!c) return (u64)((u8 *)b + m * sz); if (c < 0) hi = m; else lo = m + 1; } return 0;
}
static u64 envcache[64]; static char envkey[64][64]; static int nenvc;
static u64 WINAPI c_getenv(const char *k) {
    char ku[128]; nx_a2u(k, -1, ku, 128); char *v = nx_getenv(ku); if (!v) return 0;
    for (int i = 0; i < nenvc; i++) if (!strcasecmp(envkey[i], ku)) { nx_free((void *)envcache[i]); char *a = nx_alloc(strlen(v) + 1); nx_u2a(v, a, strlen(v) + 1); envcache[i] = (u64)a; return (u64)a; }
    if (nenvc < 64) { strncpy0(envkey[nenvc], ku, 64); char *a = nx_alloc(strlen(v) + 1); nx_u2a(v, a, strlen(v) + 1); envcache[nenvc++] = (u64)a; return (u64)a; }
    return 0;
}
static u64 WINAPI c__wgetenv(const WCHAR *k) { char ku[128]; nx_w2u(k, -1, ku, 128); char *v = nx_getenv(ku); if (!v) return 0; WCHAR *w = nx_alloc((strlen(v) + 1) * 2); nx_u2w(v, w, strlen(v) + 1); return (u64)w; }
static int WINAPI c_getenv_s(u64 *n, char *b, u64 cap, const char *k) { u64 v = c_getenv(k); if (nx_is32) cap = (u32)cap; if (!v) { nx_putp(n, 0); if (b && cap) b[0] = 0; return 0; } u64 l = strlen((char *)v) + 1; nx_putp(n, l); if (b && l <= cap) memcpy(b, (char *)v, l); return 0; }
static int WINAPI c__putenv(const char *s) { char u[600]; nx_a2u(s, -1, u, 600); char *e = strchr(u, '='); if (!e) return -1; *e = 0; env_set(u, e[1] ? e + 1 : 0); return 0; }
static int WINAPI c__putenv_s(const char *k, const char *v) { char a[200], b[600]; nx_a2u(k, -1, a, 200); nx_a2u(v, -1, b, 600); env_set(a, b[0] ? b : 0); return 0; }
static int WINAPI c_system(const char *c) { if (!c) return 0; c_errno_v = 2; nx_note("nectar: system() no esta disponible"); return -1; }
static u64 exitfn[64]; static int nexitfn;
static int WINAPI c_atexit(u64 f) { if (nexitfn < 64) exitfn[nexitfn++] = nx_is32 ? (u32)f : f; return 0; }
static u64 WINAPI c__onexit(u64 f) { c_atexit(f); return f; }
static u64 WINAPI c___dllonexit(u64 f, u64 b, u64 e) { return c__onexit(f); }
static int WINAPI c__crt_atexit(u64 f) { return c_atexit(f); }
static void run_atexit(void) { while (nexitfn > 0) { u64 f = exitfn[--nexitfn]; nx_call(f, 0); } }
NORET static void WINAPI c_exit(int code) { run_atexit(); k_ExitProcess(code); }
NORET static void WINAPI c__exit(int code) { k_ExitProcess(code); }
static void WINAPI c__cexit(void) { run_atexit(); nx_crt_flush(); }
static void WINAPI c__c_exit(void) { nx_crt_flush(); }
NORET static void WINAPI c_abort(void) { nx_fatal("Néctar", tr("El programa ha terminado de forma anormal (abort).")); }
NORET static void WINAPI c__amsg_exit(int n) { char m[120]; snprintf(m, 120, tr("Error de la biblioteca de C del programa (R60%02d)."), n); nx_fatal("Néctar", m); }
NORET static void WINAPI c__purecall(void) { nx_fatal("Néctar", tr("El programa ha llamado a una función virtual pura.")); }
NORET static void WINAPI c_terminate(void) { nx_fatal("Néctar", tr("El programa ha terminado (terminate).")); }
NORET static void WINAPI c__CxxThrowException(void *o, void *t) { k_RaiseException(0xE06D7363, 1, 0, 0); for (;;); }
NORET static void WINAPI c__invalid_parameter_noinfo_noreturn(void) { nx_fatal("Néctar", tr("El programa ha pasado un parámetro no válido a la biblioteca de C.")); }
static void WINAPI c__invalid_parameter_noinfo(void) { nx_log("parametro no valido en el CRT"); }
static u64 WINAPI c__set_invalid_parameter_handler(u64 h) { return 0; }
/* onexit de ucrt: {primero, ultimo, fin} */
static int WINAPI c__initialize_onexit_table(u64 *t) { u8 *p = (u8 *)t; nx_putp(p, 0); nx_putp(p + PSZ, 0); nx_putp(p + 2 * PSZ, 0); return 0; }
static int WINAPI c__register_onexit_function(u64 *t, u64 f) {
    u8 *p = (u8 *)t; u64 first = nx_getp(p), last = nx_getp(p + PSZ), end = nx_getp(p + 2 * PSZ);
    if (last == end) { u64 n = first ? (end - first) / PSZ : 0, nn = n ? n * 2 : 32; u8 *q = nx_alloc(nn * PSZ); if (first) { memcpy(q, (void *)first, n * PSZ); nx_free((void *)first); } last = (u64)q + (last - first); first = (u64)q; end = first + nn * PSZ; }
    nx_putp((void *)last, f); last += PSZ; nx_putp(p, first); nx_putp(p + PSZ, last); nx_putp(p + 2 * PSZ, end); return 0;
}
static int WINAPI c__execute_onexit_table(u64 *t) { u8 *p = (u8 *)t; u64 first = nx_getp(p), last = nx_getp(p + PSZ); while (last > first) { last -= PSZ; u64 f = nx_getp((void *)last); if (f) nx_call(f, 0); } c__initialize_onexit_table(t); return 0; }
/* arranque */
static void WINAPI c__initterm(u64 *a, u64 *b) { for (u8 *p = (u8 *)a; p < (u8 *)b; p += PSZ) { u64 f = nx_getp(p); if (f) nx_call(f, 0); } }
static int WINAPI c__initterm_e(u64 *a, u64 *b) { for (u8 *p = (u8 *)a; p < (u8 *)b; p += PSZ) { u64 f = nx_getp(p); if (f) { int r = (int)nx_call(f, 0); if (r) return r; } } return 0; }
static int args_done;
static void build_args(void) {
    if (args_done) return; args_done = 1;
    char *cl = (char *)nx_cmdline_a; int n = 0; char *argv[128]; char buf[4096]; int k = 0;
    for (const char *p = cl; *p && n < 127; ) {
        while (*p == ' ' || *p == '\t') p++; if (!*p) break; argv[n++] = buf + k; int q = 0;
        for (; *p && (q || (*p != ' ' && *p != '\t')); p++) {
            if (*p == '\\') { int bs = 0; while (p[bs] == '\\') bs++; if (p[bs] == '"') { for (int i = 0; i < bs / 2; i++) buf[k++] = '\\'; p += bs; if (bs & 1) buf[k++] = '"'; else { q = !q; } continue; } for (int i = 0; i < bs; i++) buf[k++] = '\\'; p += bs - 1; continue; }
            if (*p == '"') { if (q && p[1] == '"') { buf[k++] = '"'; p++; } else q = !q; continue; }
            buf[k++] = *p; if (k > 4000) break;
        }
        buf[k++] = 0;
    }
    u8 *av = nx_calloc((n + 1) * 8), *wv = nx_calloc((n + 1) * 8);
    for (int i = 0; i < n; i++) { nx_putp(av + i * PSZ, (u64)nx_strdup(argv[i])); char u[1200]; nx_a2u(argv[i], -1, u, 1200); WCHAR *w = nx_alloc(strlen(u) * 2 + 2); nx_u2w(u, w, strlen(u) + 1); nx_putp(wv + i * PSZ, (u64)w); }
    c_argc_v = n; c_argv_v = (u64)av; c_wargv_v = (u64)wv;
    /* entorno: char ** y WCHAR ** */
    u8 *ev = nx_calloc((nenv + 1) * 8), *wev = nx_calloc((nenv + 1) * 8);
    for (int i = 0; i < nenv; i++) { char *a = nx_alloc(strlen(env[i]) + 1); nx_u2a(env[i], a, strlen(env[i]) + 1); nx_putp(ev + i * PSZ, (u64)a); WCHAR *w = nx_alloc(strlen(env[i]) * 2 + 2); nx_u2w(env[i], w, strlen(env[i]) + 1); nx_putp(wev + i * PSZ, (u64)w); }
    c_environ_v = (u64)ev; c_wenviron_v = (u64)wev; c_initenv_v = c_environ_v; c_acmdln_v = nx_cmdline_a; c_wcmdln_v = nx_cmdline_w;
}
static int WINAPI c___getmainargs(int *ac, u64 *av, u64 *ev, int glob, void *si) { build_args(); *ac = c_argc_v; nx_putp(av, c_argv_v); nx_putp(ev, c_environ_v); return 0; }
static int WINAPI c___wgetmainargs(int *ac, u64 *av, u64 *ev, int glob, void *si) { build_args(); *ac = c_argc_v; nx_putp(av, c_wargv_v); nx_putp(ev, c_wenviron_v); return 0; }
static int WINAPI c__configure_narrow_argv(int m) { build_args(); return 0; }
static int WINAPI c__initialize_narrow_environment(void) { build_args(); return 0; }
static u64 WINAPI c__get_initial_narrow_environment(void) { build_args(); return c_environ_v; }
static u64 WINAPI c__get_initial_wide_environment(void) { build_args(); return c_wenviron_v; }
static void WINAPI c___set_app_type(int t) { }
static int WINAPI c__set_fmode(int m) { c_fmode_v = m; return 0; }
static int WINAPI c__get_fmode(int *m) { *m = c_fmode_v; return 0; }
static void WINAPI c___setusermatherr(u64 f) { }
static int WINAPI c__configthreadlocale(int m) { return 2; }
static int WINAPI c__seh_filter_exe(u32 c, void *p) { return 0; }
static int WINAPI c__XcptFilter(u32 c, void *p) { return 0; }
static int WINAPI c__except_handler(void) { return 1; }   /* ExceptionContinueSearch */
static u32 fpcw = 0x9001F;
static u32 WINAPI c__controlfp(u32 n, u32 m) { fpcw = (fpcw & ~m) | (n & m); return fpcw; }
static int WINAPI c__controlfp_s(u32 *c, u32 n, u32 m) { u32 r = c__controlfp(n, m); if (c) *c = r; return 0; }
static u32 WINAPI c__clearfp(void) { return 0; }
static void WINAPI c__fpreset(void) { }
static int *WINAPI c___fpecode(void) { static int v; return &v; }
static u64 WINAPI c___current_exception(void) { static u64 v; return (u64)&v; }
static void WINAPI c___std_exception_copy(const u64 *from, u64 *to) {
    u64 w = nx_getp(from); u8 df = *((u8 *)from + PSZ);
    if (df && w) { u64 n = strlen((char *)w) + 1; char *c = nx_alloc(n); memcpy(c, (char *)w, n); nx_putp(to, (u64)c); *((u8 *)to + PSZ) = 1; } else { nx_putp(to, w); *((u8 *)to + PSZ) = 0; }
}
static void WINAPI c___std_exception_destroy(u64 *e) { if (*((u8 *)e + PSZ)) nx_free((void *)nx_getp(e)); nx_putp(e, 0); *((u8 *)e + PSZ) = 0; }
static void WINAPI c___std_type_info_destroy_list(void *p) { }
static int WINAPI c___std_type_info_compare(const u64 *a, const u64 *b) { if (a == b) return 0; const char *x = (const char *)a + PSZ + 1, *y = (const char *)b + PSZ + 1; return strcmp(x, y); }
static void *sigs[32];
static u64 WINAPI c_signal(int s, u64 h) { if (s < 0 || s >= 32) return (u64)-1; u64 o = (u64)sigs[s]; sigs[s] = (void *)h; return o; }
static int WINAPI c_raise(int s) { u64 h = s >= 0 && s < 32 ? (u64)sigs[s] : 0; if (h > 1) { nx_call(h, 1, (u64)s); return 0; } if (h == 1) return 0; c_exit(3); }
/* hilos del CRT */
static u64 WINAPI c__beginthreadex(void *sec, u32 stack, u64 start, u64 arg, u32 fl, u32 *tid) { return k_CreateThread(sec, stack, start, arg, fl, tid); }
static u64 WINAPI c__beginthread(u64 start, u32 stack, u64 arg) { HANDLE h = k_CreateThread(0, stack, start, arg, 0, 0); return h ? h : (u64)-1; }
NORET static void WINAPI c__endthreadex(u32 c) { k_ExitThread(c); }
NORET static void WINAPI c__endthread(void) { k_ExitThread(0); }
static void WINAPI c__lock(int n) { }
static u32 WINAPI c__getpid(void) { return 0x40; }
static void WINAPI c__sleep(u32 ms) { k_Sleep(ms); }

/* ---------- matematicas (x87) ---------- */
static long double x_sin(long double x) { long double r; __asm__("fsin" : "=t"(r) : "0"(x)); return r; }
static long double x_cos(long double x) { long double r; __asm__("fcos" : "=t"(r) : "0"(x)); return r; }
static long double x_tan(long double x) { long double r; __asm__("fptan; fstp %%st(0)" : "=t"(r) : "0"(x)); return r; }
static long double x_atan2(long double y, long double x) { long double r; __asm__("fpatan" : "=t"(r) : "0"(x), "u"(y) : "st(1)"); return r; }
static long double x_l2(long double x) { long double r; __asm__("fld1; fxch %%st(1); fyl2x" : "=t"(r) : "0"(x)); return r; }
static long double x_exp2(long double x) { long double r; __asm__("fld %%st(0); frndint; fxch %%st(1); fsub %%st(1), %%st; f2xm1; fld1; faddp; fscale; fstp %%st(1)" : "=t"(r) : "0"(x)); return r; }
static long double x_fmod(long double x, long double y) { long double r; __asm__("1: fprem; fnstsw %%ax; sahf; jp 1b" : "=t"(r) : "0"(x), "u"(y) : "ax", "cc"); return r; }
static long double x_scale(long double x, long double n) { long double r; __asm__("fscale" : "=t"(r) : "0"(x), "u"(n)); return r; }
static int isnan_d(double v) { return v != v; }
static double m_sqrt(double x) { return nx_sqrt(x); }
static double m_sin(double x) { return x_sin(x); } static double m_cos(double x) { return x_cos(x); } static double m_tan(double x) { return x_tan(x); }
static double m_atan(double x) { return x_atan2(x, 1); } static double m_atan2(double y, double x) { return x_atan2(y, x); }
static double m_asin(double x) { return x_atan2(x, nx_sqrt((1 - x) * (1 + x))); } static double m_acos(double x) { return x_atan2(nx_sqrt((1 - x) * (1 + x)), x); }
static double m_log(double x) { if (x < 0) return __builtin_nan(""); if (x == 0) return -__builtin_inf(); return x_l2(x) * 0.6931471805599453094L; }
static double m_log10(double x) { if (x < 0) return __builtin_nan(""); if (x == 0) return -__builtin_inf(); return x_l2(x) * 0.30102999566398119521L; }
static double m_log2(double x) { if (x <= 0) return x == 0 ? -__builtin_inf() : __builtin_nan(""); return x_l2(x); }
static double m_exp(double x) { if (x > 709.8) return __builtin_inf(); if (x < -745.2) return 0; return x_exp2(x * 1.4426950408889634074L); }
static double m_exp2(double x) { return x_exp2(x); }
static double m_floor(double x) { if (isnan_d(x) || x >= 4.5e15 || x <= -4.5e15) return x; i64 i = (i64)x; double d = i; return d > x ? d - 1 : d; }
static double m_ceil(double x) { if (isnan_d(x) || x >= 4.5e15 || x <= -4.5e15) return x; i64 i = (i64)x; double d = i; return d < x ? d + 1 : d; }
static double m_trunc(double x) { if (isnan_d(x) || x >= 4.5e15 || x <= -4.5e15) return x; return (double)(i64)x; }
static double m_round(double x) { return x < 0 ? -m_floor(-x + 0.5) : m_floor(x + 0.5); }
static double m_fabs(double x) { return x < 0 ? -x : x; }
static double m_pow(double x, double y) {
    if (y == 0) return 1; if (isnan_d(x) || isnan_d(y)) return __builtin_nan("");
    if (x == 0) return y > 0 ? 0 : __builtin_inf();
    int yi = y == m_floor(y) && m_fabs(y) < 9.0e15; long double ax = x < 0 ? -(long double)x : x;
    if (x < 0 && !yi) return __builtin_nan("");
    long double r = x_exp2(y * x_l2(ax)); if (x < 0 && ((i64)y & 1)) r = -r; return r;
}
static double m_fmod(double x, double y) { if (y == 0) return __builtin_nan(""); return x_fmod(x, y); }
static double m_sinh(double x) { double e = m_exp(x); return (e - 1 / e) / 2; } static double m_cosh(double x) { double e = m_exp(x); return (e + 1 / e) / 2; }
static double m_tanh(double x) { if (x > 20) return 1; if (x < -20) return -1; double e = m_exp(2 * x); return (e - 1) / (e + 1); }
static double m_hypot(double x, double y) { return nx_sqrt(x * x + y * y); }
static double m_ldexp(double x, int n) { return x_scale(x, n); }
static double m_cbrt(double x) { return x < 0 ? -m_pow(-x, 1.0 / 3) : m_pow(x, 1.0 / 3); }
static double m_frexp(double x, int *e) {
    if (x == 0 || isnan_d(x) || x == __builtin_inf() || x == -__builtin_inf()) { *e = 0; return x; }
    u64 b; memcpy(&b, &x, 8); int ex = (b >> 52) & 0x7FF, adj = 0;
    if (!ex) { x *= 18014398509481984.0; memcpy(&b, &x, 8); ex = (b >> 52) & 0x7FF; adj = -54; }
    *e = ex - 1022 + adj; b = (b & ~(0x7FFULL << 52)) | (1022ULL << 52); memcpy(&x, &b, 8); return x;
}
static double m_modf(double x, double *ip) { double t = m_trunc(x); *ip = t; return x - t; }
#define MATH1(n) static double WINAPI c_##n(double x) { return m_##n(x); } static u64 w_##n(u32 *a) { double x; memcpy(&x, a, 8); fret(m_##n(x)); return 0; } \
    static float WINAPI c_##n##f(float x) { return (float)m_##n(x); } static u64 w_##n##f(u32 *a) { float x; memcpy(&x, a, 4); fret(m_##n(x)); return 0; }
#define MATH2(n) static double WINAPI c_##n(double x, double y) { return m_##n(x, y); } static u64 w_##n(u32 *a) { double x, y; memcpy(&x, a, 8); memcpy(&y, a + 2, 8); fret(m_##n(x, y)); return 0; } \
    static float WINAPI c_##n##f(float x, float y) { return (float)m_##n(x, y); } static u64 w_##n##f(u32 *a) { float x, y; memcpy(&x, a, 4); memcpy(&y, a + 1, 4); fret(m_##n(x, y)); return 0; }
MATH1(sqrt) MATH1(sin) MATH1(cos) MATH1(tan) MATH1(atan) MATH1(asin) MATH1(acos) MATH1(log) MATH1(log10) MATH1(log2) MATH1(exp) MATH1(exp2) MATH1(floor) MATH1(ceil)
MATH1(fabs) MATH1(sinh) MATH1(cosh) MATH1(tanh) MATH1(trunc) MATH1(round) MATH1(cbrt) MATH2(atan2) MATH2(pow) MATH2(fmod) MATH2(hypot)
static double WINAPI c_ldexp(double x, int n) { return m_ldexp(x, n); } static u64 w_ldexp(u32 *a) { double x; memcpy(&x, a, 8); fret(m_ldexp(x, (int)a[2])); return 0; }
static double WINAPI c_frexp(double x, int *e) { return m_frexp(x, e); } static u64 w_frexp(u32 *a) { double x; memcpy(&x, a, 8); fret(m_frexp(x, P(2))); return 0; }
static double WINAPI c_modf(double x, double *i) { return m_modf(x, i); } static u64 w_modf(u32 *a) { double x; memcpy(&x, a, 8); fret(m_modf(x, P(2))); return 0; }
static u64 w_atof(u32 *a) { fret(nx_strtod(P(0), 0)); return 0; }
static u64 w_strtod(u32 *a) { char *e; fret(nx_strtod(P(0), &e)); if (a[1]) *(u32 *)P(1) = (u32)(u64)e; return 0; }
static u64 w_wcstod(u32 *a) { u64 e; fret(c_wcstod(P(0), a[1] ? &e : 0)); if (a[1]) *(u32 *)P(1) = (u32)e; return 0; }
static int WINAPI c__isnan(double x) { return isnan_d(x); } static u64 w__isnan(u32 *a) { double x; memcpy(&x, a, 8); return isnan_d(x); }
static int WINAPI c__finite(double x) { return !isnan_d(x) && x != __builtin_inf() && x != -__builtin_inf(); } static u64 w__finite(u32 *a) { double x; memcpy(&x, a, 8); return c__finite(x); }
static double WINAPI c__copysign(double x, double y) { return (y < 0) != (x < 0) ? -x : x; }
static i64 WINAPI c_llround(double x) { return (i64)m_round(x); }
static LONG WINAPI c_lround(double x) { return (LONG)m_round(x); }
static u64 w_lround(u32 *a) { double x; memcpy(&x, a, 8); return (u32)(LONG)m_round(x); }

/* ---------- hora ---------- */
static u8 tmbuf[64]; static char ascbuf[32];
static i64 now_s(void) { return (i64)((nx_now_ft() - FT_EPOCH) / 10000000ULL); }
static void to_tm(i64 t, int *tm) { i64 d = t / 86400, s = t % 86400; if (s < 0) { s += 86400; d--; } int y, m, dd; nx_civil(d, &y, &m, &dd); tm[0] = s % 60; tm[1] = s / 60 % 60; tm[2] = s / 3600; tm[3] = dd; tm[4] = m - 1; tm[5] = y - 1900; tm[6] = (d + 4) % 7; if (tm[6] < 0) tm[6] += 7; tm[7] = (int)(d - nx_days(y, 1, 1)); tm[8] = 0; }
static i64 from_tm(int *tm) { int y = tm[5] + 1900, m = tm[4]; y += m / 12; m %= 12; if (m < 0) { m += 12; y--; } i64 t = nx_days(y, m + 1, 1) * 86400 + (i64)(tm[3] - 1) * 86400 + tm[2] * 3600 + tm[1] * 60 + tm[0]; to_tm(t, tm); return t; }
static i64 WINAPI c__time64(i64 *t) { i64 v = now_s(); if (t) *t = v; return v; }
static i32 WINAPI c__time32(i32 *t) { i32 v = (i32)now_s(); if (t) *t = v; return v; }
static i64 WINAPI c_time(void *t) { i64 v = now_s(); if (t) { if (nx_is32) *(i32 *)t = (i32)v; else *(i64 *)t = v; } return v; }
static u64 WINAPI c__localtime64(const i64 *t) { to_tm(*t, (int *)tmbuf); return (u64)tmbuf; }
static u64 WINAPI c__localtime32(const i32 *t) { to_tm(*t, (int *)tmbuf); return (u64)tmbuf; }
static u64 WINAPI c_localtime(const void *t) { to_tm(nx_is32 ? *(const i32 *)t : *(const i64 *)t, (int *)tmbuf); return (u64)tmbuf; }
static int WINAPI c__localtime64_s(int *tm, const i64 *t) { to_tm(*t, tm); return 0; }
static int WINAPI c__localtime32_s(int *tm, const i32 *t) { to_tm(*t, tm); return 0; }
static i64 WINAPI c__mktime64(int *tm) { return from_tm(tm); }
static i32 WINAPI c__mktime32(int *tm) { return (i32)from_tm(tm); }
static i64 WINAPI c_mktime(int *tm) { return from_tm(tm); }
static u64 WINAPI c_asctime(const int *tm) { static const char *D[] = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"}, *M[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
    snprintf(ascbuf, 32, "%s %s %2d %02d:%02d:%02d %d\n", D[(tm[6] % 7 + 7) % 7], M[(tm[4] % 12 + 12) % 12], tm[3], tm[2], tm[1], tm[0], tm[5] + 1900); return (u64)ascbuf; }
static u64 WINAPI c_ctime(const void *t) { return c_asctime((int *)c_localtime(t)); }
static u64 WINAPI c__ctime64(const i64 *t) { return c_asctime((int *)c__localtime64(t)); }
static u64 WINAPI c__ctime32(const i32 *t) { return c_asctime((int *)c__localtime32(t)); }
static double WINAPI c__difftime64(i64 a, i64 b) { return (double)(a - b); }
static u64 w__difftime64(u32 *a) { fret((double)((i64)((u64)a[1] << 32 | a[0]) - (i64)((u64)a[3] << 32 | a[2]))); return 0; }
static u64 w__difftime32(u32 *a) { fret((double)((i32)a[0] - (i32)a[1])); return 0; }
static i32 WINAPI c_clock(void) { static u64 t0; if (!t0) t0 = z_ms() - 1; return (i32)(z_ms() - t0); }
static u64 strftime_u(char *o, u64 max, const char *f, const int *tm) {
    static const char *D[] = {"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"}, *M[] = {"January","February","March","April","May","June","July","August","September","October","November","December"};
    char t[1024]; int k = 0;
    for (; *f && k < 1000; f++) { if (*f != '%') { t[k++] = *f; continue; } f++; if (*f == '#') f++;
        switch (*f) { case 'a': k += snprintf(t + k, 1024 - k, "%.3s", D[tm[6] % 7]); break; case 'A': k += snprintf(t + k, 1024 - k, "%s", D[tm[6] % 7]); break;
        case 'b': case 'h': k += snprintf(t + k, 1024 - k, "%.3s", M[tm[4] % 12]); break; case 'B': k += snprintf(t + k, 1024 - k, "%s", M[tm[4] % 12]); break;
        case 'c': k += snprintf(t + k, 1024 - k, "%02d/%02d/%02d %02d:%02d:%02d", tm[4] + 1, tm[3], tm[5] % 100, tm[2], tm[1], tm[0]); break;
        case 'd': k += snprintf(t + k, 1024 - k, "%02d", tm[3]); break; case 'H': k += snprintf(t + k, 1024 - k, "%02d", tm[2]); break;
        case 'I': k += snprintf(t + k, 1024 - k, "%02d", tm[2] % 12 ? tm[2] % 12 : 12); break; case 'j': k += snprintf(t + k, 1024 - k, "%03d", tm[7] + 1); break;
        case 'm': k += snprintf(t + k, 1024 - k, "%02d", tm[4] + 1); break; case 'M': k += snprintf(t + k, 1024 - k, "%02d", tm[1]); break;
        case 'p': k += snprintf(t + k, 1024 - k, "%s", tm[2] < 12 ? "AM" : "PM"); break; case 'S': k += snprintf(t + k, 1024 - k, "%02d", tm[0]); break;
        case 'w': k += snprintf(t + k, 1024 - k, "%d", tm[6]); break; case 'x': k += snprintf(t + k, 1024 - k, "%02d/%02d/%02d", tm[4] + 1, tm[3], tm[5] % 100); break;
        case 'X': case 'T': k += snprintf(t + k, 1024 - k, "%02d:%02d:%02d", tm[2], tm[1], tm[0]); break; case 'y': k += snprintf(t + k, 1024 - k, "%02d", tm[5] % 100); break;
        case 'Y': k += snprintf(t + k, 1024 - k, "%d", tm[5] + 1900); break; case 'F': k += snprintf(t + k, 1024 - k, "%d-%02d-%02d", tm[5] + 1900, tm[4] + 1, tm[3]); break;
        case 'D': k += snprintf(t + k, 1024 - k, "%02d/%02d/%02d", tm[4] + 1, tm[3], tm[5] % 100); break; case 'R': k += snprintf(t + k, 1024 - k, "%02d:%02d", tm[2], tm[1]); break;
        case 'e': k += snprintf(t + k, 1024 - k, "%2d", tm[3]); break; case 'n': t[k++] = '\n'; break; case 't': t[k++] = '\t'; break;
        case 'z': case 'Z': break; case '%': t[k++] = '%'; break; default: t[k++] = '%'; t[k++] = *f; break; } }
    t[k] = 0; if ((u64)k >= max) { if (max) o[0] = 0; return 0; } memcpy(o, t, k + 1); return k;
}
static u64 WINAPI c_strftime(char *o, u64 max, const char *f, const int *tm) { return strftime_u(o, nx_is32 ? (u32)max : max, f, tm); }
static u64 WINAPI c_wcsftime(WCHAR *o, u64 max, const WCHAR *f, const int *tm) { char ff[256], t[1024]; wto8(f, ff, 256); u64 n = strftime_u(t, 1024, ff, tm); if (nx_is32) max = (u32)max; if (n >= max) return 0; for (u64 i = 0; i <= n; i++) o[i] = (u8)t[i]; return n; }
static u64 WINAPI c__strdate(char *b) { int tm[9]; to_tm(now_s(), tm); snprintf(b, 9, "%02d/%02d/%02d", tm[4] + 1, tm[3], tm[5] % 100); return (u64)b; }
static u64 WINAPI c__strtime(char *b) { int tm[9]; to_tm(now_s(), tm); snprintf(b, 9, "%02d:%02d:%02d", tm[2], tm[1], tm[0]); return (u64)b; }
static void WINAPI c__tzset(void) { }
static void WINAPI c__ftime(u8 *p) { u64 ms = (nx_now_ft() - FT_EPOCH) / 10000; *(i32 *)p = ms / 1000; *(u16 *)(p + 4) = ms % 1000; *(i16 *)(p + 6) = 0; *(i16 *)(p + 8) = 0; }
static void WINAPI c__ftime64(u8 *p) { u64 ms = (nx_now_ft() - FT_EPOCH) / 10000; *(i64 *)p = ms / 1000; *(u16 *)(p + 8) = ms % 1000; *(i16 *)(p + 10) = 0; *(i16 *)(p + 12) = 0; }

/* ---------- sistema de archivos ---------- */
static int stat_u(const char *u, u8 *o, int kind) {   /* kind: 0 _stat32, 1 _stat64i32, 2 _stat64, 3 _stati64 (32) */
    char z[320]; nx_path(u, z, 320); zdirent d; if (z_stat(z, &d)) { c_errno_v = 2; return -1; }
    u16 mode = d.is_dir ? 0x4000 | 0x1FF : 0x8000 | 0x1B6; i64 t = now_s(); int drv = toupper(u[0] && u[1] == ':' ? u[0] : nx_cdir[0]) - 'A';
    memset(o, 0, kind == 2 ? 56 : kind == 0 ? 36 : 48); *(u32 *)o = drv; *(u16 *)(o + 6) = mode; *(i16 *)(o + 8) = 1; *(u32 *)(o + 16) = drv;
    if (kind == 0) { *(i32 *)(o + 20) = (i32)d.size; *(i32 *)(o + 24) = t; *(i32 *)(o + 28) = t; *(i32 *)(o + 32) = t; }
    else if (kind == 1) { *(i32 *)(o + 20) = (i32)d.size; *(i64 *)(o + 24) = t; *(i64 *)(o + 32) = t; *(i64 *)(o + 40) = t; }
    else if (kind == 2) { *(i64 *)(o + 24) = d.size; *(i64 *)(o + 32) = t; *(i64 *)(o + 40) = t; *(i64 *)(o + 48) = t; }
    else { *(i64 *)(o + 24) = d.size; *(i32 *)(o + 32) = t; *(i32 *)(o + 36) = t; *(i32 *)(o + 40) = t; }
    return 0;
}
static int WINAPI c__stat(const char *n, u8 *o) { char u[600]; nx_a2u(n, -1, u, 600); return stat_u(u, o, nx_is32 ? 0 : 1); }
static int WINAPI c__stat32(const char *n, u8 *o) { char u[600]; nx_a2u(n, -1, u, 600); return stat_u(u, o, 0); }
static int WINAPI c__stat64(const char *n, u8 *o) { char u[600]; nx_a2u(n, -1, u, 600); return stat_u(u, o, 2); }
static int WINAPI c__stat64i32(const char *n, u8 *o) { char u[600]; nx_a2u(n, -1, u, 600); return stat_u(u, o, 1); }
static int WINAPI c__stati64(const char *n, u8 *o) { char u[600]; nx_a2u(n, -1, u, 600); return stat_u(u, o, nx_is32 ? 3 : 2); }
static int WINAPI c__wstat(const WCHAR *n, u8 *o) { char u[600]; nx_w2u(n, -1, u, 600); return stat_u(u, o, nx_is32 ? 0 : 1); }
static int WINAPI c__wstat64(const WCHAR *n, u8 *o) { char u[600]; nx_w2u(n, -1, u, 600); return stat_u(u, o, 2); }
static int fstat_k(int fd, u8 *o, int kind) { nx_fd *f = fd_get(fd); if (!f) return -1; nx_obj *x = nx_hget(f->h, 0); memset(o, 0, kind == 2 ? 56 : kind == 0 ? 36 : 48);
    if (x && x->type == HT_FILE && x->name) { char w[320]; nx_winpath(x->name, w, 320); return stat_u(w, o, kind); } *(u16 *)(o + 6) = 0x2000 | 0x1B6; return 0; }
static int WINAPI c__fstat(int fd, u8 *o) { return fstat_k(fd, o, nx_is32 ? 0 : 1); }
static int WINAPI c__fstat32(int fd, u8 *o) { return fstat_k(fd, o, 0); }
static int WINAPI c__fstat64(int fd, u8 *o) { return fstat_k(fd, o, 2); }
static int WINAPI c__fstat64i32(int fd, u8 *o) { return fstat_k(fd, o, 1); }
static int WINAPI c__fstati64(int fd, u8 *o) { return fstat_k(fd, o, nx_is32 ? 3 : 2); }
static int WINAPI c__access(const char *n, int m) { char u[600]; nx_a2u(n, -1, u, 600); char z[320]; nx_path(u, z, 320); zdirent d; if (z_stat(z, &d)) { c_errno_v = 2; return -1; } return 0; }
static int WINAPI c__waccess(const WCHAR *n, int m) { char u[600]; nx_w2u(n, -1, u, 600); char z[320]; nx_path(u, z, 320); zdirent d; if (z_stat(z, &d)) { c_errno_v = 2; return -1; } return 0; }
static int WINAPI c__access_s(const char *n, int m) { return c__access(n, m) ? c_errno_v : 0; }
static int WINAPI c__mkdir(const char *n) { return k_CreateDirectoryA(n, 0) ? 0 : (c_errno_v = 17, -1); }
static int WINAPI c__wmkdir(const WCHAR *n) { return k_CreateDirectoryW(n, 0) ? 0 : (c_errno_v = 17, -1); }
static int WINAPI c__rmdir(const char *n) { return k_RemoveDirectoryA(n) ? 0 : (c_errno_v = 2, -1); }
static int WINAPI c__chdir(const char *n) { return k_SetCurrentDirectoryA(n) ? 0 : (c_errno_v = 2, -1); }
static int WINAPI c__wchdir(const WCHAR *n) { return k_SetCurrentDirectoryW(n) ? 0 : (c_errno_v = 2, -1); }
static u64 WINAPI c__getcwd(char *b, int n) { char t[600]; nx_u2a(nx_cdir, t, 600); if (!b) return (u64)nx_strdup(t); if ((int)strlen(t) >= n) { c_errno_v = 34; return 0; } strcpy(b, t); return (u64)b; }
static u64 WINAPI c__wgetcwd(WCHAR *b, int n) { WCHAR t[600]; int l = nx_u2w(nx_cdir, t, 600); if (!b) { b = nx_alloc((l + 1) * 2); n = l + 1; } if (l >= n) { c_errno_v = 34; return 0; } memcpy(b, t, (l + 1) * 2); return (u64)b; }
static u64 WINAPI c__getdcwd(int d, char *b, int n) { return c__getcwd(b, n); }
static int WINAPI c__getdrive(void) { return toupper(nx_cdir[0]) - 'A' + 1; }
static int WINAPI c_remove(const char *n) { return k_DeleteFileA(n) ? 0 : (c_errno_v = 2, -1); }
static int WINAPI c__wremove(const WCHAR *n) { return k_DeleteFileW(n) ? 0 : (c_errno_v = 2, -1); }
static int WINAPI c__unlink(const char *n) { return c_remove(n); }
static int WINAPI c__wunlink(const WCHAR *n) { return c__wremove(n); }
static int WINAPI c_rename(const char *a, const char *b) { return k_MoveFileA(a, b) ? 0 : (c_errno_v = 13, -1); }
static int WINAPI c__wrename(const WCHAR *a, const WCHAR *b) { return k_MoveFileW(a, b) ? 0 : (c_errno_v = 13, -1); }
static int WINAPI c__chmod(const char *n, int m) { return 0; }
static u64 WINAPI c__fullpath(char *b, const char *p, u64 n) { if (!b) { b = nx_alloc(300); n = 300; } return k_GetFullPathNameA(p, nx_is32 ? (u32)n : (u32)n, b, 0) ? (u64)b : 0; }
static void WINAPI c__splitpath(const char *p, char *dr, char *di, char *fn, char *ex) {
    const char *s = p, *dir0; if (dr) dr[0] = 0; if (p[0] && p[1] == ':') { if (dr) { dr[0] = p[0]; dr[1] = ':'; dr[2] = 0; } s += 2; }
    dir0 = s; const char *last = 0; for (const char *q = s; *q; q++) if (*q == '\\' || *q == '/') last = q;
    if (di) { int l = last ? last - dir0 + 1 : 0; memcpy(di, dir0, l); di[l] = 0; }
    const char *b = last ? last + 1 : dir0, *dot = strrchr(b, '.');
    if (fn) { int l = dot ? dot - b : (int)strlen(b); memcpy(fn, b, l); fn[l] = 0; } if (ex) strcpy(ex, dot ? dot : "");
}
static void WINAPI c__makepath(char *o, const char *dr, const char *di, const char *fn, const char *ex) {
    o[0] = 0; if (dr && *dr) { strcat(o, dr); if (!strchr(dr, ':')) strcat(o, ":"); }
    if (di && *di) { strcat(o, di); char c = di[strlen(di) - 1]; if (c != '\\' && c != '/') strcat(o, "\\"); }
    if (fn) strcat(o, fn); if (ex && *ex) { if (*ex != '.') strcat(o, "."); strcat(o, ex); }
}
/* _findfirst: _finddata_t (32 bits: attrib, time_create, time_access, time_write (32), size (32), name[260]) */
static i64 find_h(const char *pat, u8 *o, int kind) {
    u8 fd[600]; HANDLE h = k_FindFirstFileA(pat, fd); if (h == (HANDLE)-1) { c_errno_v = 2; return -1; }
    i64 t = now_s(); memset(o, 0, kind ? 280 : 276); *(u32 *)o = *(u32 *)fd;
    if (!kind) { *(i32 *)(o + 4) = t; *(i32 *)(o + 8) = t; *(i32 *)(o + 12) = t; *(u32 *)(o + 16) = *(u32 *)(fd + 32); strcpy((char *)o + 20, (char *)fd + 44); }
    else { *(i64 *)(o + 8) = t; *(i64 *)(o + 16) = t; *(i64 *)(o + 24) = t; *(u32 *)(o + 32) = *(u32 *)(fd + 32); strcpy((char *)o + 36, (char *)fd + 44); }
    return (i64)h;
}
static int find_n(u64 h, u8 *o, int kind) { u8 fd[600]; if (!k_FindNextFileA(h, fd)) { c_errno_v = 2; return -1; } *(u32 *)o = *(u32 *)fd;
    if (!kind) { *(u32 *)(o + 16) = *(u32 *)(fd + 32); strcpy((char *)o + 20, (char *)fd + 44); } else { *(u32 *)(o + 32) = *(u32 *)(fd + 32); strcpy((char *)o + 36, (char *)fd + 44); } return 0; }
static u64 WINAPI c__findfirst(const char *p, u8 *o) { return find_h(p, o, !nx_is32); }
static u64 WINAPI c__findfirst32(const char *p, u8 *o) { return find_h(p, o, 0); }
static u64 WINAPI c__findfirst64i32(const char *p, u8 *o) { return find_h(p, o, 1); }
static int WINAPI c__findnext(u64 h, u8 *o) { return find_n(h, o, !nx_is32); }
static int WINAPI c__findnext32(u64 h, u8 *o) { return find_n(h, o, 0); }
static int WINAPI c__findnext64i32(u64 h, u8 *o) { return find_n(h, o, 1); }
static int WINAPI c__findclose(u64 h) { return k_FindClose(h) ? 0 : -1; }

/* ---------- locale y varios ---------- */
static u64 WINAPI c_setlocale(int c, const char *l) { static char cur[64] = "C"; if (l && *l) strncpy0(cur, !strcmp(l, "C") ? "C" : "Spanish_Spain.1252", 64); else if (l) strcpy(cur, "Spanish_Spain.1252"); return (u64)cur; }
static u64 WINAPI c__wsetlocale(int c, const WCHAR *l) { static WCHAR w[64]; nx_u2w((const char *)c_setlocale(c, l ? "x" : 0), w, 64); return (u64)w; }
static u8 lconv_b[160];
static u64 WINAPI c_localeconv(void) { static const char dp[] = ".", e[] = "", cm[] = "\x7F"; for (int i = 0; i < 10; i++) nx_putp(lconv_b + i * PSZ, (u64)(i == 0 ? dp : e)); memset(lconv_b + 10 * PSZ, 0x7F, 8); (void)cm; return (u64)lconv_b; }
static u64 WINAPI c__create_locale(int c, const char *l) { return (u64)lconv_b; }
static void WINAPI c__free_locale(u64 l) { }
static u64 WINAPI c__get_current_locale(void) { return (u64)lconv_b; }
static u64 WINAPI c____lc_handle_func(void) { return (u64)lconv_b; }
static int WINAPI c_mblen(const char *s, u64 n) { return s ? (*s != 0) : 0; }
static int WINAPI c_mbtowc(WCHAR *w, const char *s, u64 n) { if (!s) return 0; if (w) *w = cp_to_uni(nx_acp, *s); return *s != 0; }
static int WINAPI c_wctomb(char *s, u32 w) { if (!s) return 0; *s = uni_to_cp(nx_acp, w); return 1; }
static u64 WINAPI c_mbstowcs(WCHAR *w, const char *s, u64 n) { if (nx_is32) n = (u32)n; u64 l = strlen(s); if (!w) return l; u64 i = 0; for (; i < n && s[i]; i++) w[i] = cp_to_uni(nx_acp, s[i]); if (i < n) w[i] = 0; return i; }
static u64 WINAPI c_wcstombs(char *s, const WCHAR *w, u64 n) { if (nx_is32) n = (u32)n; u64 l = wlen(w); if (!s) return l; u64 i = 0; for (; i < n && w[i]; i++) s[i] = uni_to_cp(nx_acp, w[i]); if (i < n) s[i] = 0; return i; }
static u32 WINAPI c_btowc(int c) { return c < 0 ? 0xFFFF : cp_to_uni(nx_acp, c); }
static u64 WINAPI c_wcrtomb(char *s, u32 w, void *st) { if (!s) return 1; *s = uni_to_cp(nx_acp, w); return 1; }
static u64 WINAPI c_mbrtowc(WCHAR *w, const char *s, u64 n, void *st) { if (!s) return 0; if (w) *w = cp_to_uni(nx_acp, *s); return *s ? 1 : 0; }
static int WINAPI c__ismbblead(u32 c) { return 0; }
static int WINAPI c__getch(void) { return con_getch(0); }
static int WINAPI c__getche(void) { return con_getch(1); }
static int WINAPI c__kbhit(void) { return con_kbhit(); }
static int WINAPI c__putch(int c) { u8 b = c; con_write(&b, 1, 0); return c; }
static u32 WINAPI c__getwch(void) { return con_getch(0); }
static int WINAPI c__cputs(const char *s) { con_write((const u8 *)s, strlen(s), 0); return 0; }
static int WINAPI c__cprintf(const char *f, ...) { VA64(f); nx_out o = {0}; nx_vformat(&o, f, 0, &A_, 1); VAEND; con_write(o.b, o.n, 0); nx_free(o.b); return o.total; }
static u64 w__cprintf(u32 *a) { nx_va x; va_from32(&x, a + 1); nx_out o = {0}; nx_vformat(&o, P(0), 0, &x, 1); con_write(o.b, o.n, 0); nx_free(o.b); return o.total; }
static void WINAPI c__beep(u32 f, u32 d) { }
NORET static void assert_fail(const char *m, const char *f, u32 l) { char t[600]; snprintf(t, 600, tr("Ha fallado una comprobación del programa (assert): %s (%s, línea %u)."), m, f, l); nx_fatal("Néctar", t); }
NORET static void WINAPI c__assert(const char *m, const char *f, u32 l) { char a[300], b[200]; nx_a2u(m, -1, a, 300); nx_a2u(f, -1, b, 200); assert_fail(a, b, l); }
NORET static void WINAPI c__wassert(const WCHAR *m, const WCHAR *f, u32 l) { char a[300], b[200]; nx_w2u(m, -1, a, 300); nx_w2u(f, -1, b, 200); assert_fail(a, b, l); }
static int WINAPI c___lconv_init(void) { return 0; }
static void WINAPI c__register_thread_local_exe_atexit_callback(u64 f) { }
static void WINAPI c__crt_debugger_hook(int r) { }
static int WINAPI c___uncaught_exception(void) { return 0; }
