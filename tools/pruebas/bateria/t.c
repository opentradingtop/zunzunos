/* Prueba de la bateria: un DSDT con las regiones del EC como las de un ThinkPad y un EC simulado.
   Tambien el limite de carga: modelo por el DSDT (LENOVO TP-8D) o por la SMBIOS, y los umbrales del EC (0x03 bit 2 + 0x24). */
#include "kernel.h"
bi_t bi; volatile u64 ticks = 100000;
static u8 ecmem[256], dsdt[4096], smb[512]; static int dn; u8 fseg[0x10000];
void *ioremap(u64 pa, u64 n) { (void)n; return pa == 0x7000 ? smb : dsdt; }
static u8 thr[2]; static int ec_writes, ec_ro;   /* ec_ro: un EC que no acepta los umbrales */   /* umbrales del EC: inicio y parada, segun el bit 2 del registro 0x03 */
/* EC simulado: comando 0x80 leer, 0x81 escribir */
static int st_cmd, st_addr = -1, obf; static u8 outv;
u8 inb(u16 p) { if (p == 0x66) return obf ? 1 : 0; if (p == 0x62) { obf = 0; return outv; } return 0xFF; }
u16 inw(u16 p) { (void)p; return 0; } void outw(u16 p, u16 v) { (void)p; (void)v; }
void outb(u16 p, u8 v) { if (p == 0x66) { st_cmd = v; st_addr = -1; return; } if (p == 0x62) { if (st_addr < 0) { st_addr = v; if (st_cmd == 0x80) { outv = v == 0x24 ? thr[ecmem[3] >> 2 & 1] : ecmem[v]; obf = 1; } } else if (st_cmd == 0x81) { ec_writes++; if (st_addr == 0x24) { if ((v & 0x80) && !ec_ro) thr[ecmem[3] >> 2 & 1] = v; } else ecmem[st_addr] = v; } } }
#include "acpi.c"
static void b(int v) { dsdt[dn++] = v; } static void seg(const char *s) { memcpy(dsdt + dn, s, 4); dn += 4; }
static void plen(int l) { if (l < 64) b(l); else { b(0x40 | (l & 15)); b(l >> 4); } }
static int fstart; static void field_begin(const char *reg) { b(0x5B); b(0x81); fstart = dn; b(0); b(0); seg(reg); b(0x01); }
static void field_end(void) { int l = dn - fstart; dsdt[fstart] = 0x40 | (l & 15); dsdt[fstart + 1] = l >> 4; }
static void res(int bits) { b(0); plen(bits); } static void nf(const char *n, int bits) { seg(n); plen(bits); }
int main(void) {
    dn = 36; b(0x5B); b(0x80); b('\\'); seg("ECOR"); b(0x03); b(0x0A); b(0); b(0x0B); b(0); b(1);   /* OperationRegion (\ECOR, EmbeddedControl, 0, 0x100) */
    b(0x5B); b(0x80); seg("GNVS"); b(0x00); b(0x0A); b(0); b(0x0A); b(16);                          /* otra region que no es del EC */
    field_begin("GNVS"); nf("SBRC", 16); field_end();                                                 /* no debe confundir */
    field_begin("ECOR"); res(0x38 * 8); nf("HB0S", 7); nf("HB0A", 1); res((0x46 - 0x39) * 8 + 4); nf("HPAC", 1); res(3); res((0x81 - 0x47) * 8); nf("HIID", 8); field_end();
    field_begin("ECOR"); res(0xA0 * 8); nf("SBRC", 16); nf("SBFC", 16); nf("SBAE", 16); nf("SBRS", 16); nf("SBAC", 16); field_end();
    dsdt_p = dsdt; dsdt_len = dn; int o[5], ok = 1;
    ecmem[0x38] = 0x80 | 0x40; ecmem[0x46] = 0x00; ecmem[0xA0] = 0x34; ecmem[0xA1] = 0x12; ecmem[0xA2] = 0x50; ecmem[0xA3] = 0x15; ecmem[0x81] = 0x55;  /* 0x1234 de 0x1550: 85 %, descargando, sin cargador */
    int r = acpi_battery(o); printf("r=%d hay=%d %d%% cargando=%d cargador=%d descargando=%d HIID=%x\n", r, o[0], o[1], o[2], o[3], o[4], ecmem[0x81]);
    if (r || !o[0] || o[1] != 85 || o[2] || o[3] || !o[4] || ecmem[0x81] != 0) { printf("FALLO 1\n"); ok = 0; }
    ticks += 10 * HZ; ecmem[0x38] = 0x80 | 0x20; ecmem[0x46] = 0x10; ecmem[0xA0] = 0x50; ecmem[0xA1] = 0x15;   /* lleno y cargando con cargador */
    r = acpi_battery(o); printf("r=%d hay=%d %d%% cargando=%d cargador=%d descargando=%d\n", r, o[0], o[1], o[2], o[3], o[4]);
    if (r || o[1] != 100 || !o[2] || !o[3] || o[4]) { printf("FALLO 2\n"); ok = 0; }
    ticks += 10 * HZ; ecmem[0x38] = 0x00; r = acpi_battery(o); printf("sin bateria: hay=%d\n", o[0]); if (o[0]) { printf("FALLO 3\n"); ok = 0; }
    /* limite de carga: X220 reconocido por el DSDT */
    ticks += 10 * HZ; ecmem[0x38] = 0x80 | 0x40; memcpy(dsdt + 10, "LENOVO", 6); memcpy(dsdt + 16, "TP-8D   ", 8); ecmem[3] = 0x40; thr[0] = 0x80; thr[1] = 0x80;
    long st = acpi_bat_ctl(0, 0, 0); printf("estado %lx\n", st); if (!(st & 2) || (st >> 8 & 255) != 0 || (st >> 16 & 255) != 100) { printf("FALLO 4: deberia poder limitar (de fabrica 0-0, que es 0-100)\n"); ok = 0; }
    long r2 = acpi_bat_ctl(1, 75, 80); printf("75-80: r=%ld thr=%02x/%02x reg3=%02x\n", r2, thr[0], thr[1], ecmem[3]);
    if (r2 || thr[0] != (75 | 0x80) || thr[1] != (80 | 0x80) || (ecmem[3] & ~4) != 0x40) { printf("FALLO 5: umbrales mal escritos o el registro 0x03 cambio otros bits\n"); ok = 0; }
    st = acpi_bat_ctl(0, 0, 0); if ((st >> 8 & 255) != 75 || (st >> 16 & 255) != 80) { printf("FALLO 6: lectura de los umbrales %ld-%ld\n", st >> 8 & 255, st >> 16 & 255); ok = 0; }
    int w0 = ec_writes; acpi_bat_ctl(1, 75, 80); if (ec_writes - w0 > 4) { printf("FALLO 7: reescribe umbrales que ya estaban (%d escrituras)\n", ec_writes - w0); ok = 0; }   /* solo el selector al leer */
    r2 = acpi_bat_ctl(1, 0, 100); st = acpi_bat_ctl(0, 0, 0); if (r2 || thr[0] != 0x80 || thr[1] != 0x80 || (st >> 16 & 255) != 100) { printf("FALLO 8: autonomia maxima %02x/%02x (deberia volver a la de fabrica, 80/80)\n", thr[0], thr[1]); ok = 0; }
    if (acpi_bat_ctl(1, 80, 75) != E_INVAL || acpi_bat_ctl(1, 0, 101) != E_INVAL) { printf("FALLO 9: acepta umbrales imposibles\n"); ok = 0; }
    char m[48]; acpi_bat_ctl(3, (long)m, 0); printf("modelo: %s\n", m);
    /* otro ThinkPad (T420, TP-83) sin SMBIOS: no se toca el EC */
    thr_state = -1; memcpy(dsdt + 16, "TP-83   ", 8); w0 = ec_writes; st = acpi_bat_ctl(0, 0, 0); r2 = acpi_bat_ctl(1, 75, 80);
    if ((st & 2) || r2 != E_NOSYS || ec_writes != w0) { printf("FALLO 10: limito un modelo no comprobado (st %lx r %ld)\n", st, r2); ok = 0; }
    /* el mismo DSDT, pero la SMBIOS dice ThinkPad X220 */
    { u8 *e = fseg + 0x1230; memcpy(e, "_SM_", 4); e[5] = 31; memcpy(e + 16, "_DMI_", 5); *(u32 *)(e + 24) = 0x7000; *(u16 *)(e + 22) = 200; u8 sum = 0; for (int i = 0; i < 31; i++) sum += e[i]; e[4] = (u8)-sum;
      u8 *t = smb; t[0] = 0; t[1] = 0x14; t += 0x14; memcpy(t, "BIOS\0\0", 6); t += 6;   /* tipo 0 */
      t[0] = 1; t[1] = 0x1B; t[4] = 1; t[5] = 2; t[6] = 3; t += 0x1B; const char S[] = "LENOVO\0004291XXX\0ThinkPad X220  \0"; memcpy(t, S, sizeof S); t += sizeof S; t[0] = 127; t[1] = 4; }
    thr_state = -1; st = acpi_bat_ctl(0, 0, 0); acpi_bat_ctl(3, (long)m, 0); printf("SMBIOS: estado %lx modelo \"%s\"\n", st, m);
    if (!(st & 2) || strcmp(m, "ThinkPad X220")) { printf("FALLO 11: no reconocio el X220 por la SMBIOS\n"); ok = 0; }
    /* un X220 cuyo EC no acepta los umbrales: error y deja de decir que se puede limitar */
    ec_ro = 1; r2 = acpi_bat_ctl(1, 60, 70); st = acpi_bat_ctl(0, 0, 0); ec_ro = 0;
    if (r2 != E_IO || (st & 2)) { printf("FALLO 13: EC que no acepta los umbrales (r %ld, estado %lx)\n", r2, st); ok = 0; }
    /* bateria simulada para QEMU */
    acpi_bat_ctl(2, 19, 0); r = acpi_battery(o); if (r || !o[0] || o[1] != 19 || o[3] || !o[4]) { printf("FALLO 12: simulada\n"); ok = 0; }
    acpi_bat_ctl(2, -1, 0); ticks += 10 * HZ;
    printf("bateria: %s\n", ok ? "OK" : "FALLO"); return !ok; }
