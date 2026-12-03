/* Red por cable Atheros (Attansic) de los Asus Eee PC. Controladores propios, sin interrupciones, con copia a buferes fijos:
 *   L1c/L2c/L2c-b (AR8131, AR8132, AR8151, AR8152): Eee 1001, 1005, 1015 y similares
 *   L1e (AR8121, AR8113, AR8114): Eee 901, 1000, 1000H
 *   L2 (L2 de 10/100): Eee 701, 900
 * Los registros y los descriptores siguen la documentacion publica de los chips. Todo se anota en el registro del sistema
 * (DIAGNOST.TXT) porque estas tarjetas no se pueden probar en QEMU. */
#include "kernel.h"
#define NR 64
#define NT 64
#define BSZ 1536
typedef struct {
    volatile u8 *r; int kind, type, gig, up, speed, full; u16 dev;
    u8 *rb, *tb; u32 ri, ti, rprod;
    /* L1c */ u32 *rfd, *rrd, *tpd, *tpd1;
    /* L1e */ u8 *rxp[2]; u32 *rxcmb[2]; u32 rxoff, rxpage, rxseq; u32 *tcmb;
    /* L2 */ u8 *txd; u32 *txs; u8 *rxd; u32 txd_w, txs_i, rxd_i, txd_bytes;
} at_t;
#define AR(o) R32(a->r + (o))
#define AR16(o) R16(a->r + (o))
enum { K_L1C = 1, K_L1E, K_L2 };
enum { L1C = 1, L2C, L2CB, L2CB2, L1D, L1D2 };
static const char *const tname[] = {"", "AR8131", "AR8132", "AR8152 v1.1", "AR8152 v2.0", "AR8151 v1.0", "AR8151 v2.0"};

/* --- PHY por MDIO (registro 0x1414 en los tres chips) --- */
static int mdio_wait(at_t *a) { for (int i = 0; i < 200; i++) { u32 x = AR(0x1414); if (!(x & (1u << 27 | 1u << 23))) return (int)(x & 0xFFFF); udelay(10); } return -1; }
static int phy_rd(at_t *a, int reg) { AR(0x1414) = 1u << 22 | 1u << 23 | 1u << 21 | (u32)(reg & 31) << 16; return mdio_wait(a); }
static int phy_wr(at_t *a, int reg, u16 v) { AR(0x1414) = 1u << 22 | 1u << 23 | (u32)(reg & 31) << 16 | v; return mdio_wait(a) < 0 ? -1 : 0; }
static int dbg_rd(at_t *a, int reg) { phy_wr(a, 0x1D, reg); return phy_rd(a, 0x1E); }
static void dbg_wr(at_t *a, int reg, u16 v) { phy_wr(a, 0x1D, reg); phy_wr(a, 0x1E, v); }
static void ext_wr(at_t *a, int dev, int reg, u16 v) { AR(0x1448) = (u32)dev << 16 | reg; AR(0x1414) = 1u << 22 | 1u << 23 | 1u << 30 | v; mdio_wait(a); }
/* autonegociacion: 10/100 (y 1000 si el chip es gigabit) */
static void phy_aneg(at_t *a) { phy_wr(a, 4, 0x0DE1); phy_wr(a, 9, a->gig ? 0x0300 : 0); phy_wr(a, 0, 0x8000 | 0x1000 | 0x0200); }
/* estado del enlace: BMSR (se lee dos veces: el bit de enlace se queda bajo hasta leerlo) y el registro propio 0x11 */
static int phy_link(at_t *a) {
    phy_rd(a, 1); int s = phy_rd(a, 1); if (s < 0 || !(s & 4)) return 0;
    int p = phy_rd(a, 0x11); if (p < 0 || !(p & 0x0800)) return 0;
    a->speed = (p & 0xC000) == 0x8000 ? 1000 : (p & 0xC000) == 0x4000 ? 100 : 10; a->full = !!(p & 0x2000); return 1;
}
static void mac_get(at_t *a, netdev_t *n) {
    u32 lo = AR(0x1488), hi = AR(0x148C); u8 *m = n->mac;
    m[0] = hi >> 8; m[1] = hi; m[2] = lo >> 24; m[3] = lo >> 16; m[4] = lo >> 8; m[5] = lo;
    int zero = !(m[0] | m[1] | m[2] | m[3] | m[4] | m[5]), ff = (m[0] & m[1] & m[2] & m[3] & m[4] & m[5]) == 0xFF;
    if (zero || ff || (m[0] & 1)) {   /* la BIOS no la ha cargado: una local para poder trabajar */
        u64 t = rdtsc(); m[0] = 0x02; m[1] = 0x5A; m[2] = t >> 24; m[3] = t >> 16; m[4] = t >> 8; m[5] = t;
        kprintf("red: Atheros sin direccion MAC en el registro: se usa %02x:%02x:%02x:%02x:%02x:%02x\n", m[0], m[1], m[2], m[3], m[4], m[5]);
    }
    AR(0x1488) = (u32)m[2] << 24 | (u32)m[3] << 16 | (u32)m[4] << 8 | m[5]; AR(0x148C) = (u32)m[0] << 8 | m[1];
}
static int wait_idle(at_t *a, u32 mask) { for (int i = 0; i < 1000; i++) { if (!(AR(0x1410) & mask)) return 0; udelay(20); } return -1; }

