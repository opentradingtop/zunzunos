/* Polen: comunicacion. Colas de espera, tuberias, sockets Unix (con paso de descriptores), sockets de Internet sobre la
   pila de ZunzunOS, eventfd, timerfd, signalfd, epoll y poll. */
#include "polen.h"

/* ---------- colas de espera (tambien avisan desde el hilo de red y el de ventanas) ---------- */
void wq_add(wq_t *q, wqe_t *e) { u64 f = irq_save(); e->next = q->head; e->pp = &q->head; if (q->head) q->head->pp = &e->next; q->head = e; irq_restore(f); }
void wq_del(wqe_t *e) { u64 f = irq_save(); if (e->pp) { *e->pp = e->next; if (e->next) e->next->pp = e->pp; e->pp = 0; } irq_restore(f); }
void wq_wake(wq_t *q) { u64 f = irq_save(); for (wqe_t *e = q->head, *n; e; e = n) { n = e->next; e->fn(e); } irq_restore(f); }
void wqe_task(wqe_t *e) { task_wake(e->arg); }
u64 lx_ms(void) { return ticks * 1000 / HZ; }
int lx_wait(wq_t *q, u64 until) {
    if (lx_pending()) return LE_INTR;
    wqe_t e = {.fn = wqe_task, .arg = cur}; u64 f = irq_save(), now = lx_ms();
    if (until && now >= until) { irq_restore(f); return 0; }
    if (q) wq_add(q, &e); task_block(until ? until - now : 0); if (q) wq_del(&e); irq_restore(f);
    return lx_pending() ? LE_INTR : 0;
}

/* ---------- datos repartidos en varios trozos del programa (iovec) ---------- */
typedef struct { u64 (*v)[2]; int n, i; u64 off, left; } uio_t;
static int uio_load(uio_t *u, u64 iov, u64 n) {
    memset(u, 0, sizeof *u); if (n > 1024) return LE_MSGSIZE; if (!n) return 0; u->v = kmalloc(n * 16); if (!u->v) return LE_NOMEM; u->n = n;
    if (cin(u->v, iov, n * 16)) { kfree(u->v); u->v = 0; return LE_FAULT; } for (u64 i = 0; i < n; i++) u->left += u->v[i][1]; return 0;
}
static int uio_move(uio_t *u, void *k, u64 n, int in) {
    u8 *p = k; while (n) {
        while (u->i < u->n && u->off == u->v[u->i][1]) { u->i++; u->off = 0; } if (u->i >= u->n) return LE_FAULT;
        u64 c = MIN(n, u->v[u->i][1] - u->off), a = u->v[u->i][0] + u->off; int r = in ? cin(p, a, c) : cout(a, p, c); if (r) return r; p += c; n -= c; u->off += c; u->left -= c;
    }
    return 0;
}

/* ---------- tuberias ---------- */
#define PIPEN 65536u
typedef struct { u8 *b; u32 r, l; int nr, nw; wq_t wq; mutex_t m; } pipe_t;   /* m: copiar puede esperar al disco (pagina del paquete sin leer) */
static long mk_pipe(u64 up, int fl) {
    pipe_t *p = kzalloc(sizeof *p); if (!p) return LE_NOMEM; p->b = umalloc(PIPEN); if (!p->b) { kfree(p); return LE_NOMEM; } p->nr = p->nw = 1;
    lxf_t *a = lxf_new(F_PIPE, fl & LO_NONBLOCK), *b = lxf_new(F_PIPE, (fl & LO_NONBLOCK) | 1); a->o = b->o = p; b->wend = 1;
    int v[2]; v[0] = fd_put(a, 0, !!(fl & LO_CLOEXEC)); if (v[0] < 0) { fput(b); return v[0]; } v[1] = fd_put(b, 0, !!(fl & LO_CLOEXEC)); if (v[1] < 0) { fd_close(v[0]); return v[1]; } return cout(up, v, 8);
}
static i64 pipe_read(lxf_t *f, u64 ub, u64 n) {
    pipe_t *p = f->o; if (f->wend) return LE_BADF; if (!n) return 0;
again:
    while (!p->l) { if (!p->nw) return 0; if (f->fl & LO_NONBLOCK) return LE_AGAIN; int r = lx_wait(&p->wq, 0); if (r) return r; }
    u64 d = 0; int r = 0; mutex_lock(&p->m); while (d < n && p->l) { u32 c = MIN(MIN(n - d, p->l), PIPEN - p->r); if ((r = cout(ub + d, p->b + p->r, c))) break; p->r = (p->r + c) % PIPEN; p->l -= c; d += c; }
    mutex_unlock(&p->m); wq_wake(&p->wq); if (!d && !r) goto again;   /* otro lector se lo llevo todo */
    return d ? (i64)d : r;
}
static i64 pipe_write(lxf_t *f, u64 ub, u64 n) {
    pipe_t *p = f->o; if (!f->wend) return LE_BADF; u64 d = 0;
    while (d < n) {
        if (!p->nr) { if (d) break; lx_tkill(LT, 13); return LE_PIPE; }
        u32 fr = PIPEN - p->l; if (!fr || (n <= 4096 && fr < n - d)) { if (f->fl & LO_NONBLOCK) return d ? (i64)d : LE_AGAIN; int r = lx_wait(&p->wq, 0); if (r) return d ? (i64)d : r; continue; }
        mutex_lock(&p->m); fr = PIPEN - p->l; u32 w = (p->r + p->l) % PIPEN, c = MIN(MIN(n - d, fr), PIPEN - w); int r = cin(p->b + w, ub + d, c); if (!r) p->l += c; mutex_unlock(&p->m); if (r) return d ? (i64)d : r; d += c; wq_wake(&p->wq);
    }
    return d;
}

