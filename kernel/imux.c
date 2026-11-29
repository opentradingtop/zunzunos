/* usbmux del iPhone: el nucleo solo pone los dos canales USB al alcance de un programa (/rd/bin/iphone), que hace el
   protocolo (user/lib/zusbmux.c), el emparejamiento y la sesion con el lockdownd. Ver docs/IPHONE.md.
   z_imux(0): numero de conexion del iPhone enchufado (0 si no hay); 1: escribir un paquete; 2: leer con plazo en ms. */
#include "kernel.h"
#include "usbnet.h"
#define RB 16384
#define WB 32768
static imux_t mx; static volatile int hay; static u32 gen; static u8 *rb, *wb; static int pend;
void imux_attach(const imux_t *u) {
    if (!rb) { rb = dma_alloc(RB); wb = dma_alloc(WB); }
    mx = *u; pend = 0; gen++; hay = 1; kprintf("iphone: usbmux listo (conexion %d)\n", gen); }
static int vivo(void) { return hay && mx.gone && !*mx.gone; }
long imux_sys(long op, long ub, long n, long ms) {
    if (op == 0) return vivo() ? gen : 0;
    if (!vivo()) return -1;
    if (op == 1) {
        if (n < 0 || n > WB) return E_INVAL; memcpy(wb, (void *)ub, n);
        int r = mx.out(mx.dev, wb, n); if (r < 0) return -1;
        if (n % (mx.mps ? mx.mps : 512) == 0 && mx.out(mx.dev, wb, 0) < 0) return -1;   /* paquete vacio: fin de transferencia */
        return n; }
    if (op == 2) {
        if (n < RB) return E_INVAL;
        if (!pend) { if (mx.in_start(mx.dev, rb, RB)) return -1; pend = 1; }
        u64 t0 = ticks;
        for (;;) {
            int r = mx.in_poll(mx.dev);
            if (r >= 0) { pend = 0; memcpy((void *)ub, rb, r); return r; }
            if (r < -1) { pend = 0; return -1; }
            if (!vivo()) { pend = 0; return -1; }
            if ((long)(ticks - t0) >= ms) return 0;   /* la lectura sigue pendiente para la proxima llamada */
            msleep(1); } }
    return E_INVAL; }