/* ===== L1c / L2c / L2c-b / L1d ===== */
static void c_reset(at_t *a) {
    AR(0x15A0) &= ~(1u << 31); AR(0x1590) &= ~(1u << 5); wait_idle(a, 0xC); AR(0x1480) &= ~3u; wait_idle(a, 3);
    u32 m = AR(0x1400) | 1u << 6; AR(0x1400) = m | 1; (void)AR(0x1400); msleep(10);
    if (wait_idle(a, 0xF)) kprintf("red: L1c sin parar tras el reinicio (%x)\n", AR(0x1410));
    AR(0x1400) = m; AR(0x1480) |= 1u << 30;   /* velocidad y duplex los pone el controlador */
    u32 s = AR(0x1424);
    if (a->type == L2CB) AR(0x1424) = s & ~(3u << 17); else if (a->type == L2CB2 || a->type == L1D2) AR(0x1424) = s | 3u << 17;
}
static void c_phy(at_t *a) {
    u32 v = AR(0x140C) & ~(1u | 1u << 7 | 1u << 5 | 1u << 14 | 1u << 2 | 1u << 17 | 1u << 13);
    v |= 1u << 12; v &= ~(1u << 10 | 1u << 11);   /* sin hibernacion: el enlace se detecta siempre */
    AR(0x140C) = v; udelay(10); AR(0x140C) = v | 1; udelay(800);
    if (a->type == L2CB) { int d = dbg_rd(a, 0x0A); if (d >= 0) dbg_wr(a, 0x0A, d & ~0x2000); }
    if (a->type == L2CB || a->type == L2CB2) { int d = dbg_rd(a, 0x3E); if (d >= 0) dbg_wr(a, 0x3E, d | 0x8000); }
    { int d = dbg_rd(a, 0x29); if (d >= 0) dbg_wr(a, 0x29, d & ~0x8000); d = dbg_rd(a, 0x0B); if (d >= 0) dbg_wr(a, 0x0B, d & ~0x8000); }   /* sin ahorro por hibernacion del PHY */
    if (a->type == L1D || a->type == L1D2 || a->type == L2CB2) { AR(0x1440) &= ~1u; ext_wr(a, 7, 0x3C, 0); ext_wr(a, 3, 0x8003, 0x4D19); }
    dbg_wr(a, 0x00, 0x02EF); dbg_wr(a, 0x05, 0x2C46); dbg_wr(a, 0x12, 0x4C04); dbg_wr(a, 0x36, 0xE12C | 0x80);
    phy_aneg(a);
}
static void c_start(at_t *a) {
    u32 m = AR(0x1480) & ~(3u << 20 | 0xFu << 10 | 1u << 5);
    m |= 1 | 2 | 1u << 2 | 1u << 3 | 1u << 6 | 1u << 7 | 1u << 26 | 1u << 25 | 1u << 28 | 1u << 29 | 7u << 10 | (a->speed == 1000 ? 2u : 1u) << 20 | (a->full ? 1u << 5 : 0);
    AR(0x1590) |= 1u << 5; AR(0x15A0) |= 1u << 31; AR(0x1480) = m;
}
static int c_tx(netdev_t *n, const void *p, u32 l) {
    at_t *a = n->priv; u32 nx = (a->ti + 1) % NT; if (nx == AR16(0x15F6)) return -1;   /* anillo lleno */
    u8 *b = a->tb + a->ti * BSZ; memcpy(b, p, l); if (l < 60) { memset(b + l, 0, 60 - l); l = 60; }
    u32 *d = a->tpd + a->ti * 4; d[0] = l; d[1] = 1u << 31; d[2] = (u32)V2P(b); d[3] = 0; mb();
    a->ti = nx; AR16(0x15F2) = (u16)nx; return 0;
}
static int c_rx(netdev_t *n, void *o) {
    at_t *a = n->priv; u32 *r = a->rrd + a->ri * 4; u32 w3 = r[3]; if (!(w3 & 0x80000000u)) return 0;
    u32 w0 = r[0], num = (w0 >> 16) & 0xF, idx = (w0 >> 20) & 0xFFF; int l = (int)(w3 & 0x3FFF) - 4;
    if (num != 1 || idx >= NR || (w3 & (1u << 20)) || l <= 0 || l > BSZ) l = -1; else memcpy(o, a->rb + idx * BSZ, l);
    r[3] = 0; mb(); a->ri = (a->ri + 1) % NR;
    a->rprod = (a->rprod + (num ? num : 1)) % NR; AR(0x15E0) = a->rprod; return l;
}
static void c_init(at_t *a, netdev_t *n) {
    AR(0x14A0) = 0; AR(0x12FC) &= ~0x1000u; AR(0x1400) &= ~(1u << 12);
    if (a->type == L1C || a->type == L2C) AR(0x1000) |= 1u << 2; else AR(0x1400) |= 1u << 5;
    AR(0x12F8) &= ~(1u << 3 | 1u << 12 | 1u << 30);   /* sin ahorro de energia del enlace PCIe (ASPM) */
    msleep(5); c_reset(a); mac_get(a, n); c_phy(a);
    a->tpd = dma_alloc(NT * 16); a->tpd1 = dma_alloc(NT * 16); a->rfd = dma_alloc(NR * 8); a->rrd = dma_alloc(NR * 16);
    a->rb = dma_alloc(NR * BSZ); a->tb = dma_alloc(NT * BSZ);
    for (int i = 0; i < NR; i++) { a->rfd[i * 2] = (u32)V2P(a->rb + i * BSZ); a->rfd[i * 2 + 1] = 0; }
    AR(0x1544) = 0; AR(0x1580) = (u32)V2P(a->tpd); AR(0x157C) = (u32)V2P(a->tpd1); AR(0x1584) = NT;
    AR(0x1540) = 0; AR(0x1550) = (u32)V2P(a->rfd); AR(0x1560) = NR; AR(0x1564) = BSZ; AR(0x1568) = (u32)V2P(a->rrd); AR(0x1578) = NR;
    if (a->type == L2CB) { AR(0x1524) = 0x02a0; AR(0x152C) = 0x0100; AR(0x1520) = 0x029f0000; AR(0x1500) = 0x02bf02a0; AR(0x1528) = 0x03bf02c0; AR(0x1518) = 0x03df03c0; AR(0x1598) = 0; AR(0x15AC) = 0; }
    AR(0x1534) = 1;   /* cargar las direcciones */
    AR(0x1600) = ~0u; AR(0x1604) = 0; AR(0x1814) = 0; AR(0x1608) = 50000;
    AR(0x1400) = (AR(0x1400) & ~(1u << 10 | 1u << 11 | 1u << 14)) | 1u << 7;
    AR(0x15C4) = 200000; AR(0x149C) = 1500 + 14 + 4 + 4; AR(0x1490) = 0; AR(0x1494) = 0;
    AR(0x1594) = (7 * 1024) >> 3;
    AR(0x1590) = 5 | 1u << 4 | 1u << 6 | 1u << 7 | (a->type == L2CB || a->type == L2CB2 ? 0x40u : 0x200u) << 16;
    AR(0x15A0) = 8u << 20;
    AR(0x15C0) = 4 | 1u << 10 | 0u << 4 | 4u << 16 | 15u << 11;   /* peticiones de lectura de 128 bytes: valen con cualquier PCIe */
    a->rprod = NR - 1; AR(0x15E0) = a->rprod; a->ti = 0; AR16(0x15F2) = 0;
}