/* ---------- sockets Unix (y los de Internet hacia el propio equipo, 127.0.0.1) ---------- */
#define US_LIM 212992u
typedef struct msg { struct msg *next; u32 len, off; lxf_t **fd; int nfd, pid; int nl; char name[110]; u8 d[]; } msg_t;
typedef struct us {
    int refs, type, inet, port, rport, st, hup, rshut, wshut, pid, ppid, passcred, backlog, nacc, dead; mutex_t rl; struct us *peer, *next, *acc, *accn; msg_t *q, *qe; u32 qb; wq_t wq; node_t *node; char name[110]; int nl; char pname[110]; int pnl; char dst[110]; int dl;
} us_t;   /* st: 0 suelto, 1 a la escucha, 2 conectado */
static us_t *ubound;   /* los que tienen nombre abstracto o puerto local */
static us_t *us_new(int type) { us_t *s = kzalloc(sizeof *s); if (s) { s->refs = 1; s->type = type; s->pid = LP->pid; } return s; }
static void us_put(us_t *s) { if (--s->refs == 0) kfree(s); }
static void msg_free(msg_t *m) { for (int i = 0; i < m->nfd; i++) if (m->fd[i]) fput(m->fd[i]); kfree(m->fd); kfree(m); }
static void us_unlist(us_t *s) { for (us_t **p = &ubound; *p; p = &(*p)->next) if (*p == s) { *p = s->next; break; } }
static void us_close(us_t *s) {
    s->dead = 1; us_unlist(s); if (s->node) { s->node->sock = 0; node_put(s->node); s->node = 0; }
    while (s->acc) { us_t *a = s->acc; s->acc = a->accn; us_close(a); }
    us_t *p = s->peer; if (p) { s->peer = 0; p->peer = 0; p->hup = 1; wq_wake(&p->wq); us_put(p); us_put(s); }
    while (s->q) { msg_t *m = s->q; s->q = m->next; msg_free(m); } s->qe = 0; wq_wake(&s->wq); us_put(s);
}
static void us_pair(us_t *a, us_t *b) { a->peer = b; b->peer = a; a->refs++; b->refs++; a->st = b->st = 2; a->ppid = b->pid; b->ppid = a->pid; }
static us_t *us_find(const char *nm, int nl, int *err) {   /* nm: lo que sigue a la familia en sockaddr_un */
    if (nl && !nm[0]) { for (us_t *s = ubound; s; s = s->next) if (!s->inet && s->nl == nl && !memcmp(s->name, nm, nl)) return s; *err = LE_CONNREFUSED; return 0; }
    char p[112]; memcpy(p, nm, nl); p[nl] = 0; node_t *n = fs_lookup(0, p, 1, err); if (!n) return 0; us_t *s = n->type == N_SOCK ? n->sock : 0; node_put(n); if (!s) *err = LE_CONNREFUSED; return s;
}
static us_t *port_find(int type, int port) { for (us_t *s = ubound; s; s = s->next) if (s->inet && s->port == port && s->type == type) return s; return 0; }
static int wait_io(lxf_t *f, wq_t *q, int fl, u64 until) { if (f->fl & LO_NONBLOCK || fl & 0x40) return LE_AGAIN; int r = lx_wait(q, until); if (r) return r; return until && lx_ms() >= until ? LE_AGAIN : 0; }
static i64 us_send(lxf_t *f, us_t *s, uio_t *u, const char *to, int tl, lxf_t **fds, int nf, int fl) {
    int stream = s->type == 1; u64 total = u->left, done = 0; msg_t *m; int r = 0; us_t *p0 = 0;   /* el destino, retenido mientras se espera o se copia */
    for (;;) {
        if (p0) us_put(p0); p0 = 0; us_t *p = s->peer;
        if (s->type == 2) { if (tl) p = us_find(to, tl, &r); else if (!p && s->dl) p = us_find(s->dst, s->dl, &r); if (!p) { if (!r) r = s->hup ? LE_CONNREFUSED : LE_NOTCONN; break; } }
        else if (!p) { r = s->st == 2 ? LE_PIPE : LE_NOTCONN; break; }
        p0 = p; p->refs++; if (s->wshut || p->rshut) { r = LE_PIPE; break; }
        if (!stream && total > US_LIM) { r = LE_MSGSIZE; break; }
        if (stream && done == total) break;
        u32 room = p->qb < US_LIM ? US_LIM - p->qb : 0; u64 c = stream ? MIN(MIN(u->left, 65536UL - sizeof(msg_t)), MAX(room, 4096u)) : total;
        if (!room || (!stream && p->q && room < total)) { if ((r = wait_io(f, s->type == 2 ? &p->wq : &s->wq, fl, 0))) break; continue; }
        m = umalloc(sizeof *m + c); if (!m) { r = LE_NOMEM; break; } m->next = 0; m->len = c; m->off = 0; m->fd = 0; m->nfd = 0; m->pid = LP->pid; m->nl = s->nl; memcpy(m->name, s->name, s->nl);
        if ((r = uio_move(u, m->d, c, 1))) { kfree(m); break; }
        if (s->type == 2 ? p->dead : s->peer != p) { kfree(m); r = s->type == 2 ? LE_CONNREFUSED : LE_PIPE; break; }   /* cerraron mientras se copiaba */
        if (nf && !(m->fd = kmalloc(nf * sizeof *m->fd))) { kfree(m); r = LE_NOMEM; break; } if (nf) { memcpy(m->fd, fds, nf * sizeof *m->fd); m->nfd = nf; nf = 0; }
        if (p->qe) p->qe->next = m; else p->q = m; p->qe = m; p->qb += c + 64; done += c; wq_wake(&p->wq); if (!stream) break;
    }
    if (p0) us_put(p0); for (int i = 0; i < nf; i++) fput(fds[i]);
    if (r == LE_PIPE && !done && !(fl & 0x4000)) lx_tkill(LT, 13);
    return done || !r ? (i64)done : r;
}
typedef struct { lxf_t **fd; int nfd, pid, trunc; char name[110]; int nl; } rinfo_t;
static i64 us_recv(lxf_t *f, us_t *s, uio_t *u, int fl, rinfo_t *ri, u64 until) {
    int stream = s->type == 1, peek = fl & 2; u64 done = 0, want = u->left; int r;
    for (;;) {
        mutex_lock(&s->rl); msg_t *m = s->q; r = 0;   /* un solo lector a la vez: la copia puede esperar al disco */
        if (!m) {
            mutex_unlock(&s->rl); if (done && !(fl & 0x100)) break; if (s->hup || s->rshut || (s->peer && s->peer->wshut)) break; if (s->type != 2 && s->st != 2) return LE_NOTCONN;
            if (stream && !want) break; if ((r = wait_io(f, &s->wq, fl, until))) { if (done) break; return r; } continue;
        }
        if (stream && ((done && (m->nfd || done == want)) || !want)) { mutex_unlock(&s->rl); break; }
        u32 c = MIN(u->left, (u64)(m->len - m->off)); u8 *src = m->d + m->off; int end = !stream || m->off + c == m->len;
        if (!ri->pid) ri->pid = m->pid; if (m->nl) { memcpy(ri->name, m->name, m->nl); ri->nl = m->nl; } if (!stream && c < m->len) ri->trunc = 1;
        if (peek) { r = uio_move(u, src, c, 0); mutex_unlock(&s->rl); if (r) return r; done += c; break; }   /* mirar sin sacar: solo el primer mensaje */
        if (m->nfd) { ri->fd = m->fd; ri->nfd = m->nfd; m->fd = 0; m->nfd = 0; }
        if (end) { s->q = m->next; if (!s->q) s->qe = 0; s->qb -= m->len + 64; if (s->peer) wq_wake(&s->peer->wq); if (s->type == 2) wq_wake(&s->wq); } else m->off += c;
        r = uio_move(u, src, c, 0); u32 ml = m->len; if (end) msg_free(m); mutex_unlock(&s->rl); if (r) return done ? (i64)done : r; done += !stream && fl & 0x20 ? ml : c;
        if (!stream || ri->nfd || (done == want)) break;
    }
    return done;
}

/* ---------- sockets de Internet ---------- */
typedef struct { file_t *z; int type; wq_t wq; int conn, inprog, port, opt; u32 rip; u16 rport; int rto, sto, uso; } is_t;   /* uso: llamadas en marcha sobre el */
static void is_wake(void *q) { wq_wake(q); }
static void is_hook(is_t *s) { *net_lx_hook(s->z) = &s->wq; }
static int is_state(is_t *s) {   /* 1 conectado, 0 en ello, <0 error */
    if (s->type == 2) return 1; u32 p = net_lx_poll(s->z); if (s->inprog && p) { s->inprog = 0; if (!(p & P_ERR)) s->conn = 1; } return s->conn ? 1 : s->inprog ? 0 : LE_NOTCONN;
}
static i64 is_send(lxf_t *f, is_t *s, uio_t *u, u32 ip, int port, int fl) {
    u64 done = 0, total = u->left; int r = 0; u8 *b = kmalloc(MIN(MAX(total, 1UL), 32768UL)); if (!b) return LE_NOMEM;
    if (s->type == 2) { if (!port) { ip = s->rip; port = s->rport; } if (!port) r = LE_DESTADDRREQ; else if (total > 1472) r = LE_MSGSIZE; else if (!(r = uio_move(u, b, total, 1))) { i64 k = sock_sendto(s->z, ip, port, b, total); is_hook(s); r = k < 0 ? (int)k : 0; done = k > 0 ? k : 0; } kfree(b); return r ? r == E_TIMEOUT ? LE_HOSTUNREACH : r : (i64)done; }
    while (done < total) {
        int st = is_state(s); if (st < 0) { r = LE_PIPE; break; } if (!st) { if ((r = wait_io(f, &s->wq, fl, 0))) break; continue; }
        u32 p = net_lx_poll(s->z); if (p & (P_ERR | P_HUP)) { r = net_lx_err(s->z); if (!r) r = LE_PIPE; break; }
        if (!(p & P_OUT)) { if ((r = wait_io(f, &s->wq, fl, 0))) break; continue; }
        u64 c = MIN(total - done, 32768UL), o = 0; if ((r = uio_move(u, b, c, 1))) break;
        while (o < c) { i64 k = net_lx_send(s->z, b + o, c - o); if (k < 0) { r = k; break; } o += k; if (o < c) { if (!k) { if (done + o && (f->fl & LO_NONBLOCK || fl & 0x40)) break; lx_wait(&s->wq, lx_ms() + 50); if (lx_pending()) break; } } }
        done += o; if (o < c) break;
    }
    kfree(b); if (r == LE_PIPE && !done && !(fl & 0x4000)) lx_tkill(LT, 13); return done ? (i64)done : r;
}
static i64 is_recv(lxf_t *f, is_t *s, uio_t *u, int fl, u32 *ip, u16 *port, int *trunc, u64 until) {
    u64 want = u->left, done = 0; int r = 0; u8 *b = 0; if (!want && s->type == 1) return 0;
    for (;;) {
        int st = is_state(s); if (st < 0) return LE_NOTCONN; u32 p = st ? net_lx_poll(s->z) : 0;
        if (!(p & (P_IN | P_ERR | P_HUP))) { if (done && !(fl & 0x100)) break; if ((r = wait_io(f, &s->wq, fl, until))) break; continue; }
        u64 cap = s->type == 2 ? 1600 : MIN(want - done, 65536UL); if (!b && !(b = kmalloc(MAX(cap, 1600UL)))) return LE_NOMEM; i64 k;
        if (fl & 2) { extern i64 net_lx_peek(file_t *, void *, u64); k = net_lx_peek(s->z, b, cap); } else k = sock_recv(s->z, b, cap, 0);
        if (k == E_TIMEOUT) { if (done) break; if ((r = wait_io(f, &s->wq, fl, until))) break; continue; }
        if (k < 0) { r = k == E_CONN ? LE_CONNRESET : (int)k; break; } if (s->type == 2) { sock_from(s->z, ip, port); u64 c = MIN((u64)k, want); if ((u64)k > want) *trunc = 1; r = uio_move(u, b, c, 0); done = fl & 0x20 ? (u64)k : c; break; }
        if (!k) break; if ((r = uio_move(u, b, k, 0))) break; done += k; if (done == want || fl & 2) break; if (!(fl & 0x100) && !net_lx_avail(s->z)) break;
    }
    kfree(b); return done ? (i64)done : r;
}

