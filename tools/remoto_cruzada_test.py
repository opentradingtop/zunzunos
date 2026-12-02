#!/usr/bin/env python3
"""Prueba cruzada del escritorio remoto: ZunzunOS (QEMU) <-> Debian 13 (Docker, X11 con Xvfb y PulseAudio).
 1) ZunzunOS controla Linux: el contenedor publica el puerto 7143 en el Mac y ZunzunOS (red de usuario de QEMU) llama a
    10.0.2.2; escribe en un xterm de Linux, recibe un texto copiado en Linux y oye un tono que suena en Linux.
 2) Linux controla ZunzunOS: QEMU reenvia el puerto 7243 del Mac al 7143 de ZunzunOS y el contenedor llama a
    host.docker.internal:7243; escribe en el Editor de ZunzunOS y lo guarda (se comprueba en su disco).
Uso: remoto_cruzada_test.py DIR_SALIDA"""
import math, os, re, shutil, struct, subprocess, sys, threading, time, wave
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imgfs, remoto_test_id as RID
out = os.path.abspath(sys.argv[1]); os.makedirs(out, exist_ok=True); SRC = os.getcwd(); IMG = 'zzremoto-debian'; BUILD = 'build/linux-' + ('arm64' if os.uname().machine == 'arm64' else 'amd64')
MH = 42 + 9 * 28 + 14; MY = 800 - 36 - MH - 2
FAM = [['rescate', 'files', 'discos', 'papelera', 'restaurar', 'instalar'], ['escritor', 'hoja', 'diapos', 'agenda', 'editor', 'calc', 'pdf'], ['browser', 'apps', 'correo', 'lumen', 'redlocal', 'navjs', 'jsconsola', 'nube', 'remoto'], ['viewer', 'player', 'grabadora', 'paint', 'pantalla', 'video', 'radio'], ['snake', 'mines', 'blocks', 'enjambre'], ['config', 'impresoras', 'term', 'sysmon', 'acerca', 'alquimia', 'nectar']]
def M(b):
    f = [i for i, l in enumerate(FAM) if b in l][0]; L = FAM[f]; i = L.index(b); y0 = max(42, min(42 + f * 28, MH - 6 - len(L) * 28)); fy = MY + 42 + 28 * f + 14; ay = MY + y0 + 28 * i + 14
    return ['click:50,782', 'sleep:0.6', f'move:100,{fy}', 'sleep:0.5', f'move:245,{fy}', 'sleep:0.3', f'move:350,{ay}', 'sleep:0.3', f'click:350,{ay}', 'sleep:2']
ok = True
def fail(m): global ok; print('FALLO:', m); ok = False
def run(*a, **k): return subprocess.run(a, capture_output=True, text=True, **k)
ENV = 'export DISPLAY=:1 XDG_RUNTIME_DIR=/tmp/run HOME=/root LANG=es_ES.UTF-8 ZZREMOTO_REGISTRO=/out/registro.txt; '
def ex(c, cmd, bg=False): return run('docker', 'exec', *(['-d'] if bg else []), c, 'sh', '-c', ENV + cmd)
def rd(p): return open(p, errors='replace').read() if os.path.exists(p) else ''
def wait_in(p, txt, to=60, what=''):
    t0 = time.time()
    while time.time() - t0 < to:
        if re.search(txt, rd(p)): print(f'ok {what}: {txt!r} ({time.time() - t0:.1f}s)'); return True
        time.sleep(0.3)
    fail(f'{what}: no aparecio {txt!r}'); return False
def container(c, ports):
    run('docker', 'rm', '-f', c); d = os.path.join(out, c); os.makedirs(d, exist_ok=True)
    for f in os.listdir(d): os.remove(os.path.join(d, f))
    r = run('docker', 'run', '-d', '--name', c, '--hostname', c, *ports, '-v', f'{SRC}:/src:ro', '-v', f'{d}:/out', IMG, 'sleep', 'infinity')
    if r.returncode: sys.exit(r.stderr)
    ex(c, 'mkdir -p /tmp/run && chmod 700 /tmp/run; (Xvfb :1 -screen 0 1280x800x24 -fbdir /out >/dev/null 2>&1 &); pulseaudio -D --exit-idle-time=-1 -n --load=module-native-protocol-unix --load="module-null-sink sink_name=nulo" 2>/dev/null; sleep 1.5; pactl set-default-sink nulo')
    return d
