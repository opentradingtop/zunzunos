#!/usr/bin/env python3
"""Proveedores de IA falsos para probar LUMEN en el anfitrion (tools/lumen/prueba.sh), sin cifrar y en un solo puerto.
La prueba manda cada peticion a http://127.0.0.1:PUERTO/<servidor real>/<ruta>, asi que aqui se sabe a que proveedor iba:
openrouter.ai, integrate.api.nvidia.com, dashscope-intl.aliyuncs.com, api.deepseek.com y api.lyceum.technology.
El ultimo mensaje del usuario puede pedir fallos: [satura:TEXTO] (429 en los modelos cuyo id lo contiene),
[satura-todo:SERVIDOR], [sse429:TEXTO] (200 con un error 429 dentro del flujo, como OpenRouter), [vacio:TEXTO]
(sin texto), [corta:TEXTO] (algo de texto y luego un error) y [404:TEXTO].
Cada peticion se anota en DIR/peticiones.jsonl. Uso: fake_proveedores.py DIR PUERTO"""
import http.server, json, os, re, sys, time
OUT, PORT = sys.argv[1], int(sys.argv[2]); os.makedirs(OUT, exist_ok=True); LOG = os.path.join(OUT, 'peticiones.jsonl'); open(LOG, 'w').close()
KEYS = {'openrouter.ai': 'sk-or-v1-prueba', 'integrate.api.nvidia.com': 'nvapi-prueba', 'dashscope-intl.aliyuncs.com': 'sk-qwen-prueba', 'api.deepseek.com': 'sk-ds-prueba', 'api.lyceum.technology': 'lk_prueba'}
def m(id, name=None, ctx=131072, pin='0', pout='0'):
    return {'id': id, 'name': name or id, 'context_length': ctx, 'pricing': {'prompt': pin, 'completion': pout}, 'architecture': {'output_modalities': ['text']}}
MODELS = {
    'openrouter.ai': [m('openrouter/free', 'Free Models Router', 200000), m('deepseek/deepseek-v4.1-flash', 'DeepSeek: DeepSeek V4.1 Flash', 1048576, '0.00000005', '0.0000002'),
                      m('deepseek/deepseek-r1-0528-qwen3-8b:free', 'DeepSeek: R1 0528 Qwen3 8B (free)'), m('qwen/qwen3.8-27b:free', 'Qwen: Qwen3.8 27B (free)', 262144),
                      m('qwen/qwen4-35b-a3b', 'Qwen: Qwen4 35B A3B', 1048576, '0.00000006', '0.00000036'), m('google/gemma-4-31b-it:free', 'Google: Gemma 4 31B (free)'),
                      m('nvidia/nemotron-3-ultra:free', 'NVIDIA: Nemotron 3 Ultra (free)')],
    # NVIDIA no da precios; tambien lista modelos que no son de chat (LUMEN los quita)
    'integrate.api.nvidia.com': [{'id': i, 'object': 'model', 'owned_by': i.split('/')[0]} for i in ('deepseek-ai/deepseek-v4.1-flash', 'deepseek-ai/deepseek-v4-pro-0813', 'qwen/qwen3.5-397b-a17b',
                      'meta/llama-3.3-70b-instruct', 'nvidia/nv-embedqa-e5-v5', 'nvidia/llama-3.2-nv-rerankqa-1b-v2', 'meta/llama-guard-4-12b', 'nvidia/nemotron-parse')],
    'dashscope-intl.aliyuncs.com': [{'id': i, 'object': 'model'} for i in ('qwen4-max', 'qwen3.8-max', 'qwen-flash', 'text-embedding-v4')],
    'api.deepseek.com': [{'id': i, 'object': 'model', 'owned_by': 'deepseek'} for i in ('deepseek-flash', 'deepseek-v4-pro')],
    'api.lyceum.technology': [{'id': i, 'object': 'model'} for i in ('lyceum/router', 'deepseek/deepseek-v4.1-flash')]}