/* ---------- direcciones ---------- */
static int addr_in(u64 ua, u32 len, u8 *b) { if (len > 128) return LE_INVAL; memset(b, 0, 130); return len ? cin(b, ua, len) : 0; }
static long addr_out(u64 ua, u64 ul, const void *b, u32 len) { if (!ua || !ul) return 0; u32 cap; if (cin(&cap, ul, 4)) return LE_FAULT; if (cout(ua, b, MIN(cap, len))) return LE_FAULT; return cout(ul, &len, 4); }
static long un_out(u64 ua, u64 ul, const char *nm, int nl) { u8 b[130]; memset(b, 0, sizeof b); *(u16 *)b = 1; memcpy(b + 2, nm, nl); return addr_out(ua, ul, b, 2 + nl + (nl && nm[0] ? 1 : 0)); }
static u32 in_fill(u8 *b, u32 ip, int port) { memset(b, 0, 16); *(u16 *)b = 2; *(u16 *)(b + 2) = __builtin_bswap16(port); *(u32 *)(b + 4) = ip; return 16; }
static int un_len(const u8 *b, u32 len) { if (len <= 2) return 0; int n = len - 2; if (b[2]) { int k = 0; while (k < n && b[2 + k]) k++; n = k; } return MIN(n, 108); }
static int is_loop(u32 ip) { return (ip & 255) == 127 || (ip && ip == net_lx_ip()); }
static lxf_t *getsock(int fd, int *err) { lxf_t *f = fget(fd); *err = !f ? LE_BADF : f->type != F_USOCK && f->type != F_ISOCK ? LE_NOTSOCK : 0; return *err ? 0 : f; }
static int us_auto(us_t *s) { static int pn = 33000; do { if (++pn > 60000) pn = 33000; } while (port_find(s->type, pn)); return pn; }
static us_t *is_local(lxf_t *f) {   /* un socket de Internet que resulta ser hacia el propio equipo pasa a ser local */
    is_t *i = f->o; if (i->uso) return 0; us_t *s = us_new(i->type); if (!s) return 0; s->inet = 1; s->port = i->port; if (s->port) { s->next = ubound; ubound = s; } *net_lx_hook(i->z) = 0; sock_close(i->z); f->o = s; f->type = F_USOCK;
    u64 fl = irq_save(); s->wq = i->wq; if (s->wq.head) s->wq.head->pp = &s->wq.head; irq_restore(fl); kfree(i); wq_wake(&s->wq); return s;   /* quien esperaba en el (poll, epoll) pasa al nuevo */
}
static long do_socket(int dom, int type, int proto) {
    int t = type & 15; if (dom == 1) { if (t != 1 && t != 2 && t != 5) return LE_PROTONOSUPPORT; us_t *s = us_new(t); lxf_t *f = lxf_new(F_USOCK, 2 | (type & LO_NONBLOCK)); f->o = s; return fd_put(f, 0, !!(type & LO_CLOEXEC)); }
    if (dom != 2) return LE_AFNOSUPPORT; if (t != 1 && t != 2) return LE_PROTONOSUPPORT; if (proto == 1) return LE_ACCES;
    file_t *z = sock_file(t); if (!z) return LE_NOMEM; is_t *s = kzalloc(sizeof *s); s->z = z; s->type = t; is_hook(s); lxf_t *f = lxf_new(F_ISOCK, 2 | (type & LO_NONBLOCK)); f->o = s; return fd_put(f, 0, !!(type & LO_CLOEXEC));
}
static long do_bind(lxf_t *f, u64 ua, u32 len) {
    u8 b[132]; int err; if (addr_in(ua, len, b)) return LE_FAULT; int fam = *(u16 *)b;
    if (f->type == F_ISOCK || ((us_t *)f->o)->inet) { if (fam != 2) return LE_AFNOSUPPORT; int port = __builtin_bswap16(*(u16 *)(b + 2)); u32 ip = *(u32 *)(b + 4);
        if (f->type == F_ISOCK && !is_loop(ip)) { is_t *i = f->o; if (port && port_find(i->type, port)) return LE_ADDRINUSE; i->port = port; net_lx_bind(i->z, i->type == 2 ? port : 0); return 0; }
        us_t *s = f->type == F_ISOCK ? is_local(f) : f->o; if (!s) return LE_NOMEM; if (s->port) return LE_INVAL; if (port && port_find(s->type, port)) return LE_ADDRINUSE; s->port = port ? port : us_auto(s); s->next = ubound; ubound = s; return 0; }
    us_t *s = f->o; if (fam != 1 || s->nl) return LE_INVAL; int nl = un_len(b, len);
    if (!nl) { static u32 k; nl = 6; b[2] = 0; snprintf((char *)b + 3, 6, "%05x", ++k & 0xFFFFF); }
    if (b[2]) { char p[112]; memcpy(p, b + 2, nl); p[nl] = 0; node_t *n = fs_create_at(-100, p, N_SOCK, S_IFSOCK | (0777 & ~LP->umask), &err); if (!n) return err == LE_EXIST ? LE_ADDRINUSE : err; n->sock = s; s->node = n; }
    else { if (us_find((char *)b + 2, nl, &err)) return LE_ADDRINUSE; s->next = ubound; ubound = s; }
    memcpy(s->name, b + 2, nl); s->nl = nl; return 0;
}
static long us_connect(lxf_t *f, us_t *s, us_t *l) {
    if (s->st == 2) return LE_ISCONN; if (l->type != s->type) return s->inet ? LE_CONNREFUSED : LE_PROTOTYPE; if (l->st != 1) return LE_CONNREFUSED;
    l->refs++; while (l->nacc > l->backlog && !l->dead) { int r = wait_io(f, &l->wq, 0, lx_ms() + 5000); if (r) { us_put(l); return r; } } int dead = l->dead; us_put(l); if (dead) return LE_CONNREFUSED; if (s->st == 2) return LE_ISCONN;
    us_t *n = us_new(s->type); if (!n) return LE_NOMEM; n->pid = l->pid; n->inet = l->inet; n->port = l->port; n->rport = s->port; s->rport = l->port; memcpy(n->name, l->name, l->nl); n->nl = l->nl; memcpy(n->pname, s->name, s->nl); n->pnl = s->nl; memcpy(s->pname, l->name, l->nl); s->pnl = l->nl;
    us_pair(s, n); us_t **p = &l->acc; while (*p) p = &(*p)->accn; *p = n; l->nacc++; wq_wake(&l->wq); return 0;
}
static long do_connect(lxf_t *f, u64 ua, u32 len) {
    u8 b[132]; int err = 0; if (addr_in(ua, len, b)) return LE_FAULT; int fam = *(u16 *)b; int port = __builtin_bswap16(*(u16 *)(b + 2)); u32 ip = *(u32 *)(b + 4);
    if (f->type == F_USOCK && !((us_t *)f->o)->inet) {
        us_t *s = f->o; if (s->type == 2 && !fam) { s->dl = 0; return 0; } if (fam != 1) return LE_INVAL; int nl = un_len(b, len); us_t *l = us_find((char *)b + 2, nl, &err); if (!l) return err;
        if (s->type == 2) { if (l->type != 2) return LE_PROTOTYPE; memcpy(s->dst, b + 2, nl); s->dl = nl; return 0; } return us_connect(f, s, l);
    }
    if (fam == 0 && f->type == F_ISOCK) { ((is_t *)f->o)->rport = 0; return 0; } if (fam != 2) return LE_AFNOSUPPORT; if (!ip) ip = 127 | 1 << 24;
    int t = f->type == F_ISOCK ? ((is_t *)f->o)->type : ((us_t *)f->o)->type;
    if (t == 1 && (is_loop(ip) || f->type == F_USOCK)) { us_t *l = port_find(1, port); if (!l) return LE_CONNREFUSED; us_t *s = f->type == F_ISOCK ? is_local(f) : f->o; if (!s) return LE_NOMEM; if (!s->port) s->port = us_auto(s); return us_connect(f, s, l); }
    if (f->type != F_ISOCK) return LE_OPNOTSUPP; is_t *s = f->o;
    if (t == 2) { if (is_loop(ip)) return LE_CONNREFUSED; int r = sock_connect(s->z, ip, port, 0); is_hook(s); if (r) return r == E_CONN ? -101 : r; s->rip = ip; s->rport = port; return 0; }
    if (s->conn) return LE_ISCONN; if (s->inprog) { if (is_state(s)) { int e = net_lx_err(s->z); return e ? e : 0; } return LE_ALREADY; }
    int r = net_lx_connect(s->z, ip, port); if (r) return r == E_CONN ? -101 : r; s->rip = ip; s->rport = port; s->inprog = 1; if (f->fl & LO_NONBLOCK) return LE_INPROGRESS;
    s->uso++; while (!is_state(s)) if ((r = lx_wait(&s->wq, 0))) { s->uso--; return r; } s->uso--; return s->conn ? 0 : (r = net_lx_err(s->z)) ? r : LE_CONNREFUSED;
}
static long do_accept(int fd, u64 ua, u64 ul, int fl) {
    int err; lxf_t *f = getsock(fd, &err); if (!f) return err; if (f->type != F_USOCK) return LE_OPNOTSUPP; us_t *s = f->o; if (s->st != 1) return LE_INVAL; fref(f); long r;
    while (!s->acc) if ((r = wait_io(f, &s->wq, 0, 0))) { fput(f); return r; }
    us_t *n = s->acc; s->acc = n->accn; n->accn = 0; s->nacc--; wq_wake(&s->wq); fput(f); n->pid = LP->pid; if (n->peer) n->peer->ppid = LP->pid; lxf_t *g = lxf_new(F_USOCK, 2 | (fl & LO_NONBLOCK)); g->o = n; r = fd_put(g, 0, !!(fl & LO_CLOEXEC));
    if (r >= 0) { if (n->inet) { u8 b[16]; in_fill(b, 127 | 1 << 24, n->rport); addr_out(ua, ul, b, 16); } else un_out(ua, ul, n->pname, n->pnl); } return r;
}

