"""Serve one upgrade package to the board, and broken variants of it, to test OTA.

    python scripts/ota_server.py 192.168.4.3 [out/app_pack.rbl]
Then on the board:  ap_cmd http_ota http://192.168.4.3:8070/ok.rbl
    ok.rbl   the package        cut.rbl  the connection drops half way
    bad.rbl  one byte changed   anything else  404
Plain HTTP without a password: run it only while testing. Nothing but the package is served.
"""
import sys, time
from http.server import BaseHTTPRequestHandler, HTTPServer

data = open(sys.argv[2] if len(sys.argv) > 2 else 'out/app_pack.rbl', 'rb').read()
bad = bytearray(data)
bad[len(bad) // 2] ^= 0xFF
FILES = {'/ok.rbl': (data, len(data)), '/cut.rbl': (data, len(data) // 2), '/bad.rbl': (bytes(bad), len(bad))}


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path not in FILES:
            return self.send_error(404)
        body, end = FILES[self.path]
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
