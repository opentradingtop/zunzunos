/* Polen: programas de Linux (x86-64) dentro de ZunzunOS.
   Capa propia con la misma idea que Nectar: el programa entra con la instruccion "syscall" y aqui se atienden las
   llamadas de Linux sobre el kernel de ZunzunOS. No hay codigo de Linux: solo la interfaz publica (numeros y formatos).

   Regla de concurrencia: dentro de Polen no hay apropiacion (cur->nopre), asi que entre dos esperas nadie mas toca las
   estructuras. Por eso casi no hay cerrojos: despues de cada espera se vuelve a comprobar lo que haga falta. */
#pragma once
#include "../kernel.h"
typedef unsigned short u16_;
#define LX_USER_TOP 0x7FFFFFFFF000UL
#define PTE_NX (1UL << 63)

/* errores de Linux (los de kernel.h ya coinciden con ellos) */
enum { LE_PERM = -1, LE_NOENT = -2, LE_SRCH = -3, LE_INTR = -4, LE_IO = -5, LE_2BIG = -7, LE_NOEXEC = -8, LE_BADF = -9, LE_CHILD = -10, LE_AGAIN = -11, LE_NOMEM = -12,
    LE_ACCES = -13, LE_FAULT = -14, LE_BUSY = -16, LE_EXIST = -17, LE_XDEV = -18, LE_NODEV = -19, LE_NOTDIR = -20, LE_ISDIR = -21, LE_INVAL = -22, LE_MFILE = -24, LE_NOTTY = -25, LE_FBIG = -27,
    LE_NOSPC = -28, LE_SPIPE = -29, LE_ROFS = -30, LE_PIPE = -32, LE_RANGE = -34, LE_DEADLK = -35, LE_NAMETOOLONG = -36, LE_NOSYS = -38, LE_NOTEMPTY = -39, LE_LOOP = -40, LE_NODATA = -61, LE_NOTSOCK = -88,
    LE_DESTADDRREQ = -89, LE_MSGSIZE = -90, LE_PROTOTYPE = -91, LE_NOPROTOOPT = -92, LE_PROTONOSUPPORT = -93, LE_OPNOTSUPP = -95, LE_AFNOSUPPORT = -97, LE_ADDRINUSE = -98, LE_ADDRNOTAVAIL = -99, LE_CONNRESET = -104,
    LE_ISCONN = -106, LE_NOTCONN = -107, LE_TIMEDOUT = -110, LE_CONNREFUSED = -111, LE_HOSTUNREACH = -113, LE_ALREADY = -114, LE_INPROGRESS = -115, LE_RESTART = -512 };

/* ---------- colas de espera ---------- */
typedef struct wqe { struct wqe *next, **pp; void (*fn)(struct wqe *); void *arg; } wqe_t;
typedef struct { wqe_t *head; } wq_t;
void wq_add(wq_t *q, wqe_t *e); void wq_del(wqe_t *e); void wq_wake(wq_t *q); void wqe_task(wqe_t *e);
int lx_wait(wq_t *q, u64 until_ms);   /* espera un aviso: 0 avisado o vencido, LE_INTR si hay senales o el proceso termina. until 0 = sin limite */
int lx_pending(void);                 /* el proceso termina o hay una senal sin bloquear */
u64 lx_ms(void);

/* ---------- memoria ---------- */
#define VM_SHARED 1
#define VM_STACK 2
#define VM_FILE 4
#define PR_R 1
#define PR_W 2
#define PR_X 4
struct node;
typedef struct { u64 lo, hi, off; struct node *n; u32 prot, fl; } vma_t;
typedef struct { int refs; u64 cr3; vma_t **v; int n, cap, last; u64 brk0, brk, top; u64 rss; } lxmm_t;
lxmm_t *mm_new(u64 cr3); lxmm_t *mm_fork(lxmm_t *o); void mm_put(lxmm_t *mm); void mm_clear(lxmm_t *mm);
int lx_fault(u64 a, u64 err);         /* 1 resuelto, 0 violacion de segmento, -1 mas alla del final del archivo (SIGBUS) */
int lx_vma_ok(u64 a);
long mm_map(lxmm_t *mm, u64 a, u64 len, u32 prot, u32 fl, struct node *n, u64 off, int fixed);
long mm_unmap(lxmm_t *mm, u64 a, u64 len);
long sys_mmap(u64 a, u64 len, u32 prot, u32 fl, int fd, u64 off); long sys_mprotect(u64 a, u64 len, u32 prot);
long sys_mremap(u64 a, u64 olen, u64 nlen, u32 fl, u64 na); long sys_madvise(u64 a, u64 len, int adv); long sys_brk(u64 a); long sys_mincore(u64 a, u64 len, u64 v);
int ucopy(void *d, const void *s, u64 n);   /* start.S: 0 bien, LE_FAULT si una de las dos direcciones no vale */
int cin(void *k, u64 u, u64 n); int cout(u64 u, const void *k, u64 n); int czero(u64 u, u64 n); long cstr(char *k, u64 u, u64 cap);
u64 upage(void); void *umalloc(u64 n);   /* memoria para datos de los programas: 0 si solo queda la reserva del kernel */
void pg_ref(u64 pa); void pg_put(u64 pa); int pg_init(void); u32 pg_refs(u64 pa);
int mm_maps(lxmm_t *mm, char *b, int cap); struct node *mm_shared(lxmm_t *mm, u64 u, u64 *off); void mm_where(lxmm_t *mm, u64 a); int lx_poke(lxmm_t *mm, u64 va, int v); u64 *vm_pte(u64 cr3, u64 va, int create);

