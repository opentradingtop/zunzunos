/* Nectar: kernel32 (1): proceso, hilos, TEB/PEB, HANDLE, memoria, modulos y entorno. */
#include "nx.h"

int nx_is32, nx_prueba;
static inline long z_seg(int op, u64 v) { return SC2(119, op, v); }
NORET static void z_thread_exit(int c) { SC1(120, c); for (;;) z_yield(); }

void nx_log(const char *fmt, ...) { if (!nx_prueba) return; char b[400]; va_list ap; va_start(ap, fmt); int n = snprintf(b, 32, "[prueba] nectar: "); vsnprintf(b + n, sizeof b - n, fmt, ap); va_end(ap); z_log(b); }
void nx_note(const char *fmt, ...) { char b[400]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap); z_log(b); }
static int fatal_once;
NORET void nx_fatal(const char *title, const char *msg) {
    nx_note("nectar: %s", msg);
    if (!fatal_once++) { con_flush(); zsys s; z_sysinfo(&s); int w = 560, h = 190; zwin *d = zw_new(title, (s.scr_w - w) / 2, (s.scr_h - h) / 2, w, h, WF_DECOR);
        if (d) { zevent e; for (int go = 1; go; ) { g_clear(d, UI_BG); g_rect(d, 0, 0, w, 6, 0xD97706);
                int y = 26; const char *p = msg; char line[80];   /* partir el mensaje en lineas */
                while (*p && y < h - 60) { int n = 0, sp = -1; const char *q = p; int c = 0; while (*q && c < 64) { if (*q == ' ') sp = q - p; utf8_next(&q); c++; } n = *q ? (sp > 0 ? sp : q - p) : q - p;
                    if (n > 79) n = 79; memcpy(line, p, n); line[n] = 0; g_text(d, 20, y, line, UI_TEXT); y += 20; p += n; while (*p == ' ') p++; }
                ui_button(d, w - 130, h - 46, 110, 30, "Cerrar", 2); zw_present(d);
                if (!z_event(&e, -1) || e.win != (u32)d->id) continue;
                if (e.type == EV_CLOSE || (e.type == EV_KEY && (e.ch == 27 || e.ch == '\n')) || (e.type == EV_DOWN && e.y >= h - 46 && e.x >= w - 130)) go = 0; } } }
    z_exit(3);
}

/* ---------- PEB, TEB e hilos ---------- */
static u64 peb64, peb32; static u32 next_tid = 0x104; static volatile int tlock;
#define MAXT 64
static nx_thread *thr[MAXT];
nx_thread *nx_cur(void) { return (nx_thread *)*(u64 *)(nx_teb() + NXT_THR); }
u32 nx_tid(void) { return nx_cur()->tid; }
u64 nx_peb_addr(void) { return nx_is32 ? peb32 : peb64; }
void nx_setlast(u32 e) { nx_thread *t = nx_cur(); if (nx_is32) *(u32 *)(u64)(t->teb32 + 0x34) = e; else *(u32 *)(t->teb64 + 0x68) = e; }
u32 nx_getlast(void) { nx_thread *t = nx_cur(); return nx_is32 ? *(u32 *)(u64)(t->teb32 + 0x34) : *(u32 *)(t->teb64 + 0x68); }
static HANDLE heap_handle;
static void peb_init(void) {
    u64 a = nx_vres(0, 0x4000, VK_PRIV); peb64 = a; peb32 = a + 0x2000; heap_handle = a + 0x1000;
    u8 *p = (u8 *)peb64; *(u64 *)(p + 0x10) = nx_exe ? nx_exe->base : 0; *(u64 *)(p + 0x30) = heap_handle;
    *(u32 *)(p + 0x118) = 6; *(u32 *)(p + 0x11C) = 1; *(u16 *)(p + 0x120) = 7601; *(u32 *)(p + 0x124) = 2; *(u32 *)(p + 0xB8) = 1;
    p = (u8 *)peb32; *(u32 *)(p + 8) = nx_exe ? (u32)nx_exe->base : 0; *(u32 *)(p + 0x18) = (u32)heap_handle; *(u32 *)(p + 0x64) = 1;
    *(u32 *)(p + 0xA4) = 6; *(u32 *)(p + 0xA8) = 1; *(u16 *)(p + 0xAC) = 7601; *(u32 *)(p + 0xB0) = 2;
}
static nx_thread *thread_new(void) {
    nx_thread *t = nx_calloc(sizeof *t); u64 a = nx_vres(0, 0x4000, VK_PRIV); if (!t || !a) return 0;
    nx_lock(&tlock); t->tid = next_tid; next_tid += 4; for (int i = 0; i < MAXT; i++) if (!thr[i]) { thr[i] = t; break; } nx_unlock(&tlock);
    t->teb64 = a; u8 *p = (u8 *)a; *(u64 *)(p + 0x30) = a; *(u64 *)(p + 0x60) = peb64; *(u64 *)(p + 0x40) = 0x40; *(u64 *)(p + 0x48) = t->tid; *(u64 *)(p + NXT_THR) = (u64)t;
    if (nx_is32) { t->teb32 = (u32)(a + 0x2000); u8 *q = (u8 *)(a + 0x2000); *(u32 *)q = 0xFFFFFFFF; *(u32 *)(q + 0x18) = t->teb32; *(u32 *)(q + 0x20) = 0x40; *(u32 *)(q + 0x24) = t->tid; *(u32 *)(q + 0x30) = (u32)peb32; }
    return t;
}
static void thread_stack(nx_thread *t, u64 lo, u64 hi) {
    t->stk_lo = lo; t->stk_hi = hi; *(u64 *)(t->teb64 + 8) = hi; *(u64 *)(t->teb64 + 16) = lo;
    if (nx_is32) { *(u32 *)(u64)(t->teb32 + 4) = (u32)hi; *(u32 *)(u64)(t->teb32 + 8) = (u32)lo; }
}
static void thread_enter(nx_thread *t) {   /* en el hilo nuevo: bases de gs (y fs en 32 bits) */
    z_seg(1, t->teb64);
    if (nx_is32) { nx_segs32(); z_seg(0, t->teb32); u16 cw = 0x27F; __asm__ volatile("fldcw %0" : : "m"(cw)); }
}
nx_thread *nx_thread_main(u64 lo, u64 hi) {
    peb_init(); nx_thread *t = thread_new(); thread_stack(t, lo, hi); thread_enter(t); t->h = nx_hnew(HT_THREAD, t); return t;
}

