/* Red de ZunzunOS hecha con la libc, para probar LUMEN en Linux o macOS sin arrancar el sistema.
   Todas las direcciones van a 127.0.0.1 (al servidor falso de tools/lumen/fake_proveedores.py). */
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <poll.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
int z_socket(int t) { (void)t; int s = socket(AF_INET, SOCK_STREAM, 0); return s < 0 ? -errno : s; }
int z_dns(const char *h, uint32_t *ip) { (void)h; *ip = htonl(0x7F000001); return 0; }
int z_connect(int s, uint32_t ip, int port, int to) { (void)to; struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = ip;
    int one = 1; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one); return connect(s, (struct sockaddr *)&a, sizeof a) ? -111 : 0; }
long z_send(int s, const void *b, long n) { long w = 0; while (w < n) { long r = send(s, (const char *)b + w, n - w, 0); if (r <= 0) return r < 0 ? -errno : -5; w += r; } return w; }
long z_recv(int s, void *b, long n, int to) { struct pollfd p = {s, POLLIN, 0}; int r = poll(&p, 1, to <= 0 ? 0 : to); if (r == 0) return -110; if (r < 0) return -errno; long k = recv(s, b, n, 0); return k < 0 ? -errno : k; }
