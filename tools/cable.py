#!/usr/bin/env python3
"""Cable realista entre ZunzunOS y la red de usuario de QEMU.

La red de usuario de QEMU nunca pierde, desordena ni retrasa paquetes, y acepta segmentos de cualquier tamano; Internet no.
Este programa se pone en medio (puertos UDP de -netdev dgram) y hace lo que hacen las redes de verdad:

  --mss N      los servidores anuncian un segmento maximo de N y los paquetes mas grandes se pierden (Google, Wikipedia...)
  --mtu N      un router intermedio no deja pasar paquetes de mas de N bytes; con --icmp lo avisa, sin el se calla
  --ms N       retraso en cada sentido   --baile N  variacion al azar (desordena)   --pierde P  % de paquetes perdidos

  with Cable(puerto, mss=1400) as c: ... c.qemu  (opciones para la maquina de prueba)   c.cuenta  (lo que ha pasado)
"""
import argparse, heapq, random, select, socket, struct, subprocess, sys, threading, time

def suma(b, s=0):
    if len(b) & 1: b += b'\0'
    s += sum(struct.unpack(f'!{len(b) // 2}H', b))
    while s >> 16: s = (s & 0xffff) + (s >> 16)
    return ~s & 0xffff

class Cable:
    def __init__(s, puerto, mss=0, mtu=0, icmp=False, ms=0, baile=0, pierde=0, semilla=1, modelo='e1000e'):
        s.p, s.mss, s.mtu, s.icmp, s.ms, s.baile, s.pierde, s.azar = puerto, mss, mtu, icmp, ms, baile, pierde, random.Random(semilla)
        s.cuenta = dict(sale=0, entra=0, grandes=0, perdidos=0, mayor=0, syn=0); s.vivo = True
        d = lambda a, b: f'local.type=inet,local.host=127.0.0.1,local.port={a},remote.type=inet,remote.host=127.0.0.1,remote.port={b}'
        s.qemu = f'-netdev dgram,id=n1,{d(puerto, puerto + 1)} -device {modelo},netdev=n1'
        s.red = ['qemu-system-x86_64', '-M', 'none', '-nodefaults', '-display', 'none', '-netdev', 'user,id=u', '-netdev', f'dgram,id=d,{d(puerto + 3, puerto + 2)}',
                 '-netdev', 'hubport,id=h1,hubid=0,netdev=u', '-netdev', 'hubport,id=h2,hubid=0,netdev=d']
    def __enter__(s):
        s.a, s.b = (socket.socket(socket.AF_INET, socket.SOCK_DGRAM) for _ in 'ab')
        for k, p in ((s.a, s.p + 1), (s.b, s.p + 2)): k.bind(('127.0.0.1', p)); k.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 << 20)
        s.q = subprocess.Popen(s.red, stdin=subprocess.DEVNULL); s.h = threading.Thread(target=s.mueve, daemon=True); s.h.start(); return s
    def __exit__(s, *_): s.vivo = False; s.h.join(2); s.q.terminate(); s.q.wait(5); s.a.close(); s.b.close()
    def mira(s, f, sale):
        """devuelve la trama (quiza cambiada) o None si se pierde"""
        c = s.cuenta; c['sale' if sale else 'entra'] += 1
        if len(f) < 34 or f[12:14] != b'\x08\0': return f
        largo = struct.unpack('!H', f[16:18])[0]; ih = (f[14] & 15) * 4; t = 14 + ih; tcp = f[23] == 6
        if s.mtu and sale and largo > s.mtu:   # solo lo que sale: la red de usuario de QEMU no haria caso del aviso
            c['grandes'] += 1
            if s.icmp: s.avisa(f, ih)
            return None
        if tcp and s.mss:
            dl = largo - ih - (f[t + 12] >> 4) * 4; puerto = struct.unpack('!H', f[t + 2:t + 4])[0]
            if sale: c['mayor'] = max(c['mayor'], dl)
            if sale and dl > s.mss: c['grandes'] += 1; return None
            if not sale and f[t + 13] & 18 == 18:   # SYN+ACK: el servidor anuncia su maximo
                c['syn'] += 1; g = bytearray(f[:14 + largo]); i, fin = t + 20, t + (f[t + 12] >> 4) * 4
                while i < fin and g[i]:
                    if g[i] == 1: i += 1; continue
                    if g[i] == 2: g[i + 2:i + 4] = struct.pack('!H', s.mss)
                    i += max(2, g[i + 1])
                g[t + 16:t + 18] = b'\0\0'; g[t + 16:t + 18] = struct.pack('!H', suma(bytes(g[t:]), suma_ps(g, ih))); f = bytes(g)
        if s.pierde and s.azar.random() * 100 < s.pierde: c['perdidos'] += 1; return None
        return f
    def avisa(s, f, ih):
        """ICMP 3/4: hace falta fragmentar; lo manda el router"""
        ic = bytearray(struct.pack('!BBHHH', 3, 4, 0, 0, s.mtu) + f[14:14 + ih + 8]); ic[2:4] = struct.pack('!H', suma(bytes(ic)))
        ip = bytearray(struct.pack('!BBHHHBBH', 0x45, 0, 20 + len(ic), 1, 0, 64, 1, 0) + bytes([10, 0, 2, 2]) + f[26:30]); ip[10:12] = struct.pack('!H', suma(bytes(ip)))
        s.pone(f[6:12] + f[0:6] + b'\x08\0' + bytes(ip) + bytes(ic), False)
    def pone(s, f, sale): s.n += 1; heapq.heappush(s.cola, (time.time() + (s.ms + s.azar.random() * s.baile) / 1000, s.n, sale, f))
    def mueve(s):
        s.cola, s.n = [], 0
        while s.vivo:
            esp = max(0, min(0.2, s.cola[0][0] - time.time())) if s.cola else 0.2
            for k in select.select([s.a, s.b], [], [], esp)[0]:
                f = k.recv(65536); sale = k is s.a; f = s.mira(f, sale)
                if f: s.pone(f, sale)
            while s.cola and s.cola[0][0] <= time.time():
                _, _, sale, f = heapq.heappop(s.cola)
                try: (s.b if sale else s.a).sendto(f, ('127.0.0.1', s.p + 3 if sale else s.p))
                except OSError: pass

def suma_ps(g, ih):
    n = len(g) - 14 - ih; x = bytes(g[26:34]) + struct.pack('!HH', 6, n); return sum(struct.unpack(f'!{len(x) // 2}H', x))

if __name__ == '__main__':
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); a.add_argument('puerto', type=int)
    for o in ('mss', 'mtu', 'ms', 'baile'): a.add_argument('--' + o, type=int, default=0)
    a.add_argument('--pierde', type=float, default=0); a.add_argument('--icmp', action='store_true'); v = vars(a.parse_args())
    with Cable(**v) as c:
        print('opciones de QEMU:', c.qemu, flush=True)
        try:
            while True: time.sleep(5); print(c.cuenta, flush=True)
        except KeyboardInterrupt: pass