/* ---------- HANDLE ---------- */
#define MAXH 4096
static nx_obj ho[MAXH]; static volatile int hl;
HANDLE nx_hstdin, nx_hstdout, nx_hstderr;
HANDLE nx_hnew(int type, void *p) {
    nx_lock(&hl); for (int i = 1; i < MAXH; i++) if (!ho[i].type) { memset(&ho[i], 0, sizeof ho[i]); ho[i].type = type; ho[i].p = p; ho[i].refs = 1; ho[i].fd = -1; nx_unlock(&hl); return (HANDLE)(i * 4); }
    nx_unlock(&hl); return 0;
}
nx_obj *nx_hget(HANDLE h, int type) {
    h = H(h); if (h == (HANDLE)-2 && (!type || type == HT_THREAD)) { static nx_obj cth; cth.type = HT_THREAD; cth.p = nx_cur(); return &cth; }
    if (h & 3 || h / 4 >= MAXH || !h) return 0; nx_obj *o = &ho[h / 4]; if (!o->type || (type && o->type != type)) return 0; return o;
}
int nx_hclose(HANDLE h) {
    nx_obj *o = nx_hget(h, 0); if (!o) return 0;
    if (H(h) == nx_hstdin || H(h) == nx_hstdout || H(h) == nx_hstderr) return 1;
    if (--o->refs > 0) return 1;
    if (o->type == HT_FILE && o->fd >= 0) z_close(o->fd);
    if (o->type == HT_FIND && o->p) nx_free(o->p);
    if (o->name) nx_free(o->name);
    o->type = 0; return 1;
}
static BOOL WINAPI k_CloseHandle(HANDLE h) { if (!nx_hclose(h)) { nx_setlast(6); return 0; } return 1; }
static BOOL WINAPI k_DuplicateHandle(HANDLE sp, HANDLE s, HANDLE tp, HANDLE *t, DWORD acc, BOOL inh, DWORD opt) {
    nx_obj *o = nx_hget(s, 0); if (!o) { nx_setlast(6); return 0; }
    if (H(s) == (HANDLE)-2) { HANDLE n = nx_hnew(HT_THREAD, nx_cur()); nx_putp(t, n); return 1; }
    o->refs++; nx_putp(t, H(s)); if (opt & 1) nx_hclose(s); return 1;
}

