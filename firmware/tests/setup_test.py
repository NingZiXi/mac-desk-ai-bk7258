#!/usr/bin/env python3
"""Tests the Wi-Fi setup: the reader of the page's requests (net_config/setup_http.c), the name server (cp/captive_dns/
dns_reply.c), both also with broken and random input, and the QR code (ui/qr.c; read back if OpenCV is installed).
  setup_test.py [address]    with an address: also asks the board, after "ap_cmd env page" on it"""
import ctypes as C, json, os, random, subprocess, sys
from urllib.parse import urlencode
here = os.path.dirname(os.path.abspath(__file__)); src = os.path.join(here, '../app/ap/main/net_config'); lib = os.path.join(here, 'setup.dll.exe')
subprocess.run([os.environ.get('CC', 'gcc'), '-O2', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC', '-static-libgcc', '-o', lib, os.path.join(src, 'setup_http.c'),
               os.path.join(here, '../app/cp/captive_dns/dns_reply.c'), os.path.join(here, '../app/ap/main/ui/qr.c')], check=True)
L = C.CDLL(lib); CAP = 2047

class Req(C.Structure): _fields_ = [('post', C.c_bool), ('path', C.c_char_p), ('body', C.c_char_p)]

def guarded(n): b = C.create_string_buffer(b'\xa5' * (n + 32), n + 32); return b
def intact(b, n): assert b.raw[n:] == b'\xa5' * 32, 'wrote past the end'

def parse(data):
    b = guarded(CAP + 1); C.memmove(b, data + b'\0', len(data) + 1); r = Req()
    s = L.setup_http_parse(b, len(data), CAP, C.byref(r)); intact(b, CAP + 1)
    return (s, r.post, r.path, r.body) if s == 200 else (s,)

def field(body, name, size=33):
    b = guarded(size); n = L.setup_form_get(body, name.encode(), b, size); intact(b, size)
    return n if n < 0 else b.value

def names(l, size=4096):
    a = ((C.c_char * 33) * max(len(l), 1))(*[(C.c_char * 33)(*x) for x in l]); b = guarded(size)
    n = L.setup_json_names(a, len(l), b, size); intact(b, size); assert n == len(b.value) < size
    return json.loads(b.value.decode('utf8'))

def post(body, extra=b''): return b'POST / HTTP/1.1\r\nHost: a\r\n' + extra + b'Content-Length: %d\r\n\r\n' % len(body) + body

n = 0
def eq(a, b):
    global n; n += 1
    assert a == b, (a, b)

eq(parse(b'GET /scan?x=1 HTTP/1.1\r\nHost: a\r\n\r\n'), (200, False, b'/scan', b''))
form = urlencode({'ssid': '我家 的&=Wi-Fi+5%', 'password': 'p&=+ %"\\密'}).encode(); full = post(form)
eq(parse(full), (200, True, b'/', form)); eq(parse(full.replace(b'Content-L', b'cONTENT-l')), (200, True, b'/', form))
for k in range(len(full)): eq(parse(full[:k]), (0,)) if k >= 5 else None
eq(field(form, 'ssid'), '我家 的&=Wi-Fi+5%'.encode()); eq(field(form, 'password', 65), 'p&=+ %"\\密'.encode())
eq(field(b'password=x&ssid=y', 'ssid'), b'y'); eq(field(b'xssid=n&ssid=y', 'ssid'), b'y'); eq(field(b'a=1', 'ssid'), -1); eq(field(b'ssid=', 'ssid'), b'')
eq(field(b'ssid=' + b'a' * 32, 'ssid'), b'a' * 32); eq(field(b'ssid=' + b'a' * 33, 'ssid'), -2); eq(field(b'password=' + b'a' * 5000, 'password', 65), -2)
for bad in (b'ssid=%', b'ssid=%4', b'ssid=%zz', b'ssid=%00a', b'ssid=%0a'): eq(field(bad, 'ssid'), -2)
for d, s in ((b'PUT / HTTP/1.1\r\n\r\n', 405), (b'GET nothing\r\n\r\n', 400), (b'GET /\r\n\r\n', 400), (b'POST / HTTP/1.1\r\n\r\n', 411),
             (b'POST / HTTP/1.1\r\nContent-Length: -1\r\n\r\n', 400), (b'POST / HTTP/1.1\r\nContent-Length: 99999999999999999999\r\n\r\n', 413),
             (b'POST / HTTP/1.1\r\nContent-Length: 1\r\nContent-Length: 2\r\n\r\nab', 400), (b'POST / HTTP/1.1\r\nContent-Length: 2047\r\n\r\n', 413),
             (b'GET / HTTP/1.1\r\nX: ' + b'a' * CAP, 431), (b'GET /\0 HTTP/1.1\r\n\r\n', 400)): eq(parse(d[:CAP]), (s,))
