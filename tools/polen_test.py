#!/usr/bin/env python3
"""Polen: programas de Linux dentro de ZunzunOS, en QEMU.
  tools/polen_test.py CARPETA [capa|firefox|todo]
capa     con build/polen/PRUEBA.ZPK (tools/pruebas/polen/paquete.sh): las llamadas de Linux (prueba.c y prueba.py) y el sonido mezclado
firefox  con build/polen/FIREFOX.ZPK (tools/polen/firefox.sh): instalar, permiso de red, pagina de pruebas, teclado, pegar, descarga,
         sonido, cerrar, perfil guardado, volver a abrir desde el menu y apagar con Firefox abierto
Con MEM=8192 QX='-cpu SandyBridge' PUERTO=4868 delante se cambia la memoria, se anaden opciones de QEMU o se usa otro puerto.
Si falta un paquete esa parte se salta (necesitan Docker y red para hacerse)."""
import http.server, io, math, os, re, struct, subprocess, sys, threading, time, urllib.parse, wave
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imgfs
out = os.path.abspath(sys.argv[1]); que = sys.argv[2] if len(sys.argv) > 2 else 'todo'; os.makedirs(out, exist_ok=True); fallo = 0
def mal(t):
    global fallo; fallo = 1; print('FALLO: ' + t)
def disco(nombre, paquete, mb):
    d = os.path.join(out, 'd-' + nombre, 'POLEN'); os.makedirs(d, exist_ok=True); z = os.path.join(d, os.path.basename(paquete))
    if os.path.exists(z): os.unlink(z)
    os.link(paquete, z); img = os.path.join(out, nombre + '.img'); subprocess.run([sys.executable, '-I', 'tools/mkimage.py', 'build/boot.bin', 'build/BOOTX64.EFI', 'build/KERNEL.BIN', 'build/INITRD.BIN', 'docs/LEEME.TXT', img, '--disk-bytes', str(mb << 20), '--docs', d], check=True, stdout=subprocess.DEVNULL); os.truncate(img, mb << 20); return img
FAM = [['rescate', 'files', 'discos', 'papelera', 'restaurar', 'instalar', 'forense', 'clonar'], ['escritor', 'hoja', 'diapos', 'agenda', 'editor', 'calc', 'pdf'], ['browser', 'apps', 'correo', 'lumen', 'redlocal', 'navjs', 'jsconsola', 'nube', 'remoto', 'polen'], ['viewer', 'player', 'grabadora', 'paint', 'pantalla', 'video', 'radio'], ['snake', 'mines', 'blocks', 'enjambre'], ['config', 'impresoras', 'term', 'sysmon', 'acerca', 'alquimia', 'nectar']]
def M(b):
    f = [i for i, l in enumerate(FAM) if b in l][0]; L = FAM[f]; i = L.index(b); MH = 42 + 9 * 28 + 14; MY = 800 - 36 - MH - 2; h = len(L) * 28
    y0 = max(2, MH - 6 - h) if MH - 6 - h < 42 else min(42 + f * 28, MH - 6 - h); fy = MY + 42 + 28 * f + 14; ay = MY + y0 + 28 * i + 14
    return ['click:50,782', 'sleep:0.6', f'move:100,{fy}', 'sleep:0.5', f'move:245,{fy}', 'sleep:0.3', f'move:350,{ay}', 'sleep:0.3', f'click:350,{ay}']
INI = ['wait:escritorio listo', 'wait:vfs: /sys', 'sleep:1']; TERM = M('term') + ['sleep:1.5', 'click:400,300', 'sleep:0.3']
def vm(nombre, img, pasos, mem=os.environ.get('MEM', '2048'), timeout='400', son=None):
    d = os.path.join(out, nombre); q = ((f'-audiodev wav,id=w,path={son} -device AC97,audiodev=w ' if son else '') + os.environ.get('QX', '')).strip()
    r = subprocess.run([sys.executable, '-I', 'tools/vm.py', '--mode', 'bios', '--img', img, '--out', d, '--mem', mem, '--timeout', timeout, '--port', os.environ.get('PUERTO', '4668')] + (['--qemu=' + q] if q else []) + pasos, capture_output=True, text=True); open(os.path.join(d, 'vm.txt'), 'w').write(r.stdout + r.stderr)
    return r.returncode, open(os.path.join(d, 'serial-bios.log'), errors='replace').read()