/* ---------- entorno y linea de ordenes ---------- */
u64 nx_cmdline_a, nx_cmdline_w; static char *env[128]; static int nenv;
char *nx_getenv(const char *k) { int l = strlen(k); for (int i = 0; i < nenv; i++) if (!strncasecmp(env[i], k, l) && env[i][l] == '=') return env[i] + l + 1; return 0; }
static void env_set(const char *k, const char *v) {
    int l = strlen(k);
    for (int i = 0; i < nenv; i++) if (!strncasecmp(env[i], k, l) && env[i][l] == '=') { nx_free(env[i]); if (v) { env[i] = nx_alloc(l + strlen(v) + 2); snprintf(env[i], l + strlen(v) + 2, "%s=%s", k, v); } else { env[i] = env[--nenv]; } return; }
    if (v && nenv < 128) { env[nenv] = nx_alloc(l + strlen(v) + 2); snprintf(env[nenv], l + strlen(v) + 2, "%s=%s", k, v); nenv++; }
}
static void env_init(void) {
    static const char *d[] = {"ALLUSERSPROFILE=C:\\ProgramData", "APPDATA=C:\\users\\zunzun\\AppData\\Roaming", "COMPUTERNAME=ZUNZUN", "ComSpec=C:\\windows\\system32\\cmd.exe",
        "HOMEDRIVE=C:", "HOMEPATH=\\users\\zunzun", "LOCALAPPDATA=C:\\users\\zunzun\\AppData\\Local", "NUMBER_OF_PROCESSORS=1", "OS=Windows_NT",
        "PATH=C:\\windows\\system32;C:\\windows", "PATHEXT=.COM;.EXE;.BAT;.CMD", "ProgramData=C:\\ProgramData", "ProgramFiles=C:\\Program Files",
        "PUBLIC=C:\\users\\Public", "SystemDrive=C:", "SystemRoot=C:\\windows", "TEMP=C:\\windows\\temp", "TMP=C:\\windows\\temp",
        "USERNAME=zunzun", "USERPROFILE=C:\\users\\zunzun", "windir=C:\\windows"};
    for (unsigned i = 0; i < sizeof d / sizeof *d; i++) env[nenv++] = nx_strdup(d[i]);
    env_set("PROCESSOR_ARCHITECTURE", nx_is32 ? "x86" : "AMD64");
}
static u32 ret_str(const char *u, void *buf, u32 cap, int wide) {   /* devuelve longitud copiada o la necesaria (con el 0) */
    if (wide) { WCHAR t[2048]; int n = nx_u2w(u, t, 2048); if (cap > (u32)n) { memcpy(buf, t, (n + 1) * 2); return n; } if (cap && buf) ((WCHAR *)buf)[0] = 0; return n + 1; }
    char t[2048]; int n = nx_u2a(u, t, 2048); if (cap > (u32)n) { memcpy(buf, t, n + 1); return n; } if (cap && buf) ((char *)buf)[0] = 0; return n + 1;
}
static char *arg_u(const void *s, int wide, char *o, int cap) { if (!s) return 0; if (wide) nx_w2u(s, -1, o, cap); else nx_a2u(s, -1, o, cap); return o; }
static u64 WINAPI k_GetCommandLineA(void) { return nx_cmdline_a; }
static u64 WINAPI k_GetCommandLineW(void) { return nx_cmdline_w; }
static u32 env_get(const void *k, void *buf, u32 cap, int wide) { char ku[256]; arg_u(k, wide, ku, 256); char *v = nx_getenv(ku); if (!v) { nx_setlast(203); return 0; } return ret_str(v, buf, cap, wide); }
static u32 WINAPI k_GetEnvironmentVariableA(const char *k, char *b, u32 n) { return env_get(k, b, n, 0); }
static u32 WINAPI k_GetEnvironmentVariableW(const WCHAR *k, WCHAR *b, u32 n) { return env_get(k, b, n, 1); }
static BOOL env_put(const void *k, const void *v, int wide) { char ku[256], vu[2048]; arg_u(k, wide, ku, 256); env_set(ku, v ? arg_u(v, wide, vu, 2048) : 0); return 1; }
static BOOL WINAPI k_SetEnvironmentVariableA(const char *k, const char *v) { return env_put(k, v, 0); }
static BOOL WINAPI k_SetEnvironmentVariableW(const WCHAR *k, const WCHAR *v) { return env_put(k, v, 1); }
static u64 env_block(int wide) {
    long n = 2; for (int i = 0; i < nenv; i++) n += strlen(env[i]) * 3 + 1;
    u8 *b = nx_alloc(n * (wide ? 2 : 1) + 4); long k = 0;
    for (int i = 0; i < nenv; i++) { if (wide) k += nx_u2w(env[i], (WCHAR *)b + k, n - k) + 1; else k += nx_u2a(env[i], (char *)b + k, n - k) + 1; }
    if (wide) { ((WCHAR *)b)[k] = 0; ((WCHAR *)b)[k + 1] = 0; } else { b[k] = 0; b[k + 1] = 0; }
    return (u64)b;
}
static u64 WINAPI k_GetEnvironmentStringsA(void) { return env_block(0); }
static u64 WINAPI k_GetEnvironmentStringsW(void) { return env_block(1); }
static BOOL WINAPI k_FreeEnvironmentStringsA(void *p) { nx_free(p); return 1; }
static u32 expand(const void *s, void *d, u32 cap, int wide) {
    char u[2048], o[4096]; arg_u(s, wide, u, 2048); int k = 0;
    for (const char *p = u; *p && k < 4000; ) { if (*p == '%') { const char *e = strchr(p + 1, '%'); if (e) { char key[128]; int l = MIN(e - p - 1, 127); memcpy(key, p + 1, l); key[l] = 0; char *v = nx_getenv(key);
                if (v) { k += snprintf(o + k, sizeof o - k, "%s", v); p = e + 1; continue; } } } o[k++] = *p++; }
    o[k] = 0; u32 r = ret_str(o, d, cap, wide); return r < cap ? r + 1 : r;
}
static u32 WINAPI k_ExpandEnvironmentStringsA(const char *s, char *d, u32 n) { return expand(s, d, n, 0); }
static u32 WINAPI k_ExpandEnvironmentStringsW(const WCHAR *s, WCHAR *d, u32 n) { return expand(s, d, n, 1); }
static void startup(void *p, int wide) {
    u32 sz = nx_is32 ? 68 : 104; memset(p, 0, sz); *(u32 *)p = sz;
    if (nx_is32) { *(u32 *)((u8 *)p + 56) = (u32)nx_hstdin; *(u32 *)((u8 *)p + 60) = (u32)nx_hstdout; *(u32 *)((u8 *)p + 64) = (u32)nx_hstderr; *(u16 *)((u8 *)p + 48) = 1; }
    else { *(u64 *)((u8 *)p + 80) = nx_hstdin; *(u64 *)((u8 *)p + 88) = nx_hstdout; *(u64 *)((u8 *)p + 96) = nx_hstderr; *(u16 *)((u8 *)p + 64) = 1; }
}
static void WINAPI k_GetStartupInfoA(void *p) { startup(p, 0); }
static void WINAPI k_GetStartupInfoW(void *p) { startup(p, 1); }

