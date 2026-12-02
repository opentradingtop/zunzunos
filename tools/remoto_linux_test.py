#!/usr/bin/env python3
"""Prueba del escritorio remoto para Linux (zzremoto) con dos Debian 13 en Docker (imagen zzremoto-debian de linux/Dockerfile),
unidos por una red de Docker: cada uno con su X virtual (Xvfb), PulseAudio con una salida nula y sin gestor de ventanas.
A se deja controlar (servicio, contrasena fija PRUEBA2024) y tiene un xterm que guarda lo que se teclea; B se conecta por
su numero (descubrimiento por difusion en la red), escribe la contrasena con xdotool y comprueba:
  - teclado y raton: lo que teclea B llega al xterm de A;
  - portapapeles de texto en los dos sentidos (xclip);
  - archivos: un archivo copiado en A como lo copia un gestor de archivos (x-special/gnome-copied-files) aparece en el
    portapapeles de B con el mismo contenido;
  - sonido: un tono de 440 Hz que suena en A se oye en B (se graba su salida nula).
Opcionalmente ZUNZUN=1 anade la prueba cruzada con ZunzunOS en QEMU (ver remoto_cruzada_test.py).
Uso: remoto_linux_test.py DIR_SALIDA"""
import hashlib, math, os, re, struct, subprocess, sys, time, wave, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import remoto_test_id as RID
out = os.path.abspath(sys.argv[1]); os.makedirs(out, exist_ok=True); SRC = os.getcwd(); IMG = 'zzremoto-debian'; NET = 'zzr-prueba'; BUILD = 'build/linux-' + ('arm64' if os.uname().machine == 'arm64' else 'amd64')
ok = True
def run(*a, **k): return subprocess.run(a, capture_output=True, text=True, **k)
def ex(c, cmd, bg=False): return run('docker', 'exec', *(['-d'] if bg else []), c, 'sh', '-c', ENV + cmd)
ENV = 'export DISPLAY=:1 XDG_RUNTIME_DIR=/tmp/run HOME=/root LANG=es_ES.UTF-8 ZZREMOTO_REGISTRO=/out/registro.txt; '
def fail(m): global ok; print('FALLO:', m); ok = False
def log(c, f='registro.txt'): p = os.path.join(out, c, f); return open(p, errors='replace').read() if os.path.exists(p) else ''
def wait_log(c, txt, to=30, f='registro.txt'):
    t0 = time.time()
    while time.time() - t0 < to:
        if re.search(txt, log(c, f)): print(f'ok {c}: {txt!r} ({time.time() - t0:.1f}s)'); return True
        time.sleep(0.3)
    fail(f'{c}: no aparecio {txt!r}'); return False
def kill_viewers(c): ex(c, 'for p in /proc/[0-9]*; do tr "\\0" " " < $p/cmdline 2>/dev/null | grep -q -- "zzremot[o] --ver" && kill ${p#/proc/}; done; true')
def shot(c, name): p = os.path.join(out, c, 'Xvfb_screen0'); subprocess.call(['python3', '-I', 'tools/xwd2png.py', p, os.path.join(out, c, name + '.png')])
r = run('docker', 'run', '--rm', '-v', f'{SRC}:/src', '-w', '/src', IMG, 'make', '-s', '-f', 'linux/Makefile', f'O={BUILD}')
if r.returncode: print(r.stdout, r.stderr); sys.exit('no compila')
run('docker', 'network', 'create', NET)
MAC = {'zzrA': '02:42:0a:00:00:0a', 'zzrB': '02:42:0a:00:00:0b'}
for c, mac in MAC.items():
    run('docker', 'rm', '-f', c); os.makedirs(os.path.join(out, c), exist_ok=True)
    for f in os.listdir(os.path.join(out, c)): os.remove(os.path.join(out, c, f))
    r = run('docker', 'run', '-d', '--name', c, '--hostname', c, '--network', NET, '--mac-address', mac, '-v', f'{SRC}:/src:ro', '-v', f'{os.path.join(out, c)}:/out', IMG, 'sleep', 'infinity')
    if r.returncode: sys.exit(r.stderr)
    ex(c, 'mkdir -p /tmp/run && chmod 700 /tmp/run; (Xvfb :1 -screen 0 1280x800x24 -fbdir /out >/dev/null 2>&1 &); pulseaudio -D --exit-idle-time=-1 -n --load=module-native-protocol-unix --load="module-null-sink sink_name=nulo" 2>/dev/null; sleep 1.5; pactl set-default-sink nulo')
