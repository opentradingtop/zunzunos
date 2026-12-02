#!/usr/bin/env python3
"""Nectar: ejecuta en QEMU programas de Windows de prueba (32 y 64 bits; consola y ventanas).
  tools/nectar_test.py CARPETA [consola|ventanas|todo]
Compila los .exe con tools/pruebas/nectar/hacer.sh, los copia a /sys/DOCS/nectar de una imagen, arranca ZunzunOS,
abre cada uno desde el Terminal con "nectar --prueba" y comprueba en el registro las lineas OK/MAL que escriben."""
import os, re, shutil, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imgfs
out = os.path.abspath(sys.argv[1]); que = sys.argv[2] if len(sys.argv) > 2 else 'todo'; os.makedirs(out, exist_ok=True)
exe = os.path.join(out, 'exe')
r = subprocess.run(['sh', 'tools/pruebas/nectar/hacer.sh', exe], capture_output=True, text=True)
if r.returncode: print(r.stdout, r.stderr); sys.exit('FALLO: no se pudieron compilar los .exe de prueba')
img = os.path.join(out, 'disco.img'); shutil.copy('build/zunzun.img', img)
imgfs.put(img, {f'DOCS/nectar/{n}': open(os.path.join(exe, n), 'rb').read() for n in sorted(os.listdir(exe)) if n.endswith('.exe') or n.endswith('.dll')})
FAM = [['rescate', 'files', 'discos', 'papelera', 'restaurar', 'instalar', 'forense', 'clonar'], ['escritor', 'hoja', 'diapos', 'agenda', 'editor', 'calc', 'pdf'], ['browser', 'apps', 'correo', 'lumen', 'redlocal', 'navjs', 'jsconsola', 'nube', 'remoto'], ['viewer', 'player', 'grabadora', 'paint', 'pantalla', 'video', 'radio'], ['snake', 'mines', 'blocks', 'enjambre'], ['config', 'impresoras', 'term', 'sysmon', 'acerca', 'alquimia', 'nectar']]
def M(b):
    f = [i for i, l in enumerate(FAM) if b in l][0]; L = FAM[f]; i = L.index(b); MH = 42 + 9 * 28 + 14; MY = 800 - 36 - MH - 2
    y0 = max(42, min(42 + f * 28, MH - 6 - len(L) * 28)); fy = MY + 42 + 28 * f + 14; ay = MY + y0 + 28 * i + 14
    return ['click:50,782', 'sleep:0.6', f'move:100,{fy}', 'sleep:0.5', f'move:245,{fy}', 'sleep:0.3', f'move:350,{ay}', 'sleep:0.3', f'click:350,{ay}']
s = ['wait:escritorio listo', 'wait:vfs: /sys', 'wait:HID puntero', 'sleep:1'] + M('term') + ['sleep:1.5', 'click:400,300', 'sleep:0.3']
cnt = {}
def wc(t): cnt[t] = cnt.get(t, 0) + 1; return f'waitcount:{t}|{cnt[t]}'
def consola(name, args='', entrada=None, fin=None):
    s.extend([f'type:nectar --prueba /sys/DOCS/nectar/{name}.exe{args}\n', wc('nectar: entrada en')])
    if entrada: s.extend([wc(entrada[0]), 'sleep:0.4', f'type:{entrada[1]}\n'])
    s.extend([wc(fin), wc('esperando una tecla para cerrar la consola'), 'sleep:0.5', f'shot:{name}', 'key:ret', wc('(nectar) termino'), 'sleep:0.8', 'click:400,300', 'sleep:0.3'])
if que in ('consola', 'todo'):
    consola('hola32', ' uno', ('consola: Escribe tu nombre', 'Zunzun'), 'consola: FIN hola')
    consola('hola64', ' uno', ('consola: Escribe tu nombre', 'Zunzun'), 'consola: FIN hola')
    consola('ucrt32', '', None, 'consola: FIN ucrt')
    consola('ucrt64', '', None, 'consola: FIN ucrt')
    consola('fijo32', '', None, 'consola: FIN ucrt')
    consola('reubica64', '', None, 'consola: FIN ucrt')
def ventanas(name):
    s.extend([f'type:nectar --prueba /sys/DOCS/nectar/{name}.exe\n', wc('OK ventana creada'), wc('OK temporizador 5 ticks'), 'sleep:0.5', f'shot:{name}-1',
              'click:400,380', wc('OK raton 300,280'), 'type:abc', wc('OK teclado abc'),
              'click:460,121', wc('MessageBox [Saludo]'), 'sleep:0.8', f'shot:{name}-2', 'key:ret', wc('OK messagebox 1'),
              'click:200,90', 'sleep:0.8', f'shot:{name}-3', 'click:205,114', wc('OK dialogo abierto'), 'sleep:0.8', 'type:Zun', 'sleep:0.3', f'shot:{name}-4', 'key:ret',
              wc('OK dialogo aceptado: Zun'), wc('OK dialogo devolvio 7'), 'sleep:0.5', 'click:130,90', 'sleep:0.8', 'click:150,147', wc('OK fin del bucle 5'), wc('(nectar) termino: 5'), 'sleep:0.8', 'click:400,300', 'sleep:0.3'])
if que in ('ventanas', 'todo'):
    ventanas('ventana32'); ventanas('ventana64')
rc = subprocess.call(['python3', '-I', 'tools/vm.py', '--mode', 'bios', '--img', img, '--abs', '--out', out, '--timeout', '60', '--port', '4660', '--qemu', '-device qemu-xhci -device usb-tablet'] + s)
log = open(os.path.join(out, 'serial-bios.log'), errors='replace').read()
oks = re.findall(r'nectar:? (?:consola|depuracion): OK ([^\n]*)', log); mals = re.findall(r'nectar:? (?:consola|depuracion): MAL ([^\n]*)', log) + re.findall(r'(OK pintado PERO MAL)', log)
fallos = re.findall(r'(nectar: falta [^\n]*|excepcion [^\n]*proceso terminado|fallo de pagina[^\n]*)', log)
for m in mals: print('FALLO:', m)
for f in fallos: print('FALLO:', f)
need = {'consola': 2 * 16 + 4 * 2, 'ventanas': 2 * 13, 'todo': 2 * 16 + 4 * 2 + 2 * 13}.get(que, 0)
print(f'ok nectar: {len(oks)} comprobaciones bien, {len(mals)} mal' if not mals and not fallos and len(oks) >= need and rc == 0 else f'FALLO: nectar ({len(oks)} bien de {need}, {len(mals)} mal, vm={rc})')
sys.exit(0 if not mals and not fallos and len(oks) >= need and rc == 0 else 1)
