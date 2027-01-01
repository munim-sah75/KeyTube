#!/usr/bin/env python3
"""KeyTube helper: runs on your own PC (or an old Android phone) at home.

The Nokia asks it for a video. The helper gets the video from YouTube with your own login
(cookies.txt in this folder) and passes the small 144p/240p pieces on to the phone.
Your login file stays on this computer. Only devices in your home network can connect,
and they need the code shown at the start.
"""
import hmac
import ipaddress
import json
import os
import re
import secrets
import shutil
import socket
import sys
import threading
import time
import urllib.error
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit

VERSION = '1.0'
PORT = 8099
HERE = os.path.dirname(os.path.abspath(__file__))
COOKIES = os.path.join(HERE, 'cookies.txt')
CONFIG = os.path.join(HERE, 'helper_config.json')
TEST_VIDEO = 'aqz-KE-bpKQ'          # Big Buck Bunny
MAX_PIECE = 16 * 1024 * 1024
ID = re.compile(r'[A-Za-z0-9_-]{11}')

_locks, _locks_guard, _cache = {}, threading.Lock(), {}


class Refused(Exception):
    """A reason the phone can show."""


def say(text):
    print(time.strftime('%H:%M:%S ') + text, flush=True)


# ---------------------------------------------------------------- YouTube
def runtimes():
    """JavaScript programs yt-dlp may use for YouTube's link puzzle."""
    here = os.path.dirname(sys.executable)
    found = {}
    for name, exe in (('deno', 'deno'), ('node', 'node'), ('bun', 'bun'), ('quickjs', 'qjs')):
        path = shutil.which(exe, path=here) or shutil.which(exe)
        if path:
            found[name] = {'path': path}
    return found


def explain(err):
    text = re.sub(r'\x1b\[[0-9;]*m', '', str(err)).replace('ERROR: ', '')
    text = re.sub(r'^\[[^\]]+\]\s*(\S+:\s*)?', '', text)
    if 'not a bot' in text:
        if os.path.isfile(COOKIES):
            return 'YouTube does not accept the login file. Make a new cookies.txt on the PC.'
        return 'YouTube wants a login. Put cookies.txt in the helper folder on the PC.'
    return text.split('. ')[0][:160]


def extract(video_id):
    import yt_dlp

    class Quiet:
        def debug(self, m): pass
        info = debug
        def warning(self, m): say('  yt-dlp: ' + re.sub(r'\x1b\[[0-9;]*m', '', m)[:200])
        def error(self, m): pass

    opts = {'quiet': True, 'noplaylist': True, 'skip_download': True, 'logger': Quiet(), 'socket_timeout': 20,
            'ignore_no_formats_error': False, 'format': 'all'}
    rt = runtimes()
    if rt:
        opts['js_runtimes'] = rt
    if os.path.isfile(COOKIES):
        opts['cookiefile'] = COOKIES
    try:
        with yt_dlp.YoutubeDL(opts) as ydl:
            return ydl.extract_info('https://www.youtube.com/watch?v=' + video_id, download=False)
    except yt_dlp.utils.DownloadError as e:
        raise Refused(explain(e)) from e


def usable(f):
    """Separate H.264 pictures or AAC sound with a plain address: what the phone's player reads."""
    if f.get('protocol') != 'https' or not f.get('url') or f.get('has_drm'):
        return None
    v, a = f.get('vcodec') or 'none', f.get('acodec') or 'none'
    if v.startswith('avc1') and a == 'none':
        return 'video'
    if v == 'none' and a.startswith('mp4a') and f.get('ext') in ('m4a', 'mp4'):
        return 'audio'
    return None


