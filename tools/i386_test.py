#!/usr/bin/env python3
"""Prueba del sistema de 32 bits (PC sin modo de 64 bits: Asus Eee PC) con la memoria que lleva los dos sistemas.

  i386_test.py DIR_SALIDA

1. Arranca la memoria (build/usb.img) en un Atom N270 emulado (-cpu n270: sin modo de 64 bits): debe cargar el
   sistema de 32 bits. Instala ZunzunOS en un disco vacio desde el programa Instalar.
2. Arranca ese disco en el N270 (32 bits) y en un procesador de 64 bits (64 bits).
3. Lo actualiza desde la memoria en 64 bits y comprueba que el de 32 sigue arrancando.
"""
import os, shutil, subprocess, sys
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
FAM = [['rescate', 'files', 'discos', 'papelera', 'restaurar', 'instalar'], ['escritor', 'hoja', 'diapos', 'agenda', 'editor', 'calc', 'pdf'], ['browser', 'apps', 'correo', 'lumen', 'redlocal', 'navjs', 'jsconsola', 'nube', 'remoto'], ['viewer', 'player', 'grabadora', 'paint', 'pantalla', 'video', 'radio'], ['snake', 'mines', 'blocks', 'enjambre'], ['config', 'impresoras', 'term', 'sysmon', 'acerca', 'alquimia', 'nectar']]
def M(b, i386):
    fam = [[x for x in l if not i386 or x not in ('navjs', 'jsconsola', 'nectar')] for l in FAM]
    f = [i for i, l in enumerate(fam) if b in l][0]; L = fam[f]; i = L.index(b); MH = 42 + 9 * 28 + 14; MY = 800 - 36 - MH - 2
    y0 = max(42, min(42 + f * 28, MH - 6 - len(L) * 28)); fy = MY + 42 + 28 * f + 14; ay = MY + y0 + 28 * i + 14
    return ['click:50,782', 'sleep:0.6', f'move:100,{fy}', 'sleep:0.5', f'move:245,{fy}', 'sleep:0.3', f'move:350,{ay}', 'sleep:0.3', f'click:350,{ay}', 'sleep:1.5']
stick, disk = os.path.join(out, 'stick.img'), os.path.join(out, 'disco.img')
shutil.copy('build/usb.img', stick); os.truncate(stick, 4026531840)
open(disk, 'wb').close(); os.truncate(disk, 2048 << 20)
STICK = f'-device usb-ehci,id=e -device usb-kbd,bus=e.0 -device usb-tablet,bus=e.0 -drive if=none,id=st,format=raw,file={stick} -device usb-storage,bus=e.0,drive=st,bootindex=0'
AHCI = f'-device ich9-ahci,id=a -drive if=none,id=h0,format=raw,file={disk} -device ide-hd,drive=h0,bus=a.0'
fails = []
def run(name, qemu, steps, img=None, port=4660):
    d = os.path.join(out, name)
    args = ['python3', '-I', 'tools/vm.py', '--mode', 'bios', '--out', d, '--timeout', '150', '--port', str(port), '--qemu', qemu]
    args += ['--img', img] if img else ['--no-disk', '--abs']
    subprocess.call(args + steps)
    return open(os.path.join(d, 'serial-bios.log'), errors='replace').read()
def check(name, log, want, bad=('PANICO', 'fallo de pagina', 'excepcion')):
    for w in want:
        if w not in log: fails.append(f'{name}: falta "{w}"')
    for b in bad:
        if b in log: fails.append(f'{name}: "{b}"')
    print(f'== {name}: {"bien" if not [f for f in fails if f.startswith(name)] else "FALLO"}')

# 1. instalar desde el sistema de 32 bits
ix, iy = 60 + 28, 50 + 26
s = ['wait:escritorio listo', 'wait:vfs: /sys', 'sleep:1'] + M('instalar', True) + ['shot:instalar', f'click:{ix + 620 - 80},{iy + 400 - 30}', 'sleep:0.6', 'type:BORRAR\n',
     'wait:instalacion en ahci0', 'sleep:1', 'shot:instalado', 'key:alt-f4', 'sleep:0.5'] + M('term', True) + ['type:ls /ahci0p1/ZUNZUN\n', 'sleep:1', 'shot:archivos', 'type:apagar\n', 'exit:10']
log = run('1-instalar32', f'-cpu n270 {STICK} {AHCI}', s)
check('1-instalar32', log, ['arrancando (BIOS, 32 bits)', 'Atom(TM) CPU N270', 'instalacion en ahci0: OK'])
# 2. el disco instalado arranca en los dos procesadores
log = run('2-disco32', '-cpu n270', ['wait:escritorio listo', 'sleep:2', 'shot:escritorio'], img=disk)
check('2-disco32', log, ['arrancando (BIOS, 32 bits)', 'escritorio listo'])
log = run('2-disco64', '', ['wait:escritorio listo', 'sleep:2', 'shot:escritorio'], img=disk)
check('2-disco64', log, ['arrancando (BIOS)', 'escritorio listo'])
# 3. actualizar desde el sistema de 64 bits: el de 32 debe seguir arrancando
s = ['wait:escritorio listo', 'wait:vfs: /sys', 'sleep:1'] + M('instalar', False) + ['sleep:1', 'shot:instalar64', f'click:{ix + 620 - 416 + 130},{iy + 400 - 30}', 'sleep:0.8', 'key:ret',
     'wait:actualizacion en ahci0p1', 'sleep:1', 'shot:actualizado', 'key:alt-f4', 'sleep:0.5'] + M('term', False) + ['type:ls /ahci0p1/ZUNZUN\n', 'sleep:1', 'shot:archivos', 'type:apagar\n', 'exit:10']
log = run('3-actualizar64', f'{STICK} {AHCI}', s)
check('3-actualizar64', log, ['arrancando (BIOS)', 'actualizacion en ahci0p1: OK'])
log = run('4-disco32', '-cpu n270', ['wait:escritorio listo', 'sleep:2', 'shot:escritorio'], img=disk)
check('4-disco32', log, ['arrancando (BIOS, 32 bits)', 'escritorio listo'])
os.remove(stick); os.remove(disk)
print('\n'.join(fails) if fails else 'i386: todo bien')
sys.exit(1 if fails else 0)