/* ---------- proceso ---------- */
static volatile int exiting;
NORET void nx_exit(int code) {
    if (__atomic_exchange_n(&exiting, 1, __ATOMIC_ACQ_REL)) z_thread_exit(code);
    nx_crt_flush(); nx_log("fin del programa: %d", code); con_finish(code); z_exit(code);
}
NORET static void WINAPI k_ExitProcess(u32 code) { nx_dll_notify(0); nx_exit(code); }
static BOOL WINAPI k_TerminateProcess(HANDLE h, u32 code) { if (H(h) == (HANDLE)-1) nx_exit(code); nx_setlast(5); return 0; }
static HANDLE WINAPI k_GetCurrentProcess(void) { return (HANDLE)-1; }
static u32 WINAPI k_GetCurrentProcessId(void) { return 0x40; }
static HANDLE WINAPI k_GetCurrentThread(void) { return (HANDLE)-2; }
static u32 WINAPI k_GetCurrentThreadId(void) { return nx_tid(); }
static BOOL WINAPI k_GetExitCodeProcess(HANDLE h, u32 *c) { *c = 259; return 1; }
static BOOL WINAPI k_CreateProcessA(void) { nx_note("nectar: CreateProcess no esta disponible"); nx_setlast(2); return 0; }
static u32 WINAPI k_WinExec(const char *c, u32 s) { nx_note("nectar: WinExec no esta disponible"); return 2; }
static u32 WINAPI k_GetVersion(void) { return 0x1DB10106; }   /* 6.1, compilacion 7601 (Windows 7) */
static BOOL version_ex(void *p, int wide) {
    u32 sz = *(u32 *)p; *(u32 *)((u8 *)p + 4) = 6; *(u32 *)((u8 *)p + 8) = 1; *(u32 *)((u8 *)p + 12) = 7601; *(u32 *)((u8 *)p + 16) = 2;
    if (wide) { WCHAR *c = (WCHAR *)((u8 *)p + 20); nx_u2w("Service Pack 1", c, 128); } else strcpy((char *)p + 20, "Service Pack 1");
    u32 ext = wide ? 276 : 148; if (sz >= ext + 8) { u8 *e = (u8 *)p + ext; *(u16 *)e = 1; *(u16 *)(e + 2) = 0; *(u16 *)(e + 4) = 0x100; e[6] = 1; }
    return 1;
}
static BOOL WINAPI k_GetVersionExA(void *p) { return version_ex(p, 0); }
static BOOL WINAPI k_GetVersionExW(void *p) { return version_ex(p, 1); }
static u32 WINAPI k_RtlGetVersion(void *p) { version_ex(p, 1); return 0; }
static BOOL WINAPI k_VerifyVersionInfoW(void *p, u32 mask, u64 cond) { return 1; }
static u64 WINAPI k_VerSetConditionMask(u64 m, u32 t, u8 c) { return m; }
static void sysinfo(u8 *p) {
    zsys s; z_sysinfo(&s); memset(p, 0, nx_is32 ? 36 : 48);
    *(u16 *)p = nx_is32 ? 0 : 9; *(u32 *)(p + 4) = 4096;
    if (nx_is32) { *(u32 *)(p + 8) = 0x10000; *(u32 *)(p + 12) = 0x7BFEFFFF; *(u32 *)(p + 16) = 1; *(u32 *)(p + 20) = 1; *(u32 *)(p + 24) = 586; *(u32 *)(p + 28) = 0x10000; *(u16 *)(p + 32) = 6; *(u16 *)(p + 34) = 0x1706; }
    else { *(u64 *)(p + 8) = 0x10000; *(u64 *)(p + 16) = 0x7FFFFFFEFFFF; *(u64 *)(p + 24) = 1; *(u32 *)(p + 32) = 1; *(u32 *)(p + 36) = 8664; *(u32 *)(p + 40) = 0x10000; *(u16 *)(p + 44) = 6; *(u16 *)(p + 46) = 0x1706; }
}
static void WINAPI k_GetSystemInfo(void *p) { sysinfo(p); }
static BOOL WINAPI k_IsWow64Process(HANDLE h, BOOL *w) { *w = 0; return 1; }
static BOOL WINAPI k_GlobalMemoryStatusEx(u8 *p) {
    zsys s; z_sysinfo(&s); *(u32 *)(p + 4) = (u32)(100 - s.mem_free * 100 / (s.mem_total ? s.mem_total : 1));
    u64 *q = (u64 *)(p + 8); q[0] = s.mem_total; q[1] = s.mem_free; q[2] = s.mem_total * 2; q[3] = s.mem_free * 2; q[4] = nx_is32 ? 0x7C000000 : 0x7FFFFFFE0000ULL; q[5] = q[4] / 2; q[6] = 0; return 1;
}
static void WINAPI k_GlobalMemoryStatus(u8 *p) {
    zsys s; z_sysinfo(&s); u64 t = MIN(s.mem_total, 0x7FFFFFFFUL), f = MIN(s.mem_free, 0x7FFFFFFFUL); *(u32 *)(p + 4) = (u32)(100 - f * 100 / (t ? t : 1));
    if (nx_is32) { u32 *q = (u32 *)(p + 8); q[0] = t; q[1] = f; q[2] = t; q[3] = f; q[4] = 0x7C000000; q[5] = 0x40000000; }
    else { u64 *q = (u64 *)(p + 8); q[0] = t; q[1] = f; q[2] = t; q[3] = f; q[4] = 0x7FFFFFFE0000ULL; q[5] = 0x40000000; }
}
static BOOL WINAPI k_IsProcessorFeaturePresent(u32 f) { return f == 6 || f == 10 || f == 3 || f == 7 || f == 8; }   /* SSE, SSE2, MMX, 3 = cmpxchg8b... */
static u32 WINAPI k_GetLastError(void) { return nx_getlast(); }
static void WINAPI k_SetLastError(u32 e) { nx_setlast(e); }
static u32 WINAPI k_SetErrorMode(u32 m) { static u32 old; u32 r = old; old = m; return r; }
static BOOL WINAPI k_IsDebuggerPresent(void) { return 0; }
static void WINAPI k_DebugBreak(void) { nx_fatal("Néctar", tr("El programa se ha detenido en un punto de depuración (DebugBreak).")); }
static void WINAPI k_OutputDebugStringA(const char *s) { char u[600]; nx_a2u(s, -1, u, 600); nx_note("nectar depuracion: %s", u); }
static void WINAPI k_OutputDebugStringW(const WCHAR *s) { char u[600]; nx_w2u(s, -1, u, 600); nx_note("nectar depuracion: %s", u); }
static void WINAPI k_RaiseException(u32 code, u32 fl, u32 n, const u64 *args) {
    char m[200]; if (code == 0xE06D7363) snprintf(m, 200, "%s", tr("El programa ha lanzado una excepción de C++ que no ha atrapado. Néctar todavía no tiene excepciones."));
    else snprintf(m, 200, tr("El programa ha lanzado la excepción %08X y se cerrará."), code);
    nx_fatal("Néctar", m);
}
static u64 unhandled_filter;
static u64 WINAPI k_SetUnhandledExceptionFilter(u64 f) { u64 o = unhandled_filter; unhandled_filter = f; return o; }
static i32 WINAPI k_UnhandledExceptionFilter(void *p) { return 1; }
static u64 WINAPI k_EncodePointer(u64 p) { return p ^ 0x5A554E5AUL; }
static u64 WINAPI k_DecodePointer(u64 p) { return p ^ 0x5A554E5AUL; }
static u64 WINAPI k_EncodePointer32(u64 p) { return (u32)p ^ 0x5A554E5AU; }
static void WINAPI k_Beep(u32 f, u32 ms) { }
static u32 WINAPI k_SetHandleCount(u32 n) { return n; }
static u32 WINAPI k_GetPriorityClass(HANDLE h) { return 0x20; }
static BOOL WINAPI k_SetPriorityClass(HANDLE h, u32 c) { return 1; }
static BOOL WINAPI k_GetProcessAffinityMask(HANDLE h, u64 *a, u64 *b) { nx_putp(a, 1); nx_putp(b, 1); return 1; }
static BOOL WINAPI k_SetProcessAffinityMask(HANDLE h, u64 m) { return 1; }
static BOOL WINAPI k_true(void) { return 1; }
static u64 WINAPI k_zero(void) { return 0; }
static BOOL WINAPI k_fail(void) { nx_setlast(120); return 0; }   /* ERROR_CALL_NOT_IMPLEMENTED */