def vm(name, steps, img, net, port, res):
    q = (f'-device usb-ehci,id=e -device usb-kbd,bus=e.0 -device usb-tablet,bus=e.0 -drive if=none,id=st,format=raw,file={img} -device usb-storage,bus=e.0,drive=st,bootindex=0 '
         f'{net} -audiodev wav,id=au,path={os.path.join(out, name + "-sonido.wav")} -device intel-hda -device hda-output,audiodev=au')
    res[name] = subprocess.call(['python3', '-I', 'tools/vm.py', '--mode', 'bios', '--no-disk', '--abs', '--out', os.path.join(out, name), '--timeout', '120', '--port', str(port), '--qemu', q] + steps, stdout=open(os.path.join(out, name + '.txt'), 'w'))
def freq_of_wav(p, rate_hint=None):
    raw = open(p, 'rb').read(); ch = struct.unpack('<H', raw[22:24])[0]; rate = struct.unpack('<I', raw[24:28])[0]; d = raw[44:]; d = d[:len(d) // (2 * ch) * 2 * ch]
    a = struct.unpack('<%dh' % (len(d) // 2), d); L = a[0::ch]; win = rate // 10
    loud = [i for i in range(0, len(L) - win, win) if max(abs(x) for x in L[i:i + win]) > 2000]; secs = len(loud) / 10
    seg = L[loud[len(loud) // 2]:loud[len(loud) // 2] + rate // 4] if loud else []; z = sum(1 for k in range(1, len(seg)) if (seg[k - 1] < 0) != (seg[k] < 0)); return secs, (z / 2 / (len(seg) / rate) if seg else 0)
r = run('docker', 'run', '--rm', '-v', f'{SRC}:/src', '-w', '/src', IMG, 'make', '-s', '-f', 'linux/Makefile', f'O={BUILD}')
if r.returncode: print(r.stdout, r.stderr); sys.exit('no compila')
LOGIN = ['wait:escritorio listo', 'wait:HID puntero', 'wait:vfs: /sys', 'sleep:2', 'move:640,400', 'wait:sesion: escritorio']

# ---------- 1) ZunzunOS controla Linux ----------
print('== 1) ZunzunOS controla Linux')
dL = container('zzrL', ['-p', '7143:7143'])
priv, pub, ID, IDS, fija = RID.identity('prueba cruzada linux', 'PRUEBA2024')
mac = run('docker', 'exec', 'zzrL', 'cat', '/sys/class/net/eth0/address').stdout.strip().replace(':', '')
ex('zzrL', f'mkdir -p /root/.config/zzremoto && printf "ZZREMOTO1\\nprivada={priv.hex()}\\nfija={fija.hex()}\\n" > /root/.config/zzremoto/REMOTO-ID-{mac}.TXT')
ex('zzrL', "xterm -geometry 70x12+100+100 -e sh -c 'cat > /out/escrito.txt' >/dev/null 2>&1 &")
ex('zzrL', f'/src/{BUILD}/zzremoto --servicio > /out/salida.txt 2>&1', bg=True)
wait_in(os.path.join(dL, 'registro.txt'), f'remoto servicio listo: {IDS}', 20, 'Linux')
with wave.open(os.path.join(dL, 'tono.wav'), 'wb') as w:
    w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000); w.writeframes(b''.join(struct.pack('<hh', v, v) for v in (int(9000 * math.sin(2 * math.pi * 440 * i / 48000)) for i in range(48000 * 2))))
B = os.path.join(out, 'zz-b.img'); shutil.copy('build/zunzun.img', B); LB = os.path.join(out, 'zzb', 'serial-bios.log')
SB = LOGIN + ['wait:red: IP', 'sleep:1'] + M('remoto') + ['wait:remoto abierto', 'sleep:1', 'clicklog:remoto campo en (\\d+),(\\d+)', 'sleep:0.3', 'type:10.0.2.2\n',
      'wait:remoto visor: saludo con', 'sleep:1.5', 'type:prueba2024\n', 'wait:remoto visor: sesion con', 'wait:remoto visor: primer cuadro 1280x800', 'sleep:2', 'shot:b-sesion',
      'clicklog:remoto visor ventana .* normal \\(boton completa en (\\d+),(\\d+)\\)', 'wait:completa (boton', 'sleep:2', 'click:250,150', 'sleep:1', 'type:hola desde ZunzunOS\n', 'sleep:2', 'shot:b-escrito',
      f'waitfile:{os.path.join(dL, "registro.txt")}|remoto: fin de la prueba', 'sleep:1']
res = {}; t = threading.Thread(target=vm, args=('zzb', SB, B, '-nic user,model=e1000', 4741, res)); t.start()
if wait_in(LB, 'remoto visor: sesion con', 150, 'ZunzunOS'):
    wait_in(os.path.join(dL, 'escrito.txt'), 'hola desde ZunzunOS', 60, 'xterm de Linux')
    ex('zzrL', 'printf "copiado en Linux" | xclip -selection clipboard')
    wait_in(LB, 'portapapeles recibido texto 16 bytes: copiado en Linux', 20, 'ZunzunOS')
    ex('zzrL', 'paplay /out/tono.wav'); time.sleep(2)
open(os.path.join(dL, 'registro.txt'), 'a').write('[prueba] remoto: fin de la prueba\n'); t.join()
try:
    secs, fq = freq_of_wav(os.path.join(out, 'zzb-sonido.wav')); print('sonido de Linux en ZunzunOS: %.1f s con senal, %.0f Hz' % (secs, fq))
    if secs < 1 or abs(fq - 440) > 15: fail('el tono de Linux no se oye bien en ZunzunOS')
except Exception as e: fail(f'sonido de ZunzunOS: {e}')
run('docker', 'rm', '-f', 'zzrL')

# ---------- 2) Linux controla ZunzunOS ----------
print('== 2) Linux controla ZunzunOS')
privA, pubA, IDA, IDSA, fijaA = RID.identity('prueba cruzada zunzun', 'PRUEBA2024')
A = os.path.join(out, 'zz-a.img'); shutil.copy('build/zunzun.img', A); imgfs.put(A, {'ZUNZUN/AJUSTES.TXT': 'remoto_activo=1\n', 'ZUNZUN/REMOTO-ID-525400aa0001.TXT': f'ZZREMOTO1\nprivada={privA.hex()}\nfija={fijaA.hex()}\n'})
LA = os.path.join(out, 'zza', 'serial-bios.log'); dV = container('zzrV', [])
SA = LOGIN + ['wait:remoto servicio listo', 'wait:red: IP', 'sleep:1'] + M('editor') + ['sleep:2', 'wait:remoto: sesion con', f'waitfile:{os.path.join(dV, "registro.txt")}|remoto: fin de la prueba', 'sleep:2', 'shot:a-fin']
res2 = {}; t = threading.Thread(target=vm, args=('zza', SA, A, '-nic user,model=e1000,mac=52:54:00:aa:00:01,hostfwd=tcp::7243-:7143', 4742, res2)); t.start()
if wait_in(LA, f'remoto servicio listo: {IDSA}', 150, 'ZunzunOS') and wait_in(LA, 'proceso .*: /rd/bin/editor', 60, 'ZunzunOS'):
    time.sleep(3); ex('zzrV', f'/src/{BUILD}/zzremoto --ver host.docker.internal:7243 > /out/salida.txt 2>&1', bg=True)
    if wait_in(os.path.join(dV, 'registro.txt'), 'remoto visor: saludo con', 30, 'Linux'):
        time.sleep(1); ex('zzrV', 'w=$(xdotool search --name "Escritorio remoto" | tail -1); xdotool windowfocus --sync $w; xdotool type --delay 40 prueba2024; xdotool key Return')
    if wait_in(os.path.join(dV, 'registro.txt'), 'remoto visor: primer cuadro 1280x800', 30, 'Linux'):
        time.sleep(3); m = re.findall(r'imagen (\d+),(\d+) (\d+)x(\d+) de (\d+)x(\d+)', rd(os.path.join(dV, 'registro.txt'))); ix, iy, dw, dh, rw, rh = map(int, m[-1])
        tx, ty = ix + 400 * dw // rw, iy + 300 * dh // rh   # dentro del Editor de ZunzunOS
        ex('zzrV', f'xdotool mousemove {tx} {ty} sleep 0.5 click 1 sleep 1 type --delay 80 "hola desde Linux"; sleep 1; xdotool key ctrl+s; sleep 3; xdotool key Return; sleep 3')
        subprocess.call(['python3', '-I', 'tools/xwd2png.py', os.path.join(dV, 'Xvfb_screen0'), os.path.join(dV, 'v-fin.png')])
open(os.path.join(dV, 'registro.txt'), 'a').write('[prueba] remoto: fin de la prueba\n'); t.join(); run('docker', 'rm', '-f', 'zzrV')
d = imgfs.get(A, 'nota.txt')
if not d or b'hola desde Linux' not in d: fail(f'el Editor de ZunzunOS no guardo lo escrito desde Linux: {d[:60] if d else d}')
else: print('ok: ZunzunOS guardo lo escrito desde Linux:', d[:40])
for p in (LA, LB):
    for m in ('PANICO', 'fallo de pagina', 'excepcion'):
        if m in rd(p): fail(f'{p}: {m}')
print('escritorio remoto ZunzunOS <-> Linux: OK' if ok else 'escritorio remoto ZunzunOS <-> Linux: FALLO'); sys.exit(0 if ok else 1)
