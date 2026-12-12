/* Modulo de ALSA para los programas de Linux que se ejecutan en ZunzunOS (Polen): lleva su sonido a /dev/zunzun-sonido,
   que lo mezcla con el de los demas. Se compila para musl y va dentro del paquete:
     gcc -O2 -shared -fPIC -DPIC alsa.c -o usr/lib/alsa-lib/libasound_module_pcm_zunzun.so -lasound
   ordenes del dispositivo: 1 lo mas que puede haber pendiente, 2 sitio libre para que poll avise, 3 bytes pendientes, 4 retardo fijo de la tarjeta */
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <poll.h>
#include <alsa/asoundlib.h>
#include <alsa/pcm_external.h>
typedef struct { snd_pcm_ioplug_t io; int fd; snd_pcm_uframes_t w; } zz_t;   /* w: cuadros entregados desde prepare */
static long pend(zz_t *z) { int v = 0; ioctl(z->fd, 0x5A03, &v); return v / 4; }
static int zz_start(snd_pcm_ioplug_t *io) { (void)io; return 0; }
static int zz_stop(snd_pcm_ioplug_t *io) { (void)io; return 0; }
static int zz_pause(snd_pcm_ioplug_t *io, int on) { (void)io; (void)on; return 0; }
static int zz_prepare(snd_pcm_ioplug_t *io) { zz_t *z = io->private_data; int v = io->buffer_size * 4; z->w = 0; ioctl(z->fd, 0x5A01, &v); v = io->period_size * 4; ioctl(z->fd, 0x5A02, &v); return 0; }
static int zz_sw(snd_pcm_ioplug_t *io, snd_pcm_sw_params_t *p) { zz_t *z = io->private_data; snd_pcm_uframes_t m = 0; if (!snd_pcm_sw_params_get_avail_min(p, &m) && m) { int v = m * 4; ioctl(z->fd, 0x5A02, &v); } return 0; }
static snd_pcm_sframes_t zz_pointer(snd_pcm_ioplug_t *io) { zz_t *z = io->private_data; snd_pcm_uframes_t p = pend(z); return z->w > p ? z->w - p : 0; }
static snd_pcm_sframes_t zz_transfer(snd_pcm_ioplug_t *io, const snd_pcm_channel_area_t *a, snd_pcm_uframes_t of, snd_pcm_uframes_t n) {
    zz_t *z = io->private_data; ssize_t r = write(z->fd, (char *)a->addr + (a->first + a->step * of) / 8, n * 4); if (r < 0) return -errno; z->w += r / 4; return r / 4;
}
static int zz_delay(snd_pcm_ioplug_t *io, snd_pcm_sframes_t *d) { zz_t *z = io->private_data; int v = 0; ioctl(z->fd, 0x5A04, &v); *d = pend(z) + v / 4; return 0; }
static int zz_drain(snd_pcm_ioplug_t *io) { zz_t *z = io->private_data; while (pend(z) > 0) usleep(5000); return 0; }
static int zz_revents(snd_pcm_ioplug_t *io, struct pollfd *f, unsigned n, unsigned short *r) { (void)io; *r = n ? f->revents : 0; return 0; }
static int zz_close(snd_pcm_ioplug_t *io) { zz_t *z = io->private_data; close(z->fd); free(z); return 0; }
static const snd_pcm_ioplug_callback_t cb = {.start = zz_start, .stop = zz_stop, .pause = zz_pause, .prepare = zz_prepare, .sw_params = zz_sw, .pointer = zz_pointer, .transfer = zz_transfer, .delay = zz_delay, .drain = zz_drain, .poll_revents = zz_revents, .close = zz_close};
SND_PCM_PLUGIN_DEFINE_FUNC(zunzun) {
    (void)root; (void)conf; if (stream != SND_PCM_STREAM_PLAYBACK) return -ENODEV; zz_t *z = calloc(1, sizeof *z); if (!z) return -ENOMEM; z->fd = open("/dev/zunzun-sonido", O_WRONLY | O_CLOEXEC | (mode & SND_PCM_NONBLOCK ? O_NONBLOCK : 0)); if (z->fd < 0) { int e = errno; free(z); return -e; }
    z->io.version = SND_PCM_IOPLUG_VERSION; z->io.name = "ZunzunOS"; z->io.callback = &cb; z->io.private_data = z; z->io.poll_fd = z->fd; z->io.poll_events = POLLOUT; z->io.flags = SND_PCM_IOPLUG_FLAG_BOUNDARY_WA; int e = snd_pcm_ioplug_create(&z->io, name, stream, mode); if (e < 0) { close(z->fd); free(z); return e; }
    static const unsigned ac[] = {SND_PCM_ACCESS_RW_INTERLEAVED, SND_PCM_ACCESS_MMAP_INTERLEAVED}, fm[] = {SND_PCM_FORMAT_S16_LE};
    if ((e = snd_pcm_ioplug_set_param_list(&z->io, SND_PCM_IOPLUG_HW_ACCESS, 2, ac)) < 0 || (e = snd_pcm_ioplug_set_param_list(&z->io, SND_PCM_IOPLUG_HW_FORMAT, 1, fm)) < 0 || (e = snd_pcm_ioplug_set_param_minmax(&z->io, SND_PCM_IOPLUG_HW_CHANNELS, 2, 2)) < 0 || (e = snd_pcm_ioplug_set_param_minmax(&z->io, SND_PCM_IOPLUG_HW_RATE, 48000, 48000)) < 0
        || (e = snd_pcm_ioplug_set_param_minmax(&z->io, SND_PCM_IOPLUG_HW_PERIOD_BYTES, 4096, 32768)) < 0 || (e = snd_pcm_ioplug_set_param_minmax(&z->io, SND_PCM_IOPLUG_HW_BUFFER_BYTES, 16384, 131072)) < 0 || (e = snd_pcm_ioplug_set_param_minmax(&z->io, SND_PCM_IOPLUG_HW_PERIODS, 2, 32)) < 0) { snd_pcm_ioplug_delete(&z->io); return e; }
    *pcmp = z->io.pcm; return 0;
}
SND_PCM_PLUGIN_SYMBOL(zunzun);
