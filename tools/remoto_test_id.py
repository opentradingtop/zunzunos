"""Identidad de prueba para el escritorio remoto: X25519 (RFC 7748), numero de 9 cifras y clave de la contrasena fija,
igual que user/apps/remoto/noise.c. Lo usan remoto_test.py, remoto_linux_test.py y remoto_cruzada_test.py."""
import hashlib
P = 2 ** 255 - 19
def x25519(k, u):
    k = bytearray(k); k[0] &= 248; k[31] &= 127; k[31] |= 64; k = int.from_bytes(k, 'little'); u = int.from_bytes(u, 'little') & ((1 << 255) - 1)
    x1, x2, z2, x3, z3, sw = u, 1, 0, u, 1, 0
    for t in reversed(range(255)):
        kt = (k >> t) & 1; sw ^= kt
        if sw: x2, x3, z2, z3 = x3, x2, z3, z2
        sw = kt; A = x2 + z2; AA = A * A; B = x2 - z2; BB = B * B; E = AA - BB; C = x3 + z3; D = x3 - z3; DA = D * A; CB = C * B
        x3 = (DA + CB) ** 2 % P; z3 = x1 * (DA - CB) ** 2 % P; x2 = AA * BB % P; z2 = E * (AA + 121665 * E) % P
    if sw: x2, z2 = x3, z3
    return (x2 * pow(z2, P - 2, P) % P).to_bytes(32, 'little')
def identity(seed, password):
    priv = hashlib.sha256(seed.encode()).digest(); pub = x25519(priv, (9).to_bytes(32, 'little'))
    n = int.from_bytes(hashlib.sha256(b'zzremoto id' + pub).digest()[:8], 'big') % 900000000 + 100000000
    return priv, pub, n, f'{n // 1000000:03d} {n // 1000 % 1000:03d} {n % 1000:03d}', hashlib.pbkdf2_hmac('sha256', password.upper().encode(), pub, 20000, 32)
