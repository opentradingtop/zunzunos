/* Brillo: registros PWM de las graficas Intel; si no, atenuacion por software.
   kind: 1 = Sandy/Ivy Bridge, 2 = Haswell y posteriores, 3 = GMA 900/950/3150 (915GM/910GML, 945GM/GSE y Pineview: Asus Eee PC),
   4 = GMA X3100/4500MHD (GM965, GM45). En las 3 y 4 el ciclo esta en BLC_PWM_CTL (0x61254); en las 3 va desplazado un bit y
   el maximo esta en sus 15 bits altos, en las 4 el maximo esta en BLC_PWM_CTL2 (0x61250). */
#include "kernel.h"
static volatile u8 *mm; static u32 maxv; static int kind, cur_pct = 100; static const pci_t *gpu;
#define RD(o) R32(mm + (o))
extern void wm_set_dim(int);
static int gma_kind(u16 d) {
    u16 f = d & 0xFF00;
    if (f == 0x0100) return 1;
    if (f == 0x0400 || f == 0x0A00 || f == 0x0C00 || f == 0x0D00) return 2;
    if (d == 0x2592 || d == 0x27A2 || d == 0x27AE || d == 0xA011) return 3;
    if (d == 0x2A02 || d == 0x2A12 || d == 0x2A42) return 4;
    return 0;
}
static u32 bl_get(void) {
    switch (kind) { case 1: return RD(0x48254) & 0xFFFF; case 2: return RD(0xC8254) & 0xFFFF; case 3: return (RD(0x61254) & 0xFFFE) >> 1; case 4: return RD(0x61254) & 0xFFFF; }
    return 0;
}
static void bl_put(u32 lv) {
    switch (kind) {
    case 1: R32(mm + 0x48254) = (RD(0x48254) & 0xFFFF0000u) | lv; break;
    case 2: R32(mm + 0xC8254) = (RD(0xC8254) & 0xFFFF0000u) | lv; break;
    case 3: R32(mm + 0x61254) = (RD(0x61254) & ~0xFFFEu) | ((lv << 1) & 0xFFFE); break;   /* el bit 0 (polaridad en Pineview) se respeta */
    case 4: R32(mm + 0x61254) = (RD(0x61254) & 0xFFFF0000u) | lv; break;
    }
}
void backlight_init(void) {
    for (int i = 0; i < pci_count; i++) {
        pci_t *p = &pci_devs[i]; if (p->cls != 3 || p->vendor != 0x8086) continue; u16 d = p->device; int k = gma_kind(d); if (!k) continue;
        kind = k; gpu = p; pci_enable(p, 1, 0, 1); mm = ioremap(pci_bar(p, 0), k >= 3 ? 0x80000 : 0x100000);
        if (k <= 2) maxv = RD(0xC8254) >> 16;
        else if (k == 3) {
            u32 c = RD(0x61254); maxv = c >> 17;
            if ((c & (1 << 16)) && d != 0xA011) { u8 lbpc = pci_read(p, 0xF4) & 0xFF; kprintf("brillo: modo combinado (LBPC=%u): se pone al maximo\n", lbpc); pci_write(p, 0xF4, (pci_read(p, 0xF4) & ~0xFFu) | 0xFF); }
        } else maxv = RD(0x61250) >> 16;
        u32 cur = bl_get(); kprintf("brillo: Intel %04x tipo %d max=%u actual=%u\n", d, k, maxv, cur);
        if (maxv < 16 || cur > maxv) { maxv = 0; kind = 0; mm = 0; } else cur_pct = MAX(5, MIN(100, cur * 100 / maxv));
        return;
    }
}
int backlight_get(void) { return cur_pct | (kind ? 256 : 0); }
extern void wm_blank(int);
/* apaga la pantalla: luz de fondo a cero (Intel) y imagen en negro; al encender recupera el brillo */
int screen_power(int on) {
    if (!on) { if (kind) bl_put(0); wm_blank(1); }
    else { wm_blank(0); backlight_set(cur_pct); }
    return 0;
}
int backlight_set(int p) {
    p = MAX(5, MIN(p, 100)); cur_pct = p;
    if (kind) {
        u32 lv = MAX(maxv * p / 100, maxv / 20); bl_put(lv);
        if (bl_get() == lv) { wm_set_dim(100); return 0; }
        kprintf("brillo: el registro no acepta el valor (%u, queda %u), se usa software\n", lv, bl_get()); kind = 0;
    }
    wm_set_dim(p); return 0;
}

/* ===== Pantalla del tamano del panel =====
   El cargador BIOS pide el modo VESA del tamano del panel (EDID). Si la BIOS de video no lo tiene (Asus Eee PC: paneles de
   1024x600 y 800x480) elige uno del mismo ancho y mas alto, y aqui se usan solo las lineas de arriba. En QEMU y VirtualBox
   (tarjeta Bochs) se pone directamente la resolucion del panel. */
