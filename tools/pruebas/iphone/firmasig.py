# Separa un certificado PEM en lo firmado (TBS) y la firma, para comprobarla con openssl dgst. Uso: firmasig.py CERT.pem SALIDA
import sys, base64
pem = open(sys.argv[1]).read(); der = base64.b64decode(''.join(l for l in pem.splitlines() if not l.startswith('-----')))
def tlv(b, i):
    l = b[i + 1]; h = 2
    if l & 0x80: k = l & 0x7f; l = int.from_bytes(b[i + 2:i + 2 + k], 'big'); h = 2 + k
    return i + h, l
c, _ = tlv(der, 0); t0 = c; tc, tl = tlv(der, t0); tbs = der[t0:tc + tl]
a0 = tc + tl; ac, al = tlv(der, a0); s0 = ac + al; sc, sl = tlv(der, s0); sig = der[sc + 1:sc + sl]
open(sys.argv[2] + '.tbs', 'wb').write(tbs); open(sys.argv[2] + '.sig', 'wb').write(sig)
