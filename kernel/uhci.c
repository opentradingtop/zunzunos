/* USB 1.1 (UHCI): los controladores "companeros" de los chipsets Intel ICH6, ICH7 y NM10 (Asus Eee PC y PC de su epoca)
 * y los de VIA. Por ellos van los teclados, ratones, impresoras y memorias de baja y plena velocidad: el EHCI les cede
 * el puerto. Sin interrupciones: un hilo revisa los puertos y las transferencias.
 * Cada cola (QH) tiene una pagina de descriptores (TD) de 16 bytes; las transferencias de control usan como mucho
 * 1024 bytes de datos y las masivas se hacen por tramos de 255 paquetes. */
#include "kernel.h"
#include "usb.h"
#define TT 1u                       /* fin de lista */
#define TQ 2u                       /* el enlace apunta a una cola */
#define TVF 4u                      /* primero en profundidad: sigue con el TD siguiente en el mismo marco */
#define S_ACT (1u << 23)
#define S_STALL (1u << 22)
#define S_ERR 0x760000u             /* parado, error de bufer, balbuceo, CRC o tiempo, relleno de bits */
#define PID_IN 0x69
#define PID_OUT 0xE1
#define PID_SETUP 0x2D
#define NTDS 256
typedef struct { volatile u32 link, cs, tok, buf; } utd_t;
typedef struct { volatile u32 head, elem; u32 pad[2]; } uqh_t;
typedef struct { uqh_t *qh; utd_t *td; int mps, num, in, tog, per; } uep_t;
typedef struct uhc uhc_t;
typedef struct udev {
    uhc_t *h; struct udev *next, *hub, *child[8]; int addr, ls, gone, port, nhid, prn_if, prn_alt, is_hub, nports; u8 lun;
    uep_t ep0, hep[4], bin, bout, pout; hidif_t hif[4]; u8 *buf, *cbw, *pbuf; u8 dd[18]; u32 tag; blkdev_t *blk;
} udev_t;
struct uhc { u16 io; int id, nports, next_addr; u32 *frames; uqh_t *sint, *sasync; u8 *pool; int pool_off; mutex_t list; udev_t *root[8], *devs; };
#define PA(x) ((u32)V2P((const void *)(x)))
#define PORT(h, i) ((u16)((h)->io + 0x10 + (i) * 2))