/* ---------- memoria ---------- */
static u64 WINAPI k_VirtualAlloc(u64 addr, u64 size, u32 type, u32 prot) {
    if (nx_is32) size = (u32)size;
    if (addr) { nx_vreg *r = nx_vfind(addr); if (r) { if (addr + size <= r->base + r->size) return addr & ~4095UL; nx_setlast(487); return 0; } }
    u64 a = nx_vres(addr, size, VK_PRIV); if (!a) { nx_setlast(8); return 0; }
    nx_vreg *r = nx_vfind(a); if (r) r->prot = prot;
    return addr ? addr & ~4095UL : a;
}
static BOOL WINAPI k_VirtualFree(u64 addr, u64 size, u32 type) {
    if (type & 0x8000) { if (nx_vfree(addr)) return 1; nx_setlast(487); return 0; }
    return nx_vdiscard(addr, nx_is32 ? (u32)size : size) || 1;
}
static BOOL WINAPI k_VirtualProtect(u64 addr, u64 size, u32 prot, u32 *old) { nx_vreg *r = nx_vfind(addr); if (old) *old = r ? (u32)r->prot : 0x40; if (r) r->prot = prot; return 1; }
static u64 WINAPI k_VirtualQuery(u64 addr, u8 *mbi, u64 len) {
    nx_vreg *r = nx_vfind(addr); u64 base = addr & ~4095UL, ab = r ? r->base : base, rs = r ? r->base + r->size - base : 4096;
    u32 state = r ? 0x1000 : 0x10000, prot = r ? (u32)r->prot : 1, type = r ? (r->kind == VK_IMAGE ? 0x1000000 : 0x20000) : 0;
    if (r && r->kind == VK_IMAGE) prot = 0x40;
    if (nx_is32) { u32 *q = (u32 *)mbi; q[0] = base; q[1] = ab; q[2] = 0x40; q[3] = rs; q[4] = state; q[5] = prot; q[6] = type; return 28; }
    u64 *q = (u64 *)mbi; q[0] = base; q[1] = ab; *(u32 *)(mbi + 16) = 0x40; q[3] = rs; *(u32 *)(mbi + 32) = state; *(u32 *)(mbi + 36) = prot; *(u32 *)(mbi + 40) = type; return 48;
}
static BOOL WINAPI k_FlushInstructionCache(HANDLE h, u64 a, u64 n) { return 1; }
static HANDLE WINAPI k_GetProcessHeap(void) { return heap_handle; }
static u32 WINAPI k_GetProcessHeaps(u32 n, HANDLE *o) { if (n) nx_putp(o, heap_handle); return 1; }
static HANDLE WINAPI k_HeapCreate(u32 fl, u64 init, u64 max) { return heap_handle + 16; }
static BOOL WINAPI k_HeapDestroy(HANDLE h) { return 1; }
static u64 WINAPI k_HeapAlloc(HANDLE h, u32 fl, u64 n) { if (nx_is32) n = (u32)n; void *p = (fl & 8) ? nx_calloc(n) : nx_alloc(n); if (!p) nx_setlast(8); return (u64)p; }
static BOOL WINAPI k_HeapFree(HANDLE h, u32 fl, void *p) { nx_free(p); return 1; }
static u64 WINAPI k_HeapReAlloc(HANDLE h, u32 fl, void *p, u64 n) {
    if (nx_is32) n = (u32)n; u64 o = nx_size(p); if ((fl & 0x10) && n > o) return 0;
    u8 *q = nx_realloc(p, n); if (q && (fl & 8) && n > o) memset(q + o, 0, n - o); return (u64)q;
}
static u64 WINAPI k_HeapSize(HANDLE h, u32 fl, void *p) { return p ? nx_size(p) : (u64)-1; }
static BOOL WINAPI k_HeapValidate(HANDLE h, u32 fl, void *p) { return 1; }
static u64 WINAPI k_HeapCompact(HANDLE h, u32 fl) { return 1 << 20; }
static BOOL WINAPI k_HeapSetInformation(HANDLE h, u32 c, void *i, u64 n) { return 1; }
static BOOL WINAPI k_HeapQueryInformation(HANDLE h, u32 c, u32 *i, u64 n, u64 *r) { if (i && n >= 4) *i = 2; return 1; }
/* Global/Local: sin memoria movible; el "HANDLE" es la direccion */
static u64 WINAPI k_GlobalAlloc(u32 fl, u64 n) { if (nx_is32) n = (u32)n; void *p = (fl & 0x40) ? nx_calloc(n ? n : 1) : nx_alloc(n ? n : 1); return (u64)p; }
static u64 WINAPI k_GlobalReAlloc(u64 h, u64 n, u32 fl) { if (nx_is32) n = (u32)n; if (fl & 0x80) return h; u64 o = nx_size((void *)h); u8 *q = nx_realloc((void *)h, n ? n : 1); if (q && (fl & 0x40) && n > o) memset(q + o, 0, n - o); return (u64)q; }
static u64 WINAPI k_GlobalFree(u64 h) { nx_free((void *)h); return 0; }
static u64 WINAPI k_GlobalLock(u64 h) { return h; }
static BOOL WINAPI k_GlobalUnlock(u64 h) { return 1; }
static u64 WINAPI k_GlobalSize(u64 h) { return nx_size((void *)h); }
static u64 WINAPI k_GlobalHandle(u64 p) { return p; }
static u32 WINAPI k_GlobalFlags(u64 h) { return 0; }

