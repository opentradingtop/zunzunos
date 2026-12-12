# Programa de Linux (va en el disco de prueba): baja y sube datos y comprueba que llegan enteros. red.py DIRECCION MB_BAJAR MB_SUBIR
import hashlib, http.client, sys, time
def di(*a): print(*a, flush=True)
b, s = float(sys.argv[2]), float(sys.argv[3]); mal = 0
def pide(m, r, d=None):
    c = http.client.HTTPConnection(sys.argv[1], timeout=90); t = time.time(); c.request(m, r, d); q = c.getresponse(); x = q.read(); c.close(); return x, q.getheader('X-Suma'), time.time() - t
try:
    x, h, t = pide('GET', f'/baja/{int(b * 1048576)}'); ok = hashlib.sha1(x).hexdigest() == h; mal += not ok; di(f'RED baja {"bien" if ok else "MAL"} {len(x)} bytes {len(x) / 1048576 / t:.2f} MB/s')
    d = bytes((i * 7 + (i >> 8)) & 255 for i in range(int(s * 1048576))); x, h, t = pide('POST', '/sube', d); ok = x.decode() == hashlib.sha1(d).hexdigest(); mal += not ok; di(f'RED sube {"bien" if ok else "MAL"} {len(d)} bytes {len(d) / 1048576 / t:.2f} MB/s')
except Exception as e: mal += 1; di('RED MAL', type(e).__name__, e)
di('RED fin', 'bien' if not mal else 'MAL')