/* ===== L1e (AR8121/AR8113/AR8114) =====
   Envio: anillo de TPD de 16 bytes (direccion, longitud, fin de paquete). Recepcion: dos paginas por cola donde el chip
   escribe los paquetes seguidos, cada uno con una cabecera RRS de 16 bytes y alineado a 32; deja en memoria hasta donde
   ha escrito (buzon) y cuando una pagina se acaba se le devuelve marcandola valida. */
#define EPG 32768
#define EPG_REAL 34816
static void e_reset(at_t *a) {
    AR(0x1400) = 0x200 | 1; msleep(1);
    for (int i = 0; i < 20 && AR(0x1410); i++) msleep(1);
    if (AR(0x1410)) kprintf("red: L1e sin parar tras el reinicio (%x)\n", AR(0x1410));
}
static void e_phy(at_t *a) {
    AR16(0x140C) = 0x3C00; msleep(2); AR16(0x140C) = 0x3C01; msleep(2);
    dbg_wr(a, 0x0B, 0xBC00); dbg_wr(a, 0x00, 0x02EF); dbg_wr(a, 0x12, 0x4C04); dbg_wr(a, 0x04, 0x8BBB); dbg_wr(a, 0x05, 0x2C46); msleep(1);
    phy_wr(a, 0x12, 0xC00); int bmsr = phy_rd(a, 1); a->gig = bmsr > 0 && (bmsr & 0x100); phy_aneg(a);
}
static void e_start(at_t *a) {
    AR(0x1480) = 1 | 2 | 4 | 8 | 0x40 | 0x80 | 7u << 10 | (a->speed == 1000 ? 2u : 1u) << 20 | 1u << 26 | 1u << 25 | (a->full ? 0x20 : 0);
}
static int e_tx(netdev_t *n, const void *p, u32 l) {
    at_t *a = n->priv; u32 nx = (a->ti + 1) % NT; if (nx == AR16(0x1804)) return -1;
    u8 *b = a->tb + a->ti * BSZ; memcpy(b, p, l); if (l < 60) { memset(b + l, 0, 60 - l); l = 60; }
    u32 *d = a->tpd + a->ti * 4; d[0] = (u32)V2P(b); d[1] = 0; d[2] = l & 0x3FFF; d[3] = 1; mb();
    a->ti = nx; AR(0x15F0) = nx; return 0;
}
static int e_rx(netdev_t *n, void *o) {
    at_t *a = n->priv; int pg = a->rxpage; u32 w = *(volatile u32 *)a->rxcmb[pg];
    if (a->rxoff >= w) return 0;
    u8 *h = a->rxp[pg] + a->rxoff; u16 seq = *(u16 *)h, pf = *(u16 *)(h + 8), ef = *(u16 *)(h + 10); u32 size = (*(u32 *)(h + 4) >> 16) & 0x3FFF; int l = (int)size - 4;
    if (seq != (u16)a->rxseq) { kprintf("red: L1e secuencia %u, se esperaba %u\n", seq, a->rxseq & 0xFFFF); a->rxseq = seq; }
    a->rxseq++;
    if (((pf & 0x200) && (ef & 0x27)) || l <= 0 || l > BSZ) l = -1; else memcpy(o, h + 16, l);
    a->rxoff += (size + 16 + 31) & ~31u;
    if (a->rxoff >= EPG) { a->rxoff = 0; *(volatile u32 *)a->rxcmb[pg] = 0; mb(); R8(a->r + 0x15F4 + pg) = 1; a->rxpage ^= 1; }
    return l;
}
static void e_init(at_t *a, netdev_t *n) {
    AR(0x1008) |= 0x8000; e_reset(a); mac_get(a, n); e_phy(a);
    a->tpd = dma_alloc(NT * 16); a->tb = dma_alloc(NT * BSZ); a->tcmb = dma_alloc(64); u32 *mb2 = dma_alloc(64);
    for (int i = 0; i < 2; i++) { a->rxp[i] = dma_alloc(EPG_REAL); a->rxcmb[i] = mb2 + i * 2; }
    u32 dc = AR(0x60), dw = MIN((dc >> 5) & 7, 3u), dr = MIN((dc >> 12) & 7, 3u);
    AR(0x1600) = ~0u; AR(0x1604) = 0; AR(0x14A0) = 0;
    AR(0x1540) = 0; AR(0x154C) = (u32)V2P(a->tpd); AR(0x155C) = NT; AR(0x1840) = (u32)V2P(a->tcmb);
    AR(0x1544) = (u32)V2P(a->rxp[0]); AR(0x1548) = (u32)V2P(a->rxp[1]); AR(0x1820) = (u32)V2P(a->rxcmb[0]); AR(0x1824) = (u32)V2P(a->rxcmb[1]);
    R8(a->r + 0x15F4) = 1; R8(a->r + 0x15F5) = 1; AR(0x1558) = EPG; AR(0x1534) = 1;
    AR(0x1400) = 0x200; AR16(0x140E) = 50000; AR(0x149C) = 1500 + 14 + 4 + 4;
    AR(0x1584) = (1500 + 22 + 7) >> 3; AR16(0x1582) = (u16)(128u << dr); AR16(0x1580) = 5 | 0x40 | 0x20;
    AR16(0x15A4) = (u16)(((1500 + 22 + 7) >> 3) & 0x7FF) | 1u << 11;
    u32 rl = AR(0x1524); AR(0x15A8) = ((rl * 4 / 5) & 0xFFF) | ((rl / 5) & 0xFFF) << 16;
    AR(0x1560) = 0; AR(0x157C) = 0; AR(0x15A0) = 0x80 | 0x40000000u | 0x80000000u;
    AR(0x15C0) = 0x200000 | dr << 4 | dw << 7 | 0x400 | 4 | 15u << 11 | 4u << 16;
    AR(0x15C4) = 200000; AR(0x1490) = 0; AR(0x1494) = 0; AR(0x1600) = 0x7FFFFFFF;
    a->ti = 0; a->rxoff = 0; a->rxpage = 0; a->rxseq = 0;
}


