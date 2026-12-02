#!/usr/bin/env python3
"""Prueba de la proteccion de la bateria con una bateria simulada (/sys/ZUNZUN/BATERIA-SIMULADA.TXT: "nivel cargador
tras_segundos"; QEMU no tiene bateria). Cuatro arranques:
  A) protegida, baja al 19 % sin cargador con el Editor abierto y cambios: aviso, "Guardar y apagar ahora", el Editor
     pregunta si guardar, se guarda y el equipo se apaga;
  B) 19 % con el cargador: no se apaga; limite 75-80 %; en Configuracion, Bateria, se cambia a maxima autonomia (0-100)
     y se vuelve a proteger;
  C) 19 % sin cargador: aviso y "Seguir sin proteger la bateria": no se apaga y queda en maxima autonomia;
  D) en la pantalla de inicio, 1 % sin cargador: aviso en la pantalla y se apaga al acabar la cuenta atras.
Uso: bateria_test.py DIR_SALIDA DIR_DISCOS"""
import os, shutil, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imgfs
out, K = sys.argv[1], sys.argv[2]; os.makedirs(out, exist_ok=True)
MH = 42 + 9 * 28 + 14; MY = 800 - 36 - MH - 2
FAM = [['rescate', 'files', 'discos', 'papelera', 'restaurar', 'instalar'], ['escritor', 'hoja', 'diapos', 'agenda', 'editor', 'calc', 'pdf'], ['browser', 'apps', 'correo', 'lumen', 'redlocal', 'navjs', 'jsconsola', 'nube', 'remoto'], ['viewer', 'player', 'grabadora', 'paint', 'pantalla', 'video', 'radio'], ['snake', 'mines', 'blocks', 'enjambre'], ['config', 'impresoras', 'term', 'sysmon', 'acerca', 'alquimia', 'nectar']]
def M(b):
    f = [i for i, l in enumerate(FAM) if b in l][0]; L = FAM[f]; i = L.index(b); y0 = max(42, min(42 + f * 28, MH - 6 - len(L) * 28)); fy = MY + 42 + 28 * f + 14; ay = MY + y0 + 28 * i + 14
    return ['click:50,782', 'sleep:0.6', f'move:100,{fy}', 'sleep:0.5', f'move:245,{fy}', 'sleep:0.3', f'move:350,{ay}', 'sleep:0.3', f'click:350,{ay}', 'sleep:2']
CX, CY = 88, 76                         # contenido de Configuracion (900x560): primera ventana del arranque
BAT = [f'click:{CX + 55},{CY + 44 + 11 * 32 + 13}', 'sleep:1.2']           # seccion Bateria (la 12.a)
PROT, AUTO = f'click:{CX + 260},{CY + 90 + 8}', f'click:{CX + 260},{CY + 90 + 74 + 8}'
DX, DY = (1280 - 640) // 2, (800 - 206) // 2                               # aviso del escritorio (640x206, centrado)
GUARDAR_YA, SIN_PROTEGER = f'click:{DX + 640 - 130},{DY + 206 - 31}', f'click:{DX + 150},{DY + 206 - 31}'
ok = True
def run(name, sim, steps, login=True, timeout=60):
    img = os.path.join(K, f'bateria-{name}.img'); shutil.copy('build/zunzun.img', img); imgfs.put(img, {'ZUNZUN/BATERIA-SIMULADA.TXT': sim})
    q = f'-device usb-ehci,id=e -device usb-kbd,bus=e.0 -device usb-tablet,bus=e.0 -drive if=none,id=st,format=raw,file={img} -device usb-storage,bus=e.0,drive=st,bootindex=0'
    o = os.path.join(out, name); r = subprocess.call(['python3', '-I', 'tools/vm.py', '--mode', 'bios', '--no-disk', '--abs', '--out', o, '--timeout', str(timeout), '--port', '4672', '--qemu', q] + ([] if login else ['--no-login']) + steps, stdout=subprocess.DEVNULL)
    return r, open(os.path.join(o, 'serial-bios.log'), errors='replace').read(), img