/* ---------- sendmsg y recvmsg ---------- */
typedef struct { u64 name; u32 nl, p0; u64 iov, niov, ctl, cl; u32 fl, p1; } mh_t;
static i64 do_send(lxf_t *f, uio_t *u, u64 name, u32 nl, u64 ctl, u64 cl, int fl) {
    u8 b[132]; int err = 0; if (fl & 0x20000000) return LE_OPNOTSUPP; if (name && nl) { if (addr_in(name, nl, b)) return LE_FAULT; } else nl = 0;
    if (f->type == F_ISOCK) { if (nl && *(u16 *)b != 2) return LE_AFNOSUPPORT; is_t *s = f->o; if (nl && s->type == 2 && is_loop(*(u32 *)(b + 4))) return LE_CONNREFUSED; s->uso++; i64 r = is_send(f, s, u, nl ? *(u32 *)(b + 4) : 0, nl ? __builtin_bswap16(*(u16 *)(b + 2)) : 0, fl); s->uso--; return r; }
    us_t *s = f->o; lxf_t **fds = 0; int nf = 0;
    if (ctl && cl) {   /* SCM_RIGHTS: descriptores que viajan con los datos */
        if (cl > 8192) return LE_INVAL; u8 *c = kmalloc(cl); if (!c) return LE_NOMEM; if (cin(c, ctl, cl)) { kfree(c); return LE_FAULT; }
        for (u64 o = 0; o + 16 <= cl;) { u64 l = *(u64 *)(c + o); int lv = *(int *)(c + o + 8), ty = *(int *)(c + o + 12); if (l < 16 || l > cl - o) { err = LE_INVAL; break; }
            if (lv == 1 && ty == 1) { int n = (l - 16) / 4; if (n > 253) { err = LE_INVAL; break; } if (!fds && !(fds = kmalloc(253 * sizeof *fds))) { err = LE_NOMEM; break; } for (int i = 0; i < n && nf < 253; i++) { lxf_t *x = fget(*(int *)(c + o + 16 + i * 4)); if (!x) { err = LE_BADF; break; } fref(x); fds[nf++] = x; } }
            o += ALIGN(l, 8); }
        kfree(c); if (err) { for (int i = 0; i < nf; i++) fput(fds[i]); kfree(fds); return err; }
    }
    i64 r = us_send(f, s, u, nl ? (char *)b + 2 : 0, nl ? un_len(b, nl) : 0, fds, nf, fl); kfree(fds); return r;
}
static i64 do_recv(lxf_t *f, uio_t *u, mh_t *h, int fl, u64 until) {
    if (f->type == F_ISOCK) { is_t *s = f->o; u32 ip = s->rip; u16 port = s->rport; int tr = 0; s->uso++; i64 r = is_recv(f, s, u, fl, &ip, &port, &tr, until); s->uso--; if (r < 0) return r; h->fl = tr ? 0x20 : 0; h->cl = 0; if (h->name && s->type == 2) { u8 b[16]; in_fill(b, ip, port); if (cout(h->name, b, MIN(h->nl, 16u))) return LE_FAULT; h->nl = 16; } else h->nl = 0; return r; }
    us_t *s = f->o; rinfo_t ri; memset(&ri, 0, sizeof ri); i64 r = us_recv(f, s, u, fl, &ri, until); u64 cap = h->cl, o = 0; h->fl = ri.trunc ? 0x20 : 0;
    if (ri.nfd) {
        int n = cap >= 20 && h->ctl && r >= 0 ? (int)MIN((cap - 16) / 4, (u64)ri.nfd) : 0; if (n < ri.nfd) h->fl |= 8;
        u8 *c = kzalloc(16 + ri.nfd * 4 + 8); for (int i = 0; i < ri.nfd; i++) { if (i < n) { int d = fd_put(ri.fd[i], 0, !!(fl & 0x40000000)); if (d < 0) { n = i; h->fl |= 8; } else *(int *)(c + 16 + i * 4) = d; } else fput(ri.fd[i]); }
        if (n) { *(u64 *)c = 16 + n * 4; *(int *)(c + 8) = 1; *(int *)(c + 12) = 1; if (cout(h->ctl, c, 16 + n * 4)) r = LE_FAULT; o = ALIGN(16 + n * 4, 8); } kfree(c); kfree(ri.fd);
    }
    if (s->passcred && r >= 0 && h->ctl && cap >= o + 28) { u64 c[4] = {28, 1 | 2UL << 32, 0, 0}; ((int *)c)[4] = ri.pid ? ri.pid : s->ppid; ((int *)c)[5] = ((int *)c)[6] = 1000; cout(h->ctl + o, c, 28); o = ALIGN(o + 28, 8); }
    h->cl = MIN(o, cap); if (h->name && s->type == 2 && ri.nl) { u8 b[112]; memset(b, 0, sizeof b); b[0] = 1; memcpy(b + 2, ri.name, ri.nl); cout(h->name, b, MIN(h->nl, (u32)ri.nl + 2)); h->nl = ri.nl + 2; } else h->nl = 0; return r;
}
static long do_sendmsg(int fd, u64 um, int fl) { int err; lxf_t *f = getsock(fd, &err); if (!f) return err; mh_t h; if (cin(&h, um, 56)) return LE_FAULT; uio_t u; if ((err = uio_load(&u, h.iov, h.niov))) return err; fref(f); i64 r = do_send(f, &u, h.name, h.nl, h.ctl, h.cl, fl); fput(f); kfree(u.v); return r; }
static u64 rto(lxf_t *f) { int ms = f->type == F_ISOCK ? ((is_t *)f->o)->rto : 0; return ms ? lx_ms() + ms : 0; }
static long do_recvmsg(int fd, u64 um, int fl) { int err; lxf_t *f = getsock(fd, &err); if (!f) return err; mh_t h; if (cin(&h, um, 56)) return LE_FAULT; uio_t u; if ((err = uio_load(&u, h.iov, h.niov))) return err; fref(f); i64 r = do_recv(f, &u, &h, fl, rto(f)); fput(f); kfree(u.v); if (r >= 0 && (cout(um + 8, &h.nl, 4) || cout(um + 40, &h.cl, 12))) return LE_FAULT; return r; }
i64 ipc_rw1(lxf_t *f, u64 ub, u64 n, int wr, int fl) { u64 v[1][2] = {{ub, n}}; uio_t u = {v, 1, 0, 0, n}; mh_t h; memset(&h, 0, sizeof h); return wr ? do_send(f, &u, 0, 0, 0, 0, fl) : do_recv(f, &u, &h, fl, rto(f)); }