def tonos(f, frecs):   # segundos en que suena cada frecuencia y en que suenan todas a la vez
    b = open(f, 'rb').read()[44:]; n = len(b) // 4; s = struct.unpack('<%dh' % (n * 2), b[:n * 4])[::2]; R = 44100; D = R // 4; c = {x: 0 for x in frecs}; j = 0
    for k in range(0, n - D, D):
        if max(s[k:k + D:16], default=0) < 50: continue
        v = []
        for x in frecs:
            re_ = im = 0.0; w = 2 * math.pi * x / R
            for i in range(0, 4410, 2): re_ += s[k + i] * math.cos(w * i); im += s[k + i] * math.sin(w * i)
            v.append(math.hypot(re_, im) / 1102 > 800)
        for x, y in zip(frecs, v): c[x] += y / 4
        j += all(v) / 4
    return c, j
P = 'build/polen/PRUEBA.ZPK'; F = 'build/polen/FIREFOX.ZPK'
if que in ('capa', 'todo'):
    if not os.path.exists(P): print('se salta la capa: falta ' + P + ' (tools/pruebas/polen/paquete.sh)')
    else:
        img = disco('capa', P, 400); son = os.path.join(out, 'capa.wav'); ordenes = ['/usr/bin/prueba-est', '/usr/bin/prueba-din', '/usr/bin/python3 /usr/bin/prueba.py', '/bin/sh /usr/bin/suena.sh']; s = INI + TERM
        for i, c in enumerate(ordenes): s += [f'type:polen --prueba /sys/DOCS/POLEN/PRUEBA.ZPK {c}\n', f'waitcount:(polen) termino|{i + 1}', 'sleep:0.5']
        rc, log = vm('r-capa', img, s, son=son, timeout='240'); ok = len(re.findall(r'\] OK ', log))
        for m in re.findall(r'\] (MAL [^\n]*)', log): mal('polen: ' + m)
        fin = re.findall(r'FIN (?:prueba|python): (\d+) bien, (\d+) mal', log)
        if rc or len(fin) != 3 or 'FIN sonido' not in log: mal(f'polen: la prueba de la capa no termino (vm={rc}, {len(fin)} de 3)')
        else: print(f'ok polen capa: {ok} comprobaciones bien')
        c, j = tonos(son, (440, 1000)) if os.path.exists(son) else ({440: 0, 1000: 0}, 0)
        print(f'ok polen sonido: dos programas a la vez durante {j:.1f} s') if c[440] >= 2.4 and c[1000] >= 2.4 and j >= 1 else mal(f'polen sonido: {c}, juntos {j}')