eq(names([]), []); eq(names([b'a"b\\c\x01', '家'.encode(), b'\xc4\xe3', b'\xe4\xb8', b'']), ['a"b\\c\x01', '家'])
eq(len(names([b'\x01' * 32] * 32)), 20); eq(names([b'\x01' * 32] * 3, 210), ['\x01' * 32])
R = random.Random(1)
for i in range(200000):
    d = bytearray(full if i % 2 else b'GET / HTTP/1.1\r\nHost: a\r\n\r\n')
    for _ in range(R.randint(1, 6)):
        k = R.randrange(len(d)); d[k:k + R.randint(0, 3)] = bytes(R.choice(b'\r\n %&=:/0123456789abcPOST\xff\0') for _ in range(R.randint(0, 3)))
    r = parse(bytes(d[:CAP])); assert r[0] in (0, 200, 400, 405, 411, 413, 431), r
    if r[0] == 200: field(r[3], 'ssid'); field(r[3], 'password', 65)
    if i % 10 == 0: names([bytes(R.randrange(1, 256) for _ in range(R.randint(1, 32))) for _ in range(R.randint(0, 32))], R.choice((4096, 300, 20)))
print(f'reader: {n} cases and 200000 broken requests ok')

IP = bytes((192, 168, 188, 1))
def dns(q, size=300):
    b = guarded(size); n = L.dns_reply(q, len(q), IP, b, size); intact(b, size); assert 0 <= n <= size
    return b.raw[:n]
def question(name, kind=1, extra=b'', count=1): return b'\x12\x34\1\0' + bytes((0, count, 0, 0, 0, 0, 0, len(extra) > 0)) + b''.join(bytes([len(x)]) + x.encode() for x in name.split('.')) + b'\0' + bytes((0, kind, 0, 1)) + extra
EDNS = b'\0\0\x29\x10\0\0\0\0\0\0\0'       # most phones add this
for host in ('captive.apple.com', 'connectivitycheck.gstatic.com', 'connect.rom.miui.com', 'a'):
    for extra in (b'', EDNS):
        q = question(host, 1, extra); a = dns(q); e = len(question(host))
        eq(a, b'\x12\x34\x85\x80\0\1\0\1\0\0\0\0' + q[12:e] + b'\xc0\x0c\0\1\0\1\0\0\0\x0a\0\4' + IP)
    for kind in (28, 65): eq(dns(question(host, kind)), b'\x12\x34\x85\x80\0\1\0\0\0\0\0\0' + question(host, kind)[12:])
q = question('captive.apple.com')
for k in range(len(q)): eq(dns(q[:k]), b'')
eq(dns(q, 40), b''); eq(dns(dns(q)), b''); eq(dns(question('a', count=2)), b'')
for i in range(100000):
    d = bytearray(q)
    for _ in range(R.randint(1, 5)): d[R.randrange(len(d))] = R.randrange(256)
    dns(bytes(d) + bytes(R.randrange(256) for _ in range(R.randint(0, 9))), R.choice((300, 60, 20)))
