#include "kernel.h"
#include "../user/lib/version.h"
bootinfo_t bi;

/* El reloj del equipo puede llevar la hora local (Windows) o la universal (Linux). rtc_min son los minutos que hay que sumarle para tener la
   local; los pone z_reloj (user/lib/zmisc.c) segun el ajuste de cada equipo y su zona */
static int rtc_min;
static i64 civ(i64 y, i64 m, i64 d) { y -= m <= 2; i64 e = (y >= 0 ? y : y - 399) / 400, ye = y - e * 400, dy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1; return e * 146097 + ye * 365 + ye / 4 - ye / 100 + dy - 719468; }
static void mueve(u32 *o, int mi) {
    if (!mi) return; i32 dia = civ(o[5], o[4], o[3]), t = o[2] * 60 + o[1] + mi; while (t < 0) { t += 1440; dia--; } while (t >= 1440) { t -= 1440; dia++; } o[2] = t / 60; o[1] = t % 60;
    i32 z = dia + 719468, e = z / 146097, de = z - e * 146097, ye = (de - de / 1460 + de / 36524 - de / 146096) / 365, dy = de - (365 * ye + ye / 4 - ye / 100), mp = (5 * dy + 2) / 153; o[3] = dy - (153 * mp + 2) / 5 + 1; o[4] = mp < 10 ? mp + 3 : mp - 9; o[5] = ye + e * 400 + (o[4] <= 2);
}
int rtc_desfase(int pon, int mi) { int v = rtc_min; if (pon && mi > -1000 && mi < 1000) rtc_min = mi; return v; }
void rtc_read(u32 *o) {
    static const u8 regs[6] = {0, 2, 4, 7, 8, 9}; u8 v[6], w[6];
    #define CM(r) (outb(0x70, r), inb(0x71))
    for (int t = 0; t < 100; t++) {
        while (CM(10) & 0x80);
        for (int i = 0; i < 6; i++) v[i] = CM(regs[i]);
        for (int i = 0; i < 6; i++) w[i] = CM(regs[i]);
        if (!memcmp(v, w, 6)) break;
    }
    u8 b = CM(11);
    for (int i = 0; i < 6; i++) {
        u8 x = v[i]; int pm = i == 2 && (x & 0x80); if (i == 2) x &= 0x7F;
        if (!(b & 4)) x = (x >> 4) * 10 + (x & 15);
        if (i == 2 && !(b & 2)) x = (x % 12) + (pm ? 12 : 0);
        o[i] = x;
    }
    o[5] += 2000; mueve(o, rtc_min);
}

void rtc_write(const u32 *t) {
    #define CW_(r, v) (outb(0x70, r), outb(0x71, v))
    u8 b = (outb(0x70, 11), inb(0x71)); u32 w[6]; memcpy(w, t, sizeof w); mueve(w, -rtc_min); u32 v[6] = {w[0], w[1], w[2], w[3], w[4], w[5] % 100}; static const u8 regs[6] = {0, 2, 4, 7, 8, 9};
    u64 f = irq_save(); CW_(11, b | 0x80);
    for (int i = 0; i < 6; i++) { u8 x = v[i]; if (!(b & 4)) x = (x / 10) << 4 | (x % 10); CW_(regs[i], x); }
    CW_(11, b & 0x7F); irq_restore(f);
}
void kmain(bootinfo_t *p) {
    serial_init();
    memcpy(&bi, p, sizeof bi);
    kprintf("\nZunzunOS %s arrancando (%s%s)\n", ZZ_VERSION, bi.boot_mode == 2 ? "UEFI" : "BIOS", sizeof(void *) == 4 ? ", 32 bits" : "");
    if (bi.magic != 0x31544F424F4E555AUL) panic("bootinfo no valido");
    cpu_init(); mm_init(); acpi_init(); timer_init(); sched_init();
    __asm__("sti");
    kprintf("cpu: %s\n", cpu_brand);
#ifdef __x86_64__
    { extern void lx_init(void); lx_init(); }
#endif
    vfs_init(); pci_init(); input_init(); wm_init(); backlight_init();
    ata_init(); ahci_init(); nvme_init(); sdhci_init(); xhci_init(); ehci_init(); uhci_init();
    netdrv_init(); net_init(); snd_init();
    if (wm_ready()) {
        int r = proc_spawn("/rd/bin/desktop", "");
        if (r < 0) kprintf("no se pudo iniciar el escritorio: %d\n", r);
    }
    kprintf("[zz] sistema listo\n");
    for (;;) msleep(1000);
}
