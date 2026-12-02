/* Escritorio remoto de ZunzunOS: definiciones comunes del protocolo ZZR1 (docs/REMOTO.md).
   Lo comparten el programa de ZunzunOS y el de Linux (el mismo codigo compilado con la capa linux/zlinux.c).

   Conexion: TCP 7143 (o un rele). El que controla ("visor") manda "ZZR1" y los tres mensajes del saludo Noise XX
   (X25519, AES-256-GCM, SHA-256) con el equipo controlado ("anfitrion"); despues, mensajes cifrados:
   u32 longitud (big endian) + AES-GCM(tipo u8 + datos) + 16 bytes de etiqueta. */
#pragma once
#define ZZR_PORT 7143          /* TCP: conexiones; UDP: descubrimiento en la red local */
#define ZZR_MAGIC "ZZR1"
#define ZZR_MAXMSG (24 << 20)  /* un mensaje cifrado como mucho (un cuadro de pantalla grande cabe de sobra) */
#define ZZR_TILE 64

/* tipos de mensaje (primer byte del texto en claro) */
enum {
    M_INFO = 1,        /* los dos: "clave=valor\n" (nombre, sistema, version, pantalla, capacidades) */
    M_AUTH = 2,        /* visor: modo (u8: 0 contrasena, 1 pedir permiso) + 32 bytes de prueba (HMAC) */
    M_AUTHOK = 3,      /* anfitrion: u8 resultado (A_*) */
    M_FRAME = 10,      /* anfitrion: cuadro (codec.c) */
    M_ACK = 11,        /* visor: u32 numero de cuadro ya pintado */
    M_CURSOR = 12,     /* anfitrion: u32 serie, u16 an, al, px, py, an*al u32 ARGB (an = 0: solo la posicion) */
    M_CURPOS = 13,     /* anfitrion: i32 x, y (el puntero se movio en el anfitrion) */
    M_SCREEN = 14,     /* anfitrion: u16 ancho, alto (cambio de resolucion) */
    M_MOUSE = 20,      /* visor: i32 x, y, u32 botones (bit 0 izq, 1 der, 2 centro), i32 rueda */
    M_KEY = 21,        /* visor: u16 codigo HID, u8 pulsada, u8 mods, u32 caracter */
    M_CLIPTXT = 30,    /* los dos: texto UTF-8 */
    M_CLIPIMG = 31,    /* los dos: imagen PNG */
    M_CLIPFILES = 32,  /* los dos: u32 lote, u32 n, u64 total, n * (u32 id, u64 tam, u8 carpeta, u16 l, ruta relativa) */
    M_FILEREQ = 33,    /* los dos: u32 lote, u32 id, u64 desde (pide los datos de un archivo) */
    M_FILEDATA = 34,   /* los dos: u32 lote, u32 id, u64 posicion, datos (0 bytes = fin del archivo) */
    M_FILEERR = 35,    /* los dos: u32 lote, u32 id, u32 error */
    M_SENDFILES = 36,  /* visor: como M_CLIPFILES, pero el anfitrion los guarda en Documentos/Recibidos */
    M_AUDIOFMT = 40,   /* anfitrion: u32 hz, u8 canales, u16 kbps (MP3) */
    M_AUDIO = 41,      /* anfitrion: cuadros MP3 */
    M_PING = 50,       /* los dos: u64 marca de tiempo */
    M_PONG = 51,
    M_CONTROL = 60,       /* visor: u8 orden (C_*), u32 valor */
    M_NOTE = 61,       /* anfitrion: texto para mostrar en el visor (p. ej. "pantalla bloqueada") */
    M_BYE = 99         /* los dos: u8 motivo, texto */
};
enum { A_OK = 0, A_BADPASS = 1, A_REJECTED = 2, A_WAIT = 3, A_BLOCKED = 4, A_DISABLED = 5, A_BUSY = 6 };
enum { C_REFRESH = 1, C_QUALITY = 2, C_AUDIO = 3, C_FPS = 4, C_CLIPSYNC = 5 };
/* calidad: 0 maxima (sin perdida), 1 equilibrada (JPEG 80 en zonas de fotos o video), 2 rapida (JPEG 55) */