print('name server: ok, also 100000 broken questions')

def qr(t):
    b = guarded(625); ok = L.qr_make(t, b) & 1; intact(b, 625); return b.raw[:625] if ok else None
eq(qr(b'x' * 33), None)
try: import cv2, numpy as np
except ImportError: print('QR code: not read back, no OpenCV')
else:
    ok = 0; texts = [f'WIFI:T:nopass;S:MacDesk-{R.randrange(65536):04X};;' for _ in range(200)]
    for t in texts:
        img = np.pad(255 - 255 * np.frombuffer(qr(t.encode()), np.uint8).reshape(25, 25), 3, constant_values=255)
        ok += cv2.QRCodeDetector().detectAndDecode(cv2.resize(img, None, fx=8, fy=8, interpolation=0))[0] == t
    print(f'QR code: {ok} of {len(texts)} read back'); assert ok > 190

if len(sys.argv) > 1:
    import socket, time, urllib.request as U, urllib.error
    host = sys.argv[1]; url = f'http://{host}/'
    def ask(path='', data=None):
        t = time.time()
        try: r = U.urlopen(url + path, data, timeout=15); return r.status, r.read(), time.time() - t
        except urllib.error.HTTPError as e: return e.code, e.read(), time.time() - t
    sys.path.insert(0, os.path.join(here, '../scripts')); from gen_setup_page import page; want = page().encode()
    for i in range(30): s, b, t = ask(); assert (s, b) == (200, want), (s, len(b))
    print(f'page: 30 times complete, last {t * 1000:.0f} ms')
    class Stay(U.HTTPRedirectHandler):
        def redirect_request(self, *a): return None
    for path in ('generate_204', 'hotspot-detect.html', 'connecttest.txt'):     # what phones and PCs look at
        try: U.build_opener(Stay).open(url + path, timeout=5); assert 0, 'no redirect'
        except urllib.error.HTTPError as e: assert (e.code, e.headers['Location']) == (302, url), (e.code, e.headers['Location'])
    for name in ('captive.apple.com', 'connectivitycheck.gstatic.com'):
        x = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); x.settimeout(3); x.sendto(question(name, 1, EDNS), (host, 53))
        try: a = x.recv(600)
        except TimeoutError: print('name server: no answer; some VPN and proxy programs on the PC block this'); break
        assert a[3] & 15 == 0 and a[-4:] == socket.inet_aton(host), a
    else: print('name server ok')
    print('redirect ok')
    for i in range(3): s, b, t = ask('scan'); print(f'scan: {s}, {len(json.loads(b))} networks, {t:.1f} s')
    print('form:', [ask('', urlencode(d).encode())[0] for d in ({'ssid': '测试', 'password': '12345678'}, {'ssid': '测试'}, {'ssid': '', 'password': 'x'}, {'ssid': 'a' * 33}, {'ssid': 'a', 'password': 'short'}, {'ssid': 'a', 'password': 'b' * 65})], 'want [200, 200, 400, 400, 400, 400]')
    idle = [socket.create_connection((host, 80), 5) for _ in range(6)]; s, b, t = ask(); print(f'with 6 silent connections open: {s}, {t * 1000:.0f} ms'); [x.close() for x in idle]
    for i in range(60):
        x = socket.create_connection((host, 80), 5)
        try: x.sendall(bytes(R.randrange(256) for _ in range(R.randint(1, 4000)))); x.close() if i % 2 else (x.settimeout(1), x.recv(100))
        except OSError: pass
        finally: x.close()
    x = socket.create_connection((host, 80), 5)
    for k in full: x.sendall(bytes([k]))
    print('one byte at a time:', x.recv(20)); x.close()
    s, b, t = ask(); assert b == want; print(f'after 60 junk requests: {s}, {t * 1000:.0f} ms')