/* ---------- modulos ---------- */
static u64 mod_handle(const void *n, int wide) {
    if (!n) return nx_exe->base;
    char u[300]; arg_u(n, wide, u, 300); nx_mod *m = nx_findmod(u);
    if (!m && nx_bi_dll(u)) { char e[100]; m = nx_load(u, 0, e, 100); }   /* las DLL propias estan siempre "cargadas" */
    if (!m) { nx_setlast(126); return 0; } return m->base;
}
static u64 WINAPI k_GetModuleHandleA(const char *n) { return mod_handle(n, 0); }
static u64 WINAPI k_GetModuleHandleW(const WCHAR *n) { return mod_handle(n, 1); }
static BOOL WINAPI k_GetModuleHandleExA(u32 fl, const char *n, u64 *o) { u64 h = (fl & 4) ? (nx_modbyaddr((u64)n) ? nx_modbyaddr((u64)n)->base : 0) : mod_handle(n, 0); nx_putp(o, h); return h != 0; }
static BOOL WINAPI k_GetModuleHandleExW(u32 fl, const WCHAR *n, u64 *o) { u64 h = (fl & 4) ? (nx_modbyaddr((u64)n) ? nx_modbyaddr((u64)n)->base : 0) : mod_handle(n, 1); nx_putp(o, h); return h != 0; }
static nx_mod *mod_of(u64 h) { if (!h) return nx_exe; for (nx_mod *m = nx_mods; m; m = m->next) if (m->base == h) return m; return 0; }
static u32 modfile(u64 h, void *b, u32 n, int wide) {
    nx_mod *m = mod_of(h); if (!m) { nx_setlast(126); return 0; }
    u32 r = ret_str(m->wpath, b, n, wide); if (r >= n && n) { if (wide) { nx_u2w(m->wpath, b, n); } else nx_u2a(m->wpath, b, n); nx_setlast(122); return n; } return r;
}
static u32 WINAPI k_GetModuleFileNameA(u64 h, char *b, u32 n) { return modfile(h, b, n, 0); }
static u32 WINAPI k_GetModuleFileNameW(u64 h, WCHAR *b, u32 n) { return modfile(h, b, n, 1); }
static u64 loadlib(const void *n, int wide) {
    char u[300], a[300], e[300]; arg_u(n, wide, u, 300); nx_u2a(u, a, 300);
    nx_mod *m = nx_load(a, 0, e, 300); if (!m) { nx_log("LoadLibrary %s: %s", u, e); nx_setlast(126); return 0; }
    nx_dll_notify(1); return m->base;
}
static u64 WINAPI k_LoadLibraryA(const char *n) { return loadlib(n, 0); }
static u64 WINAPI k_LoadLibraryW(const WCHAR *n) { return loadlib(n, 1); }
static u64 WINAPI k_LoadLibraryExA(const char *n, HANDLE f, u32 fl) { return loadlib(n, 0); }
static u64 WINAPI k_LoadLibraryExW(const WCHAR *n, HANDLE f, u32 fl) { return loadlib(n, 1); }
static BOOL WINAPI k_FreeLibrary(u64 h) { return 1; }
static u64 WINAPI k_GetProcAddress(u64 h, const char *n) {
    nx_mod *m = mod_of(h); if (!m) { nx_setlast(6); return 0; }
    u64 a = (u64)n < 0x10000 ? nx_proc(m, 0, (int)(u64)n) : nx_proc(m, n, 0);
    if (!a) { nx_log("GetProcAddress %s!%s: no esta", m->name, (u64)n < 0x10000 ? "#" : n); nx_setlast(127); }
    return a;
}
static BOOL WINAPI k_DisableThreadLibraryCalls(u64 h) { return 1; }
/* recursos: el nombre puede ser un numero, "#numero" o un texto */
static u64 res_id(const void *n, int wide, char *buf) { if ((u64)n < 0x10000) return (u64)n; arg_u(n, wide, buf, 256); return (u64)buf; }
static u64 find_res(u64 h, const void *name, const void *type, int wide) {
    char a[256], b[256]; u32 sz = 0; u64 d = nx_res_find(mod_of(h), res_id(type, wide, a), res_id(name, wide, b), &sz);
    if (!d) { nx_setlast(1814); return 0; }
    u64 *r = nx_alloc(16); r[0] = d; r[1] = sz; return (u64)r;   /* la "HRSRC" guarda direccion y tamano */
}
static u64 WINAPI k_FindResourceA(u64 h, const char *n, const char *t) { return find_res(h, n, t, 0); }
static u64 WINAPI k_FindResourceW(u64 h, const WCHAR *n, const WCHAR *t) { return find_res(h, n, t, 1); }
static u64 WINAPI k_FindResourceExA(u64 h, const char *t, const char *n, u16 l) { return find_res(h, n, t, 0); }
static u64 WINAPI k_FindResourceExW(u64 h, const WCHAR *t, const WCHAR *n, u16 l) { return find_res(h, n, t, 1); }
static u64 WINAPI k_LoadResource(u64 h, u64 r) { return r ? ((u64 *)r)[0] : 0; }
static u64 WINAPI k_LockResource(u64 g) { return g; }
static u32 WINAPI k_SizeofResource(u64 h, u64 r) { return r ? (u32)((u64 *)r)[1] : 0; }
static BOOL WINAPI k_FreeResource(u64 g) { return 0; }

