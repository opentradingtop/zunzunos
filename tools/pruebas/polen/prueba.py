# Prueba de Polen con Python: modulos en C, hilos, subprocesos, asyncio, sqlite y red.
import sys, os, threading, subprocess, time, json, hashlib, zlib, tempfile, socket, queue, signal, select
bien = mal = 0
def T(n, f):
    global bien, mal
    try: r = f()
    except Exception as e: r = None; n += f' [{type(e).__name__}: {e}]'
    if r: bien += 1; print('OK', n, flush=True)
    else: mal += 1; print('MAL', n, flush=True)
T('version ' + sys.version.split()[0], lambda: sys.platform == 'linux')
T('sha256 y zlib', lambda: zlib.decompress(zlib.compress(b'zunzun' * 1000)) == b'zunzun' * 1000 and hashlib.sha256(b'a').hexdigest()[:6] == 'ca9781')
def hilos():
    q = queue.Queue(); ts = [threading.Thread(target=lambda: [q.put(i) for i in range(500)]) for _ in range(10)]; [t.start() for t in ts]; [t.join() for t in ts]; return q.qsize() == 5000
T('hilos y cola', hilos)
T('subproceso', lambda: subprocess.run(['sh', '-c', 'echo $((6*7)); ls / | wc -l'], capture_output=True, text=True).stdout.split()[0] == '42')
T('tuberias entre programas', lambda: subprocess.check_output('seq 1 1000 | grep 7 | sort -rn | head -1', shell=True) == b'997\n')
def asinc():
    import asyncio
    async def uno():
        async def eco(r, w): w.write(await r.read(10)); await w.drain(); w.close()
        s = await asyncio.start_server(eco, '127.0.0.1', 0); p = s.sockets[0].getsockname()[1]; r, w = await asyncio.open_connection('127.0.0.1', p); w.write(b'hola'); w.write_eof(); d = await r.read(); await asyncio.sleep(0.02); s.close(); return d == b'hola'
    return asyncio.run(uno())
T('asyncio', asinc)
def multi():
    import multiprocessing as mp
    with mp.get_context('fork').Pool(3) as p: return sum(p.map(abs, range(-50, 50))) == 2500
T('multiproceso', multi)
def tmp():
    with tempfile.TemporaryDirectory() as d:
        f = os.path.join(d, 'a.json'); json.dump({'a': [1, 2]}, open(f, 'w')); return json.load(open(f)) == {'a': [1, 2]}
T('archivos temporales', tmp)
def sq():
    import sqlite3; c = sqlite3.connect('/tmp/p.db'); c.execute('pragma journal_mode=wal'); c.execute('create table if not exists t(x)'); c.executemany('insert into t values(?)', [(i,) for i in range(1000)]); c.commit(); return c.execute('select sum(x) from t').fetchone()[0] == 499500
T('sqlite con WAL', sq)
T('ctypes y libc', lambda: __import__('ctypes').CDLL(None).getpid() == os.getpid())
if os.path.isdir('/zunzun/sys'):   # solo dentro de ZunzunOS: que se ve de sus unidades
    def ve(p):
        try: return os.listdir(p) is not None
        except OSError: return False
    def escribe():
        d = '/zunzun/sys/DOCS/PRUEBA POLEN.TXT'; open(d, 'w').write('hola\n' * 20000); open(d, 'a').write('fin'); t = open(d).read(); os.rename(d, d + '.2'); os.unlink(d + '.2'); return t.endswith('hola\nfin') and len(t) == 100003 and not os.path.exists(d)
    T('documentos a la vista', lambda: ve('/zunzun/sys/DOCS') and set(x.upper() for x in os.listdir('/zunzun/sys')) <= {'DOCS', 'ESCRITORIO'})
    T('ajustes del sistema fuera de alcance', lambda: not ve('/zunzun/sys/ZUNZUN') and not os.path.exists('/zunzun/sys/ZUNZUN/PERMISOS-RED.TXT') and not os.path.exists('/zunzun/sys/DOCS/../ZUNZUN/PERMISOS-RED.TXT') and not ve('/zunzun/rd/bin') and not os.access('/zunzun/sys/PROGRAMAS', os.F_OK))
    T('crear, anadir, renombrar y borrar un documento', escribe)
if len(sys.argv) > 1:
    T('nombre DNS', lambda: socket.gethostbyname('example.com').count('.') == 3)
    import urllib.request
    T('http', lambda: b'Example Domain' in urllib.request.urlopen('http://example.com/', timeout=30).read())
    T('https', lambda: b'Example Domain' in urllib.request.urlopen('https://example.com/', timeout=40).read())
print(f'FIN python: {bien} bien, {mal} mal')