/* ---- enteros en orden de red ---- */
static inline void zp16(u8 *p, u32 v) { p[0] = v >> 8; p[1] = v; }
static inline void zp32(u8 *p, u32 v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static inline void zp64(u8 *p, u64 v) { zp32(p, (u32)(v >> 32)); zp32(p + 4, (u32)v); }
static inline u32 zg16(const u8 *p) { return (u32)p[0] << 8 | p[1]; }
static inline u32 zg32(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static inline u64 zg64(const u8 *p) { return (u64)zg32(p) << 32 | zg32(p + 4); }

/* ---- bufer que crece ---- */
typedef struct { u8 *p; long n, cap; } zb_t;
static inline int zb_need(zb_t *b, long more) {
    if (b->n + more <= b->cap) return 0; long c = b->cap ? b->cap : 4096; while (c < b->n + more) c *= 2;
    u8 *q = realloc(b->p, c); if (!q) return -1; b->p = q; b->cap = c; return 0; }
static inline void zb_put(zb_t *b, const void *d, long n) { if (n > 0 && !zb_need(b, n)) { memcpy(b->p + b->n, d, n); b->n += n; } }
static inline void zb_u8(zb_t *b, u32 v) { u8 x = v; zb_put(b, &x, 1); }
static inline void zb_u16(zb_t *b, u32 v) { u8 x[2]; zp16(x, v); zb_put(b, x, 2); }
static inline void zb_u32(zb_t *b, u32 v) { u8 x[4]; zp32(x, v); zb_put(b, x, 4); }
static inline void zb_u64(zb_t *b, u64 v) { u8 x[8]; zp64(x, v); zb_put(b, x, 8); }
static inline void zb_free(zb_t *b) { free(b->p); b->p = 0; b->n = b->cap = 0; }

/* ---- lz.c: compresor LZ77 rapido (formato propio, sin entropia) ---- */
long zlz_bound(long n);
long zlz_pack(const u8 *in, long n, u8 *out);                    /* out de zlz_bound(n) bytes */
long zlz_unpack(const u8 *in, long n, u8 *out, long cap);        /* -1 si los datos estan mal */

/* ---- codec.c: cuadros de pantalla por mosaicos ---- */
typedef struct {
    int w, h, tw, th;          /* pantalla y mosaicos en horizontal y vertical */
    u32 *prev;                 /* lo ultimo que se mando (lo que tiene el visor) */
    u8 *lossy;                 /* por mosaico: 1 si se mando con perdida (para repasarlo sin perdida cuando se quede quieto) */
    u8 *still;                 /* por mosaico: cuadros seguidos sin cambiar */
    u32 frame;
} zenc_t;
typedef struct { long solid, pal, rgb, jpeg, bytes_in, bytes_out; int rects; } zstat_t;
int zenc_init(zenc_t *e, int w, int h);
void zenc_free(zenc_t *e);
void zenc_reset(zenc_t *e);   /* el siguiente cuadro va entero */
/* compara la pantalla con lo mandado y escribe en out un cuadro con lo que cambio; devuelve el numero de
   rectangulos (0: nada que mandar). quality: 0 sin perdida, 1 equilibrada, 2 rapida */
int zenc_frame(zenc_t *e, const u32 *scr, int quality, zb_t *out, zstat_t *st);
/* aplica un cuadro a fb (w*h); dirty recibe la zona cambiada (x0, y0, x1, y1). Devuelve el numero de cuadro o -1 */
long zdec_frame(const u8 *d, long n, u32 *fb, int w, int h, int *dirty);

/* JPEG: en ZunzunOS y Linux son z_jpeg_encode y z_jpeg_decode (user/lib); en las pruebas del Mac, los de la prueba */
long zzr_jpeg_enc(const u32 *px, int w, int h, int q, u8 **out);
int zzr_jpeg_dec(const u8 *d, long n, u32 **out, int *w, int *h);

/* ---- noise.c: saludo Noise_XX_25519_AESGCM_SHA256 y mensajes cifrados ---- */
typedef struct { u8 k[32]; u64 n; int has; zgcm g; } zcs_t;          /* estado de cifrado (una direccion) */
typedef struct {
    u8 h[32], ck[32]; zcs_t cs;      /* estado simetrico del saludo */
    u8 s_priv[32], s_pub[32], e_priv[32], e_pub[32], rs[32], re[32];
    int initiator;
} zhs_t;
void nx_keypair(u8 *priv, u8 *pub);
void nx_init(zhs_t *hs, int initiator, const u8 *s_priv, const u8 *s_pub);
/* cada paso escribe o lee un mensaje del saludo; payload va cifrado desde el mensaje 2 */
long nx_write1(zhs_t *hs, const u8 *pl, long pn, u8 *out);
long nx_read1(zhs_t *hs, const u8 *in, long n, u8 *pl, long cap);
long nx_write2(zhs_t *hs, const u8 *pl, long pn, u8 *out);
long nx_read2(zhs_t *hs, const u8 *in, long n, u8 *pl, long cap);
long nx_write3(zhs_t *hs, const u8 *pl, long pn, u8 *out);
long nx_read3(zhs_t *hs, const u8 *in, long n, u8 *pl, long cap);
void nx_split(zhs_t *hs, zcs_t *tx, zcs_t *rx);   /* claves de transporte; hs->h queda como huella de la sesion */
long nx_seal(zcs_t *c, const u8 *in, long n, u8 *out);           /* out: n + 16 */
long nx_open(zcs_t *c, const u8 *in, long n, u8 *out);           /* -1 si no autentica */

/* identidad: numero de 9 cifras sacado de la clave publica (como el ID de RustDesk) */
u32 zzr_id_of(const u8 *pub);
void zzr_fmt_id(u32 id, char *o);                /* "123 456 789" */
/* prueba de la contrasena: PBKDF2-HMAC-SHA256(contrasena, clave publica del anfitrion, 20000) y HMAC con la huella */
void zzr_pass_key(const char *pass, const u8 *host_pub, u8 *key32);
void zzr_pbkdf2(const char *pass, const u8 *salt, int sl, int iters, u8 *key32);
void zzr_proof(const u8 *key32, const u8 *hash, u8 *out32);