def rules(text):
    return re.findall(r'\[([a-z0-9-]+):([^\]]+)\]', text)
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *a): pass
    def split(self):
        p = self.path.lstrip('/'); host, _, rest = p.partition('/'); return host, '/' + rest
    def log_req(self, body=None):
        host, path = self.split()
        with open(LOG, 'a') as f: f.write(json.dumps({'m': self.command, 'host': host, 'path': path, 'auth': self.headers.get('Authorization', ''), 'xtitle': self.headers.get('X-Title', ''), 'body': body}) + '\n')
    def send_json(self, code, obj):
        b = json.dumps(obj).encode(); self.send_response(code); self.send_header('Content-Type', 'application/json'); self.send_header('Content-Length', str(len(b))); self.send_header('Connection', 'close'); self.end_headers(); self.wfile.write(b)
    def authed(self, host):
        return self.headers.get('Authorization', '') == 'Bearer ' + KEYS.get(host, '')
    def do_GET(self):
        self.log_req(); host, path = self.split()
        if path.endswith('/models'): return self.send_json(200, {'object': 'list', 'data': MODELS.get(host, [])})
        if host == 'openrouter.ai' and path.endswith('/key'):
            if self.authed(host): return self.send_json(200, {'data': {'label': 'sk-or-v1-pru...eba', 'usage': 0, 'limit': None, 'is_management_key': False}})
            return self.send_json(401, {'error': {'message': 'No auth credentials found', 'code': 401}})
        self.send_json(404, {'error': {'message': 'Not Found', 'code': 404}})
    def do_POST(self):
        n = int(self.headers.get('Content-Length', '0')); body = json.loads(self.rfile.read(n) or b'{}'); self.log_req(body); host, path = self.split()
        if not path.endswith('/chat/completions'): return self.send_json(404, {'error': {'message': 'no existe', 'code': 404}})
        if not self.authed(host): return self.send_json(401, {'error': {'message': 'Invalid API key', 'code': 401}})
        model = body.get('model', ''); msgs = body.get('messages', []); last = msgs[-1]['content'] if msgs else ''
        if isinstance(last, list): last = ' '.join(p.get('text', '') for p in last if p.get('type') == 'text')
        if body.get('max_tokens') == 1: return self.send_json(200, {'choices': [{'message': {'role': 'assistant', 'content': 'p'}}]})
        mode = None
        for k, v in rules(last):
            if k == 'satura-todo' and v == host: mode = 'satura'
            elif k in ('satura', 'sse429', 'vacio', 'corta', '404') and v in model: mode = mode or k
        if mode == 'satura': return self.send_json(429, {'error': {'message': f'Rate limit exceeded: {model} is temporarily rate-limited upstream', 'code': 429}})
        if mode == '404': return self.send_json(404, {'error': {'message': f'No endpoints found for {model}.', 'code': 404}})
        answer = f'Hola desde **{model}** en {host}.'; reasoning = 'Pienso un momento.' if 'deepseek' in model else ''
        served = 'deepseek/deepseek-v4.1-flash' if model == 'openrouter/free' else model
        if not body.get('stream'):
            if mode in ('vacio', 'sse429'): return self.send_json(200, {'model': served, 'choices': [{'message': {'role': 'assistant', 'content': ''}}]})
            return self.send_json(200, {'model': served, 'choices': [{'message': {'role': 'assistant', 'content': answer, 'reasoning': reasoning}}], 'usage': {'prompt_tokens': 9, 'completion_tokens': 8}})
        self.send_response(200); self.send_header('Content-Type', 'text/event-stream'); self.send_header('Transfer-Encoding', 'chunked'); self.send_header('Connection', 'close'); self.end_headers()
        def ev(obj):
            d = ('data: ' + (obj if isinstance(obj, str) else json.dumps(obj)) + '\n\n').encode(); self.wfile.write(b'%x\r\n%s\r\n' % (len(d), d)); self.wfile.flush(); time.sleep(0.005)
        if host == 'openrouter.ai': c = b': OPENROUTER PROCESSING\n\n'; self.wfile.write(b'%x\r\n%s\r\n' % (len(c), c))
        if mode == 'sse429': ev({'error': {'message': 'Provider returned error: rate limited', 'code': 429}})
        elif mode != 'vacio':
            if reasoning: ev({'model': served, 'choices': [{'delta': {'reasoning_content' if host == 'api.deepseek.com' else 'reasoning': reasoning}}]})
            parts = [answer[i:i + 7] for i in range(0, len(answer), 7)]
            for i, p in enumerate(parts):
                ev({'model': served, 'choices': [{'delta': {'content': p}}]})
                if mode == 'corta' and i == 1: ev({'error': {'message': 'Upstream error', 'code': 502}}); break
            ev({'model': served, 'choices': [{'delta': {}, 'finish_reason': 'stop'}], 'usage': {'prompt_tokens': 9, 'completion_tokens': 8}})
        ev('[DONE]'); self.wfile.write(b'0\r\n\r\n'); self.wfile.flush()
class S(http.server.ThreadingHTTPServer): daemon_threads = True; allow_reuse_address = True
S(('127.0.0.1', PORT), H).serve_forever()