def order(log, marks, what):
    global ok; i = 0
    for m in marks:
        j = log.find(m, i)
        if j < 0: print(f'FALLO {what}: falta {m!r} (o esta fuera de orden)'); ok = False; return
        i = j + len(m)
def absent(log, marks, what):
    global ok
    for m in marks:
        if m in log: print(f'FALLO {what}: no deberia aparecer {m!r}'); ok = False
BOOT = ['wait:escritorio listo', 'wait:vfs: /sys', 'wait:HID puntero', 'sleep:1']
# A) protegida: el Editor guarda al apagar
r, log, img = run('a', '19 0 30', BOOT + M('editor') + ['sleep:1', 'type:hola bateria', 'wait:bateria: aviso', 'sleep:1.5', 'shot:a-aviso', GUARDAR_YA, 'wait:bateria: cerrando', 'sleep:1.5', 'shot:a-pregunta',
    'key:ret', 'sleep:1.2', 'shot:a-ruta', 'key:ret', 'exit:30'], timeout=70)
order(log, ['[prueba] bateria simulada', 'bateria: simulada 19 % sin cargador', 'limite de carga 75-80 % (simulado)', 'bateria: 19% sin cargador, apagado en 60 s', 'bateria: aviso',
            'bateria: guardar y apagar ahora', 'bateria: cerrando 1 ventanas', 'editor guardo', 'editor cerrado al apagar', 'apagado por bateria'], 'A')
if r != 0: print('FALLO A: el equipo no se apago'); ok = False
d = imgfs.get(img, 'nota.txt')
if not d or b'hola bateria' not in d: print('FALLO A: el Editor no guardo nota.txt', d[:40] if d else d); ok = False
# B) con el cargador no se apaga; cambiar de modo en Configuracion
r, log, _ = run('b', '19 1 0', BOOT + ['sleep:12'] + M('config') + ['sleep:1'] + BAT + ['shot:b-bateria', AUTO, 'wait:bateria proteger 0', 'sleep:1.5', 'shot:b-autonomia', PROT, 'wait:bateria proteger 1', 'sleep:1.5'])
order(log, ['bateria: simulada 19 % con cargador', 'limite de carga 75-80 % (simulado)', 'bateria proteger 0', 'limite de carga 0-100 % (simulado)', 'bateria proteger 1', 'limite de carga 75-80 % (simulado)'], 'B')
absent(log, ['bateria: aviso', 'apagado por bateria'], 'B')
if r != 0: print('FALLO B'); ok = False
# C) seguir sin proteger: el aviso se va y no se apaga a 19 %
r, log, _ = run('c', '19 0 20', BOOT + ['move:640,400', 'wait:bateria: aviso', 'sleep:1.5', SIN_PROTEGER, 'wait:seguir sin proteger', 'sleep:12', 'shot:c-sin-proteger'])
order(log, ['bateria: aviso', 'seguir sin proteger', 'limite de carga 0-100 % (simulado)', 'bateria: no se apaga'], 'C')
absent(log, ['cerrando', 'apagado por bateria'], 'C')
if r != 0: print('FALLO C'); ok = False
# D) en la pantalla de inicio (sin sesion): aviso en la pantalla y se apaga al acabar la cuenta atras
r, log, _ = run('d', '1 0 0', ['wait:pantalla de inicio', 'wait:bateria: 1% sin cargador', 'sleep:3', 'shot:d-inicio', 'exit:150'], login=False, timeout=60)   # el reloj de QEMU va algo mas lento que el real
order(log, ['bateria: 1% sin cargador, apagado en 60 s', 'apagado por bateria'], 'D')
if r != 0: print('FALLO D: no se apago'); ok = False
for m in ('PANICO', 'fallo de pagina', 'excepcion'):
    if m in log: print('FALLO:', m); ok = False
print('bateria protegida: OK' if ok else 'bateria protegida: FALLO'); sys.exit(0 if ok else 1)