def get_video(video_id, fresh=False):
    """The video's streams, kept until shortly before YouTube's addresses run out."""
    with _locks_guard:
        lock = _locks.setdefault(video_id, threading.Lock())
    with lock:
        old = _cache.get(video_id)
        if old and old['until'] > time.time() and not (fresh and time.time() - old['made'] > 20):
            return old
        t = time.time()
        info = extract(video_id)
        if info.get('is_live'):
            raise Refused('Live videos are not supported yet.')
        streams, until = {}, time.time() + 3 * 3600
        for f in info.get('formats') or []:
            kind = usable(f)
            if not kind or (kind == 'video' and (f.get('height') or 9999) > 480):
                continue
            streams[str(f['format_id'])] = dict(kind=kind, f=f)
            m = re.search(r'[?&/]expire[=/](\d+)', f['url'])
            if m:
                until = min(until, int(m.group(1)) - 300)
        kinds = {s['kind'] for s in streams.values()}
        if kinds != {'video', 'audio'}:
            have = sorted({'%s/%s/%s' % (f.get('protocol'), (f.get('vcodec') or '')[:4], (f.get('acodec') or '')[:4])
                           for f in info.get('formats') or []})
            say('  no fitting streams for %s. YouTube offered: %s' % (video_id, ', '.join(have) or 'nothing'))
            raise Refused('YouTube gave no H.264 video for this one.')
        v = dict(id=video_id, info=info, streams=streams, until=until, made=time.time())
        _cache[video_id] = v
        while len(_cache) > 30:
            _cache.pop(next(iter(_cache)))
        say('  %s ready in %.1f s (%s)' % (video_id, time.time() - t, 'with login' if os.path.isfile(COOKIES) else 'without login'))
        return v


def answer(v, base, code):
    """The same form as YouTube's own answer, so the phone reads both with one piece of code."""
    fmts = []
    for sid, s in v['streams'].items():
        f = s['f']
        codec = f['vcodec'] if s['kind'] == 'video' else f['acodec']
        itag = re.match(r'\d+', sid)
        d = {'itag': int(itag.group()) if itag else 0,
             'url': '%s/s?k=%s&id=%s&f=%s' % (base, code, v['id'], sid),
             'mimeType': '%s/mp4; codecs="%s"' % (s['kind'], codec),
             'bitrate': int((f.get('tbr') or 0) * 1000),
             'approxDurationMs': str(int((v['info'].get('duration') or 0) * 1000))}
        if f.get('filesize'):
            d['contentLength'] = str(f['filesize'])
        if s['kind'] == 'video':
            d.update(width=f.get('width') or 0, height=f.get('height') or 0, fps=int(f.get('fps') or 0))
        elif f.get('language_preference') is not None:
            d['audioTrack'] = {'id': str(f.get('language') or ''), 'audioIsDefault': f['language_preference'] >= 0}
        fmts.append(d)
    i = v['info']
    return {'playabilityStatus': {'status': 'OK'},
            'videoDetails': {'videoId': v['id'], 'title': i.get('title') or '', 'author': i.get('channel') or i.get('uploader') or '',
                             'lengthSeconds': str(int(i.get('duration') or 0))},
            'streamingData': {'expiresInSeconds': str(int(v['until'] - time.time())), 'adaptiveFormats': fmts}}


def fetch_piece(video_id, sid, first, last):
    for attempt in (0, 1):
        v = get_video(video_id, fresh=attempt == 1)
        if sid not in v['streams']:
            raise Refused('This quality is gone. Play the video again.')
        f = v['streams'][sid]['f']
        req = urllib.request.Request(f['url'], headers=dict(f.get('http_headers') or {}, Range='bytes=%d-%d' % (first, last)))
        try:
            with urllib.request.urlopen(req, timeout=25) as r:
                if r.status == 200 and first:
                    raise Refused('YouTube ignored the requested part.')
                return r.read(last - first + 1)
        except urllib.error.HTTPError as e:
            if e.code == 416:
                return b''
            say('  piece refused by YouTube: %d%s' % (e.code, ', getting new addresses' if not attempt else ''))
            if attempt:
                raise
    raise Refused('no data')


