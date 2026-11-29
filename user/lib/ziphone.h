/* iPhone: emparejamiento ("Confiar en este ordenador") y sesion con su lockdownd (puerto 62078 a traves de usbmux).
   El transporte lo pone quien llama: en ZunzunOS, el usbmux propio por USB; en el Mac, el usbmuxd de macOS (pruebas). */
#pragma once
#include "zplist.h"
#include "zcert.h"
#include "ztls.h"
typedef struct {
    void *io; long (*snd)(void *, const void *, long); long (*rcv)(void *, void *, long, int); /* rcv(io, buf, n, ms) */
    ztls *tls;            /* tras ip_sesion con EnableSessionSSL, todo va cifrado */
    char err[128], sesion[80];
} zld;
zpl *ld_pide(zld *l, zpl *req);          /* envia req (y lo libera) y devuelve la respuesta; 0 si se corta la conexion */
zpl *ld_peticion(const char *req);       /* {Label: ZunzunOS, Request: req} */
/* registro de emparejamiento nuevo: claves y certificados propios, el certificado del iPhone (de su DevicePublicKey en PEM)
   e identificadores al azar. No lleva aun EscrowBag: la da el iPhone al aceptar. */
zpl *ip_registro_nuevo(const u8 *pem_iphone, int pl, const ztm *ahora);
enum { IP_OK = 0, IP_ESPERA = 1, IP_DENEGADO = 2, IP_BLOQUEADO = 3, IP_ERROR = -1 };
int ip_emparejar(zld *l, zpl *reg);      /* IP_ESPERA: el iPhone muestra "Confiar"; volver a llamar hasta IP_OK */
int ip_sesion(zld *l, zpl *reg, long ahora_yyyymmddhhmmss); /* StartSession y, si el iPhone lo pide, TLS con el certificado del equipo */
void ip_fin_sesion(zld *l);