static uqh_t *qh_new(uhc_t *h) {
    mutex_lock(&h->list);
    if (!h->pool || h->pool_off >= 4096) { h->pool = dma_alloc(4096); h->pool_off = 0; }
    uqh_t *q = (uqh_t *)(h->pool + h->pool_off); h->pool_off += 16; mutex_unlock(&h->list);
    q->head = TT; q->elem = TT; return q;
}
static void q_add(uhc_t *h, uqh_t *skel, uqh_t *q) { mutex_lock(&h->list); q->head = skel->head; mb(); skel->head = PA(q) | TQ; mb(); mutex_unlock(&h->list); }
static void q_del(uhc_t *h, uqh_t *skel, uqh_t *q) {
    mutex_lock(&h->list); uqh_t *p = skel;
    for (int i = 0; i < 512; i++) { u32 l = p->head; if (l & TT) break; if ((l & ~15u) == PA(q)) { p->head = q->head; mb(); break; } p = P2V(l & ~15u); }
    mutex_unlock(&h->list); msleep(2);   /* el controlador puede estar a mitad de marco con esa cola */
}
static void ep_init(udev_t *d, uep_t *e, int num, int in, int mps, int per) {
    uhc_t *h = d->h; e->num = num; e->in = in; e->mps = mps ? mps : 8; e->tog = 0; e->per = per;
    if (!e->td) e->td = dma_alloc(NTDS * sizeof(utd_t));
    e->qh = qh_new(h); q_add(h, per ? h->sint : h->sasync, e->qh);
}
static void ep_drop(udev_t *d, uep_t *e) { if (!e->qh) return; e->qh->elem = TT; q_del(d->h, e->per ? d->h->sint : d->h->sasync, e->qh); e->qh = 0; }
static void td_set(udev_t *d, uep_t *e, utd_t *t, int pid, int tog, u32 pa, int len, utd_t *next) {
    t->link = next ? PA(next) | TVF : TT; t->buf = pa;
    t->tok = (u32)((len - 1) & 0x7FF) << 21 | (u32)(tog & 1) << 19 | (u32)e->num << 15 | (u32)d->addr << 8 | pid;
    mb(); t->cs = 3u << 27 | (u32)d->ls << 26 | (pid == PID_IN ? 1u << 29 : 0) | S_ACT;   /* 3 reintentos; IN: avisa del paquete corto */
}
/* ejecuta los TD first..n-1 de la cola. 0: todos bien; 1: paquete corto (en *last); <0: -6 parado, -4 error, -2 tiempo, -1 retirado */
static int run(udev_t *d, uep_t *e, int first, int n, int ms, int *got, int *last) {
    utd_t *t = e->td; mb(); e->qh->elem = PA(&t[first]); u64 end = ticks + ms; *got = 0; *last = first;
    for (;;) {
        int g = 0, i;
        for (i = first; i < n; i++) {
            u32 cs = t[i].cs; if (cs & S_ACT) break;
            *last = i;
            if (cs & S_ERR) { e->qh->elem = TT; msleep(2); *got = g; return (cs & S_STALL) ? -6 : -4; }
            int al = (cs + 1) & 0x7FF, ml = ((t[i].tok >> 21) + 1) & 0x7FF; g += al;
            if (al < ml) { e->qh->elem = TT; msleep(2); *got = g; return 1; }
        }
        if (i == n) { *got = g; return 0; }
        if (d->gone) { e->qh->elem = TT; return -1; }
        if (ticks > end) { e->qh->elem = TT; msleep(2); *got = g; *last = i; return -2; }
        yield();
    }
}
static int ctrl(udev_t *d, u8 rt, u8 rq, u16 val, u16 idx, u16 len, void *data) {
    uep_t *e = &d->ep0; int in = rt & 0x80, mps = e->mps, n = 0, got, last; u8 *s = d->buf + 4032; utd_t *t = e->td;
    if (len > 1024 || 2 + (len + mps - 1) / mps > NTDS) return -22;
    s[0] = rt; s[1] = rq; *(u16 *)(s + 2) = val; *(u16 *)(s + 4) = idx; *(u16 *)(s + 6) = len;
    if (len && !in && data) memcpy(d->buf, data, len);
    int nd = (len + mps - 1) / mps, st = 1 + nd;
    td_set(d, e, &t[0], PID_SETUP, 0, PA(s), 8, &t[1]); n = 1;
    for (int k = 0, tog = 1; k < nd; k++, tog ^= 1) { int c = MIN(mps, len - k * mps); td_set(d, e, &t[n], in ? PID_IN : PID_OUT, tog, PA(d->buf + k * mps), c, &t[n + 1]); n++; }
    td_set(d, e, &t[st], in && len ? PID_OUT : PID_IN, 1, PA(d->buf + 4064), 0, 0); n = st + 1;
    int r = run(d, e, 0, n, 2000, &got, &last);
    if (r == 1 && last < st) r = run(d, e, st, n, 1000, &got, &last);   /* datos mas cortos de lo pedido: falta la fase de estado */
    if (r < 0) return r;
    if (len && in && data) memcpy(data, d->buf, len);
    return 0;
}
static int ctrl_retry(udev_t *d, u8 rt, u8 rq, u16 v, u16 i, u16 l, void *p) { int r = -1; for (int k = 0; k < 3 && !d->gone; k++) { r = ctrl(d, rt, rq, v, i, l, p); if (!r) return 0; msleep(20); } return r; }
/* transferencia masiva: devuelve los bytes movidos o un error */
static int bulk(udev_t *d, uep_t *e, void *buf, u32 len, int ms) {
    u8 *p = buf; u32 done = 0;
    while (done < len) {
        utd_t *t = e->td; int n = 0; u32 o = done;
        while (n < NTDS - 1 && o < len) { int c = MIN((u32)e->mps, len - o); td_set(d, e, &t[n], e->in ? PID_IN : PID_OUT, e->tog, PA(p + o), c, 0); if (n) t[n - 1].link = PA(&t[n]) | TVF; e->tog ^= 1; o += c; n++; }
        int got, last, r = run(d, e, 0, n, ms, &got, &last);
        if (r == 1) { e->tog = ((t[last].tok >> 19) & 1) ^ 1; return (int)(done + got); }
        if (r < 0) {
            if (r == -6) e->tog = 0; else if (last < n) e->tog = (t[last].tok >> 19) & 1;   /* el paquete que fallo se repite con el mismo conmutador */
            return r;
        }
        done = o;
    }
    return (int)done;
}
static void clear_halt(udev_t *d, uep_t *e) { ctrl(d, 2, 1, 0, e->num | (e->in ? 0x80 : 0), 0, 0); e->tog = 0; }
/* --- almacenamiento (Bulk-Only) --- */
static int bot(udev_t *d, const u8 *cdb, int cl, void *buf, u32 len, int in) {
    u8 *w = d->cbw; memset(w, 0, 64); u32 tag = ++d->tag; *(u32 *)w = 0x43425355; *(u32 *)(w + 4) = tag; *(u32 *)(w + 8) = len; w[12] = in ? 0x80 : 0; w[13] = d->lun; w[14] = cl; memcpy(w + 15, cdb, cl);
    int e = bulk(d, &d->bout, w, 31, 5000); if (e < 0) { if (e == -6) clear_halt(d, &d->bout); return -1; }
    if (len) { uep_t *p = in ? &d->bin : &d->bout; e = bulk(d, p, buf, len, 30000); if (e == -1) return -1; if (e == -6) clear_halt(d, p); else if (e < 0) return -1; }
    e = bulk(d, &d->bin, w + 32, 13, 5000); if (e == -6) { clear_halt(d, &d->bin); e = bulk(d, &d->bin, w + 32, 13, 5000); } if (e < 0) return -1;
    if (*(u32 *)(w + 32) != 0x53425355 || *(u32 *)(w + 36) != tag) return -1;
    return w[44] ? -2 : 0;
}
static int scsi_rw(blkdev_t *b, u64 lba, u32 n, void *buf, int wr) {
    udev_t *d = b->drv; u8 c[10] = {wr ? 0x2A : 0x28, 0, lba >> 24, lba >> 16, lba >> 8, lba, 0, n >> 8, n, 0};
    for (int t = 0; t < 3; t++) { int r = bot(d, c, 10, buf, n * b->ssize, !wr); if (!r) return 0; if (d->gone) return -1; kprintf("uhci: scsi lba=%lu fallo %d\n", lba, r); u8 s[6] = {3, 0, 0, 0, 18, 0}; bot(d, s, 6, d->cbw + 128, 18, 1); msleep(20); }
    return -1;
}
static int msc_rd(blkdev_t *b, u64 l, u32 n, void *p) { return scsi_rw(b, l, n, p, 0); }
static int msc_wr(blkdev_t *b, u64 l, u32 n, const void *p) { return scsi_rw(b, l, n, (void *)p, 1); }
static int msc_fl(blkdev_t *b) { u8 c[10] = {0x35}; bot(b->drv, c, 10, 0, 0, 0); return 0; }
static void msc_start(void *a) {
    udev_t *d = a; u8 *x = dma_alloc(4096); u8 inq[6] = {0x12, 0, 0, 0, 36, 0}, tur[6] = {0}, cap[10] = {0x25}, se[6] = {3, 0, 0, 0, 18, 0}; int ok = 0;
    if (bot(d, inq, 6, x, 36, 1)) { kprintf("uhci: INQUIRY fallo\n"); return; }
    char m[41]; memcpy(m, x + 8, 24); m[24] = 0; for (int i = 23; i >= 0 && m[i] == ' '; i--) m[i] = 0;
    for (int t = 0; t < 40 && !d->gone; t++) { if (!bot(d, tur, 6, 0, 0, 0)) { ok = 1; break; } bot(d, se, 6, x, 18, 1); msleep(100); }
    if (!ok || bot(d, cap, 10, x, 8, 1)) { kprintf("uhci: medio no listo\n"); return; }
    u32 l = x[0] << 24 | x[1] << 16 | x[2] << 8 | x[3], sz = x[4] << 24 | x[5] << 16 | x[6] << 8 | x[7];
    if (sz < 512 || sz > 4096) { kprintf("uhci: sector de %u bytes\n", sz); return; }
    blkdev_t *b = blk_new("usb"); b->drv = d; b->ssize = sz; b->sectors = (u64)l + 1; strncpy0(b->model, m, 41); b->read = msc_rd; b->write = msc_wr; b->flush = msc_fl; b->removable = 1; b->maxsect = 32 * 1024 / sz; d->blk = b; blk_register(b); dma_free(x, 4096);
}
/* --- enumeracion --- */
static void hid_arm(udev_t *d, int i) { uep_t *e = &d->hep[i]; hidif_t *f = &d->hif[i]; td_set(d, e, &e->td[0], PID_IN, e->tog, PA(f->rep), f->rep_len, 0); mb(); e->qh->elem = PA(&e->td[0]); }
static int uprn_wr(void *ctx, const void *p, u32 n) { udev_t *d = ctx; if (d->gone) return -1; memcpy(d->pbuf, p, n); int e = bulk(d, &d->pout, d->pbuf, n, 90000); if (e < 0) { if (!d->gone && e == -6) clear_halt(d, &d->pout); return -5; } return (int)n; }
static void configure(udev_t *d) {
    u8 *c = kmalloc(1024), *hr = kmalloc(1024); int hrl[4] = {0}, kind = 0, msc = 0, hub = 0; hidif_t *ch = 0;
    if (ctrl_retry(d, 0x80, 6, 0x200, 0, 9, c)) goto out;
    int tl = MIN(*(u16 *)(c + 2), 1024); if (ctrl_retry(d, 0x80, 6, 0x200, 0, tl, c)) goto out; u8 cv = c[5];
    for (int i = 0; i + 2 <= tl && c[i]; i += c[i]) {
        u8 *x = c + i; int t = x[1];
        if (t == 4) { int cl = x[5], su = x[6], pr = x[7]; kind = 0; ch = 0; if (x[3]) continue;
            if (cl == 3 && d->nhid < 4) { ch = &d->hif[d->nhid]; memset(ch, 0, sizeof *ch); ch->ifn = x[2]; ch->is_kbd = su == 1 && pr == 1; kind = 1; }
            else if (cl == 8 && pr == 0x50 && !msc) kind = 2;
            else if (cl == 7 && su == 1 && (pr == 1 || pr == 2) && !d->pout.qh) { kind = 4; d->prn_if = x[2]; d->prn_alt = x[3]; }
            else if (cl == 9) hub = 1; }
        else if (t == 0x21 && kind == 1) hrl[d->nhid] = *(u16 *)(x + 7);
        else if (t == 5 && kind) {
            int a = x[2], at = x[3] & 3, mps = *(u16 *)(x + 4) & 0x7FF, in = a >> 7, n = a & 15;
            if (kind == 1 && ch && in && at == 3 && !ch->dci) { ch->dci = n; ch->rep_len = MIN(mps, 64); ep_init(d, &d->hep[d->nhid], n, 1, mps, 1); d->nhid++; ch = 0; kind = 0; }
            else if (kind == 2 && at == 2) { uep_t *e = in ? &d->bin : &d->bout; if (!e->qh) ep_init(d, e, n, in, mps, 0); if (d->bin.qh && d->bout.qh) msc = 1; }
            else if (kind == 4 && at == 2 && !in && !d->pout.qh) ep_init(d, &d->pout, n, 0, mps, 0);
        }
    }
    if (ctrl_retry(d, 0, 9, cv, 0, 0, 0)) { kprintf("uhci: SET_CONFIGURATION fallo\n"); goto out; }
    for (int i = 0; i < d->nhid; i++) {
        hidif_t *f = &d->hif[i]; f->rep = dma_alloc(4096); f->id = (u32)*(u16 *)(d->dd + 8) << 16 | *(u16 *)(d->dd + 10);
        if (f->is_kbd) ctrl(d, 0x21, 0x0B, 0, f->ifn, 0, 0); else if (hrl[i]) { int n = MIN(hrl[i], 1024); if (!ctrl_retry(d, 0x81, 6, 0x2200, f->ifn, n, hr)) hid_parse(f, hr, n); }
        ctrl(d, 0x21, 0x0A, 0, f->ifn, 0, 0); kprintf("uhci: HID %s dir %d%s%s\n", f->is_kbd || f->kb ? "teclado" : f->joy ? "mando" : f->xs ? "puntero" : "otro", d->addr, d->ls ? " baja velocidad" : "", f->absolute ? " absoluto" : ""); hid_arm(d, i);
    }
    if (d->pout.qh) { d->pbuf = dma_alloc(16384); u8 *id = kmalloc(1024); memset(id, 0, 1024); if (ctrl(d, 0xA1, 0, 0, d->prn_if << 8 | d->prn_alt, 1023, id)) id[0] = id[1] = 0; usbprn_add(*(u16 *)(d->dd + 8), *(u16 *)(d->dd + 10), id, uprn_wr, d, &d->gone); kfree(id); }
    if (msc) { d->cbw = dma_alloc(4096); kprintf("uhci: almacenamiento dir %d\n", d->addr); kthread("usb-msc", msc_start, d); }
    else if (hub) {
        u8 hd[12]; if (ctrl_retry(d, 0xA0, 6, 0x2900, 0, 9, hd)) goto out; d->is_hub = 1; d->nports = MIN((int)hd[2], 7);
        for (int p = 1; p <= d->nports; p++) ctrl(d, 0x23, 3, 8, p, 0, 0);   /* alimentar los puertos */
        msleep(MAX(hd[5] * 2, 100)); kprintf("uhci: hub dir %d con %d puertos\n", d->addr, d->nports);
    }
out: kfree(c); kfree(hr);
}
static udev_t *enumerate(uhc_t *h, int ls, int port, udev_t *hub) {
    udev_t *d = kzalloc(sizeof *d); d->h = h; d->ls = ls; d->port = port; d->hub = hub; d->buf = dma_alloc(4096);
    ep_init(d, &d->ep0, 0, 0, 8, 0);
    int r = ctrl_retry(d, 0x80, 6, 0x100, 0, 8, d->dd);
    if (r) { kprintf("uhci%d: sin respuesta en el puerto %d (%d)\n", h->id, port, r); ep_drop(d, &d->ep0); return 0; }
    int mps = d->dd[7] ? d->dd[7] : 8, addr = h->next_addr; h->next_addr = addr >= 127 ? 1 : addr + 1;
    if (ctrl_retry(d, 0, 5, addr, 0, 0, 0)) { kprintf("uhci: SET_ADDRESS fallo\n"); ep_drop(d, &d->ep0); return 0; }
    msleep(10); d->addr = addr; d->ep0.mps = mps;
    if (ctrl_retry(d, 0x80, 6, 0x100, 0, 18, d->dd)) { kprintf("uhci: descriptor fallo dir %d\n", addr); ep_drop(d, &d->ep0); return 0; }
    kprintf("uhci%d: %04x:%04x clase %d dir %d %s puerto %d hub %d\n", h->id, *(u16 *)(d->dd + 8), *(u16 *)(d->dd + 10), d->dd[4], addr, ls ? "baja velocidad" : "plena velocidad", port, hub ? hub->addr : 0);
    u64 f = irq_save(); d->next = h->devs; h->devs = d; irq_restore(f); configure(d); return d;
}
static void dev_gone(udev_t *d) {
    d->gone = 1; for (int i = 0; i < 8; i++) if (d->child[i]) { dev_gone(d->child[i]); d->child[i] = 0; }
    if (d->blk) blk_remove(d->blk);
    for (int i = 0; i < d->nhid; i++) ep_drop(d, &d->hep[i]); ep_drop(d, &d->bin); ep_drop(d, &d->bout); ep_drop(d, &d->pout); ep_drop(d, &d->ep0); kprintf("uhci: dispositivo %d retirado\n", d->addr);
}
/* PORTSC: los bits 1 y 3 se borran escribiendo 1; los 13-15 se escriben a 0 */
static void ps_clr(uhc_t *h, int i, u16 x) { u16 v = inw(PORT(h, i)); v &= ~(u16)(0x000A | 0xE000); v &= ~x; v |= 0x000A & x; outw(PORT(h, i), v); }
static void ps_set(uhc_t *h, int i, u16 x) { u16 v = inw(PORT(h, i)); v &= ~(u16)(0x000A | 0xE000); v |= x; outw(PORT(h, i), v); }
static void port_poll(uhc_t *h, int i) {
    u16 v = inw(PORT(h, i)); udev_t *d = h->root[i]; int conn = v & 1;
    if (v & 0xA) ps_clr(h, i, v & 0xA);
    if (d && (!conn || (v & 2))) { h->root[i] = 0; dev_gone(d); d = 0; }
    if (!conn || d) return;
    msleep(100); if (!(inw(PORT(h, i)) & 1)) return;
    ps_set(h, i, 1 << 9); msleep(50); ps_clr(h, i, 1 << 9); udelay(50);
    for (int t = 0; t < 10; t++) {   /* tras el reinicio hay que habilitar el puerto a mano */
        msleep(10); v = inw(PORT(h, i)); if (!(v & 1)) return;
        if (v & 0xA) { ps_clr(h, i, 0xA); continue; }
        if (v & 4) break;
        ps_set(h, i, 4);
    }
    v = inw(PORT(h, i)); if (!(v & 4)) { kprintf("uhci%d: el puerto %d no se habilita (%x)\n", h->id, i + 1, v); return; }
    msleep(20); h->root[i] = enumerate(h, (v >> 8) & 1, i + 1, 0);
}
static void hub_poll(udev_t *hb) {
    uhc_t *h = hb->h;
    for (int p = 1; p <= hb->nports && !hb->gone; p++) {
        u32 st; if (ctrl(hb, 0xA3, 0, 0, p, 4, &st)) return; int conn = st & 1; udev_t *c = hb->child[p];
        for (int b = 0; b < 5; b++) if (st & (1u << (16 + b))) ctrl(hb, 0x23, 1, 16 + b, p, 0, 0);   /* borrar los avisos de cambio */
        if (c && (!conn || (st & (1 << 16)))) { hb->child[p] = 0; dev_gone(c); c = 0; }
        if (!conn || c) continue;
        msleep(100); ctrl(hb, 0x23, 3, 4, p, 0, 0); int ok = 0;   /* reiniciar el puerto */
        for (int t = 0; t < 50; t++) { msleep(10); if (ctrl(hb, 0xA3, 0, 0, p, 4, &st)) return; if (st & (1 << 20)) { ok = 1; break; } }
        ctrl(hb, 0x23, 1, 20, p, 0, 0); ctrl(hb, 0x23, 1, 16, p, 0, 0); msleep(20);
        if (!ok || ctrl(hb, 0xA3, 0, 0, p, 4, &st) || !(st & 2)) { kprintf("uhci: reinicio fallido en el hub %d puerto %d (%x)\n", hb->addr, p, st); continue; }
        hb->child[p] = enumerate(h, (st >> 9) & 1, p, hb);
    }
}
static void thread_(void *a) {
    uhc_t *h = a; u64 nr = 0, nh = 0;
    for (;;) {
        for (udev_t *d = h->devs; d; d = d->next) { if (d->gone) continue;
            for (int i = 0; i < d->nhid; i++) { uep_t *e = &d->hep[i]; hidif_t *f = &d->hif[i];
                if ((f->is_kbd || f->kb) && f->ledgen != kbd_ledgen) { f->ledgen = kbd_ledgen; u8 l = kbd_leds; ctrl(d, 0x21, 9, 0x200, f->ifn, 1, &l); }
                u32 cs = e->td[0].cs; if (cs & S_ACT) continue;
                if (cs & S_ERR) { if (cs & S_STALL) clear_halt(d, e); hid_arm(d, i); continue; }
                e->tog ^= 1; hid_report(f, (cs + 1) & 0x7FF); hid_arm(d, i); } }
        if (ticks >= nr) { nr = ticks + 100; for (int i = 0; i < h->nports; i++) port_poll(h, i); }
        if (ticks >= nh) { nh = ticks + 300; for (udev_t *d = h->devs; d; d = d->next) if (!d->gone && d->is_hub) hub_poll(d); }
        msleep(2);
    }
}
static void start(pci_t *p, int id) {
    u64 bar = pci_bar(p, 4); if (!bar || bar > 0xFFFF) { kprintf("uhci%d: sin puertos de E/S\n", id); return; }
    pci_enable(p, 0, 1, 1); pci_write16(p, 0xC0, 0x8F00);   /* LEGSUP: sin emulacion de teclado de la BIOS ni SMI */
    uhc_t *h = kzalloc(sizeof *h); h->id = id; h->io = (u16)bar; h->next_addr = 1; u16 io = h->io;
    outw(io, 4); msleep(50); outw(io, 0); msleep(10);                    /* reinicio global */
    outw(io, 2); for (int i = 0; i < 50 && (inw(io) & 2); i++) msleep(1); /* reinicio del controlador */
    outw(io + 4, 0); outw(io + 2, 0x3F);
    h->frames = dma_alloc(4096); h->sint = qh_new(h); h->sasync = qh_new(h); h->sint->head = PA(h->sasync) | TQ;
    for (int i = 0; i < 1024; i++) h->frames[i] = PA(h->sint) | TQ;
    outl(io + 8, PA(h->frames)); outw(io + 6, 0); outb(io + 0xC, 64); outw(io, 0x80 | 0x40 | 1);   /* paquetes de 64, configurado, en marcha */
    msleep(5); if (inw(io + 2) & 0x20) { kprintf("uhci%d: %04x:%04x no arranca (%x)\n", id, p->vendor, p->device, inw(io + 2)); return; }
    for (int i = 0; i < 8; i++) { u16 v = inw(PORT(h, i)); if (v == 0xFFFF || !(v & 0x80)) break; h->nports = i + 1; }   /* el bit 7 siempre lee 1 */
    if (!h->nports) h->nports = 2;
    kprintf("uhci%d: %04x:%04x listo, %d puertos\n", id, p->vendor, p->device, h->nports); char n[8]; snprintf(n, 8, "uhci%d", id); kthread(n, thread_, h);
}
void uhci_init(void) { int id = 0; for (int i = 0; i < pci_count; i++) { pci_t *p = &pci_devs[i]; if (p->cls == 0xC && p->sub == 3 && p->pif == 0) start(p, id++); } }