/* ---------- eventfd, timerfd, signalfd, cola de eventos ---------- */
typedef struct { u64 c; int sem; wq_t wq; } ev_t;
typedef struct tfd { struct tfd *next; int clk; u64 at, iv, n; wq_t wq; } tfd_t;   /* at: vencimiento en ns monotonicos */
static tfd_t *tfds;
typedef struct { u64 mask; } sfd_t;
u64 ipc_timers(u64 now) { u64 nx = 0; for (tfd_t *t = tfds; t; t = t->next) { if (!t->at) continue; if (now >= t->at) { if (t->iv) { u64 k = (now - t->at) / t->iv + 1; t->n += k; t->at += k * t->iv; } else { t->n++; t->at = 0; } wq_wake(&t->wq); } if (t->at && (!nx || t->at < nx)) nx = t->at; } return nx; }
static long tfd_set(lxf_t *f, int fl, u64 un, u64 uo) {
    tfd_t *t = f->o; i64 v[4], o[4] = {0}; if (cin(v, un, 32)) return LE_FAULT; u64 now = lx_ns();
    if (uo) { o[0] = t->iv / 1000000000UL; o[1] = t->iv % 1000000000UL; u64 l = t->at > now ? t->at - now : 0; o[2] = l / 1000000000UL; o[3] = l % 1000000000UL; if (cout(uo, o, 32)) return LE_FAULT; }
    for (int i = 0; i < 4; i++) { if (v[i] < 0 || (i & 1 && v[i] >= 1000000000)) return LE_INVAL; if (!(i & 1)) v[i] = MIN(v[i], 8000000000L); }
    u64 val = v[2] * 1000000000UL + v[3]; t->iv = v[0] * 1000000000UL + v[1]; t->n = 0;
    if (!val) t->at = 0; else if (fl & 1) { if (t->clk == 0) { u64 rn = lx_real_ns(); t->at = val > rn ? now + (val - rn) : now + 1; } else t->at = val; } else t->at = now + val;
    if (t->at) lx_timer_kick(t->at); return 0;
}
typedef struct { task_t *t; wq_t wq; } evq_t; static evq_t *evqs[8];
void lx_ev(task_t *t) { for (int i = 0; i < 8; i++) if (evqs[i] && evqs[i]->t == t) wq_wake(&evqs[i]->wq); }
/* Sonido: un flujo de PCM a 48 kHz, 16 bits y estereo que se mezcla con los demas. Lo usa el modulo de ALSA del paquete
   (tools/polen/alsa.c): lim, lo mas que puede tener pendiente; hueco, el sitio libre a partir del cual poll avisa */
typedef struct { u64 pos; u32 lim, hueco; } snd_t; static wq_t sndq;
static void snd_wake(void) { wq_wake(&sndq); }
long ipc_snd(int fl) { if (!snd_ok()) return LE_NODEV; snd_t *s = kzalloc(sizeof *s); if (!s) return LE_NOMEM; s->lim = 65536; s->hueco = 4096; snd_hook = snd_wake; lxf_t *f = lxf_new(F_SND, fl & (LO_ACC | LO_NONBLOCK)); f->o = s; return fd_put(f, 0, !!(fl & LO_CLOEXEC)); }
static u32 snd_free(snd_t *s) { u32 p = snd_pending(s->pos); return p < s->lim ? s->lim - p : 0; }
static i64 snd_w(lxf_t *f, u64 ub, u64 n) {
    snd_t *s = f->o; u8 b[1024]; u64 d = 0; n &= ~3UL; int r;
    while (d < n) { u32 c = MIN(MIN((u64)sizeof b, n - d), (u64)snd_free(s)) & ~3u; if (!c) { if (d) break; if ((r = wait_io(f, &sndq, 0, 0))) return r; continue; } if (cin(b, ub + d, c)) return d ? (i64)d : LE_FAULT; i64 k = snd_mix(&s->pos, b, c, s->lim); if (k <= 0) break; d += k; }
    return d;
}
static long snd_ctl(snd_t *s, u32 rq, u64 a) { int v; if (rq < 0x5A03 && cin(&v, a, 4)) return LE_FAULT; if (rq == 0x5A01) { s->lim = MAX(4096, MIN(v, 1 << 18)); return 0; } if (rq == 0x5A02) { s->hueco = MAX(4, MIN(v, 1 << 18)); return 0; } if (rq == 0x5A03) { v = snd_pending(s->pos); return cout(a, &v, 4); } if (rq == 0x5A04) { v = snd_ahead(); return cout(a, &v, 4); } return LE_NOTTY; }
long ipc_evq(void) { for (int i = 0; i < 8; i++) if (!evqs[i]) { evq_t *e = kzalloc(sizeof *e); e->t = cur; evqs[i] = e; lxf_t *f = lxf_new(F_EVQ, 0); f->o = e; return fd_put(f, 0, 1); } return LE_MFILE; }

/* ---------- epoll ---------- */
typedef struct epi { struct epi *next, *fnext; struct ep *ep; lxf_t *f; int fd; u32 ev; u64 data; wqe_t w; volatile int hot; } epi_t;
typedef struct ep { epi_t *it; wq_t wq; lxf_t *f; } ep_t;
static void ep_fn(wqe_t *w) { epi_t *i = w->arg; i->hot = 1; wq_wake(&i->ep->wq); }
static void epi_free(epi_t *i) { wq_del(&i->w); for (epi_t **p = &i->ep->it; *p; p = &(*p)->next) if (*p == i) { *p = i->next; break; } for (epi_t **p = &i->f->eps; *p; p = &(*p)->fnext) if (*p == i) { *p = i->fnext; break; } kfree(i); }
void ep_forget(lxf_t *f) { while (f->eps) epi_free(f->eps); }
/* un epoll puede vigilar a otro, pero ni en circulo ni a mas de 5 niveles: avisar y preguntar van de uno a otro */
static int ep_down(lxf_t *f, lxf_t *e) { if (f == e) return 99; if (f->type != F_EPOLL) return 0; int d = 0; for (epi_t *i = ((ep_t *)f->o)->it; i && d < 9; i = i->next) if (i->f->type == F_EPOLL) d = MAX(d, ep_down(i->f, e)); return d + 1; }
static int ep_up(lxf_t *e) { int d = 0; for (epi_t *i = e->eps; i; i = i->fnext) d = MAX(d, ep_up(i->ep->f)); return d + 1; }
static long ep_ctl(int efd, int op, int fd, u64 ue) {
    lxf_t *e = fget(efd), *f = fget(fd); if (!e || !f) return LE_BADF; if (e->type != F_EPOLL || e == f) return LE_INVAL; ep_t *ep = e->o; struct PACKED { u32 ev; u64 d; } v = {0, 0}; if (op != 2 && cin(&v, ue, 12)) return LE_FAULT;
    epi_t *i = ep->it; while (i && !(i->fd == fd && i->f == f)) i = i->next;
    if (op == 1) { if (i) return LE_EXIST; if (f->type == F_NODE || f->type == F_MEM || f->type == F_ZFILE) return LE_PERM; if (f->type == F_EPOLL && ep_down(f, e) + ep_up(e) > 5) return LE_LOOP; if (!(i = kzalloc(sizeof *i))) return LE_NOMEM; i->ep = ep; i->f = f; i->fd = fd; i->ev = v.ev; i->data = v.d; i->hot = 1; i->w.fn = ep_fn; i->w.arg = i; i->next = ep->it; ep->it = i; i->fnext = f->eps; f->eps = i; wq_t *q = f_wq(f); if (q) wq_add(q, &i->w); if (f_poll(f) & (v.ev | 24)) wq_wake(&ep->wq); return 0; }
    if (!i) return LE_NOENT; if (op == 2) { epi_free(i); return 0; } if (op == 3) { i->ev = v.ev; i->data = v.d; i->hot = 1; if (f_poll(f) & (v.ev | 24)) wq_wake(&ep->wq); return 0; } return LE_INVAL;
}
#define EP_ET (1u << 31)
#define EP_ONE (1u << 30)
static long ep_wait(int efd, u64 ue, int max, u64 until, int forever) {
    lxf_t *e = fget(efd); if (!e) return LE_BADF; if (e->type != F_EPOLL || max <= 0) return LE_INVAL; ep_t *ep = e->o; long n = 0, r = 0; max = MIN(max, 1024); struct PACKED ev { u32 ev; u64 d; } *o = kmalloc(max * sizeof *o); if (!o) return LE_NOMEM; fref(e);
    for (;;) {
        epi_t *i = ep->it, *last = 0;
        for (; i && n < max; i = i->next) {
            if (!(i->ev & 0x3FFF)) continue; if (i->ev & EP_ET && !i->hot) continue; u32 p = f_poll(i->f) & ((i->ev & 0x3FFF) | P_ERR | P_HUP); if (!p) { i->hot = 0; continue; }
            o[n++] = (struct ev){p, i->data}; i->hot = 0; if (i->ev & EP_ONE) i->ev &= EP_ET | EP_ONE; last = i;
        }
        if (n) { if (last && last->next && n == max) { epi_t *h = ep->it, *t = last->next; last->next = 0; ep->it = t; while (t->next) t = t->next; t->next = h; } break; }   /* los que no cupieron van primero la proxima vez */
        if (!forever && lx_ms() >= until) break; if ((r = lx_wait(&ep->wq, forever ? 0 : until))) break;
    }
    if (n && cout(ue, o, n * 12)) { n = 0; r = LE_FAULT; } kfree(o); fput(e); return n ? n : r;   /* se copia al final: copiar puede esperar, y entre tanto otro hilo cambiar la lista */
}

