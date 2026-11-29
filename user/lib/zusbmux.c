/* usbmux del iPhone, escrito desde cero. Paquetes: protocolo, longitud y (desde la version 2) 0xFEEDFACE y dos numeros
   de secuencia, todo en big endian. Encima va un TCP reducido (sin retransmisiones: el USB no pierde datos).
   Ver docs/IPHONE.md. */
#include "zusbmux.h"
enum { P_VERSION = 0, P_CONTROL = 1, P_SETUP = 2, P_TCP = 6 };
enum { F_SYN = 2, F_RST = 4, F_ACK = 0x10 };
static void be32(u8 *p, u32 v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void be16(u8 *p, u32 v) { p[0] = v >> 8; p[1] = v; }
static u32 g32(const u8 *p) { return (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static u32 g16(const u8 *p) { return p[0] << 8 | p[1]; }
static void error(zmux *m, const char *a, const char *b) { int k = 0; for (; a && *a && k < 94; a++) m->err[k++] = *a; for (; b && *b && k < 94; b++) m->err[k++] = *b; m->err[k] = 0; }
static int paquete(zmux *m, int proto, const u8 *h, int hl, const u8 *d, int dl) {
    int mh = m->version < 2 ? 8 : 16, tot = mh + hl + dl; u8 *b = malloc(tot); if (!b) return -1;
    be32(b, proto); be32(b + 4, tot);
    if (m->version >= 2) { be32(b + 8, 0xFEEDFACE); if (proto == P_SETUP) { m->txs = 0; m->rxs = 0xFFFF; } be16(b + 12, m->txs); be16(b + 14, m->rxs); m->txs++; }
    if (hl) memcpy(b + mh, h, hl); if (dl) memcpy(b + mh + hl, d, dl);
    int r = m->escribe(m->io, b, tot); free(b); if (r < 0) { error(m, "no se pudo enviar al iPhone por USB", 0); return -1; } return 0; }
static int tcp(zmux *m, int flags, const u8 *d, int dl) {
    u8 th[20] = {0}; be16(th, m->sport); be16(th + 2, m->dport); be32(th + 4, m->tx_seq); be32(th + 8, m->tx_ack);
    th[12] = 5 << 4; th[13] = flags; be16(th + 14, 131072 >> 8);   /* ventana de 128 KB, en unidades de 256 bytes */
    return paquete(m, P_TCP, th, 20, d, dl); }
static int guarda(u8 **b, int *l, int *cap, const u8 *d, int n) {
    if (*l + n > *cap) { int c = *cap ? *cap * 2 : 4096; while (c < *l + n) c *= 2; u8 *nb = realloc(*b, c); if (!nb) return -1; *b = nb; *cap = c; }
    memcpy(*b + *l, d, n); *l += n; return 0; }
static void trata(zmux *m, const u8 *p, int n) {     /* un paquete completo */
    int mh = m->version < 2 ? 8 : 16; u32 proto = g32(p); const u8 *d = p + mh; int dl = n - mh; if (dl < 0) return;
    if (m->version >= 2) m->rxs = g16(p + 14);
    if (proto == P_VERSION) { if (dl >= 4) { u32 v = g32(d); m->version = v == 1 || v == 2 ? (int)v : -1; } return; }
    if (proto == P_CONTROL) { if (dl > 1) { char t[80]; int k = 0; for (int i = 1; i < dl && k < 79; i++) t[k++] = d[i] >= 32 && d[i] < 127 ? d[i] : ' '; t[k] = 0; error(m, "usbmux: ", t); } return; }
    if (proto != P_TCP || dl < 20) return;
    int sp = g16(d), dp = g16(d + 2), fl = d[13], off = (d[12] >> 4) * 4; if (off < 20 || off > dl || sp != m->dport || dp != m->sport) return;
    m->rx_ack = g32(d + 8); m->rx_win = g16(d + 14) << 8;
    if (fl & F_RST) { m->estado = 0; error(m, "el iPhone cerro la conexion", 0); return; }
    if (m->estado == 1) {
        if ((fl & (F_SYN | F_ACK)) == (F_SYN | F_ACK)) { m->tx_seq++; m->tx_ack = g32(d + 4) + 1; m->estado = 2; tcp(m, F_ACK, 0, 0); }
        else { m->estado = 0; error(m, "respuesta inesperada al conectar", 0); }
        return; }
    int l = dl - off;
    if (l > 0 && m->estado == 2 && !guarda(&m->dat, &m->datl, &m->datcap, d + off, l)) { m->tx_ack += l; tcp(m, F_ACK, 0, 0); } }
/* lee una transferencia USB y trata los paquetes completos: 1 llego algo, 0 vencio el plazo, -1 error */
static int bombea(zmux *m, int ms) {
    u8 *b = malloc(65536); if (!b) return -1;
    int r = m->lee(m->io, b, 65536, ms); if (r <= 0) { free(b); if (r < 0) error(m, "fallo USB al leer del iPhone", 0); return r < 0 ? -1 : 0; }
    int g = guarda(&m->pk, &m->pkl, &m->pkcap, b, r); free(b); if (g) return -1;
    while (m->pkl >= 8) {
        u32 len = g32(m->pk + 4); if (len < 8 || len > (1u << 20)) { error(m, "paquete usbmux no valido", 0); m->pkl = 0; return -1; }
        if ((u32)m->pkl < len) break;
        trata(m, m->pk, len); memmove(m->pk, m->pk + len, m->pkl - len); m->pkl -= len; }
    return 1; }
/* espera hasta que cond deje de cumplirse: ms repartidos en 20 plazos (los paquetes que llegan no gastan plazo) */
#define ESPERA(cond, ms) do { int venc_ = 0; while (cond) { int r_ = bombea(m, (ms) / 20 + 1); if (r_ < 0) return -1; if (!r_ && ++venc_ >= 20) break; } } while (0)
int mux_inicia(zmux *m, int ms) {
    m->version = 0; m->estado = 0; m->pkl = 0; m->err[0] = 0; u8 vh[12] = {0}; be32(vh, 2);   /* version 2.0 */
    if (paquete(m, P_VERSION, vh, 12, 0, 0)) return -1;
    ESPERA(m->version == 0, ms);
    if (m->version <= 0) { error(m, m->version < 0 ? "version de usbmux desconocida" : "el iPhone no contesta por usbmux", 0); return -1; }
    if (m->version >= 2 && paquete(m, P_SETUP, 0, 0, (const u8 *)"\x07", 1)) return -1;
    return 0; }
static u16 sig_puerto = 1;
int mux_conecta(zmux *m, int puerto, int ms) {
    m->sport = sig_puerto++; if (!sig_puerto) sig_puerto = 1; m->dport = puerto; m->tx_seq = m->tx_ack = m->rx_ack = 0; m->rx_win = 131072; m->datl = m->datoff = 0; m->estado = 1; m->err[0] = 0;
    if (tcp(m, F_SYN, 0, 0)) { m->estado = 0; return -1; }
    ESPERA(m->estado == 1, ms);
    if (m->estado != 2) { if (!m->err[0]) error(m, "el iPhone no acepta la conexion", 0); m->estado = 0; return -1; }
    return 0; }
long mux_envia(void *mv, const void *d, long n) {
    zmux *m = mv; const u8 *p = d; long o = 0;
    while (o < n) {
        if (m->estado != 2) return o ? o : -1;
        long k = n - o; if (k > 16000) k = 16000;
        ESPERA(m->estado == 2 && (u32)(m->tx_seq - m->rx_ack) + k > m->rx_win, 2000);   /* respeta la ventana del iPhone */
        if (tcp(m, F_ACK, p + o, k)) return -1; m->tx_seq += k; o += k; }
    return n; }
long mux_recibe(void *mv, void *d, long n, int ms) {
    zmux *m = mv;
    ESPERA(m->datoff >= m->datl && m->estado == 2, ms);
    if (m->datoff >= m->datl) return m->estado == 2 ? 0 : -1;
    long k = m->datl - m->datoff; if (k > n) k = n; memcpy(d, m->dat + m->datoff, k); m->datoff += k; if (m->datoff == m->datl) m->datoff = m->datl = 0;
    return k; }
void mux_cierra(zmux *m) {
    if (m->estado == 2) tcp(m, F_RST, 0, 0); m->estado = 0;
    free(m->pk); free(m->dat); m->pk = m->dat = 0; m->pkl = m->pkcap = m->datl = m->datoff = m->datcap = 0; }
/* como usbmuxd: aunque no haya nada que leer, el canal de entrada del iPhone se sigue vaciando */
int mux_vacia(zmux *m, int ms) { int r = bombea(m, ms); m->datl = m->datoff = 0; return r; }