/* ---------- hilos ---------- */
static u64 thr_run(void *p) {
    nx_thread *t = p;
    if (nx_is32) { nx_segs32(); z_seg(0, t->teb32); u16 cw = 0x27F; __asm__ volatile("fldcw %0" : : "m"(cw)); }
    while (t->suspended) z_sleep(2);
    nx_tls_thread(2); nx_dll_notify(2);
    u32 r = (u32)nx_call(t->start, 1, t->param);
    t->code = r; t->done = 1; nx_dll_notify(3); z_thread_exit(r);
}
static void thr_entry(void *p) { nx_thread *t = p; z_seg(1, t->teb64); nx_on_stack(t->stk_hi - 64, thr_run, t); z_thread_exit(0); }
static HANDLE WINAPI k_CreateThread(void *sec, u64 stack, u64 start, u64 param, u32 fl, u32 *tid) {
    nx_thread *t = thread_new(); if (!t) { nx_setlast(8); return 0; }
    u64 ss = MAX((u64)(nx_is32 ? (u32)stack : stack), 1UL << 20); ss = MIN(ss, 64UL << 20);
    u64 lo = nx_vres(0, ss, VK_STACK); if (!lo) { nx_setlast(8); return 0; }
    thread_stack(t, lo, lo + ss); t->start = nx_is32 ? (u32)start : start; t->param = nx_is32 ? (u32)param : param; t->suspended = (fl & 4) != 0;
    t->h = nx_hnew(HT_THREAD, t); if (tid) *tid = t->tid;
    HANDLE r = nx_hnew(HT_THREAD, t);
    if (z_thread(thr_entry, t, 32768) < 0) { nx_setlast(8); return 0; }
    nx_log("hilo nuevo %u", t->tid); return r;
}
NORET static void WINAPI k_ExitThread(u32 c) { nx_thread *t = nx_cur(); t->code = c; t->done = 1; nx_dll_notify(3); z_thread_exit(c); }
static BOOL WINAPI k_GetExitCodeThread(HANDLE h, u32 *c) { nx_obj *o = nx_hget(h, HT_THREAD); if (!o) { nx_setlast(6); return 0; } nx_thread *t = o->p; *c = t->done ? t->code : 259; return 1; }
static u32 WINAPI k_ResumeThread(HANDLE h) { nx_obj *o = nx_hget(h, HT_THREAD); if (!o) return (u32)-1; nx_thread *t = o->p; u32 r = t->suspended; t->suspended = 0; return r; }
static u32 WINAPI k_SuspendThread(HANDLE h) { return 0; }
static BOOL WINAPI k_TerminateThread(HANDLE h, u32 c) { nx_note("nectar: TerminateThread no esta disponible"); return 0; }
static BOOL WINAPI k_SetThreadPriority(HANDLE h, int p) { return 1; }
static int WINAPI k_GetThreadPriority(HANDLE h) { return 0; }
static BOOL WINAPI k_SwitchToThread(void) { z_yield(); return 1; }
static u32 WINAPI k_GetThreadId(HANDLE h) { nx_obj *o = nx_hget(h, HT_THREAD); return o ? ((nx_thread *)o->p)->tid : 0; }
/* TLS dinamico: casillas del TEB (64) y despues una tabla aparte */
static u8 tls_used[1088]; static volatile int tlsl;
static u32 WINAPI k_TlsAlloc(void) { nx_lock(&tlsl); for (int i = 0; i < 1088; i++) if (!tls_used[i]) { tls_used[i] = 1; nx_unlock(&tlsl);
        for (int k = 0; k < MAXT; k++) if (thr[k]) { if (nx_is32) *(u32 *)(u64)(thr[k]->teb32 + 0xE10 + i * 4) = 0; else if (i < 64) *(u64 *)(thr[k]->teb64 + 0x1480 + i * 8) = 0; }
        return i; } nx_unlock(&tlsl); return 0xFFFFFFFF; }