/* ---------- nodos: un arbol en memoria; los archivos del paquete se leen la primera vez que se tocan ---------- */
enum { N_REG, N_DIR, N_LNK, N_CHR, N_SOCK, N_FIFO, N_ZF, N_ZD, N_PROC };
typedef struct flk { struct flk *next; int pid; u32 ex; u64 lo, hi; } flk_t;
typedef struct node {
    int type, refs, nlink; u32 mode, ino, uid, seals; u64 size, mt, ct;
    struct node *parent; struct dent *ents; int nents;   /* carpetas */
    u64 **pg; u32 npg; u64 npages;                       /* paginas: bloques de 512 */
    struct zpk *z; u64 zoff, zsize;                      /* datos en el paquete */
    char *link; int dev; void *sock; flk_t *lk; wq_t wq; int fl_ex, fl_sh; int wshare;
} node_t;
typedef struct dent { struct dent *next, *hn; node_t *dir, *n; u32 h; u64 ck; char name[]; } dent_t;
#define NPROC_EXE 1
#define S_IFMT 0170000
#define S_IFSOCK 0140000
#define S_IFLNK 0120000
#define S_IFREG 0100000
#define S_IFDIR 0040000
#define S_IFCHR 0020000
#define S_IFIFO 0010000
node_t *node_new(int type, u32 mode); void node_ref(node_t *n); void node_put(node_t *n);
u64 node_page(node_t *n, u64 idx, int make);  /* direccion fisica de la pagina o 0 */
u64 node_peek(node_t *n, u64 idx);            /* sin leer del paquete */
int node_trunc(node_t *n, u64 size); i64 node_rw(node_t *n, u64 pos, u64 ubuf, void *kbuf, u64 len, int wr);

/* ---------- archivos abiertos ---------- */
enum { F_NODE, F_PIPE, F_USOCK, F_ISOCK, F_EVENT, F_TIMER, F_EPOLL, F_INOTIFY, F_EVQ, F_ZFILE, F_MEM, F_SIG, F_SND };
#define LO_ACC 3
#define LO_CREAT 0100
#define LO_EXCL 0200
#define LO_NOCTTY 0400
#define LO_TRUNC 01000
#define LO_APPEND 02000
#define LO_NONBLOCK 04000
#define LO_DIRECTORY 0200000
#define LO_NOFOLLOW 0400000
#define LO_CLOEXEC 02000000
#define LO_PATH 010000000
#define LO_TMPFILE 020000000
typedef struct lxf { int refs, type; u32 fl; u64 pos; node_t *n; void *o; int wend; int lk; char *path; struct epi *eps; } lxf_t;
typedef struct { lxf_t *f; u8 cx; } lxfd_t;
typedef struct { int refs; lxfd_t *v; int cap; } lxfs_t;
#define LX_FMAX (1UL << 40)   /* tamano maximo de un archivo en memoria */
/* fget apunta el archivo en el hilo hasta que acaba la llamada: aunque otro hilo lo cierre, sigue vivo */
lxf_t *lxf_new(int type, u32 fl); lxf_t *fget(int fd); void fref(lxf_t *f); void fput(lxf_t *f);
int fd_put(lxf_t *f, int from, int cx);   /* primer descriptor libre (consume la referencia) */
long fd_close(int fd); lxfs_t *files_new(void); lxfs_t *files_copy(lxfs_t *o); void files_put(lxfs_t *);
#define P_IN 1
#define P_PRI 2
#define P_OUT 4
#define P_ERR 8
#define P_HUP 16
#define P_RDHUP 0x2000
u32 f_poll(lxf_t *f); wq_t *f_wq(lxf_t *f);
i64 f_read(lxf_t *f, u64 ub, u64 n, i64 pos); i64 f_write(lxf_t *f, u64 ub, u64 n, i64 pos);
long fs_call(long nr, u64 a, u64 b, u64 c, u64 d, u64 e, u64 f, int *hit);
long ipc_call(long nr, u64 a, u64 b, u64 c, u64 d, u64 e, u64 f, int *hit);
i64 ipc_read(lxf_t *f, u64 ub, u64 n); i64 ipc_write(lxf_t *f, u64 ub, u64 n); void ipc_release(lxf_t *f); void ep_forget(lxf_t *f); long ipc_ioctl(lxf_t *f, u64 req, u64 arg);
node_t *fs_lookup(node_t *at, const char *path, int follow, int *err); int fs_mount(const char *zpk, node_t **root); void fs_path(node_t *n, char *o, int cap);
node_t *fs_mk(node_t *dir, const char *name, int type, u32 mode);
node_t *fs_create_at(int dfd, const char *path, int type, u32 mode, int *err);
int lz4_dec(const u8 *s, u64 n, u8 *d, u64 cap);

