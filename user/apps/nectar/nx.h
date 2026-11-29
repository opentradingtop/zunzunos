/* Nectar: ejecuta programas de Windows (.exe de 32 y 64 bits) en ZunzunOS, al estilo de Wine.
   Todo es codigo propio: el cargador PE, el puente entre los modos de 32 y 64 bits del procesador y nuestras
   versiones de kernel32, msvcrt/ucrt, user32 y gdi32. Ver docs/NECTAR.md. */
#pragma once
#include "z.h"

typedef short i16; typedef signed char i8;
#define ALIGN(x, a) (((x) + (a) - 1) & ~((u64)(a) - 1))
static inline double nx_sqrt(double x) { double r; __asm__("sqrtsd %1, %0" : "=x"(r) : "x"(x)); return r; }
#define WINAPI __attribute__((ms_abi))
#define NORET __attribute__((noreturn))
typedef u16 WCHAR; typedef u32 DWORD; typedef i32 LONG; typedef i32 BOOL; typedef u16 WORD; typedef u8 BYTE;
typedef u64 HANDLE;   /* los HANDLE se guardan siempre con 64 bits (en 32 bits llegan extendidos con signo: ver H()) */

/* ---------- proceso ---------- */
extern int nx_is32;        /* el programa es de 32 bits */
extern int nx_prueba;      /* "--prueba": escribe en el registro del sistema lo que hace el programa (pruebas en QEMU) */
#define PSZ (nx_is32 ? 4 : 8)
static inline HANDLE H(u64 h) { return nx_is32 ? (u64)(i64)(i32)(u32)h : h; }   /* -1 de 32 bits es -1 */
static inline u64 nx_getp(const void *p) { return nx_is32 ? *(const u32 *)p : *(const u64 *)p; }
static inline void nx_putp(void *p, u64 v) { if (nx_is32) *(u32 *)p = (u32)v; else *(u64 *)p = v; }
void nx_log(const char *fmt, ...);            /* registro "[prueba] nectar: ..." (solo con --prueba) */
void nx_note(const char *fmt, ...);           /* registro siempre (errores y avisos) */
NORET void nx_fatal(const char *title, const char *msg);   /* ventana de error y salir */
NORET void nx_exit(int code);

/* ---------- memoria (mem.c) ---------- */
#define NX_LOW_TOP 0x7C000000UL   /* aqui empieza Nectar: debajo van los .exe, sus pilas y su monton */
u64 nx_vres(u64 addr, u64 size, int kind);   /* reserva (addr 0 = donde haya hueco); 0 si no se puede */
int nx_vfree(u64 addr); int nx_vdiscard(u64 addr, u64 size);
typedef struct { u64 base, size; int kind, prot; } nx_vreg;
nx_vreg *nx_vfind(u64 addr);
enum { VK_FREE, VK_IMAGE, VK_PRIV, VK_HEAP, VK_STACK, VK_CODE };
void *nx_alloc(u64 n); void *nx_calloc(u64 n); void nx_free(void *p); void *nx_realloc(void *p, u64 n); u64 nx_size(void *p);
char *nx_strdup(const char *s);
void nx_lock(volatile int *l); void nx_unlock(volatile int *l);

/* ---------- textos: UTF-8 por dentro; ANSI = Windows-1252; OEM (consola) = 850 ---------- */
int wlen(const WCHAR *w);
u32 cp_to_uni(int cp, u8 c); int uni_to_cp(int cp, u32 u);
int nx_a2u(const char *a, int n, char *o, int cap);   /* n < 0: hasta el 0 */
int nx_w2u(const WCHAR *w, int n, char *o, int cap);
int nx_u2a(const char *u, char *o, int cap);          /* devuelve los bytes escritos sin el 0 */
int nx_u2w(const char *u, WCHAR *o, int cap);         /* devuelve las unidades escritas sin el 0 */
char *nx_a2u_dup(const char *a); char *nx_w2u_dup(const WCHAR *w);
extern int nx_acp;   /* pagina de codigos ANSI (1252) */

/* ---------- rutas: Z: es la raiz de ZunzunOS y C: es /sys/NECTAR/C ---------- */
int nx_path(const char *win, char *z, int cap);       /* ruta de Windows (UTF-8) -> ruta de ZunzunOS */
void nx_winpath(const char *z, char *w, int cap);     /* ruta de ZunzunOS -> ruta de Windows */
extern char nx_cdir[300];   /* directorio actual (ruta de Windows en UTF-8) */
extern char nx_croot[64];   /* donde vive C: */

/* ---------- modulos y PE (pe.c) ---------- */
typedef struct { const char *name; void *f64; u64 (*f32)(u32 *a); u8 n32; u8 fl; u16 ord; } nx_fn;
#define F_CDECL 1   /* en 32 bits quien llama quita los argumentos */
#define F_R64 2     /* en 32 bits devuelve 64 bits en edx:eax */
#define F_RF 4      /* en 32 bits devuelve un double en st(0) */
#define F_DATA 8    /* no es una funcion: f64 apunta al dato */
#define F_ARCH 16   /* con F_DATA: f64 es la version de 64 bits y f32 la direccion de la de 32 (setjmp...) */
typedef struct { const char *name; const nx_fn *fn; int n; const char *alias; } nx_dll;
typedef struct nx_mod {
    struct nx_mod *next; char name[64], wpath[300], zpath[300];
    u64 base, size; u32 entry; int dll, attached; const nx_dll *bi;
    u32 exp_rva, exp_size, res_rva, res_size; int is32;
    int tls_idx; u64 tls_start, tls_end, tls_cbs; u32 tls_zero; u64 tls_index_va;
} nx_mod;
extern nx_mod *nx_mods, *nx_exe;
nx_mod *nx_load(const char *wname, int depth, char *err, int ecap);   /* carga un modulo (propio o un .dll) */
nx_mod *nx_findmod(const char *name);
nx_mod *nx_modbyaddr(u64 a);
u64 nx_proc(nx_mod *m, const char *name, int ord);   /* GetProcAddress: 0 si no existe */
const nx_fn *nx_bi_find(const nx_dll *d, const char *name, int ord);
const nx_dll *nx_bi_dll(const char *name);
u64 nx_fnaddr(const nx_fn *f);   /* direccion a la que puede llamar el programa (en 32 bits, un puente) */
void nx_tls_thread(int attach);  /* bloques TLS y llamadas de TLS de cada modulo para el hilo actual */
void nx_dll_notify(int reason);  /* DllMain de los .dll cargados (DLL_THREAD_ATTACH/DETACH) */
u64 nx_res_find(nx_mod *m, u64 type, u64 name, u32 *size);   /* recursos: devuelve la direccion de los datos */
int nx_res_is_int(u64 v);