/* ---------- estado de un descriptor ---------- */
u32 f_poll(lxf_t *f) {
    switch (f->type) {
    case F_PIPE: { pipe_t *p = f->o; if (f->wend) return (p->nr ? 0 : P_ERR) | (PIPEN - p->l >= 4096 || !p->nr ? P_OUT | 0x100 : 0); return (p->l ? P_IN | 0x40 : 0) | (p->nw ? 0 : P_HUP); }
    case F_USOCK: { us_t *s = f->o; if (s->st == 1) return s->acc ? P_IN | 0x40 : 0; int pw = s->peer && s->peer->wshut; u32 r = s->q ? P_IN | 0x40 : 0; if (s->hup || s->rshut || pw) r |= P_IN | 0x40 | P_RDHUP; if (s->hup || (s->wshut && (s->rshut || pw))) r |= P_HUP;
        if (s->type == 2 ? 1 : s->hup || (s->peer && s->peer->qb < US_LIM / 2)) r |= P_OUT | 0x100; if (s->type != 2 && s->st == 0) r |= P_OUT | P_HUP; return r; }
    case F_ISOCK: { is_t *s = f->o; if (s->type == 1 && !s->conn && !s->inprog) return P_OUT | P_HUP; is_state(s); u32 p = net_lx_poll(s->z); return p | (p & P_IN ? 0x40 : 0) | (p & P_OUT ? 0x100 : 0); }
    case F_EVENT: { ev_t *e = f->o; return (e->c ? P_IN | 0x40 : 0) | (e->c < ~1UL ? P_OUT | 0x100 : 0); }
    case F_TIMER: return ((tfd_t *)f->o)->n ? P_IN | 0x40 : 0;
    case F_EPOLL: { ep_t *e = f->o; for (epi_t *i = e->it; i; i = i->next) if (i->ev & 0x3FFF && !(i->ev & EP_ET && !i->hot) && f_poll(i->f) & ((i->ev & 0x3FFF) | 24)) return P_IN; return 0; }
    case F_INOTIFY: return 0; case F_SIG: return (LT->pend | LP->pend) & ((sfd_t *)f->o)->mask ? P_IN | 0x40 : 0;
    case F_SND: { snd_t *s = f->o; return snd_free(s) >= MIN(s->hueco, s->lim) ? P_OUT | 0x100 : 0; }
    case F_EVQ: { evq_t *e = f->o; return e->t->evh != e->t->evt ? P_IN | 0x40 : 0; }
    }
    return P_IN | P_OUT | 0x140;
}
wq_t *f_wq(lxf_t *f) {
    switch (f->type) {
    case F_PIPE: return &((pipe_t *)f->o)->wq; case F_USOCK: return &((us_t *)f->o)->wq; case F_ISOCK: return &((is_t *)f->o)->wq; case F_EVENT: return &((ev_t *)f->o)->wq;
    case F_TIMER: return &((tfd_t *)f->o)->wq; case F_EPOLL: return &((ep_t *)f->o)->wq; case F_SIG: return &LP->sigq; case F_SND: return &sndq; case F_EVQ: return &((evq_t *)f->o)->wq;
    } return 0;
}
i64 ipc_read(lxf_t *f, u64 ub, u64 n) {
    int r;
    switch (f->type) {
    case F_PIPE: return pipe_read(f, ub, n); case F_USOCK: case F_ISOCK: return ipc_rw1(f, ub, n, 0, 0);
    case F_EVENT: { ev_t *e = f->o; if (n < 8) return LE_INVAL; while (!e->c) if ((r = wait_io(f, &e->wq, 0, 0))) return r; u64 v = e->sem ? 1 : e->c; e->c -= v; wq_wake(&e->wq); return cout(ub, &v, 8) ? LE_FAULT : 8; }
    case F_TIMER: { tfd_t *t = f->o; if (n < 8) return LE_INVAL; while (!t->n) if ((r = wait_io(f, &t->wq, 0, 0))) return r; u64 v = t->n; t->n = 0; return cout(ub, &v, 8) ? LE_FAULT : 8; }
    case F_SIG: { u32 si[32]; sfd_t *s = f->o; if (n < 128) return LE_INVAL; while (!sig_take(s->mask, si)) if ((r = wait_io(f, &LP->sigq, 0, 0))) return r; return cout(ub, si, 128) ? LE_FAULT : 128; }
    case F_INOTIFY: while (1) if ((r = wait_io(f, 0, 0, 0))) return r;
    } return LE_INVAL;
}
i64 ipc_write(lxf_t *f, u64 ub, u64 n) {
    int r; switch (f->type) {
    case F_SND: return snd_w(f, ub, n); case F_PIPE: return pipe_write(f, ub, n); case F_USOCK: case F_ISOCK: return ipc_rw1(f, ub, n, 1, 0);
    case F_EVENT: { ev_t *e = f->o; u64 v; if (n < 8) return LE_INVAL; if (cin(&v, ub, 8)) return LE_FAULT; if (v == ~0UL) return LE_INVAL; while (e->c + v < e->c || e->c + v == ~0UL) if ((r = wait_io(f, &e->wq, 0, 0))) return r; e->c += v; wq_wake(&e->wq); return 8; }
    } return LE_INVAL;
}
void ipc_release(lxf_t *f) {
    switch (f->type) {
    case F_PIPE: { pipe_t *p = f->o; if (f->wend) p->nw--; else p->nr--; if (!p->nr && !p->nw) { kfree(p->b); kfree(p); } else wq_wake(&p->wq); return; }
    case F_USOCK: us_close(f->o); return;
    case F_ISOCK: { is_t *s = f->o; *net_lx_hook(s->z) = 0; sock_close(s->z); kfree(s); return; }
    case F_TIMER: { for (tfd_t **p = &tfds; *p; p = &(*p)->next) if (*p == f->o) { *p = (*p)->next; break; } kfree(f->o); return; }
    case F_EPOLL: { ep_t *e = f->o; while (e->it) epi_free(e->it); kfree(e); return; }
    case F_SND: kfree(f->o); return;
    case F_EVQ: for (int i = 0; i < 8; i++) if (evqs[i] == f->o) { u64 fl = irq_save(); evqs[i] = 0; irq_restore(fl); } kfree(f->o); return;
    } kfree(f->o);
}
long ipc_ioctl(lxf_t *f, u64 rq, u64 a) {
    int v = 0; if (f->type == F_SND) return snd_ctl(f->o, rq, a); if ((u32)rq == 0x541B) {   /* FIONREAD */
        if (f->type == F_PIPE) v = ((pipe_t *)f->o)->l; else if (f->type == F_USOCK) { for (msg_t *m = ((us_t *)f->o)->q; m; m = m->next) { v += m->len - m->off; if (((us_t *)f->o)->type != 1) break; } } else if (f->type == F_ISOCK) v = net_lx_avail(((is_t *)f->o)->z); else if (f->type != F_INOTIFY) return LE_NOTTY; return cout(a, &v, 4);
    } return (u32)rq >= 0x8900 && (u32)rq < 0x8A00 ? LE_NODEV : LE_NOTTY;
}

