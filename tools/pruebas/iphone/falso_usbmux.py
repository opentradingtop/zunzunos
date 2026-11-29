# Hace de iPhone en el lado usbmux (version, SETUP y el TCP reducido) por un socket TCP local, y pasa cada conexion al
# lockdownd del iPhone de verdad a traves del usbmuxd de macOS. Comprueba los numeros de secuencia de ZunzunOS y trocea
# y junta los paquetes al azar. Uso: falso_usbmux.py PUERTO   (escribe "listo" y atiende un cliente)
import socket, struct, sys, threading, random, plistlib, time
P_VERSION, P_CONTROL, P_SETUP, P_TCP = 0, 1, 2, 6
SYN, RST, ACK = 2, 4, 0x10
errores = []
def real(puerto):
    def mux(s, d):
        b = plistlib.dumps(d); s.sendall(struct.pack('<IIII', 16 + len(b), 1, 8, 1) + b)
        n = struct.unpack('<IIII', s.recv(16, socket.MSG_WAITALL))[0]; return plistlib.loads(s.recv(n - 16, socket.MSG_WAITALL))
    s = socket.socket(socket.AF_UNIX); s.connect('/var/run/usbmuxd')
    devs = [d for d in mux(s, {'MessageType': 'ListDevices'})['DeviceList'] if d['Properties'].get('ConnectionType') == 'USB']; s.close()
    s = socket.socket(socket.AF_UNIX); s.connect('/var/run/usbmuxd')
    r = mux(s, {'MessageType': 'Connect', 'DeviceID': devs[0]['DeviceID'], 'PortNumber': socket.htons(puerto)})
    return s if r.get('Number') == 0 else None
class Disp:
    def __init__(s, c): s.c = c; s.version = 0; s.txs = 0; s.rxs = 0; s.lock = threading.RLock(); s.pend = b''; s.conn = None
    def envia(s, proto, payload):
        with s.lock:
            if s.version < 2: h = struct.pack('>II', proto, 8 + len(payload))
            else: h = struct.pack('>IIIHH', proto, 16 + len(payload), 0xFEEDFACE, s.txs & 0xFFFF, s.rxs & 0xFFFF); s.txs += 1
            s.pend += h + payload
            if random.random() < 0.5: return          # a veces se juntan varios paquetes en una transferencia
            s.vacia()
    def vacia(s):
      with s.lock:                                     # un solo hilo escribe a la vez (si no, los trozos se mezclan)
        b, s.pend = s.pend, b''
        while b:                                       # y a veces se parten
            k = random.randint(1, len(b)) if random.random() < 0.4 else len(b); s.c.sendall(b[:k]); b = b[k:]
            if b: time.sleep(0.002)
    def tcp(s, flags, data=b''):
      with s.lock:
        cn = s.conn; th = struct.pack('>HHIIBBHHH', cn['dport'], cn['sport'], cn['seq'], cn['ack'], 5 << 4, flags, 512, 0, 0)
        s.envia(P_TCP, th + data); cn['seq'] += len(data)
def del_real(d):
    try:
        while True:
            b = d.conn['real'].recv(random.choice([7, 100, 3000, 20000]))
            if not b: break
            d.tcp(ACK, b); d.vacia()
    except OSError: pass
def main():
    srv = socket.socket(); srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); srv.bind(('127.0.0.1', int(sys.argv[1]))); srv.listen(1)
    print('listo', flush=True); c, _ = srv.accept(); d = Disp(c); buf = b''
    while True:
        b = c.recv(65536)
        if not b: break
        buf += b
        while len(buf) >= 8:
            proto, ln = struct.unpack('>II', buf[:8]); mh = 8 if d.version < 2 else 16
            if len(buf) < ln: break
            p, buf = buf[:ln], buf[ln:]
            if d.version >= 2:
                magic, txs, rxs = struct.unpack('>IHH', p[8:16])
                if magic != 0xFEEDFACE: errores.append('magic %x' % magic)
            body = p[mh:]
            if proto == P_VERSION:
                maj, mino, pad = struct.unpack('>III', body[:12])
                if maj != 2: errores.append('version pedida %d' % maj)
                d.envia(P_VERSION, struct.pack('>III', 2, 0, 0)); d.vacia(); d.version = 2
            elif proto == P_SETUP:
                if body != b'\x07': errores.append('SETUP %r' % body)
            elif proto == P_TCP:
                sp, dp, seq, ack, off, fl, win = struct.unpack('>HHIIBBH', body[:16]); data = body[(off >> 4) * 4:]
                if fl & SYN:
                    r = real(dp); 
                    if not r: d.conn = {'sport': sp, 'dport': dp, 'seq': 0, 'ack': seq + 1}; d.tcp(RST); d.vacia(); continue
                    d.conn = {'sport': sp, 'dport': dp, 'seq': random.randint(0, 2**31), 'ack': seq + 1, 'real': r, 'hseq': seq + 1}
                    d.tcp(SYN | ACK); d.conn['seq'] += 1; d.vacia(); continue
                cn = d.conn
                if not cn or sp != cn['sport']: errores.append('conexion desconocida'); continue
                if fl & RST: cn['real'].close(); print('RST de ZunzunOS', flush=True); continue
                if seq != cn['hseq']: errores.append('seq %d, se esperaba %d' % (seq, cn['hseq']))
                if ack > cn['seq']: errores.append('ack %d por delante de %d' % (ack, cn['seq']))
                if data:
                    cn['hseq'] += len(data); cn['ack'] += len(data); cn['real'].sendall(data)
                    if 'hilo' not in cn: cn['hilo'] = threading.Thread(target=del_real, args=(d,), daemon=True); cn['hilo'].start()
                    d.tcp(ACK); d.vacia()
    print('errores del lado iPhone:', errores if errores else 'ninguno', flush=True)
main()
