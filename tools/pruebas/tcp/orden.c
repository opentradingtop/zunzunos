/* Prueba en el Mac o Linux de tcp_guarda (kernel/net.c, la pone orden.h): segmentos al azar, desordenados, repetidos, solapados y que
   no caben, con un lector que vacia a ratos. Lo leido tiene que ser siempre la secuencia exacta */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef uint8_t u8; typedef uint32_t u32; typedef int32_t i32; typedef uint64_t u64;
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define RXS 65536
typedef struct { u32 rnxt; u8 *rx; u32 rh, rl; struct { u32 a, b; } ov[8]; int nov; } sock_t;
#include "orden.h"
static u64 x = 88172645463325252ull; static u32 az(u32 n) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; return (x >> 11) % n; }
static u8 pat(u32 q) { return (q * 2654435761u) >> 13 ^ q; }
int main(void) {
    u64 total = 0, tarde = 0; for (int r = 0; r < 400; r++) {
        sock_t s; memset(&s, 0, sizeof s); s.rx = malloc(RXS); u32 ini = r & 1 ? 0xFFFFF000u + az(4096) : (u32)x, lei = ini; s.rnxt = ini; s.rh = az(RXS); int modo = az(4);
        for (int k = 0; k < 20000; k++) {
            static u8 d[3000]; u32 n = 1 + az(modo == 3 ? 3000 : 1460); i32 o = az(8) ? (i32)az(modo * 20000 + 1) : -(i32)az(4000); if (!az(3)) o = 0; u32 q = s.rnxt + o; for (u32 i = 0; i < n; i++) d[i] = pat(q + i);
            u32 an = s.rnxt; tcp_guarda(&s, q, d, n); if (s.rnxt - an > n) tarde++;
            if (s.rl > RXS || s.nov > 8 || s.nov < 0) { printf("FALLO: rl %u nov %d\n", s.rl, s.nov); return 1; }
            if (lei + s.rl != s.rnxt) { printf("FALLO: cuenta\n"); return 1; }
            if (!az(3)) { u32 c = az(s.rl + 1); for (u32 i = 0; i < c; i++) if (s.rx[(s.rh + i) % RXS] != pat(lei + i)) { printf("FALLO: dato cambiado en la vuelta %d\n", r); return 1; } s.rh = (s.rh + c) % RXS; s.rl -= c; lei += c; total += c; }
        }
        free(s.rx);
    }
    printf("ok tcp orden: %llu MB leidos en orden, %llu huecos rellenados\n", (unsigned long long)total >> 20, (unsigned long long)tarde); return total >> 20 < 100 || tarde < 1000;
}