#ifndef __arm__
/* Intel GMA (Eee PC): el panel LVDS siempre va a su resolucion; si el modo VESA es mas alto, la BIOS de video lo encoge con
   el escalador del panel (la imagen queda aplastada). Se apaga el escalador y el origen del tubo pasa a ser del tamano del
   panel: la imagen queda 1:1 y se usan solo las lineas de arriba. Tambien da el tamano del panel cuando no hay EDID. */
static void gma_panel(u32 *nw, u32 *nh) {
    for (int i = 0; i < pci_count; i++) {
        pci_t *p = &pci_devs[i]; int k = p->cls == 3 && p->vendor == 0x8086 ? gma_kind(p->device) : 0; if (k != 3 && k != 4) continue;
        pci_enable(p, 1, 0, 1); volatile u8 *g = ioremap(pci_bar(p, 0), 0x80000); u32 lvds = R32(g + 0x61180);
        if (!(lvds & (1u << 31))) { kprintf("pantalla: GMA %04x sin panel LVDS encendido (%x)\n", p->device, lvds); return; }
        int pipe = (lvds >> 30) & 1; u32 o = pipe * 0x1000, ht = R32(g + 0x60000 + o), vt = R32(g + 0x6000C + o), src = R32(g + 0x6001C + o), pf = R32(g + 0x61230);
        u32 aw = (ht & 0xFFF) + 1, ah = (vt & 0xFFF) + 1, sw = (src >> 16) + 1, sh = (src & 0xFFF) + 1;
        kprintf("pantalla: GMA %04x LVDS tubo %c: panel %ux%u, origen %ux%u, escalador %x, modo VESA %ux%u\n", p->device, 'A' + pipe, aw, ah, sw, sh, pf, bi.fb_w, bi.fb_h);
        if (aw < 640 || ah < 400 || aw > 2048 || ah > 1536) return;
        if (aw == bi.fb_w && ah < bi.fb_h && sh > ah && (pf & (1u << 31))) {
            R32(g + 0x61230) = pf & ~(1u << 31); R32(g + 0x6001C + o) = (sw - 1) << 16 | (ah - 1);
            for (u32 pl = 0; pl < 2; pl++) { u32 c = R32(g + 0x70180 + pl * 0x1000); if ((c & (1u << 31)) && (int)((c >> 24) & 1) == pipe) R32(g + 0x70184 + pl * 0x1000) = R32(g + 0x70184 + pl * 0x1000); }   /* el plano toma los cambios */
            msleep(40); kprintf("pantalla: escalador apagado: origen %x, escalador %x\n", R32(g + 0x6001C + o), R32(g + 0x61230));
        }
        if (!*nw || !*nh) { *nw = aw; *nh = ah; }
        return;
    }
}
#endif
void fb_fit_panel(void) {
#ifndef __arm__
#define dispi(i, v) do { outw(0x1CE, i); outw(0x1CF, v); } while (0)
#define dispi_rd(i) (outw(0x1CE, i), inw(0x1CF))
    if (bi.boot_mode == 2) return;
    u32 nw = bi.native_w, nh = bi.native_h;
    if (nw && nh && (bi.fb_w != nw || bi.fb_h != nh)) kprintf("pantalla: panel %ux%u segun el EDID, modo VESA %ux%u\n", nw, nh, bi.fb_w, bi.fb_h);
    gma_panel(&nw, &nh);
    if (!nw || !nh || (bi.fb_w == nw && bi.fb_h == nh)) return;
    int bochs = 0;
    for (int i = 0; i < pci_count; i++) { pci_t *p = &pci_devs[i]; if ((p->vendor == 0x1234 && p->device == 0x1111) || (p->vendor == 0x80EE && p->device == 0xBEEF)) bochs = 1; }
    if (bochs && nw >= 320 && nh >= 200 && nw <= 2560 && nh <= 1600 && (dispi_rd(0) & 0xFFF0) == 0xB0C0) {
        dispi(4, 0); dispi(1, nw); dispi(2, nh); dispi(3, 32); dispi(6, nw); dispi(8, 0); dispi(9, 0); dispi(4, 0x41);
        if (dispi_rd(1) == nw && dispi_rd(2) == nh) { bi.fb_w = nw; bi.fb_h = nh; bi.fb_pitch = nw * 4; bi.fb_bpp = 32; kprintf("pantalla: modo Bochs %ux%u\n", nw, nh); return; }
    }
    if (bi.fb_w == nw && bi.fb_h > nh) { bi.fb_h = nh; kprintf("pantalla: se usan las %u lineas de arriba\n", nh); }
#endif
}
