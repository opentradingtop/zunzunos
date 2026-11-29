/* usbmux: el protocolo con el que el iPhone reparte por un solo par de canales USB (interfaz FF/FE/02) sus conexiones
   internas, como la del lockdownd en el puerto 62078. Una conexion cada vez, que es lo que hace falta para emparejar. */
#pragma once
#ifdef ZC_HOST
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
#else
#include "z.h"
#endif
typedef struct {
    void *io;
    int (*escribe)(void *io, const void *p, int n);       /* una transferencia USB de salida; < 0 error */
    int (*lee)(void *io, void *p, int n, int ms);         /* una transferencia USB de entrada: bytes, 0 si vence el plazo, < 0 error */
    int version, estado;                                  /* estado: 0 cerrada, 1 conectando, 2 conectada */
    u16 txs, rxs, sport, dport; u32 tx_seq, tx_ack, rx_ack, rx_win;
    u8 *pk; int pkl, pkcap;                               /* paquete usbmux a medio llegar */
    u8 *dat; int datl, datoff, datcap;                    /* datos de la conexion aun sin leer */
    char err[96];
} zmux;
int mux_inicia(zmux *m, int ms);                          /* saludo de version (2) y SETUP; 0 bien */
int mux_conecta(zmux *m, int puerto, int ms);             /* abre una conexion a ese puerto del iPhone; 0 bien */
long mux_envia(void *m, const void *d, long n);           /* misma forma que snd/rcv de ztls y zld */
long mux_recibe(void *m, void *d, long n, int ms);
void mux_cierra(zmux *m);                                 /* RST y libera los buferes */
int mux_vacia(zmux *m, int ms);                           /* recoge (y tira) lo que mande el iPhone: 1 algo, 0 nada, -1 error */
