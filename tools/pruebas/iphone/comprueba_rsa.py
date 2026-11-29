# Comprueba con openssl la clave y las firmas que deja t_rsa: openssl pkey -check y openssl dgst -verify (PKCS#1 y PSS)
import sys, subprocess, os
D = sys.argv[1]; OSSL = sys.argv[2]
v = dict(l.strip().split('=', 1) for l in open(os.path.join(D, 'clave.txt')))
def ln(n): return bytes([n]) if n < 128 else (lambda b: bytes([0x80 | len(b)]) + b)(n.to_bytes((n.bit_length() + 7) // 8, 'big'))
def integer(x): b = x.to_bytes(max(1, (x.bit_length() + 8) // 8), 'big'); return b'\x02' + ln(len(b)) + b
def seq(*p): b = b''.join(p); return b'\x30' + ln(len(b)) + b
I = {k: int(x, 16) for k, x in v.items() if k in ('n', 'd', 'p', 'q', 'dp', 'dq', 'qi')}
priv = seq(integer(0), integer(I['n']), integer(65537), integer(I['d']), integer(I['p']), integer(I['q']), integer(I['dp']), integer(I['dq']), integer(I['qi']))
open(os.path.join(D, 'priv.der'), 'wb').write(priv)
ok = True
def run(*a, inp=None):
    p = subprocess.run([OSSL, *a], capture_output=True, input=inp); return p.returncode, (p.stdout + p.stderr).decode(errors='replace').strip()
r, o = run('pkey', '-inform', 'DER', '-in', os.path.join(D, 'priv.der'), '-check', '-noout'); print('openssl pkey -check:', 'ok' if r == 0 and 'valid' in o.lower() else 'FALLO ' + o); ok &= r == 0
run('pkey', '-inform', 'DER', '-in', os.path.join(D, 'priv.der'), '-pubout', '-out', os.path.join(D, 'pub.pem'))
open(os.path.join(D, 'msg'), 'wb').write(b'ZunzunOS empareja el iPhone')
for name, extra in (('pkcs1', []), ('pss', ['-sigopt', 'rsa_padding_mode:pss', '-sigopt', 'rsa_pss_saltlen:32'])):
    open(os.path.join(D, name + '.sig'), 'wb').write(bytes.fromhex(v[name]))
    r, o = run('dgst', '-sha256', '-verify', os.path.join(D, 'pub.pem'), *extra, '-signature', os.path.join(D, name + '.sig'), os.path.join(D, 'msg'))
    print('openssl verifica la firma', name + ':', 'ok' if r == 0 else 'FALLO ' + o); ok &= r == 0
# y al reves: openssl firma, nuestra clave privada es la misma -> la firma PKCS#1 es determinista: debe coincidir
r, o = run('dgst', '-sha256', '-sign', os.path.join(D, 'priv.der'), '-keyform', 'DER', '-out', os.path.join(D, 'ossl.sig'), os.path.join(D, 'msg'))
same = open(os.path.join(D, 'ossl.sig'), 'rb').read() == bytes.fromhex(v['pkcs1']); print('firma PKCS#1 igual a la de openssl:', 'ok' if same else 'FALLO'); ok &= same
sys.exit(0 if ok else 1)
