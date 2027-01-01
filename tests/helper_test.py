"""Helper test without YouTube: a stand-in yt_dlp and a local stream server."""
import http.client, http.server, json, os, sys, tempfile, threading, types, shutil, time
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
tmp = tempfile.mkdtemp(); shutil.copy(root + '/helper/keytube_helper.py', tmp); sys.path.insert(0, tmp)
V, A = open(root + '/tmp/m_v.mp4', 'rb').read(), open(root + '/tmp/m_a.mp4', 'rb').read()
state = {'n': 0, 'deny': 0, 'err': None, 'opts': None}
class Up(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        if state['deny'] > 0 and '/v' in self.path:
            state['deny'] -= 1; self.send_response(403); self.send_header('Content-Length', '0'); self.end_headers(); return
        d = V if '/v' in self.path else A; a, b = map(int, self.headers['Range'][6:].split('-')); p = d[a:b + 1]
        self.send_response(206 if p else 416); self.send_header('Content-Length', str(len(p))); self.end_headers(); self.wfile.write(p)
up = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Up); threading.Thread(target=up.serve_forever, daemon=True).start()
U = 'http://127.0.0.1:%d' % up.server_port
y = types.ModuleType('yt_dlp'); y.utils = types.SimpleNamespace(DownloadError=type('DownloadError', (Exception,), {}))
class YDL:
    def __init__(s, o): state['opts'] = o
    def __enter__(s): return s
    def __exit__(s, *a): pass
    def extract_info(s, u, download):
        state['n'] += 1
        if state['err']: raise y.utils.DownloadError(state['err'])
        f = lambda i, v, a, **k: dict(format_id=i, protocol='https', vcodec=v, acodec=a, http_headers={'User-Agent': 'x'}, **k)
        return dict(title='T\u00e9st', channel='Ch', duration=60, formats=[f('18', 'avc1.42001E', 'mp4a.40.2', url=U + '/m', ext='mp4', height=360),
            f('160', 'avc1.4d400c', 'none', url=U + '/v?expire=%d' % (time.time() + 9999), ext='mp4', width=256, height=144, fps=25, filesize=len(V), tbr=110),
            f('278', 'vp9', 'none', url=U + '/v', ext='webm', height=144), f('140', 'none', 'mp4a.40.2', url=U + '/a', ext='m4a', filesize=len(A), language_preference=-1),
            dict(format_id='sb', protocol='mhtml', url='x')])
y.YoutubeDL = YDL; sys.modules['yt_dlp'] = y
import keytube_helper as h
h.Handler.code = '123456'; s = h.ThreadingHTTPServer(('127.0.0.1', int(os.environ.get('PORT', 0))), h.Handler); threading.Thread(target=s.serve_forever, daemon=True).start()
c = http.client.HTTPConnection('127.0.0.1', s.server_port)
def g(p): c.request('GET', p); r = c.getresponse(); return r.status, r.read()
if 'serve' in sys.argv: print('serving', s.server_port, flush=True); time.sleep(120)
bad = 0
def ok(n, x):
    global bad; print(('ok     ' if x else 'WRONG  ') + n); bad += not x
ok('wrong code', g('/video?id=aaaaaaaaaaa&k=000000')[0] == 403); ok('bad id', g('/video?id=../../etc&k=123456')[0] == 400)
st, b = g('/video?id=aaaaaaaaaaa&k=123456'); j = json.loads(b); F = j['streamingData']['adaptiveFormats']
ok('only H.264 and AAC offered', sorted(f['itag'] for f in F) == [140, 160]); ok('address on the helper', all(f['url'].startswith('http://127.0.0.1:%d/s?' % s.server_port) for f in F))
u = [f['url'] for f in F if f['itag'] == 160][0].split(str(s.server_port), 1)[1]
ok('piece exact', g(u + '&range=1000-50000') == (200, V[1000:50001])); ok('end of file', g(u + '&range=%d-%d' % (len(V) - 10, len(V) + 500))[1] == V[-10:])
ok('too big a piece refused', g(u + '&range=0-99999999')[0] == 400); ok('one lookup for all', state['n'] == 1)
h._cache['aaaaaaaaaaa']['made'] -= 60; state['deny'] = 1; ok('refused piece: new address, then fine', g(u + '&range=0-99') == (200, V[:100]) and state['n'] == 2)
ok('no login file: not passed on', 'cookiefile' not in state['opts']); open(h.COOKIES, 'w').write('x')
state['err'] = "\x1b[0;31mERROR:\x1b[0m [youtube] bbbbbbbbbbb: Sign in to confirm you\u2019re not a bot. Use --cookies"; st, b = g('/video?id=bbbbbbbbbbb&k=123456')
ok('clear reason for the phone', 'new cookies.txt' in json.loads(b)['playabilityStatus']['reason']); ok('login file used', state['opts']['cookiefile'] == h.COOKIES)
print('FAILED' if bad else 'ALL PASS'); sys.exit(bad)