# identidad de A con la contrasena fija
priv, pub, ID, IDS, fija = RID.identity('prueba remoto linux A', 'PRUEBA2024')
ex('zzrA', f'mkdir -p /root/.config/zzremoto && printf "ZZREMOTO1\\nprivada={priv.hex()}\\nfija={fija.hex()}\\n" > /root/.config/zzremoto/REMOTO-ID-02420a00000a.TXT')
ex('zzrA', "xterm -geometry 70x12+100+100 -e sh -c 'cat > /out/escrito.txt' >/dev/null 2>&1 &", bg=False)
ex('zzrA', f'/src/{BUILD}/zzremoto --servicio > /out/salida.txt 2>&1', bg=True)
wait_log('zzrA', f'remoto servicio listo: {IDS}')
ex('zzrB', f'/src/{BUILD}/zzremoto --ver {ID} > /out/salida.txt 2>&1', bg=True)
if wait_log('zzrB', 'remoto visor: saludo con', 20):
    time.sleep(1); shot('zzrB', 'b-clave')
    ex('zzrB', 'w=$(xdotool search --name "Escritorio remoto" | tail -1); xdotool windowfocus --sync $w; xdotool type --delay 40 prueba2024; xdotool key Return')
if wait_log('zzrB', 'remoto visor: sesion con', 20) and wait_log('zzrB', 'primer cuadro 1280x800', 20):
    time.sleep(2); shot('zzrB', 'b-sesion')
    m = re.findall(r'imagen (\d+),(\d+) (\d+)x(\d+) de (\d+)x(\d+)', log('zzrB')); ix, iy, dw, dh, rw, rh = map(int, m[-1])
    tx, ty = ix + 200 * dw // rw, iy + 150 * dh // rh   # dentro del xterm de A (en 100,100)
    ex('zzrB', f'xdotool mousemove {tx} {ty} sleep 0.5 click 1 sleep 0.5 type --delay 60 "hola desde B linux"; xdotool key Return')
    t0 = time.time()
    while time.time() - t0 < 15 and 'hola desde B linux' not in (open(os.path.join(out, 'zzrA', 'escrito.txt'), errors='replace').read() if os.path.exists(os.path.join(out, 'zzrA', 'escrito.txt')) else ''): time.sleep(0.5)
    e = open(os.path.join(out, 'zzrA', 'escrito.txt'), errors='replace').read() if os.path.exists(os.path.join(out, 'zzrA', 'escrito.txt')) else ''
    if 'hola desde B linux' in e: print('ok teclado: el xterm de A recibio', repr(e.strip()))
    else: fail(f'el xterm de A no recibio lo tecleado en B: {e!r}')
    shot('zzrB', 'b-escrito'); shot('zzrA', 'a-escrito')
    # portapapeles de texto: A -> B y B -> A
    ex('zzrA', 'printf "texto de A" | xclip -selection clipboard')
    if wait_log('zzrB', 'portapapeles recibido texto 10 bytes: texto de A', 10):
        r = ex('zzrB', 'xclip -o -selection clipboard'); print('   xclip en B:', repr(r.stdout))
        if r.stdout != 'texto de A': fail('xclip en B no da el texto de A')
    ex('zzrB', 'printf "texto de B" | xclip -selection clipboard')
    if wait_log('zzrA', 'portapapeles recibido texto 10 bytes: texto de B', 10):
        r = ex('zzrA', 'xclip -o -selection clipboard'); print('   xclip en A:', repr(r.stdout))
        if r.stdout != 'texto de B': fail('xclip en A no da el texto de B')
    # archivos: copiados en A como un gestor de archivos; en B salen en el portapapeles
    DA = bytes((i * 13 + (i >> 8)) & 255 for i in range(500000)); open(os.path.join(out, 'zzrA', 'desde-a.bin'), 'wb').write(DA)
    ex('zzrA', 'printf "copy\\nfile:///out/desde-a.bin" | xclip -selection clipboard -t x-special/gnome-copied-files')
    if wait_log('zzrB', r'remoto: archivo desde-a\.bin \d+ bytes', 20) and wait_log('zzrB', 'remoto visor: recibidos 1 archivos', 10):
        time.sleep(0.5); r = ex('zzrB', 'xclip -o -selection clipboard -t x-special/gnome-copied-files'); print('   gnome-copied-files en B:', repr(r.stdout))
        m = re.search(r'file://(\S+)', r.stdout); p = m.group(1) if m else ''
        r2 = ex('zzrB', f'sha256sum "{p}"') if p else None
        if not p or not r2 or hashlib.sha256(DA).hexdigest() not in r2.stdout: fail('el archivo pegable en B no es igual al de A')
        else: print('ok archivos: el archivo de A esta en el portapapeles de B y es identico')
        r = ex('zzrB', 'xclip -o -selection clipboard -t text/uri-list'); print('   text/uri-list en B:', repr(r.stdout[:80]))
    # sonido: tono de 440 Hz en A, grabado en la salida de B
    with wave.open(os.path.join(out, 'zzrA', 'tono.wav'), 'wb') as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000); w.writeframes(b''.join(struct.pack('<hh', v, v) for v in (int(9000 * math.sin(2 * math.pi * 440 * i / 48000)) for i in range(48000 * 2))))
    ex('zzrB', 'parec -d nulo.monitor --format=s16le --rate=48000 --channels=2 > /out/grabado.raw', bg=True); time.sleep(1)
    ex('zzrA', 'paplay /out/tono.wav'); time.sleep(3); ex('zzrB', 'pkill parec'); time.sleep(0.5)
    try:
        d = open(os.path.join(out, 'zzrB', 'grabado.raw'), 'rb').read(); rate = 48000
        a = struct.unpack('<%dh' % (len(d) // 2), d[:len(d) // 4 * 4]); L = a[0::2]; win = rate // 10
        loud = [i for i in range(0, len(L) - win, win) if max(abs(x) for x in L[i:i + win]) > 2000]; secs = len(loud) / 10
        seg = L[loud[len(loud) // 2]:loud[len(loud) // 2] + rate // 4] if loud else []; z = sum(1 for k in range(1, len(seg)) if (seg[k - 1] < 0) != (seg[k] < 0)); fq = z / 2 / (len(seg) / rate) if seg else 0
        print('sonido en B: %.1f s con senal, %.0f Hz' % (secs, fq))
        if secs < 1 or abs(fq - 440) > 15: fail('el tono de A no se oye bien en B')
    except Exception as ex_: fail(f'no se pudo leer lo grabado en B: {ex_}')
    shot('zzrB', 'b-fin')
# ---- contrasena equivocada y "Pedir permiso" (aceptado en A) ----
kill_viewers('zzrB'); wait_log('zzrA', 'remoto: fin de la sesion', 15); time.sleep(1)
r = ex('zzrB', 'cat /root/.config/zzremoto/REMOTO-EQUIPOS.TXT'); print('   B recuerda:', r.stdout.split('|')[2:3], 'con clave' if len(r.stdout.split('|')) > 4 and len(r.stdout.split('|')[4].strip()) == 64 else 'sin clave')
ex('zzrB', 'rm -f /root/.config/zzremoto/REMOTO-EQUIPOS.TXT')   # sin la contrasena recordada: la pide
def viewer_window(c): return "w=$(xdotool search --name 'Escritorio remoto' | tail -1)"
ex('zzrB', f'ZZREMOTO_REGISTRO=/out/visor2.txt /src/{BUILD}/zzremoto --ver {ID} >> /out/salida.txt 2>&1', bg=True)
if wait_log('zzrB', 'saludo con', 20, 'visor2.txt'):
    time.sleep(1); ex('zzrB', viewer_window('zzrB') + '; xdotool windowfocus --sync $w; xdotool type --delay 40 malmal; xdotool key Return')
    wait_log('zzrA', 'remoto: contrasena incorrecta', 10); wait_log('zzrB', 'remoto visor: contrasena incorrecta', 10, 'visor2.txt'); time.sleep(1); shot('zzrB', 'b-mal')
    ex('zzrB', viewer_window('zzrB') + '; xdotool mousemove --window $w 245 219 click 1')   # "Pedir permiso"
    if wait_log('zzrA', 'remoto: pide permiso', 10):
        time.sleep(1.5); shot('zzrA', 'a-pregunta'); ex('zzrA', viewer_window('zzrA') + '; xdotool mousemove --window $w 385 121 click 1')   # "Aceptar" (460x150)
        wait_log('zzrB', 'sesion con', 15, 'visor2.txt')
kill_viewers('zzrB'); time.sleep(1)
# ---- por el rele (tools/zred-rele.py): B en otra red de Docker, sin poder ver a A; el rele esta en las dos ----
run('docker', 'network', 'create', 'zzr-otra'); run('docker', 'rm', '-f', 'zzrR')
run('docker', 'run', '-d', '--name', 'zzrR', '--hostname', 'zzrR', '--network', NET, '-v', f'{SRC}:/src:ro', IMG, 'python3', '/src/tools/zred-rele.py', '--puerto', '7142')
run('docker', 'network', 'connect', 'zzr-otra', 'zzrR'); run('docker', 'network', 'disconnect', NET, 'zzrB'); run('docker', 'network', 'connect', 'zzr-otra', 'zzrB')
for c in ('zzrA', 'zzrB'): ex(c, 'mkdir -p /root/.config/zzremoto && echo "remoto_rele=zzrR:7142" > /root/.config/zzremoto/AJUSTES.TXT')
ex('zzrB', 'rm -f /root/.config/zzremoto/REMOTO-EQUIPOS.TXT')
time.sleep(25)   # el servicio de A mira el rele cada segundo y vuelve a probar a los 20 s si fallo
ex('zzrB', f'ZZREMOTO_REGISTRO=/out/visor3.txt /src/{BUILD}/zzremoto --ver {ID} >> /out/salida.txt 2>&1', bg=True)
if wait_log('zzrB', 'remoto visor: por el rele', 25, 'visor3.txt') and wait_log('zzrB', 'saludo con', 10, 'visor3.txt'):
    time.sleep(1); ex('zzrB', viewer_window('zzrB') + '; xdotool windowfocus --sync $w; xdotool type --delay 40 prueba2024; xdotool key Return')
    wait_log('zzrB', 'sesion con', 15, 'visor3.txt'); wait_log('zzrA', 'conexion de .* por el rele', 5); time.sleep(2); shot('zzrB', 'b-rele')
kill_viewers('zzrB'); time.sleep(1)
# ---- 2.15: ventana principal (direccion local, estado del rele), ventana del rele con "Probar" y mensaje de error claro ----
ex('zzrA', f'ZZREMOTO_REGISTRO=/out/ventana.txt /src/{BUILD}/zzremoto >> /out/salida.txt 2>&1', bg=True)
if wait_log('zzrA', 'remoto abierto', 10, 'ventana.txt'):
    time.sleep(2.5); shot('zzrA', 'a-ventana')
    m = re.findall(r'rele en (\d+),(\d+)', log('zzrA', 'ventana.txt'))
    ex('zzrA', f'xdotool mousemove {m[-1][0]} {m[-1][1]} click 1'); time.sleep(1.5)
    ex('zzrA', "w=$(xdotool search --name '^Rel' | tail -1); xdotool mousemove --window $w 75 439 click 1")   # Probar (ventana de 680x470)
    if wait_log('zzrA', 'rele probado zzrR:7142: 0', 10, 'ventana.txt'): time.sleep(0.5); shot('zzrA', 'a-rele')
    ex('zzrA', "w=$(xdotool search --name '^Rel' | tail -1); xdotool windowfocus --sync $w; xdotool key Escape")
ex('zzrB', f'ZZREMOTO_REGISTRO=/out/visor4.txt /src/{BUILD}/zzremoto --ver 111111111 >> /out/salida.txt 2>&1', bg=True)
if wait_log('zzrB', 'Ningún equipo de la red local contesta con el número 111 111 111', 20, 'visor4.txt') and wait_log('zzrB', r'rele zzrR:7142: -3', 2, 'visor4.txt'): time.sleep(1); shot('zzrB', 'b-error')
for c in MAC:
    for m in ('violacion de segmento', 'Segmentation', 'core dumped'):
        if m in open(os.path.join(out, c, 'salida.txt'), errors='replace').read(): fail(f'{c}: {m}')
if os.environ.get('DEJAR') != '1':
    for c in list(MAC) + ['zzrR']: run('docker', 'rm', '-f', c)
print('escritorio remoto en Linux: OK' if ok else 'escritorio remoto en Linux: FALLO'); sys.exit(0 if ok else 1)
