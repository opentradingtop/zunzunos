#!/usr/bin/env python3
"""Prueba del Escritorio remoto con dos equipos en QEMU unidos por un cable virtual (direccion local 169.254):
A se deja controlar (servicio activado, contrasena fija PRUEBA2024 puesta en su identidad) y tiene el Editor abierto;
B abre Escritorio remoto, escribe el numero de A, la contrasena, pasa a pantalla completa y, desde ahi: escribe en el
Editor de A y lo guarda; lo copia (portapapeles de A a B); abre en A el Terminal, toca un tono de 440 Hz (se tiene que
oir en B) y abre Archivos en Documentos, lo selecciona todo y lo copia (los archivos pasan a B); manda a A un archivo
con "Enviar archivos..." (queda en Documentos/Recibidos de A); sale de pantalla completa y copia un texto en su
propia ventana (portapapeles de B a A). Al final se comprueban los archivos en los discos y el sonido grabado en B.
Uso: remoto_test.py DIR_SALIDA"""
import hashlib, os, re, shutil, struct, subprocess, sys, threading, time, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imgfs
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
if os.path.exists(os.path.join(out, 'fin-b.txt')): os.remove(os.path.join(out, 'fin-b.txt'))
MH = 42 + 9 * 28 + 14; MY = 800 - 36 - MH - 2
FAM = [['rescate', 'files', 'discos', 'papelera', 'restaurar', 'instalar'], ['escritor', 'hoja', 'diapos', 'agenda', 'editor', 'calc', 'pdf'], ['browser', 'apps', 'correo', 'lumen', 'redlocal', 'navjs', 'jsconsola', 'nube', 'remoto'], ['viewer', 'player', 'grabadora', 'paint', 'pantalla', 'video', 'radio'], ['snake', 'mines', 'blocks', 'enjambre'], ['config', 'impresoras', 'term', 'sysmon', 'acerca', 'alquimia', 'nectar']]
def M(b):
    f = [i for i, l in enumerate(FAM) if b in l][0]; L = FAM[f]; i = L.index(b); y0 = max(42, min(42 + f * 28, MH - 6 - len(L) * 28)); fy = MY + 42 + 28 * f + 14; ay = MY + y0 + 28 * i + 14
    return ['click:50,782', 'sleep:0.6', f'move:100,{fy}', 'sleep:0.5', f'move:245,{fy}', 'sleep:0.3', f'move:350,{ay}', 'sleep:0.3', f'click:350,{ay}', 'sleep:2']
import remoto_test_id as RID
PRIV, PUB, ID, IDS, FIJA = RID.identity('prueba remoto A', 'PRUEBA2024')
def stick(name, files):
    p = os.path.join(out, name); shutil.copy('build/zunzun.img', p); imgfs.put(p, files); return p
DA = bytes((i * 7 + (i >> 9)) & 255 for i in range(300000)); DB = hashlib.sha256(b'b').digest() * 6250
A = stick('a.img', {'ZUNZUN/AJUSTES.TXT': 'remoto_activo=1\n', 'ZUNZUN/REMOTO-ID-525400aa0001.TXT': f'ZZREMOTO1\nprivada={PRIV.hex()}\nfija={FIJA.hex()}\n', 'DOCS/desde-a.bin': DA})
B = stick('b.img', {'DOCS/desde-b.bin': DB})
SND = os.path.abspath(os.path.join(out, 'sonido-b.wav'))
def q(img, mac, net, snd): return (f'-device usb-ehci,id=e -device usb-kbd,bus=e.0 -device usb-tablet,bus=e.0 -drive if=none,id=st,format=raw,file={img} -device usb-storage,bus=e.0,drive=st,bootindex=0 '
                              f'-netdev socket,id=n1,{net} -device e1000,netdev=n1,mac={mac} -audiodev {snd},id=au -device intel-hda -device hda-output,audiodev=au')
LA, LB = os.path.join(out, 'a', 'serial-bios.log'), os.path.join(out, 'b', 'serial-bios.log')
LOGIN = ['wait:escritorio listo', 'wait:HID puntero', 'wait:vfs: /sys', 'sleep:2', 'move:640,400', 'wait:sesion: escritorio']
SA = LOGIN + ['wait:remoto servicio listo', 'wait:sin DHCP, direccion local', 'sleep:1'] + M('editor') + ['sleep:2', 'shot:a-editor',
     'wait:remoto: sesion con', 'sleep:2', 'shot:a-sesion', 'waitfile:' + os.path.join(out, 'fin-b.txt') + '|fin', 'sleep:3', 'shot:a-fin']
