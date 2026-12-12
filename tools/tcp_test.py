#!/usr/bin/env python3
"""TCP con redes como las de verdad (tools/cable.py), en QEMU: servidores que piden paquetes pequenos, routers que no dejan pasar los grandes
(avisando o en silencio), retrasos, desorden y perdidas.   tools/tcp_test.py CARPETA [caso...]
Necesita build/polen/PRUEBA.ZPK (tools/pruebas/polen/paquete.sh); sin el solo se hace la prueba del orden, que corre en este equipo."""
import hashlib, http.server, os, random, re, shutil, subprocess, sys, threading
AQUI = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, AQUI); from cable import Cable
out = os.path.abspath(sys.argv[1]); quiero = sys.argv[2:]; os.makedirs(out, exist_ok=True); fallo = 0
def mal(t):
    global fallo; fallo = 1; print('FALLO: ' + t, flush=True)
CASOS = {   # nombre: (cable, MB de bajada, MB de subida, que se comprueba del cable)
    'limpio': (dict(ms=10), 4, 2, lambda c: c['mayor'] == 0 and not c['grandes']),
    'servidor-pequeno': (dict(ms=10, mss=1400), 4, 2, lambda c: c['mayor'] == 1400 and not c['grandes']),
    'router-avisa': (dict(ms=10, mtu=1400, icmp=True), 1, 2, lambda c: 0 < c['grandes'] < 200),
    'router-calla': (dict(ms=10, mtu=1400), 1, 2, lambda c: 0 < c['grandes'] < 400),
    'desorden': (dict(ms=10, baile=12), 4, 1, lambda c: True),
    'perdidas': (dict(ms=10, baile=4, pierde=1), 2, 1, lambda c: c['perdidos'] > 10)}
if not quiero and 'static void tcp_guarda(' in (s := open('kernel/net.c', encoding='utf8').read()):
    i = s.index('static void tcp_guarda('); d = os.path.join(out, 'orden'); os.makedirs(d, exist_ok=True); open(d + '/orden.h', 'w').write(s[i:s.index('\n}\n', i) + 3])
    r = subprocess.run(['clang', '-O1', '-g', '-fsanitize=address,undefined', '-I' + d, '-o', d + '/orden', AQUI + '/pruebas/tcp/orden.c'], capture_output=True, text=True); r = r if r.returncode else subprocess.run([d + '/orden'], capture_output=True, text=True)
    print(r.stdout.strip(), flush=True) if not r.returncode else mal('tcp orden: ' + (r.stdout + r.stderr)[-400:])
P = 'build/polen/PRUEBA.ZPK'
if not os.path.exists(P): print('se saltan las redes: falta ' + P); sys.exit(fallo)
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *a): pass
    def da(self, b, h=''): self.send_response(200); self.send_header('X-Suma', h); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_GET(self): b = random.Random(7).randbytes(int(self.path.rsplit('/', 1)[1])); self.da(b, hashlib.sha1(b).hexdigest())
    def do_POST(self): self.da(hashlib.sha1(self.rfile.read(int(self.headers['Content-Length']))).hexdigest().encode())
sv = http.server.ThreadingHTTPServer(('127.0.0.1', 0), H); sv.handle_error = lambda *a: None; threading.Thread(target=sv.serve_forever, daemon=True).start()
src = open(AQUI + '/polen_test.py', encoding='utf8').read(); ns = {}; exec(src[src.index('FAM = '):src.index('def vm(')], ns)
d = os.path.join(out, 'docs', 'POLEN'); shutil.rmtree(d, ignore_errors=True); os.makedirs(d); shutil.copy(P, d); shutil.copy(AQUI + '/pruebas/tcp/red.py', d + '/RED.PY'); img = os.path.join(out, 'red.img')
subprocess.run([sys.executable, '-I', 'tools/mkimage.py', 'build/boot.bin', 'build/BOOTX64.EFI', 'build/KERNEL.BIN', 'build/INITRD.BIN', 'docs/LEEME.TXT', img, '--disk-bytes', str(400 << 20), '--docs', d], check=True, stdout=subprocess.DEVNULL); os.truncate(img, 400 << 20)
for n, (op, b, s, mira) in CASOS.items():
    if quiero and n not in quiero: continue
    with Cable(5300, **op) as c:
        o = os.path.join(out, n); r = subprocess.run([sys.executable, '-I', 'tools/vm.py', '--mode', 'bios', '--img', img, '--out', o, '--mem', '2048', '--timeout', '400', '--port', '4878', '--qemu=' + c.qemu] + ns['INI'] + ['wait:red: IP'] + ns['TERM'] + [f'type:polen --prueba /sys/DOCS/POLEN/PRUEBA.ZPK /usr/bin/python3 /zunzun/sys/DOCS/POLEN/RED.PY 10.0.2.2:{sv.server_port} {b} {s}\n', 'wait:(polen) termino', 'sleep:0.5'], capture_output=True, text=True)
        t = open(o + '/serial-bios.log', errors='replace').read(); v = re.findall(r'RED (baja|sube) bien \d+ bytes ([\d.]+) MB/s', t); dijo = re.findall(r'RED [^\n]*', t); bien = 'RED fin bien' in t and len(v) == 2
        print(f'ok tcp {n}: ' + ', '.join(f'{a} {x} MB/s' for a, x in v) + f' {c.cuenta}', flush=True) if bien and (mira(c.cuenta) or quiero) else mal(f'tcp {n}: vm={r.returncode} {dijo} {c.cuenta}')
sys.exit(fallo)