/* ---------- poll y select ---------- */
typedef struct { int fd; short ev, rev; } pfd_t;
static long poll_core(pfd_t *p, u32 n, u64 until, int forever) {
    lxf_t **fs = kmalloc(MAX(n, 1u) * sizeof *fs); wqe_t *w = kmalloc(MAX(n, 1u) * sizeof *w); long c = 0, r = 0; if (!fs || !w) { kfree(fs); kfree(w); return LE_NOMEM; }
    for (u32 i = 0; i < n; i++) { fs[i] = p[i].fd >= 0 ? fget(p[i].fd) : 0; if (fs[i]) fref(fs[i]); }
    for (;;) {
        for (u32 i = 0; i < n; i++) { p[i].rev = 0; if (p[i].fd < 0) continue; p[i].rev = fs[i] ? f_poll(fs[i]) & ((u16)p[i].ev | P_ERR | P_HUP) : 0x20; if (p[i].rev) c++; }
        if (c || (!forever && lx_ms() >= until)) break; if (lx_pending()) { r = LE_INTR; break; }
        u64 f = irq_save(); for (u32 i = 0; i < n; i++) { w[i].pp = 0; w[i].fn = wqe_task; w[i].arg = cur; wq_t *q = fs[i] ? f_wq(fs[i]) : 0; if (q) wq_add(q, &w[i]); }
        u64 now = lx_ms(); task_block(forever ? 0 : until > now ? until - now : 1); for (u32 i = 0; i < n; i++) wq_del(&w[i]); irq_restore(f);
        if (lx_pending()) { r = LE_INTR; for (u32 i = 0; i < n; i++) if (fs[i] && f_poll(fs[i]) & ((u16)p[i].ev | 24)) r = 0; if (r) break; }
    }
    for (u32 i = 0; i < n; i++) if (fs[i]) fput(fs[i]); kfree(fs); kfree(w); return c ? c : r;
}
static long do_poll(u64 up, u32 n, u64 until, int forever) {
    if (n > 65536) return LE_INVAL; pfd_t sm[16], *p = n > 16 ? kmalloc(n * 8) : sm; if (!p) return LE_NOMEM; long r = cin(p, up, n * 8) ? LE_FAULT : poll_core(p, n, until, forever); if (r >= 0 && cout(up, p, n * 8)) r = LE_FAULT; if (p != sm) kfree(p); return r;
}
static long do_select(int n, u64 *us, u64 until, int forever) {
    if (n < 0 || n > 4096) return LE_INVAL; u64 *b = kzalloc(3 * 512); pfd_t *p = kmalloc(MAX(n, 1) * 8); int k = 0; long r = 0; u32 by = ALIGN(n, 64) / 8; for (int s = 0; s < 3; s++) if (us[s] && cin(b + s * 64, us[s], by)) r = LE_FAULT;
    for (int i = 0; i < n && !r; i++) { int ev = 0; for (int s = 0; s < 3; s++) if (us[s] && b[s * 64 + i / 64] >> (i % 64) & 1) ev |= s == 0 ? P_IN : s == 1 ? P_OUT : P_PRI; if (ev) { p[k].fd = i; p[k++].ev = ev; } }
    if (!r) r = poll_core(p, k, until, forever); if (r >= 0) { memset(b, 0, 3 * 512); r = 0; for (int i = 0; i < k; i++) { int f = p[i].fd; if (p[i].rev & 0x20) { r = LE_BADF; break; } if (p[i].ev & P_IN && p[i].rev & (P_IN | P_HUP | P_ERR)) { b[f / 64] |= 1UL << f % 64; r++; } if (p[i].ev & P_OUT && p[i].rev & (P_OUT | P_ERR)) { b[64 + f / 64] |= 1UL << f % 64; r++; } } if (r >= 0) for (int s = 0; s < 3; s++) if (us[s] && cout(us[s], b + s * 64, by)) r = LE_FAULT; }
    kfree(b); kfree(p); return r;
}
/* timespec o timeval del programa a instante en ms; devuelve 1 si no hay limite */
int ts_ms(u64 uts, u64 *until) { i64 v[2]; if (!uts) { *until = 0; return 1; } if (cin(v, uts, 16)) return LE_FAULT; if (v[0] < 0 || v[1] < 0 || v[1] >= 1000000000) return LE_INVAL; v[0] = MIN(v[0], 4000000000L); u64 ms = v[0] * 1000 + (v[1] + 999999) / 1000000; *until = lx_ms() + ms; return 0; }
#define MSLIM(ms, un, fv) u64 un = lx_ms() + (u64)MAX((int)(ms), 0); int fv = (int)(ms) < 0