SB = LOGIN + ['wait:sin DHCP, direccion local', 'sleep:2'] + M('remoto') + ['wait:remoto abierto', 'sleep:1.5', 'shot:b-ventana', 'clicklog:remoto campo en (\\d+),(\\d+)', 'sleep:0.3',
     f'typefrom:{LA}|remoto servicio listo: (\\d+ \\d+ \\d+)', 'key:ret', 'wait:remoto visor: saludo con', 'sleep:2', 'shot:b-clave', 'type:prueba2024\n',
     'wait:remoto visor: sesion con', 'wait:remoto visor: primer cuadro', 'sleep:3', 'shot:b-sesion',
     'clicklog:remoto visor ventana .* normal \\(boton completa en (\\d+),(\\d+)\\)', 'wait:completa (boton', 'sleep:3', 'shot:b-completa',
     'click:640,420', 'sleep:1', 'type:hola remoto desde B', 'sleep:1.5', 'shot:b-escrito', 'key:ctrl-s', 'sleep:2.5', 'shot:b-guardar', 'key:ret', 'sleep:3', 'shot:b-guardado',
     # portapapeles de A a B: todo el texto del Editor de A
     'key:ctrl-a', 'key:ctrl-c', 'wait:remoto: portapapeles recibido texto 19 bytes: hola remoto desde B', 'sleep:1'] + M('term') + ['sleep:2',
     # sonido: un tono en A que tiene que oirse en B; y Archivos de A en Documentos, todo copiado (los archivos pasan a B)
     'type:tono 440\n', 'sleep:4', 'type:abrir files /sys/DOCS\n', 'sleep:4', 'shot:b-archivos-a', 'key:ctrl-a', 'key:ctrl-c', 'wait:remoto: archivo desde-a.bin', 'wait:remoto visor: recibidos', 'sleep:1',
     # enviar un archivo de B a A con la barra (aparece al llevar el raton arriba)
     'move:640,0', 'sleep:1', 'shot:b-barra', 'click:593,15', 'sleep:2.5', 'shot:b-selector', 'key:ctrl-a', 'type:/sys/DOCS/desde-b.bin\n', f'waitfile:{LA}|en Recibidos', 'sleep:1',
     # fuera de pantalla completa; en la ventana principal de B se copia un texto (portapapeles de B a A)
     'move:640,0', 'sleep:1', 'click:155,15', 'sleep:3', 'shot:b-ventana2', 'click:195,781', 'sleep:1.5', 'clicklog:remoto campo en (\\d+),(\\d+)', 'sleep:0.5', 'key:ctrl-a', 'type:texto de B', 'key:ctrl-c',
     f'waitfile:{LA}|portapapeles recibido texto 10 bytes: texto de B', 'sleep:1', 'shot:b-fin',
     'sh:echo fin > ' + os.path.join(out, 'fin-b.txt'), 'sleep:4']   # en un archivo aparte: QEMU escribe en el registro serie y pisaria lo anadido
res = {}
def run(name, steps, img, mac, net, port, snd):
    res[name] = subprocess.call(['python3', '-I', 'tools/vm.py', '--mode', 'bios', '--no-disk', '--abs', '--out', os.path.join(out, name), '--timeout', os.environ.get('TO', '200'), '--port', str(port), '--qemu', q(img, mac, net, snd)] + steps, stdout=open(os.path.join(out, name + '.txt'), 'w'))
ta = threading.Thread(target=run, args=('a', SA, A, '52:54:00:aa:00:01', 'listen=127.0.0.1:7481', 4731, 'none')); ta.start(); time.sleep(1.5)
tb = threading.Thread(target=run, args=('b', SB, B, '52:54:00:bb:00:02', 'connect=127.0.0.1:7481', 4732, f'wav,path={SND}')); tb.start()
ta.join(); tb.join()
la = open(LA, errors='replace').read(); lb = open(LB, errors='replace').read(); ok = res.get('a') == 0 and res.get('b') == 0
for log, what in ((la, (f'remoto servicio listo: {IDS}', 'remoto: sesion con')), (lb, ('remoto visor: saludo con', 'remoto visor: sesion con', 'remoto visor: primer cuadro 1280x800'))):
    for w in what:
        if w not in log: print('FALLO: falta', repr(w)); ok = False
d = imgfs.get(A, 'nota.txt')
if not d or b'hola remoto desde B' not in d: print('FALLO: el Editor de A no guardo lo escrito desde B:', d[:60] if d else d); ok = False
m = re.search(r'remoto: archivo desde-a.bin (\d+) bytes crc ([0-9a-f]+)', lb)
if not m or int(m.group(1)) != len(DA) or int(m.group(2), 16) != zlib.crc32(DA): print('FALLO: desde-a.bin no llego bien a B:', m and m.group(0)); ok = False
d = imgfs.get(A, 'DOCS/Recibidos/desde-b.bin')
if d != DB: print('FALLO: desde-b.bin no esta bien en Documentos/Recibidos de A:', len(d) if d else d); ok = False
if 'portapapeles recibido texto 10 bytes: texto de B' not in la: print('FALLO: el texto copiado en B no llego al portapapeles de A'); ok = False
try:   # el tono de A grabado en B: tramo con senal y frecuencia por cruces por cero
    raw = open(SND, 'rb').read(); ch = struct.unpack('<H', raw[22:24])[0]; rate = struct.unpack('<I', raw[24:28])[0]; d = raw[44:]; d = d[:len(d) // (2 * ch) * 2 * ch]
    a = struct.unpack('<%dh' % (len(d) // 2), d); L = a[0::ch]; loud = [i for i in range(0, len(L), rate // 10) if max(abs(x) for x in L[i:i + rate // 10] or [0]) > 2000]
    secs = len(loud) / 10; seg = L[loud[len(loud) // 2]:loud[len(loud) // 2] + rate // 4] if loud else []; z = sum(1 for k in range(1, len(seg)) if (seg[k - 1] < 0) != (seg[k] < 0)); fq = z / 2 / (len(seg) / rate) if seg else 0
    print('sonido en B: %.1f s con senal, %.0f Hz' % (secs, fq))
    if secs < 1 or abs(fq - 440) > 15: print('FALLO: el tono de A no se oye bien en B'); ok = False
except Exception as e: print('FALLO: no se pudo leer el sonido de B:', e); ok = False
for log in (la, lb):
    for m in ('PANICO', 'fallo de pagina', 'excepcion'):
        if m in log: print('FALLO:', m); ok = False
print('escritorio remoto: OK' if ok else 'escritorio remoto: FALLO'); sys.exit(0 if ok else 1)
