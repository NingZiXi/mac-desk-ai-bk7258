"""Serve out/release (scripts/release.py) to the board, and broken variants of it, to test online updates.

    python scripts/ota_server.py 192.168.4.3
Then on the board:  ap_cmd update check http://192.168.4.3:8070/ok/update.txt
    ok/     as it is                          cut/    the connection drops half way through the package
    bad/    one byte of the package changed   forged/ update.txt changed after it was signed
Plain HTTP without a password: run it only while testing. Nothing else is served.
"""
import glob, os, sys, time
from http.server import BaseHTTPRequestHandler, HTTPServer

folder = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../out/release')
FILES = {os.path.basename(f): open(f, 'rb').read() for f in glob.glob(os.path.join(folder, '*'))}


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        kind, _, name = self.path.strip('/').partition('/')
        if kind not in ('ok', 'cut', 'bad', 'forged') or name not in FILES:
            return self.send_error(404)
        body = bytearray(FILES[name])
        end = len(body)
        if kind == 'forged' and name == 'update.txt':
            body = body.replace(b'"version": "', b'"version": "9')
            end = len(body)
        elif name != 'update.txt':
            end = end // 2 if kind == 'cut' else end
            if kind == 'bad':
                body[end // 2] ^= 0xFF
        self.send_response(200)
        self.send_header('Content-Type', 'application/octet-stream')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        t = time.time()
        try:
            self.wfile.write(body[:end])
        finally:
            print(f'{self.path}: up to {end} of {len(body)} bytes, {time.time() - t:.1f} s', flush=True)


HTTPServer((sys.argv[1], 8070), Handler).serve_forever()