# ---------------------------------------------------------------- the phone's side
class Handler(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    server_version = 'KeyTubeHelper/' + VERSION
    sys_version = ''
    timeout = 60
    code = ''

    def log_message(self, *a): pass

    def send(self, status, body, kind='application/json'):
        if not isinstance(body, bytes):
            body = json.dumps(body).encode()
        self.send_response(status)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        ip = ipaddress.ip_address(self.client_address[0])
        if not (ip.is_private or ip.is_loopback):
            self.close_connection = True
            return self.send(403, {'error': 'home network only'})
        u = urlsplit(self.path)
        q = {k: v[0] for k, v in parse_qs(u.query).items()}
        if not hmac.compare_digest(q.get('k', '').encode(), self.code.encode()):
            time.sleep(1)
            say('%s: wrong code' % ip)
            return self.send(403, {'error': 'wrong code'})
        if not ID.fullmatch(q.get('id', '')):
            return self.send(400, {'error': 'bad video id'})
        try:
            if u.path == '/video':
                say('%s: video %s' % (ip, q['id']))
                host = self.headers.get('Host') or ''
                if not re.fullmatch(r'[0-9.]+(:\d+)?', host):
                    host = '%s:%d' % self.connection.getsockname()[:2]
                return self.send(200, answer(get_video(q['id']), 'http://' + host, self.code))
            if u.path == '/s':
                m = re.fullmatch(r'(\d{1,12})-(\d{1,12})', q.get('range', ''))
                if not m or not 0 <= int(m[2]) - int(m[1]) < MAX_PIECE:
                    return self.send(400, {'error': 'bad range'})
                return self.send(200, fetch_piece(q['id'], q.get('f', ''), int(m[1]), int(m[2])), 'application/octet-stream')
            return self.send(404, {'error': 'not found'})
        except Refused as e:
            say('  not possible: %s' % e)
            if u.path == '/video':
                return self.send(200, {'playabilityStatus': {'status': 'ERROR', 'reason': str(e)}})
            return self.send(410, {'error': str(e)})
        except (ConnectionError, socket.timeout, TimeoutError):
            self.close_connection = True
        except urllib.error.HTTPError as e:
            return self.send(403 if e.code == 403 else 502, {'error': 'YouTube %d' % e.code})
        except Exception as e:
            say('  problem: %s: %s' % (type(e).__name__, e))
            if u.path == '/video':
                return self.send(200, {'playabilityStatus': {'status': 'ERROR', 'reason': 'Helper problem: ' + str(e)[:120]}})
            return self.send(502, {'error': type(e).__name__})


def home_ips():
    out = []
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(('10.255.255.255', 1))          # sends nothing; shows which address is in use
        out.append(s.getsockname()[0])
        s.close()
    except OSError:
        pass
    try:
        out += socket.gethostbyname_ex(socket.gethostname())[2]
    except OSError:
        pass
    good = []
    for ip in out:
        a = ipaddress.ip_address(ip)
        if a.is_private and not a.is_loopback and not a.is_link_local and ip not in good:
            good.append(ip)
    return good


def load_code():
    try:
        with open(CONFIG, encoding='utf-8') as f:
            code = str(json.load(f)['code'])
        if re.fullmatch(r'\d{6}', code):
            return code
    except (OSError, ValueError, KeyError):
        pass
    code = '%06d' % secrets.randbelow(10 ** 6)
    with open(CONFIG, 'w', encoding='utf-8') as f:
        json.dump({'code': code}, f)
    return code


def self_test():
    say('Testing YouTube...')
    try:
        v = get_video(TEST_VIDEO)
        sid = min((s for s in v['streams'] if v['streams'][s]['kind'] == 'video'), key=lambda s: v['streams'][s]['f'].get('height') or 0)
        n = len(fetch_piece(TEST_VIDEO, sid, 0, 65535))
        say('YouTube test OK (%sp, %d bytes). The phone can start.' % (v['streams'][sid]['f'].get('height'), n))
    except Exception as e:
        say('YouTube test FAILED: %s' % (e if isinstance(e, Refused) else '%s: %s' % (type(e).__name__, e)))


def main():
    if '--test' in sys.argv:
        return self_test()
    Handler.code = load_code()
    try:
        server = ThreadingHTTPServer(('0.0.0.0', PORT), Handler)
    except OSError as e:
        print('Port %d is in use. Is the helper already running? (%s)' % (PORT, e))
        return
    server.daemon_threads = True
    print('=' * 60 + '\n KeyTube helper ' + VERSION)
    print(' Login file cookies.txt: ' + ('found' if os.path.isfile(COOKIES) else 'NOT FOUND in ' + HERE))
    rt = runtimes()
    print(' JavaScript program: ' + (', '.join(rt) if rt else 'none (install Deno or Node.js)'))
    print('\n On the Nokia: KeyTube > You > Settings > Video helper. Type:')
    for ip in home_ips() or ['<address of this computer>']:
        print('\n     %s/%s' % (ip, Handler.code))
    print('\n Keep this window open while you watch. Ctrl+C stops it.\n' + '=' * 60, flush=True)
    threading.Thread(target=self_test, daemon=True).start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