/* ===== L2 (Eee 701, 900) =====
   Envio: un bufer circular de 8 KB donde cada paquete va tras una cabecera de 4 bytes (longitud), alineado a 4 bytes; se le
   indica al chip hasta donde hay datos (en palabras de 4 bytes) y deja un estado de 4 bytes por paquete enviado.
   Recepcion: 64 bloques de 1536 bytes, cada uno con su estado de 8 bytes delante del paquete. */
#define L2TXD 8192
#define L2TXS 160
#define L2RXD 64
static void l2_start(at_t *a) { AR(0x1480) = 1 | 2 | 0x8000000 | 4 | 8 | 0x40 | 0x80 | 7u << 10 | 1u << 26 | 1u << 25 | 2u << 28 | (a->full ? 0x20 : 0); }
static void l2_reclaim(at_t *a) {
    for (int k = 0; k < L2TXS; k++) {
        u32 st = a->txs[a->txs_i]; if (!(st & 0x80000000u)) break;
        a->txs[a->txs_i] = 0; a->txs_i = (a->txs_i + 1) % L2TXS;
        u32 sz = *(u32 *)(a->txd + a->rxoff) & 0x7FF;   /* rxoff guarda aqui la posicion de lectura del bufer de envio */
        a->rxoff = (a->rxoff + 4 + ((sz + 3) & ~3u)) % L2TXD; if (a->rprod) a->rprod--;
    }
}
static int l2_tx(netdev_t *n, const void *p, u32 l) {
    at_t *a = n->priv; l2_reclaim(a); u32 ol = l; if (l < 60) l = 60;
    u32 used = (a->txd_w + L2TXD - a->rxoff) % L2TXD; if (l + 8 + used >= L2TXD || a->rprod >= L2TXS - 1) return -1;
    *(u32 *)(a->txd + a->txd_w) = l & 0x7FF; u32 o = (a->txd_w + 4) % L2TXD, fit = L2TXD - o; const u8 *s = p; u8 pad[60];
    if (ol < 60) { memset(pad, 0, 60); memcpy(pad, p, ol); s = pad; }   /* trama minima de Ethernet */
    if (fit >= l) { memcpy(a->txd + o, s, l); o += (l + 3) & ~3u; } else { memcpy(a->txd + o, s, fit); memcpy(a->txd, s + fit, l - fit); o = (l - fit + 3) & ~3u; }
    a->txd_w = o % L2TXD; a->rprod++; mb(); AR16(0x15F0) = (u16)(a->txd_w >> 2); return 0;
}
static int l2_rx(netdev_t *n, void *o) {
    at_t *a = n->priv; l2_reclaim(a); u8 *d = a->rxd + a->rxd_i * 1536; volatile u32 *st = (volatile u32 *)d; u32 v = *st;
    if (!(v & 0x80000000u)) return 0;
    int sz = v & 0x7FF, l = sz - 4; if (!(v & 0x10000) || sz < 60 || l > 1528) l = -1; else memcpy(o, d + 8, l);
    *st = 0; mb(); a->rxd_i = (a->rxd_i + 1) % L2RXD; AR16(0x15F4) = (u16)a->rxd_i; return l;
}
static void l2_init(at_t *a, netdev_t *n) {
    AR(0x12FC) = 0x6500; AR(0x1104) = 0x568;
    AR(0x1400) = 1; msleep(1); for (int i = 0; i < 10 && AR(0x1410); i++) msleep(1);
    if (AR(0x1410)) kprintf("red: L2 sin parar tras el reinicio (%x)\n", AR(0x1410));
    AR(0x1490) = 0; AR(0x1494) = 0;
    AR16(0x140C) = 1; msleep(1); int d = dbg_rd(a, 0); if (d > 0 && (d & 0x1000)) dbg_wr(a, 0, d & ~0x1000); msleep(1);
    phy_wr(a, 18, 0xC00); a->gig = 0; phy_aneg(a); mac_get(a, n);
    a->txd = dma_alloc(L2TXD); a->txs = dma_alloc(L2TXS * 4); a->rxd = dma_alloc(L2RXD * 1536);
    AR(0x1600) = ~0u; AR(0x1604) = 0; AR(0x14A0) = 0;
    AR(0x1540) = 0; AR(0x1544) = (u32)V2P(a->txd); AR(0x154C) = (u32)V2P(a->txs); AR(0x1554) = (u32)V2P(a->rxd);
    AR16(0x1548) = L2TXD / 4; AR16(0x1550) = L2TXS; AR16(0x1558) = L2RXD;
    AR(0x1484) = 0x60 | 0x50u << 8 | 0x40u << 16 | 0x60u << 24; AR(0x1498) = 0x37 | 0xFu << 12 | 0x10000 | 0xAu << 20 | 7u << 24;
    AR(0x1400) = 0; AR16(0x140E) = 50000; AR(0x149C) = 1500 + 14 + 4 + 4; AR(0x1590) = 0x177;
    AR16(0x15A8) = L2RXD / 8 * 7; AR16(0x15AA) = L2RXD / 12;
    a->txd_w = 0; a->rxoff = 0; a->txs_i = 0; a->rxd_i = 0; a->rprod = 0; AR16(0x15F0) = 0; AR16(0x15F4) = 0;
    R8(a->r + 0x1580) = 1; R8(a->r + 0x15A0) = 1;
}