static u64 *tls_slot64(nx_thread *t, u32 i) { if (i < 64) return (u64 *)(t->teb64 + 0x1480 + i * 8); u64 *x = (u64 *)*(u64 *)(t->teb64 + 0x1780); if (!x) { x = nx_calloc(1024 * 8); *(u64 *)(t->teb64 + 0x1780) = (u64)x; } return x + (i - 64); }
static u32 *tls_slot32(nx_thread *t, u32 i) { if (i < 64) return (u32 *)(u64)(t->teb32 + 0xE10 + i * 4); u32 *x = (u32 *)(u64)*(u32 *)(u64)(t->teb32 + 0xF94); if (!x) { x = nx_calloc(1024 * 4); *(u32 *)(u64)(t->teb32 + 0xF94) = (u32)(u64)x; } return x + (i - 64); }
static u64 WINAPI k_TlsGetValue(u32 i) { if (i >= 1088) { nx_setlast(87); return 0; } nx_thread *t = nx_cur(); nx_setlast(0); return nx_is32 ? *tls_slot32(t, i) : *tls_slot64(t, i); }
static BOOL WINAPI k_TlsSetValue(u32 i, u64 v) { if (i >= 1088) { nx_setlast(87); return 0; } nx_thread *t = nx_cur(); if (nx_is32) *tls_slot32(t, i) = (u32)v; else *tls_slot64(t, i) = v; return 1; }
static BOOL WINAPI k_TlsFree(u32 i) { if (i < 1088) tls_used[i] = 0; return 1; }
/* FLS (lo usa el CRT moderno): igual que TLS, sin llamadas al terminar */
static u32 WINAPI k_FlsAlloc(u64 cb) { return k_TlsAlloc(); }
