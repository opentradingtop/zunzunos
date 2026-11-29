# plist: ida y vuelta contra plistlib con casos raros. Uso: comprueba_plist.py DIR BIN
import sys, os, plistlib, subprocess, datetime
D, B = sys.argv[1], sys.argv[2]; ok = True
casos = {
 'lockdown': {'Request': 'QueryType', 'Label': 'zz'},
 'raro': {'vacio': '', 'dict_vacio': {}, 'lista_vacia': [], 'neg': -42, 'grande': 2**62, 'si': True, 'no': False,
          'datos': bytes(range(256)) * 3, 'sin_datos': b'', 'texto': 'ñandú <a&b> "comillas" \'x\' 漢字 😀',
          'anidado': {'a': [1, 'dos', {'tres': [True, b'\x00\x01']}]}, 'fecha': datetime.datetime(2026, 11, 28, 20, 0, 0), 'real': 1.5},
 'lista': [1, 2, [3, [4, [5]]], {}, ''],
}
for nombre, v in casos.items():
    a = os.path.join(D, nombre + '.plist'); b = a + '.zz'
    open(a, 'wb').write(plistlib.dumps(v))
    r = subprocess.run([B, a, b], capture_output=True, text=True)
    if r.returncode: print('plist', nombre + ':', 'FALLO', r.stdout); ok = False; continue
    w = plistlib.loads(open(b, 'rb').read())
    if 'raro' == nombre: w['real'] = float(w['real']) if isinstance(w['real'], str) else w['real']
    print('plist', nombre + ':', 'ok' if w == v else 'FALLO\n %r\n %r' % (w, v)); ok &= w == v
m = plistlib.loads(open(os.path.join(D, 'raro.plist.zz.mano'), 'rb').read())
exp = {'Label': 'ZunzunOS', 'Request': 'Pair2', 'PairRecord': {'DeviceCertificate': bytes((i * 7) & 255 for i in range(300)), 'HostID': 'A<&>B'}, 'ProtocolVersion': '2', 'Numeros': [-9007199254740993, True]}
print('plist hecho a mano:', 'ok' if m == exp else 'FALLO %r' % m); ok &= m == exp
for malo in [b'<plist><dict><key>a</key></dict></plist>', b'<plist version="1.0"><string>x</plist>', b'<plist><integer>12a</integer></plist>', b'<dict/>', b'<plist><data>!!</data></plist>']:
    p = os.path.join(D, 'malo.plist'); open(p, 'wb').write(malo)
    r = subprocess.run([B, p, p + '.zz'], capture_output=True, text=True)
    print('plist roto rechazado:', 'ok' if r.returncode else 'FALLO ' + malo.decode()); ok &= r.returncode != 0
sys.exit(0 if ok else 1)