if que in ('firefox', 'todo'):
    if not os.path.exists(F): print('se salta Firefox: falta ' + F + ' (tools/polen/firefox.sh)')
    else:
        ANOTA = os.path.join(out, 'visto.txt'); open(ANOTA, 'w').close()
        class L(list):   # lo que cuenta la pagina; tambien a un archivo, para que vm.py pueda esperarlo
            def append(self, v): super().append(v); open(ANOTA, 'a').write(v + '\n')
        visto = L()
        def tono():
            b = io.BytesIO(); w = wave.open(b, 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(44100); w.writeframes(b''.join(struct.pack('<hh', *[int(9000 * math.sin(2 * math.pi * 700 * i / 44100))] * 2) for i in range(44100 * 3))); w.close(); return b.getvalue()
        TONO = tono(); pag = open('tools/pruebas/polen/pagina.html', 'rb').read()
        class H(http.server.BaseHTTPRequestHandler):
            def log_message(self, *a): pass
            def do_GET(self):
                p = urllib.parse.unquote(self.path); t = 'text/plain'
                if p == '/': b = pag; t = 'text/html'
                elif p.startswith('/r/'): visto.append(p[3:]); b = b'ok'
                elif p == '/hora': b = str(time.time()).encode()
                elif p == '/descarga': b = b'linea de prueba\n' * 40000; t = 'application/octet-stream'
                elif p == '/tono.wav': b = TONO; t = 'audio/wav'
                else: self.send_error(404); return
                try: self.send_response(200); self.send_header('Content-Type', t); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
                except OSError: pass
        sv = http.server.ThreadingHTTPServer(('127.0.0.1', 0), H); threading.Thread(target=sv.serve_forever, daemon=True).start(); url = f'10.0.2.2:{sv.server_port}/'; img = disco('firefox', F, 1200); son = os.path.join(out, 'firefox.wav')
        rc, log = vm('r-ff1', img, INI + ['shot:0'] + TERM + ['type:editor\n', 'sleep:2', 'type:copiado de zunzun.', 'sleep:0.5', 'key:ctrl-a', 'key:ctrl-c', 'sleep:0.5', 'key:alt-f4', 'sleep:1', 'shot:1-editor', 'key:ret', 'sleep:1', 'click:400,300', 'sleep:0.3',
            'type:polen /sys/DOCS/POLEN/FIREFOX.ZPK\n', 'sleep:2', 'shot:2-instalar', 'click:805,428', 'wait:polen: instalado', 'wait:guardia pregunta: zpk.firefox', 'wait:primera ventana', 'sleep:3', 'shot:3-permiso', 'click:590,470', 'sleep:5',
            'click:640,90', f'type:{url}\n', f'waitfile:{ANOTA}|LISTO', 'sleep:6', 'shot:4-pagina', 'click:200,150', 'sleep:0.5', 'type:hola <mundo>', 'key:alt_r-2', 'key:alt_r-3', 'sleep:0.3', 'type:.', 'sleep:1', 'key:ctrl-a', 'key:ctrl-v', 'sleep:2', 'wheel:-2', 'sleep:2',
            'click:60,210', 'sleep:8', 'key:esc', 'sleep:1', 'click:200,270', f'waitfile:{ANOTA}|SONIDO', 'sleep:1', 'shot:5-sonido', 'click:1266,14', 'waitcount:polen: datos guardados|1', 'wait:(polen) termino', 'sleep:1', 'shot:6-fin'], mem='3072', son=son, timeout='600')
        for m in [v for v in visto if v.startswith('MAL')]: mal('firefox: ' + m)
        oks = {v[3:] for v in visto if v.startswith('OK')}; print(f'ok firefox: {len(oks)} comprobaciones de la pagina') if len(oks) >= 8 else mal(f'firefox: la pagina solo dio {sorted(oks)} (vm={rc})')
        tx = [v[6:] for v in visto if v.startswith('TEXTO ')]; print('ok firefox: teclado y pegar') if 'hola <mundo>@#.' in tx and 'copiado de zunzun.' in tx else mal(f'firefox: teclado o pegar: {tx}')
        print('ok firefox: rueda') if 'RUEDA' in visto else mal('firefox: la rueda no llega')
        c, _ = tonos(son, (700,)) if os.path.exists(son) else ({700: 0}, 0); print(f'ok firefox: sonido {c[700]:.1f} s') if 'SONIDO' in visto and c[700] >= 1.5 else mal(f'firefox: sonido {c}')
        try: b = imgfs.get(img, 'DOCS/Descargas/BAJADO.TXT')
        except Exception as e: b = None
        print('ok firefox: descarga guardada') if b == b'linea de prueba\n' * 40000 else mal('firefox: la descarga no esta en DOCS/Descargas')
        visto.clear(); rc, log = vm('r-ff2', img, INI + M('polen') + ['wait:primera ventana', 'sleep:8', 'click:640,90', f'type:{url}\n', f'waitfile:{ANOTA}|LISTO|2', 'sleep:2', 'shot:1', 'click:50,782', 'sleep:1', 'click:100,741', 'sleep:2', 'key:ret', 'exit:60'], mem='3072', timeout='400')
        print('ok firefox: el perfil y el permiso siguen tras reiniciar') if 'VISITA 2' in visto and 'guardia pregunta' not in log else mal(f'firefox: perfil o permiso perdidos ({[v for v in visto if "VISITA" in v]})')
        print('ok firefox: se guarda al apagar el equipo') if 'apagado: cerrando Firefox' in log and 'polen: datos guardados' in log and not rc else mal(f'firefox: apagar con Firefox abierto (vm={rc})')
sys.exit(fallo)