/* ---------- puente 32/64 (puente.S y pe.c) ---------- */
#define NXT_RSP 0x1C00    /* en el TEB de 64 bits (gs): pila guardada al saltar a codigo de 32 bits */
#define NXT_FRET 0x1C08   /* double devuelto a codigo de 32 bits */
#define NXT_THR 0x1C10    /* nuestro nx_thread */
u64 nx_cb32(u32 fn, const u32 *args, int n);              /* llama a codigo de 32 bits (stdcall o cdecl) */
u64 nx_on_stack(u64 top, u64 (*fn)(void *), void *arg);  /* cambia de pila y llama */
void nx_segs32(void); extern char nx_entry32[], nx_missing64[];
u64 nx_call(u64 fn, int n, ...);   /* llama a una funcion del programa (32 o 64 bits) con n argumentos */
typedef u64 (WINAPI *nx_ms16)(u64, u64, u64, u64, u64, u64, u64, u64, u64, u64, u64, u64, u64, u64, u64, u64);

/* ---------- hilos, TEB y PEB (k32.c) ---------- */
typedef struct nx_thread {
    u32 tid; HANDLE h; volatile int done, suspended; u32 code; u64 teb64; u32 teb32;
    u64 start, param; u64 stk_lo, stk_hi; int zthread;
} nx_thread;
nx_thread *nx_cur(void);
static inline u64 nx_teb(void) { u64 t; __asm__ volatile("mov %%gs:0x30, %0" : "=r"(t)); return t; }
u32 nx_tid(void);
void nx_setlast(u32 e); u32 nx_getlast(void);
u64 nx_peb_addr(void);
nx_thread *nx_thread_main(u64 stk_lo, u64 stk_hi);
extern u64 nx_cmdline_a, nx_cmdline_w;   /* GetCommandLineA/W (en memoria baja) */
char *nx_getenv(const char *k);          /* UTF-8, NULL si no esta */

/* ---------- objetos con HANDLE ---------- */
enum { HT_NONE, HT_FILE, HT_CON_IN, HT_CON_OUT, HT_THREAD, HT_EVENT, HT_MUTEX, HT_SEMA, HT_FIND, HT_PROC, HT_MAP };
typedef struct { int type; int fd; int refs; void *p; i64 a, b; char *name; } nx_obj;
HANDLE nx_hnew(int type, void *p); nx_obj *nx_hget(HANDLE h, int type); int nx_hclose(HANDLE h);
extern HANDLE nx_hstdin, nx_hstdout, nx_hstderr;

/* ---------- consola (consola.c) ---------- */
void con_open(void); int con_used(void);
void con_write(const u8 *b, long n, int wide);   /* bytes en la pagina OEM o UTF-16 */
long con_read(u8 *out, long cap, int wide);      /* lee una linea (modo cocinado) */
int con_kbhit(void); int con_getch(int echo);     /* _kbhit / _getch */
typedef struct { u16 vk, sc; u32 ch; int down, ctrl; } con_key;
int con_peek_key(con_key *k, int remove);
void con_set_attr(u16 a); u16 con_get_attr(void); void con_goto(int x, int y); void con_where(int *x, int *y);
void con_size(int *w, int *h); void con_title(const char *u); void con_cls_rect(int x, int y, int n, u32 ch, int attr, int setch, int setattr);
void con_put_cell(int x, int y, u32 ch, int attr); void con_get_cell(int x, int y, u32 *ch, u16 *attr);
void con_cursor(int visible, int size); void con_flush(void); void con_finish(int code);
extern u32 con_mode_in, con_mode_out; extern int con_cp_in, con_cp_out;
int con_event(zevent *e);   /* trata un evento si es de la ventana de la consola */

/* ---------- eventos y ventanas (u32.c) ---------- */
int nx_pump(long ms);   /* espera y reparte eventos de ZunzunOS; 0 si se agoto el tiempo */
void u32_event(zevent *e);
void u32_present_all(void);
int u32_windows(void);

/* ---------- tablas de funciones (una por DLL) ---------- */
extern const nx_dll nx_dlls[]; extern const int nx_ndlls;   /* tabla.c (se incluye la ultima) */

/* ---------- utilidades ---------- */
#define FT_EPOCH 116444736000000000ULL   /* 1601-01-01 a 1970-01-01 en unidades de 100 ns */
u64 nx_now_ft(void);   /* hora actual como FILETIME (UTC aproximada: ZunzunOS guarda la hora local) */
i64 nx_days(int y, int m, int d); void nx_civil(i64 days, int *y, int *m, int *d);
double nx_strtod(const char *s, char **end);
void nx_crt_flush(void);   /* vacia los FILE abiertos (al salir) */
