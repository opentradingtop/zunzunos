/* Prueba de la capa de Linux (Polen). Se compila con musl y se ejecuta igual en un Linux de verdad (para comprobar que la prueba
   es correcta) y en ZunzunOS. Cada comprobacion escribe "OK nombre" o "MAL nombre". */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <setjmp.h>
#include <pthread.h>
#include <semaphore.h>
#include <poll.h>
#include <spawn.h>
#include <time.h>
#include <dirent.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/timerfd.h>
#include <sys/signalfd.h>
#include <sys/time.h>
#include <sys/select.h>
#include <sys/random.h>
#include <sys/uio.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <sys/ioctl.h>
#include <sched.h>
#include <elf.h>
#include <ucontext.h>
#include <linux/seccomp.h>
#include <linux/filter.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <netinet/in.h>
#include <arpa/inet.h>
static int bien, mal;
#define T(n, c) do { int c_ = !!(c); if (c_) bien++; else mal++; printf("%s %s%s%s\n", c_ ? "OK" : "MAL", n, c_ ? "" : " ", c_ ? "" : strerror(errno)); fflush(stdout); } while (0)
static long ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
static void memoria(void) {
    char *p = mmap(0, 1 << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); T("mmap", p != MAP_FAILED); p[0] = 1; p[(1 << 20) - 1] = 2; T("mmap a cero", p[5000] == 0);
    T("madvise DONTNEED", !madvise(p, 4096, MADV_DONTNEED) && p[0] == 0); p[4096] = 7; char *q = mremap(p, 1 << 20, 3 << 20, MREMAP_MAYMOVE); T("mremap", q != MAP_FAILED && q[4096] == 7 && q[(1 << 20) - 1] == 2 && q[(3 << 20) - 1] == 0);
    T("munmap parcial", !munmap(q + 4096, 4096)); char *r = mmap(q + 4096, 4096, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0); T("MAP_FIXED", r == q + 4096 && r[0] == 0);
    char *m = malloc(50 << 20); memset(m, 3, 50 << 20); T("malloc grande", m[49 << 20] == 3); free(m);
    int fd = open("/tmp/mapa", O_RDWR | O_CREAT | O_TRUNC, 0600); ftruncate(fd, 10000); char *a = mmap(0, 10000, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0), *b = mmap(0, 10000, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0); strcpy(a + 8000, "hola"); T("mmap compartido y privado", !strcmp(b + 8000, "hola")); char x[8]; pread(fd, x, 5, 8000); T("mmap y pread", !strcmp(x, "hola")); b[8000] = 'X'; T("copia privada", a[8000] == 'h'); close(fd);
    char *br = (char *)syscall(SYS_brk, 0L); T("brk", (char *)syscall(SYS_brk, br + 8192) == br + 8192 && !br[4096]);
}
static jmp_buf jb; static volatile int nsen; static volatile long dirsen;
static void hseg(int s, siginfo_t *i, void *u) { nsen = s; dirsen = (long)i->si_addr; siglongjmp(jb, 1); }
static void hcnt(int s) { nsen++; }
static void hfix(int s, siginfo_t *i, void *u) { nsen++; mprotect((void *)((long)i->si_addr & ~4095L), 4096, PROT_READ | PROT_WRITE); }
static void senales(void) {
    struct sigaction sa = {.sa_sigaction = hseg, .sa_flags = SA_SIGINFO | SA_ONSTACK}, d = {.sa_handler = SIG_DFL}; stack_t ss = {.ss_sp = malloc(65536), .ss_size = 65536}; T("sigaltstack", !sigaltstack(&ss, 0)); sigaction(SIGSEGV, &sa, 0);
    char *g = mmap(0, 4096, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); if (!sigsetjmp(jb, 1)) { g[100] = 1; T("no deberia llegar", 0); } T("SIGSEGV capturado", nsen == SIGSEGV && dirsen == (long)g + 100);
    struct sigaction sf = {.sa_sigaction = hfix, .sa_flags = SA_SIGINFO}; sigaction(SIGSEGV, &sf, 0); nsen = 0; double f = 1.5; g[200] = 9; f *= 2; T("SIGSEGV arreglado y seguir", nsen == 1 && g[200] == 9 && f == 3.0); sigaction(SIGSEGV, &d, 0);
    struct sigaction sc = {.sa_handler = hcnt}; sigaction(SIGUSR1, &sc, 0); nsen = 0; raise(SIGUSR1); T("raise", nsen == 1); sigset_t s, o; sigemptyset(&s); sigaddset(&s, SIGUSR1); sigprocmask(SIG_BLOCK, &s, &o); raise(SIGUSR1); T("senal bloqueada", nsen == 1); sigset_t pe; sigpending(&pe); T("sigpending", sigismember(&pe, SIGUSR1)); sigprocmask(SIG_SETMASK, &o, 0); T("al desbloquear llega", nsen == 2);
    sigaction(SIGALRM, &sc, 0); nsen = 0; struct itimerval it = {{0, 0}, {0, 50000}}; setitimer(ITIMER_REAL, &it, 0); int r = pause(); T("setitimer y pause", r == -1 && errno == EINTR && nsen == 1);
    nsen = 0; setitimer(ITIMER_REAL, &it, 0); struct timespec t = {1, 0}, rem; errno = 0; r = nanosleep(&t, &rem); T("nanosleep interrumpido", r == -1 && errno == EINTR && rem.tv_sec == 0 && rem.tv_nsec > 500000000);
    sigprocmask(SIG_BLOCK, &s, 0); int sfd = signalfd(-1, &s, SFD_CLOEXEC); kill(getpid(), SIGUSR1); struct signalfd_siginfo si; T("signalfd", read(sfd, &si, sizeof si) == sizeof si && si.ssi_signo == SIGUSR1); close(sfd); sigprocmask(SIG_UNBLOCK, &s, 0);
}
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cv = PTHREAD_COND_INITIALIZER; static int suma, listo; static __thread int propio; static sem_t sem;
static void *hilo(void *a) { propio = (long)a; for (int i = 0; i < 20000; i++) { pthread_mutex_lock(&mx); suma++; pthread_mutex_unlock(&mx); } return (void *)(long)(propio * 2); }
static void *espera(void *a) { pthread_mutex_lock(&mx); while (!listo) pthread_cond_wait(&cv, &mx); listo++; pthread_mutex_unlock(&mx); sem_post(&sem); return 0; }
static void *eterno(void *a) { for (;;) sleep(10); }
static void hilos(void) {
    pthread_t t[16]; int ok = 1; for (long i = 0; i < 16; i++) ok &= !pthread_create(&t[i], 0, hilo, (void *)i); T("pthread_create", ok); for (long i = 0; i < 16; i++) { void *r; pthread_join(t[i], &r); ok &= (long)r == i * 2; } T("pthread_join y TLS", ok); T("mutex", suma == 320000);
    sem_init(&sem, 0, 0); for (int i = 0; i < 8; i++) pthread_create(&t[i], 0, espera, 0); usleep(20000); pthread_mutex_lock(&mx); listo = 1; pthread_cond_broadcast(&cv); pthread_mutex_unlock(&mx); for (int i = 0; i < 8; i++) sem_wait(&sem); for (int i = 0; i < 8; i++) pthread_join(t[i], 0); T("cond y semaforo", listo == 9);
    struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts); ts.tv_nsec += 50000000; if (ts.tv_nsec >= 1000000000) { ts.tv_sec++; ts.tv_nsec -= 1000000000; } long a = ms(); pthread_mutex_lock(&mx); int r = pthread_cond_timedwait(&cv, &mx, &ts); pthread_mutex_unlock(&mx); long e = ms() - a; T("cond_timedwait", r == ETIMEDOUT && e >= 45 && e < 400);
    pthread_create(&t[0], 0, eterno, 0); usleep(20000); pthread_cancel(t[0]); void *rr; pthread_join(t[0], &rr); T("pthread_cancel", rr == PTHREAD_CANCELED);
}
static void procesos(char *yo) {
    int x = 5, st; int *sh = mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0); pid_t p = fork(); if (!p) { x = 6; *sh = 77; _exit(x + getppid() % 1); } waitpid(p, &st, 0); T("fork, copia al escribir y wait", WIFEXITED(st) && WEXITSTATUS(st) == 6 && x == 5 && *sh == 77);
    p = fork(); if (!p) { *(volatile int *)8 = 1; _exit(0); } waitpid(p, &st, 0); T("hijo muerto por senal", WIFSIGNALED(st) && WTERMSIG(st) == SIGSEGV);
    p = fork(); if (!p) for (;;) pause(); usleep(20000); T("WNOHANG", waitpid(p, &st, WNOHANG) == 0); kill(p, SIGTERM); waitpid(p, &st, 0); T("kill", WIFSIGNALED(st) && WTERMSIG(st) == SIGTERM); T("ECHILD", waitpid(-1, &st, 0) == -1 && errno == ECHILD);
    int fd[2]; pipe2(fd, O_CLOEXEC); posix_spawn_file_actions_t fa; posix_spawn_file_actions_init(&fa); posix_spawn_file_actions_adddup2(&fa, fd[1], 1); char *av[] = {yo, "--hijo", "uno dos", 0}, *ev[] = {"CLAVE=valor", 0}; int r = posix_spawn(&p, yo, &fa, 0, av, ev); close(fd[1]); char b[200]; int n = 0, k; while ((k = read(fd[0], b + n, 199 - n)) > 0) n += k; b[n] = 0; waitpid(p, &st, 0); T("posix_spawn y execve", !r && !strcmp(b, "hijo: uno dos valor\n") && WEXITSTATUS(st) == 33); close(fd[0]);
    FILE *f = popen("echo tres; exit 4", "r"); char l[20] = ""; if (f) { fgets(l, 20, f); st = pclose(f); } T("popen (sh)", !strcmp(l, "tres\n") && WEXITSTATUS(st) == 4);
}
static void *escribe(void *a) { int fd = (long)a; char b[4096]; memset(b, 'z', 4096); for (int i = 0; i < 100; i++) { int n = 0; while (n < 4096) { int k = write(fd, b + n, 4096 - n); if (k < 0) return 0; n += k; } } close(fd); return 0; }
static void comunicacion(void) {
    int p[2]; pipe(p); pthread_t t; pthread_create(&t, 0, escribe, (void *)(long)p[1]); char b[9000]; long n = 0, k; while ((k = read(p[0], b, sizeof b)) > 0) n += k; pthread_join(t, 0); T("tuberia 400 KB", n == 409600); close(p[0]);
    int s[2]; T("socketpair", !socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, s)); int mf = memfd_create("cosa", MFD_CLOEXEC | MFD_ALLOW_SEALING); write(mf, "secreto", 8); fcntl(mf, F_ADD_SEALS, F_SEAL_SHRINK);
    T("sellos", fcntl(mf, F_GET_SEALS) == F_SEAL_SHRINK && ftruncate(mf, 2) == -1 && errno == EPERM);
    char cb[CMSG_SPACE(4)]; struct iovec v = {"AB", 2}; struct msghdr m = {.msg_iov = &v, .msg_iovlen = 1, .msg_control = cb, .msg_controllen = sizeof cb}; struct cmsghdr *c = CMSG_FIRSTHDR(&m); c->cmsg_level = SOL_SOCKET; c->cmsg_type = SCM_RIGHTS; c->cmsg_len = CMSG_LEN(4); memcpy(CMSG_DATA(c), &mf, 4); T("sendmsg con descriptor", sendmsg(s[0], &m, 0) == 2); close(mf);
    char in[10] = ""; struct iovec w = {in, 10}; struct msghdr g = {.msg_iov = &w, .msg_iovlen = 1, .msg_control = cb, .msg_controllen = sizeof cb}; n = recvmsg(s[1], &g, MSG_CMSG_CLOEXEC); c = CMSG_FIRSTHDR(&g); int rf = -1; if (c) memcpy(&rf, CMSG_DATA(c), 4); char z[8] = ""; pread(rf, z, 8, 0); T("recvmsg con descriptor", n == 2 && !memcmp(in, "AB", 2) && !strcmp(z, "secreto") && fcntl(rf, F_GETFD) == FD_CLOEXEC); close(rf);
    struct pollfd pf = {s[1], POLLIN, 0}; long a = ms(); T("poll vence", poll(&pf, 1, 60) == 0 && ms() - a >= 55); write(s[0], "x", 1); T("poll avisa", poll(&pf, 1, 1000) == 1 && pf.revents == POLLIN); shutdown(s[0], SHUT_WR); read(s[1], in, 1); T("fin de datos", read(s[1], in, 1) == 0); close(s[0]); pf.events = POLLIN; T("poll cierre", poll(&pf, 1, 1000) == 1 && pf.revents & POLLHUP); close(s[1]);
    int l = socket(AF_UNIX, SOCK_STREAM, 0), q = socket(AF_UNIX, SOCK_STREAM, 0); struct sockaddr_un u = {AF_UNIX, "/tmp/enchufe"}; unlink(u.sun_path); T("bind y listen", !bind(l, (void *)&u, sizeof u) && !listen(l, 5)); T("connect", !connect(q, (void *)&u, sizeof u)); int ac = accept4(l, 0, 0, SOCK_NONBLOCK); T("accept4", ac >= 0); T("EAGAIN", read(ac, in, 1) == -1 && errno == EAGAIN); struct ucred uc; socklen_t ul = sizeof uc; T("SO_PEERCRED", !getsockopt(ac, SOL_SOCKET, SO_PEERCRED, &uc, &ul) && uc.pid == getpid());
    int ep = epoll_create1(0), ev = eventfd(0, EFD_NONBLOCK), tf = timerfd_create(CLOCK_MONOTONIC, 0); struct epoll_event e = {EPOLLIN, {.u32 = 1}}; epoll_ctl(ep, EPOLL_CTL_ADD, ac, &e); e.data.u32 = 2; e.events = EPOLLIN | EPOLLET; epoll_ctl(ep, EPOLL_CTL_ADD, ev, &e); e.data.u32 = 3; e.events = EPOLLIN; epoll_ctl(ep, EPOLL_CTL_ADD, tf, &e);
    struct epoll_event o[4]; T("epoll vacio", epoll_wait(ep, o, 4, 0) == 0); eventfd_write(ev, 3); T("epoll por flanco", epoll_wait(ep, o, 4, 100) == 1 && o[0].data.u32 == 2 && epoll_wait(ep, o, 4, 0) == 0); eventfd_t x; eventfd_read(ev, &x); T("eventfd", x == 3); struct itimerspec it = {{0, 0}, {0, 30000000}}; timerfd_settime(tf, 0, &it, 0); a = ms(); T("timerfd", epoll_wait(ep, o, 4, 1000) == 1 && o[0].data.u32 == 3 && ms() - a >= 25); write(q, "hola", 4); n = epoll_wait(ep, o, 4, 100); T("epoll socket y reloj", n == 2); close(q); close(ac); close(l); close(ep); close(ev); close(tf);
    int d[2]; socketpair(AF_UNIX, SOCK_SEQPACKET, 0, d); write(d[0], "abc", 3); write(d[0], "de", 2); T("seqpacket", read(d[1], in, 10) == 3 && read(d[1], in, 10) == 2); close(d[0]); close(d[1]);
    int ls = socket(AF_INET, SOCK_STREAM, 0); struct sockaddr_in sa = {AF_INET, 0, {htonl(INADDR_LOOPBACK)}}; socklen_t sl = sizeof sa; T("TCP propio: bind", !bind(ls, (void *)&sa, sl) && !listen(ls, 3) && !getsockname(ls, (void *)&sa, &sl) && sa.sin_port); int cl = socket(AF_INET, SOCK_STREAM, 0); T("TCP propio: connect", !connect(cl, (void *)&sa, sl)); int sv = accept(ls, 0, 0); write(cl, "eco", 3); T("TCP propio: datos", read(sv, in, 10) == 3); close(cl); close(sv); close(ls);
    struct timeval tv = {0, 20000}; fd_set fs; FD_ZERO(&fs); pipe(p); FD_SET(p[0], &fs); T("select vence", select(p[0] + 1, &fs, 0, 0, &tv) == 0); write(p[1], "a", 1); FD_SET(p[0], &fs); T("select avisa", select(p[0] + 1, &fs, 0, 0, 0) == 1 && FD_ISSET(p[0], &fs)); signal(SIGPIPE, SIG_IGN); close(p[0]); T("EPIPE", write(p[1], "a", 1) == -1 && errno == EPIPE); close(p[1]);
}
static void archivos(void) {
    T("mkdir", !mkdir("/tmp/dir", 0755) || errno == EEXIST); int f = open("/tmp/dir/a.txt", O_RDWR | O_CREAT | O_TRUNC, 0644); T("write", write(f, "0123456789", 10) == 10); T("lseek y read", lseek(f, 4, SEEK_SET) == 4); char b[300] = ""; read(f, b, 3); T("contenido", !strcmp(b, "456")); struct stat st; T("fstat", !fstat(f, &st) && st.st_size == 10 && S_ISREG(st.st_mode)); struct iovec v[2] = {{"AA", 2}, {"BBB", 3}}; T("pwritev", pwritev(f, v, 2, 8) == 5 && !fstat(f, &st) && st.st_size == 13); close(f);
    T("O_EXCL", open("/tmp/dir/a.txt", O_CREAT | O_EXCL, 0644) == -1 && errno == EEXIST); T("rename", !rename("/tmp/dir/a.txt", "/tmp/dir/b.txt") && access("/tmp/dir/a.txt", F_OK) == -1 && !access("/tmp/dir/b.txt", R_OK)); T("symlink", !symlink("b.txt", "/tmp/dir/enlace") && readlink("/tmp/dir/enlace", b, 300) == 5 && !stat("/tmp/dir/enlace", &st) && st.st_size == 13); T("link", !link("/tmp/dir/b.txt", "/tmp/dir/c.txt") && !stat("/tmp/dir/c.txt", &st) && st.st_nlink == 2);
    int n = 0; DIR *d = opendir("/tmp/dir"); struct dirent *e; while ((e = readdir(d))) n++; closedir(d); T("readdir", n == 5); T("rmdir no vacio", rmdir("/tmp/dir") == -1 && errno == ENOTEMPTY); unlink("/tmp/dir/b.txt"); unlink("/tmp/dir/c.txt"); unlink("/tmp/dir/enlace"); T("rmdir", !rmdir("/tmp/dir") && access("/tmp/dir", F_OK) == -1);
    n = 0; d = opendir("/tmp"); closedir(d); mkdir("/tmp/muchos", 0755); for (int i = 0; i < 500; i++) { sprintf(b, "/tmp/muchos/%d", i); close(open(b, O_CREAT, 0600)); } d = opendir("/tmp/muchos"); while ((e = readdir(d))) if (e->d_name[0] != '.') { n++; sprintf(b, "/tmp/muchos/%s", e->d_name); unlink(b); } closedir(d); T("borrar mientras se lista", n == 500 && !rmdir("/tmp/muchos"));
    f = open("/tmp/cerrojo", O_RDWR | O_CREAT, 0600); struct flock fl = {.l_type = F_WRLCK}; T("fcntl F_SETLK", !fcntl(f, F_SETLK, &fl)); pid_t p = fork(); if (!p) { int g = open("/tmp/cerrojo", O_RDWR); struct flock k = {.l_type = F_WRLCK}; _exit(fcntl(g, F_SETLK, &k) == -1 && (errno == EAGAIN || errno == EACCES) ? 9 : 1); } int s; waitpid(p, &s, 0); T("cerrojo entre procesos", WEXITSTATUS(s) == 9); close(f);
    FILE *m = fopen("/proc/self/maps", "r"); n = 0; while (m && fgets(b, 300, m)) n++; if (m) fclose(m); T("/proc/self/maps", n > 5); T("/proc/self/exe", readlink("/proc/self/exe", b, 300) > 0); T("/dev/null", (f = open("/dev/null", O_WRONLY)) >= 0 && write(f, "x", 1) == 1); close(f); f = open("/dev/urandom", O_RDONLY); unsigned a[2] = {0, 0}; read(f, a, 8); T("/dev/urandom", a[0] != a[1]); close(f); unsigned char r[32] = {0}; T("getrandom", getrandom(r, 32, 0) == 32 && memcmp(r, r + 16, 16)); time_t t = time(0); T("hora", t > 1700000000);
    f = dup2(1, 50); T("dup2", f == 50); close(50); struct rlimit rl; T("getrlimit", !getrlimit(RLIMIT_NOFILE, &rl) && rl.rlim_cur >= 1024); T("getcwd", getcwd(b, 300) != 0); long h = ms(); usleep(30000); h = ms() - h; T("usleep", h >= 29 && h < 300);
}
/* filtros seccomp-bpf: en un hijo, porque no se pueden quitar */
static volatile int sys_nr, sys_dato; static void h_sys(int s, siginfo_t *i, void *u) { ucontext_t *c = u; sys_nr = i->si_syscall; sys_dato = i->si_errno; c->uc_mcontext.gregs[REG_RAX] = 777; }
static void *otro_hilo(void *a) { sem_wait(a); errno = 0; return (void *)(long)(syscall(SYS_getppid) == -1 && errno == EACCES); }
static int filtrado(void) {
    struct sock_filter f[] = {BPF_STMT(BPF_LD | BPF_W | BPF_ABS, 0), BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_getppid, 0, 1), BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EACCES), BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_getpgrp, 0, 1), BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_TRAP | 42),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_dup, 0, 3), BPF_STMT(BPF_LD | BPF_W | BPF_ABS, 16), BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, 1, 0, 1), BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EPERM), BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW)};
    struct sock_fprog p = {sizeof f / sizeof *f, f}; struct sigaction a = {0}; a.sa_sigaction = h_sys; a.sa_flags = SA_SIGINFO; sigaction(SIGSYS, &a, 0); sem_t s; sem_init(&s, 0, 0); pthread_t t; void *r; pthread_create(&t, 0, otro_hilo, &s);
    if (syscall(SYS_seccomp, SECCOMP_SET_MODE_FILTER, SECCOMP_FILTER_FLAG_TSYNC, 0) != -1 || errno != EFAULT) return 1; prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0); if (syscall(SYS_seccomp, SECCOMP_SET_MODE_FILTER, SECCOMP_FILTER_FLAG_TSYNC, &p)) return 2;
    errno = 0; if (syscall(SYS_getppid) != -1 || errno != EACCES) return 3; if (syscall(SYS_getpgrp) != 777 || sys_nr != SYS_getpgrp || sys_dato != 42) return 4; errno = 0; if (syscall(SYS_dup, 1) != -1 || errno != EPERM) return 5; int d = syscall(SYS_dup, 2); if (d < 0) return 6; if (prctl(PR_GET_SECCOMP) != 2) return 7;
    sem_post(&s); pthread_join(t, &r); if (!r) return 8; pid_t h = fork(); if (!h) { errno = 0; _exit(syscall(SYS_getppid) == -1 && errno == EACCES ? 0 : 1); } int st; waitpid(h, &st, 0); return st ? 9 : 0;
}
static void filtros(void) { pid_t h = fork(); if (!h) _exit(filtrado()); int st = -1; waitpid(h, &st, 0); T("filtros seccomp", st == 0); if (st) printf("   filtros: estado %x\n", st); }
/* datos imposibles o cruzados entre hilos: la respuesta es un error (o muere solo el programa), nunca se cae el sistema */
#define RARA 0x8000000000000000UL   /* direccion que el procesador no admite */
static int muere(void (*f)(void)) { pid_t h = fork(); if (!h) { f(); _exit(0); } int st = 0; waitpid(h, &st, 0); return st != 0; }
static void ab_senal(void) { struct sigaction a = {.sa_handler = (void (*)(int))RARA}; sigaction(SIGUSR1, &a, 0); raise(SIGUSR1); }
static void ab_elf(void) {
    struct { Elf64_Ehdr e; Elf64_Phdr p; } x; memset(&x, 0, sizeof x); memcpy(x.e.e_ident, "\177ELF\2\1\1", 7); x.e.e_type = ET_EXEC; x.e.e_machine = EM_X86_64; x.e.e_version = 1; x.e.e_entry = RARA; x.e.e_phoff = sizeof x.e; x.e.e_ehsize = sizeof x.e; x.e.e_phentsize = sizeof x.p; x.e.e_phnum = 1;
    x.p.p_type = PT_LOAD; x.p.p_flags = PF_R | PF_X; x.p.p_vaddr = x.p.p_paddr = 0x400000; x.p.p_filesz = x.p.p_memsz = sizeof x; x.p.p_align = 4096; int f = open("/tmp/malo", O_WRONLY | O_CREAT | O_TRUNC, 0755); write(f, &x, sizeof x); close(f); char *a[] = {"malo", 0}; execv("/tmp/malo", a);
}
static struct sockaddr_un dir_l = {AF_UNIX, "/tmp/lleno"}, dir_c = {AF_UNIX, "/tmp/cola"}; static int leer_de;
static void *llena(void *a) { int s = socket(AF_UNIX, SOCK_DGRAM, 0); char b[2000]; memset(b, 1, sizeof b); while (sendto(s, b, sizeof b, 0, (void *)&dir_l, sizeof dir_l) > 0) { } long e = errno; close(s); return (void *)e; }
static void *conecta(void *a) { for (;;) { int s = socket(AF_UNIX, SOCK_STREAM, 0); if (connect(s, (void *)&dir_c, sizeof dir_c)) { long e = errno; close(s); return (void *)e; } } }
static void *lee1(void *a) { char b[4]; return (void *)(long)read(leer_de, b, 4); }
static void abusos(void) {
    errno = 0; T("llamada que no existe", syscall(-5L) == -1 && errno == ENOSYS && syscall(-100000L) == -1 && syscall(1L << 30) == -1 && errno == ENOSYS);
    T("base de GS imposible", syscall(SYS_arch_prctl, 0x1001, RARA) == -1); long k = syscall(SYS_clone, CLONE_SETTLS | SIGCHLD, 0, 0, 0, RARA); if (!k) _exit(0); T("base de hilo imposible", k == -1);
    T("funcion de senal imposible", muere(ab_senal)); T("ejecutable con entrada imposible", muere(ab_elf)); T("PDEATHSIG fuera de rango", prctl(PR_SET_PDEATHSIG, 1000L) == -1 && errno == EINVAL);
    struct itimerval iv = {{0, 0}, {0, 5000000}}; T("setitimer mal", setitimer(ITIMER_REAL, &iv, 0) == -1 && errno == EINVAL); struct sigaction sc = {.sa_handler = hcnt}, d = {.sa_handler = SIG_DFL}; sigaction(SIGALRM, &sc, 0); nsen = 0; iv = (struct itimerval){{0, 200}, {0, 200}}; setitimer(ITIMER_REAL, &iv, 0); long t = ms(); while (ms() - t < 60) { } memset(&iv, 0, sizeof iv); setitimer(ITIMER_REAL, &iv, 0); T("setitimer rapidisimo", nsen > 0); sigaction(SIGALRM, &d, 0);
    int f = timerfd_create(CLOCK_MONOTONIC, 0); struct itimerspec is = {{0, 0}, {0, 2000000000}}; T("timerfd mal", timerfd_settime(f, 0, &is, 0) == -1 && errno == EINVAL); close(f); struct timespec ts = {-1, 0}; T("ppoll negativo", ppoll(0, 0, &ts, 0) == -1 && errno == EINVAL);
    int s[2], p[2]; socketpair(AF_UNIX, SOCK_STREAM, 0, s); union { char c[64]; struct cmsghdr h; } u; memset(&u, 0, sizeof u);  u.h.cmsg_level = SOL_SOCKET; u.h.cmsg_type = SCM_RIGHTS; *(unsigned long *)u.c = ~15UL; struct iovec v = {"A", 1}; struct msghdr m = {.msg_iov = &v, .msg_iovlen = 1, .msg_control = &u, .msg_controllen = sizeof u}; T("mensaje de control enorme", sendmsg(s[0], &m, 0) == -1 && errno == EINVAL);
    T("listen de uno conectado", listen(s[0], 1) == -1 && errno == EINVAL); close(s[0]); close(s[1]); f = open("/tmp/grande", O_RDWR | O_CREAT | O_TRUNC, 0600); char c; int lj = pwrite(f, "x", 1, 1L << 52); T("escribir lejisimos", (lj == 1 || (lj == -1 && errno == EFBIG)) && pread(f, &c, 1, 1L << 53) == 0); T("tamano imposible", ftruncate(f, -1) == -1 && errno == EINVAL && fallocate(f, 0, 1L << 62, 1L << 62) == -1); close(f); unlink("/tmp/grande");
    char *a = mmap(0, 8192, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); a[0] = 5; T("mremap imposible", mremap(a, 4096, ~4095UL, MREMAP_MAYMOVE) == MAP_FAILED && mremap(a, ~4095UL, 4096, 0) == MAP_FAILED && a[0] == 5); munmap(a, 8192);
    T("ioctl: descriptor de 32 bits", syscall(SYS_ioctl, 0x100000001UL, FIOCLEX) == 0 && fcntl(1, F_GETFD) == FD_CLOEXEC && !ioctl(1, FIONCLEX));
    int e1 = epoll_create1(0), e2 = epoll_create1(0); struct epoll_event e = {EPOLLIN, {0}}, o[2]; T("epoll en circulo", !epoll_ctl(e1, EPOLL_CTL_ADD, e2, &e) && epoll_ctl(e2, EPOLL_CTL_ADD, e1, &e) == -1 && errno == ELOOP); close(e2);
    int l = socket(AF_INET, SOCK_STREAM, 0), q = socket(AF_INET, SOCK_STREAM, 0); struct sockaddr_in sa = {AF_INET, 0, {htonl(INADDR_LOOPBACK)}}; socklen_t sl = sizeof sa; bind(l, (void *)&sa, sl); listen(l, 2); getsockname(l, (void *)&sa, &sl); e.events = EPOLLIN; epoll_ctl(e1, EPOLL_CTL_ADD, q, &e); epoll_wait(e1, o, 2, 0);
    e.events = EPOLLIN | EPOLLET; epoll_ctl(e1, EPOLL_CTL_MOD, q, &e); connect(q, (void *)&sa, sl); int g = accept(l, 0, 0); epoll_wait(e1, o, 2, 0); pid_t h = fork(); if (!h) { usleep(60000); write(g, "z", 1); _exit(0); } T("epoll antes de conectar", epoll_wait(e1, o, 2, 3000) == 1 && o[0].events & EPOLLIN && read(q, &c, 1) == 1 && c == 'z'); waitpid(h, 0, 0); close(q); close(g); close(l); close(e1);
    void *r; pthread_t hi; unlink(dir_l.sun_path); l = socket(AF_UNIX, SOCK_DGRAM, 0); bind(l, (void *)&dir_l, sizeof dir_l); pthread_create(&hi, 0, llena, 0); usleep(80000); close(l); pthread_join(hi, &r); T("se cierra el destino lleno", (long)r == ECONNREFUSED);
    unlink(dir_c.sun_path); l = socket(AF_UNIX, SOCK_STREAM, 0); bind(l, (void *)&dir_c, sizeof dir_c); listen(l, 1); pthread_create(&hi, 0, conecta, 0); usleep(80000); close(l); pthread_join(hi, &r); T("se cierra quien escuchaba", (long)r == ECONNREFUSED);
    pipe(p); leer_de = p[0]; pthread_create(&hi, 0, lee1, 0); usleep(40000); close(p[0]); signal(SIGPIPE, SIG_IGN); write(p[1], "ab", 2); pthread_join(hi, &r); T("cerrar mientras otro hilo lee", (long)r == 2); T("y despues no queda lector", write(p[1], "c", 1) == -1 && errno == EPIPE); close(p[1]); signal(SIGPIPE, SIG_DFL);
    mkdir("/tmp/vueltas", 0755); mkdir("/tmp/vueltas/d", 0755); symlink("d", "/tmp/vueltas/0"); char b[64], w[64]; for (int i = 1; i < 30; i++) { sprintf(b, "/tmp/vueltas/%d", i); sprintf(w, "%d/../%d", i - 1, i - 1); symlink(w, b); } t = ms(); T("enlaces que se multiplican", open("/tmp/vueltas/18", O_RDONLY) == -1 && errno == ELOOP && ms() - t < 2000);
}
int main(int c, char **v) {
    if (c > 2 && !strcmp(v[1], "--hijo")) { printf("hijo: %s %s\n", v[2], getenv("CLAVE")); return 33; }
    memoria(); senales(); hilos(); procesos(v[0]); comunicacion(); archivos(); filtros(); abusos(); printf("FIN prueba: %d bien, %d mal\n", bien, mal); return mal != 0;
}