/* ===== comun ===== */
static int at_link(netdev_t *n) {
    at_t *a = n->priv; int l = phy_link(a);
    if (l && !a->up) {
        a->up = 1; kprintf("red: %s enlace a %d Mb/s %s\n", n->name, a->speed, a->full ? "duplex" : "semiduplex");
        if (a->kind == K_L1C) c_start(a); else if (a->kind == K_L1E) e_start(a); else l2_start(a);
    } else if (!l && a->up) { a->up = 0; kprintf("red: %s sin enlace\n", n->name); }
    return l;
}
static void at_dbg(netdev_t *n) {
    at_t *a = n->priv;
    kprintf("red: Atheros %04x MASTER=%x MAC=%x GPHY=%x IDLE=%x ISR=%x TXQ=%x RXQ=%x BMCR=%x BMSR=%x PSSR=%x ID=%x:%x ti=%u ri=%u\n", a->dev, AR(0x1400), AR(0x1480), AR(0x140C), AR(0x1410), AR(0x1600),
        AR(0x1590), AR(0x15A0), phy_rd(a, 0), phy_rd(a, 1), phy_rd(a, 0x11), phy_rd(a, 2), phy_rd(a, 3), a->ti, a->ri);
}
netdev_t *netdrv_new(const char *kind, void *priv);
void atheros_probe(pci_t *p) {
    u16 d = p->device; int kind = 0, type = 0;
    if (d == 0x1063) { kind = K_L1C; type = L1C; } else if (d == 0x1062) { kind = K_L1C; type = L2C; } else if (d == 0x2060) { kind = K_L1C; type = L2CB; }
    else if (d == 0x2062) { kind = K_L1C; type = L2CB2; } else if (d == 0x1073) { kind = K_L1C; type = L1D; } else if (d == 0x1083) { kind = K_L1C; type = L1D2; }
    else if (d == 0x1026) kind = K_L1E;
    else if (d == 0x2048) kind = K_L2;
    else { kprintf("red: Atheros %04x: aun no tiene controlador\n", d); return; }
    pci_enable(p, 1, 0, 1); at_t *a = kzalloc(sizeof *a); a->r = ioremap(pci_bar(p, 0), 0x4000); a->kind = kind; a->type = type; a->dev = d;
    a->gig = d == 0x1063 || d == 0x1073 || d == 0x1083;
    netdev_t *n = netdrv_new(kind == K_L1C ? "atl1c" : kind == K_L1E ? "atl1e" : "atl2", a);
    if (kind == K_L1C) { c_init(a, n); n->tx = c_tx; n->rx = c_rx; kprintf("red: Atheros %s (%04x) %s\n", tname[type], d, a->gig ? "gigabit" : "10/100"); }
    else if (kind == K_L2) { l2_init(a, n); n->tx = l2_tx; n->rx = l2_rx; kprintf("red: Atheros L2 (%04x) 10/100\n", d); }
    else if (kind == K_L1E) { e_init(a, n); n->tx = e_tx; n->rx = e_rx; kprintf("red: Atheros L1e (%04x) %s, version %u\n", d, a->gig ? "gigabit" : "10/100", (AR(0x1400) >> 16) & 0xFF); }
    n->link = at_link; n->dbg = at_dbg; at_dbg(n); net_register(n);
}