/* ---------- procesos ---------- */
typedef struct { u64 h, fl, rest, mask; } ksig_t;
typedef struct lxp {
    struct lxp *next; int pid, ppid, pgid, sid, refs; proc_t *p; lxmm_t *mm; lxfs_t *fs; node_t *cwd, *exe, *root; u32 umask;
    ksig_t sa[65]; u64 pend; int code, zombie, native, stopped; wq_t chq, vfq; int vfork; char comm[16]; char *cmd; int cmdn; u64 ut0; u64 itimer, itint; int pdeath; wq_t sigq; int killed; struct boot *boot; u64 pmin, pmax; char pkg[24];
} lxp_t;   /* pkg: nombre del paquete para la guardia de red ("zpk.firefox") */
typedef struct lxsec lxsec_t;   /* filtros de llamadas (seccomp.c) */
typedef struct lxt { int tid; lxp_t *p; task_t *t; u64 mask, pend, oldmask; int restore; u64 ctid; u64 ss_sp, ss_size; u32 ss_fl; char comm[16]; wq_t futq; u64 robust; u64 ut; int fsig, fcode, spid; u64 faddr; long nr; lxsec_t *sec; int fnr, fdata; lxf_t *uso[4]; int nuso; } lxt_t;
void lx_soltar(lxt_t *t);
#define LP (cur->proc->lx)
#define LT (cur->lx)
extern lxp_t *lx_procs;
lxp_t *lxp_find(int pid); void lx_kill(lxp_t *p, int sig); void lx_tkill(lxt_t *t, int sig);
long proc_call(regs_t *r, long nr, u64 a, u64 b, u64 c, u64 d, u64 e, u64 f, int *hit);
long sys_futex(u64 u, int op, u32 val, u64 to, u64 u2, u32 v3); void futex_wake_at(u64 u, int n);
void lx_signals(regs_t *r, long nr, int in_sys); u64 sig_return(regs_t *r); int sig_fault(regs_t *r, int sig, int code, u64 addr);
int lx_spawn(const char *args, u64 alen); int lx_enable(const char *zpk); int lxt_make(lxp_t *p, task_t *t, int tid);
void lx_thread_gone(void); void lx_proc_gone(proc_t *p); long lx_native(u64 op, u64 a, u64 b); void sec_put(lxsec_t *s); void sec_inherit(lxt_t *to, lxt_t *from); long sec_set(u64 fl, u64 prog); int sec_check(regs_t *r, long nr); long ipc_evq(void); long ipc_snd(int fl); void lx_init(void);
void lx_exit_group(int code) __attribute__((noreturn)); u64 lx_ns(void); u64 lx_real_ns(void);
void lx_random(void *b, u64 n); void tmask_set(u64 set); long tmask_end(long r); u64 sig_take(u64 mask, u32 *info); void lx_timers_init(void); void lx_timer_kick(u64 at); u64 ipc_timers(u64 now); u64 proc_timers(u64 now); void lx_ev(task_t *t); int ts_ms(u64 uts, u64 *until);
typedef struct { i64 s, ns; } ts_t;

/* en sched.c */
int lx_newid(void); task_t *lx_task(proc_t *p, const char *name, const regs_t *r); int lx_proc_link(proc_t *p, task_t *t); void lx_task_link(task_t *t);
void lx_set_cr3(proc_t *p, u64 cr3); void lx_fsbase(u64 b); void lx_tasks(proc_t *p, void (*fn)(task_t *, void *), void *a); extern volatile int lx_resched;
/* en net.c */
u32 net_lx_poll(file_t *f); void **net_lx_hook(file_t *f); int net_lx_connect(file_t *f, u32 ip, int port); int net_lx_err(file_t *f); void net_lx_local(file_t *f, u32 *ip, u16 *port); u32 net_lx_avail(file_t *f); void net_lx_shut(file_t *f); u32 net_lx_dns(void); i64 net_lx_send(file_t *f, const void *b, u64 n); void net_lx_bind(file_t *f, int port); u32 net_lx_ip(void);
extern void (*net_wake)(void *);