static long sockopt_get(lxf_t *f, int lv, int op, u64 uv, u64 ul) {
    int v = 0; us_t *s = f->type == F_USOCK ? f->o : 0; is_t *i = s ? 0 : f->o;
    if (lv == 1) switch (op) {
        case 3: v = s ? s->type : i->type; break; case 4: if (i) { is_state(i); v = -net_lx_err(i->z); } break; case 7: case 8: v = 212992; break; case 30: v = s && s->st == 1; break; case 38: v = s && !s->inet ? 0 : (s ? s->type : i->type) == 1 ? 6 : 17; break; case 39: v = s && !s->inet ? 1 : 2; break; case 2: case 9: case 15: case 6: case 10: case 13: case 16: v = op == 16 && s ? s->passcred : 0; break;
        case 17: { if (!s) return LE_NOPROTOOPT; int c[3] = {s->ppid, 1000, 1000}; return addr_out(uv, ul, c, 12); } case 20: case 21: { i64 t[2] = {0, 0}; return addr_out(uv, ul, t, 16); } default: return LE_NOPROTOOPT; }
    else if (lv == 6 && (!s || s->inet)) { if (op == 2) v = 1460; else if (op == 11) { u8 b[104]; memset(b, 0, sizeof b); b[0] = 1; return addr_out(uv, ul, b, 104); } else if (op != 1 && op != 4 && op != 5 && op != 6 && op != 12 && op != 18) return LE_NOPROTOOPT; }
    else if (lv != 0) return LE_NOPROTOOPT;
    return addr_out(uv, ul, &v, 4);
}
static long sockopt_set(lxf_t *f, int lv, int op, u64 uv, u32 len) {
    int v = 0; if (len >= 4 && cin(&v, uv, 4)) return LE_FAULT; us_t *s = f->type == F_USOCK ? f->o : 0;
    if (lv == 1) { if (op == 16 && s) { s->passcred = !!v; return 0; } if ((op == 20 || op == 21) && !s) { i64 t[2]; if (len >= 16 && !cin(t, uv, 16)) { int ms = t[0] * 1000 + t[1] / 1000; if (op == 20) ((is_t *)f->o)->rto = ms; else ((is_t *)f->o)->sto = ms; } return 0; } if (op == 26 || op == 25 || op == 45) return LE_PERM; return 0; }
    if (lv == 6) return op == 30 || op == 23 ? LE_NOPROTOOPT : 0; if (lv == 0) return 0; if (lv == 17) return LE_NOPROTOOPT; return LE_NOPROTOOPT;
}
long ipc_call(long nr, u64 a, u64 b, u64 c, u64 d, u64 e, u64 g, int *hit) {
    int err = 0; lxf_t *f; long r; *hit = 1; if (!net_wake) net_wake = is_wake;
    switch (nr) {
    case 22: return mk_pipe(a, 0); case 293: return b & ~(u64)(LO_NONBLOCK | LO_CLOEXEC | 040000) ? LE_INVAL : mk_pipe(a, b);
    case 41: return do_socket(a, b, c);
    case 53: { if (a != 1) return LE_OPNOTSUPP; int t = b & 15; if (t != 1 && t != 2 && t != 5) return LE_PROTONOSUPPORT; us_t *x = us_new(t), *y = us_new(t); us_pair(x, y); lxf_t *p = lxf_new(F_USOCK, 2 | (b & LO_NONBLOCK)), *q = lxf_new(F_USOCK, 2 | (b & LO_NONBLOCK)); p->o = x; q->o = y; int v[2]; v[0] = fd_put(p, 0, !!(b & LO_CLOEXEC)); if (v[0] < 0) { fput(q); return v[0]; } v[1] = fd_put(q, 0, !!(b & LO_CLOEXEC)); if (v[1] < 0) { fd_close(v[0]); return v[1]; } return cout(d, v, 8); }
    case 42: if (!(f = getsock(a, &err))) return err; fref(f); r = do_connect(f, b, c); fput(f); return r;
    case 43: return do_accept(a, b, c, 0); case 288: return do_accept(a, b, c, d);
    case 44: { if (!(f = getsock(a, &err))) return err; u64 v[1][2] = {{b, c}}; uio_t u = {v, 1, 0, 0, c}; fref(f); r = do_send(f, &u, e, g, 0, 0, d); fput(f); return r; }
    case 45: { if (!(f = getsock(a, &err))) return err; u64 v[1][2] = {{b, c}}; uio_t u = {v, 1, 0, 0, c}; mh_t h; memset(&h, 0, sizeof h); u8 nb[2]; (void)nb; u32 cap = 0; if (e && g && cin(&cap, g, 4)) return LE_FAULT; h.name = e; h.nl = cap; fref(f); r = do_recv(f, &u, &h, d, rto(f)); fput(f); if (r >= 0 && e && g) cout(g, &h.nl, 4); return r; }
    case 46: return do_sendmsg(a, b, c); case 47: return do_recvmsg(a, b, c);
    case 307: { long n = 0; for (u32 i = 0; i < c; i++) { r = do_sendmsg(a, b + i * 64, d); if (r < 0) return n ? n : r; u32 l = r; if (cout(b + i * 64 + 56, &l, 4)) return LE_FAULT; n++; } return n; }
    case 299: { long n = 0; for (u32 i = 0; i < c; i++) { r = do_recvmsg(a, b + i * 64, n && d & 0x10000 ? d | 0x40 : d & ~0x10000UL); if (r < 0) return n ? n : r; u32 l = r; if (cout(b + i * 64 + 56, &l, 4)) return LE_FAULT; n++; } return n; }
    case 48: { if (!(f = getsock(a, &err))) return err; if (f->type == F_ISOCK) { if (b >= 1 && ((is_t *)f->o)->type == 1) net_lx_shut(((is_t *)f->o)->z); return 0; } us_t *s = f->o; if (s->type != 2 && s->st != 2) return LE_NOTCONN; if (b == 0 || b == 2) s->rshut = 1; if (b >= 1) s->wshut = 1; wq_wake(&s->wq); if (s->peer) wq_wake(&s->peer->wq); return 0; }
    case 49: return (f = getsock(a, &err)) ? do_bind(f, b, c) : err;
    case 50: { if (!(f = getsock(a, &err))) return err; us_t *s; if (f->type == F_ISOCK) { if (((is_t *)f->o)->type != 1) return LE_OPNOTSUPP; if (!(s = is_local(f))) return LE_NOMEM; if (!s->port) { s->port = us_auto(s); s->next = ubound; ubound = s; } } else s = f->o; if (s->type == 2) return LE_OPNOTSUPP; if ((!s->inet && !s->nl) || s->st == 2) return LE_INVAL; s->st = 1; s->backlog = MAX(1, MIN((int)b, 128)); s->pid = LP->pid; return 0; }
    case 51: case 52: { if (!(f = getsock(a, &err))) return err; u8 x[16]; if (f->type == F_ISOCK) { is_t *s = f->o; u32 ip = 0; u16 pt = 0; if (nr == 52) { if (is_state(s) <= 0 || !s->rport) return LE_NOTCONN; ip = s->rip; pt = s->rport; } else { net_lx_local(s->z, &ip, &pt); if (!pt) pt = s->port; } in_fill(x, ip, pt); return addr_out(b, c, x, 16); }
        us_t *s = f->o; if (nr == 52 && s->type != 2 && (s->st != 2 || s->hup)) return LE_NOTCONN; if (s->inet) { in_fill(x, 127 | 1 << 24, nr == 52 ? s->rport : s->port); return addr_out(b, c, x, 16); } return nr == 52 ? un_out(b, c, s->pname, s->pnl) : un_out(b, c, s->name, s->nl); }
    case 54: return (f = getsock(a, &err)) ? sockopt_set(f, b, c, d, e) : err; case 55: return (f = getsock(a, &err)) ? sockopt_get(f, b, c, d, e) : err;
    case 284: case 290: { ev_t *v = kzalloc(sizeof *v); v->c = (u32)a; v->sem = nr == 290 && b & 1; f = lxf_new(F_EVENT, 2 | (nr == 290 ? b & LO_NONBLOCK : 0)); f->o = v; return fd_put(f, 0, nr == 290 && b & LO_CLOEXEC); }
    case 283: { if (a != 0 && a != 1 && a != 7 && a != 8 && a != 9) return LE_INVAL; tfd_t *t = kzalloc(sizeof *t); t->clk = a == 8 ? 0 : a; t->next = tfds; tfds = t; f = lxf_new(F_TIMER, 2 | (b & LO_NONBLOCK)); f->o = t; return fd_put(f, 0, !!(b & LO_CLOEXEC)); }
    case 286: if (!(f = fget(a))) return LE_BADF; return f->type == F_TIMER ? tfd_set(f, b, c, d) : LE_INVAL;
    case 287: { if (!(f = fget(a))) return LE_BADF; if (f->type != F_TIMER) return LE_INVAL; tfd_t *t = f->o; u64 now = lx_ns(), l = t->at > now ? t->at - now : 0, o[4] = {t->iv / 1000000000UL, t->iv % 1000000000UL, l / 1000000000UL, l % 1000000000UL}; return cout(b, o, 32); }
    case 282: case 289: { u64 m; if (cin(&m, b, 8)) return LE_FAULT; if ((int)a >= 0) { if (!(f = fget(a)) || f->type != F_SIG) return LE_INVAL; ((sfd_t *)f->o)->mask = m; return a; } sfd_t *s = kzalloc(sizeof *s); s->mask = m; u64 fl = nr == 289 ? d : 0; f = lxf_new(F_SIG, 2 | (fl & LO_NONBLOCK)); f->o = s; return fd_put(f, 0, !!(fl & LO_CLOEXEC)); }
    case 253: case 294: { f = lxf_new(F_INOTIFY, nr == 294 ? a & LO_NONBLOCK : 0); f->o = kzalloc(8); return fd_put(f, 0, nr == 294 && a & LO_CLOEXEC); } case 254: if (!(f = fget(a)) || f->type != F_INOTIFY) return LE_BADF; return ++*(int *)f->o; case 255: return 0;
    case 213: case 291: f = lxf_new(F_EPOLL, 2); f->o = kzalloc(sizeof(ep_t)); ((ep_t *)f->o)->f = f; return fd_put(f, 0, nr == 291 && a & LO_CLOEXEC);
    case 233: return ep_ctl(a, b, c, d);
    case 232: { MSLIM(d, un, fv); return ep_wait(a, b, c, un, fv); }
    case 281: { MSLIM(d, un, fv); u64 m; if (e) { if (cin(&m, e, 8)) return LE_FAULT; tmask_set(m); } r = ep_wait(a, b, c, un, fv); return e ? tmask_end(r) : r; }
    case 441: { u64 un, m; int fv = ts_ms(d, &un); if (fv < 0) return fv; if (e) { if (cin(&m, e, 8)) return LE_FAULT; tmask_set(m); } r = ep_wait(a, b, c, un, fv); return e ? tmask_end(r) : r; }
    case 7: { MSLIM(c, un, fv); return do_poll(a, b, un, fv); }
    case 271: { u64 un, m; int fv = ts_ms(c, &un); if (fv < 0) return fv; if (d) { if (cin(&m, d, 8)) return LE_FAULT; tmask_set(m); } r = do_poll(a, b, un, fv); return d ? tmask_end(r) : r; }
    case 23: { u64 us[3] = {b, c, d}, un = 0; int fv = 1; if (e) { i64 v[2]; if (cin(v, e, 16)) return LE_FAULT; if (v[0] < 0 || v[1] < 0) return LE_INVAL; v[0] = MIN(v[0], 4000000000L); v[1] = MIN(v[1], 4000000000L); un = lx_ms() + v[0] * 1000 + (v[1] + 999) / 1000; fv = 0; } return do_select(a, us, un, fv); }
    case 270: { u64 us[3] = {b, c, d}, un, m, sp[2] = {0, 0}; int fv = ts_ms(e, &un); if (fv < 0) return fv; if (g && cin(sp, g, 16)) return LE_FAULT; if (sp[0]) { if (cin(&m, sp[0], 8)) return LE_FAULT; tmask_set(m); } r = do_select(a, us, un, fv); return sp[0] ? tmask_end(r) : r; }
    case 275: case 276: case 278: return LE_INVAL;
    }
    *hit = 0; return 0;
}
