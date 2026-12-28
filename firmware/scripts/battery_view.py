"""Shows the battery of the board as a small web page on this computer: http://localhost:8765

  python firmware/scripts/battery_view.py [COMx]

Asks the board over the serial port every 10 s ("ap_cmd lcd sense") and keeps the readings in
firmware/out/battery.csv. While out/serial_pause (flash.ps1) or out/battery_pause (bf.sh) exists
the port is released. Without the USB cable there is no serial port: the page then says so.
RTS and DTR are kept low: RTS drives the module reset through D4.
"""
import json, os, re, sys, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import serial
from serial.tools import list_ports

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', 'out')
CSV = os.path.join(OUT, 'battery.csv')          # time, mV, %, usb, charging, full
PAUSES = [os.path.join(OUT, n) for n in ('serial_pause', 'battery_pause')]
PORT = 8765
EVERY = 10
BAT = re.compile(rb'BAT (-?\d+) %, (\d+) mV, usb (\d), charging (\d)(?:, full (\d))?')

lock = threading.Lock()
rows = []
link = 'wait'                                   # ok, wait, silent, paused, busy, gone


def find_port():
    if len(sys.argv) > 1:
        return sys.argv[1] if any(p.device == sys.argv[1] for p in list_ports.comports()) else None
    return next((p.device for p in list_ports.comports() if p.vid == 0x1A86), None)


def add(m):
    row = [int(time.time())] + [int(m.group(i) or 0) for i in (2, 1, 3, 4, 5)]
    with lock:
        rows.append(row)
    with open(CSV, 'a') as f:
        f.write(','.join(map(str, row)) + '\n')


def reader():
    global link
    s, buf, asked, heard = None, b'', 0, 0
    while True:
        try:
            if any(map(os.path.exists, PAUSES)):
                if s:
                    s.close()
                s, link = None, 'paused'
                time.sleep(0.3)
                continue
            if s is None:
                port = find_port()
                if not port:
                    link = 'gone'
                    time.sleep(1)
                    continue
                n = serial.Serial()
                n.port, n.baudrate, n.timeout, n.write_timeout = port, 115200, 0.2, 2
                n.rts = n.dtr = False
                try:
                    n.open()
                except serial.SerialException:
                    link = 'busy'               # another program has the port
                    time.sleep(2)
                    continue
                s, buf, asked, heard, link = n, b'', 0, time.time(), 'wait'
            if time.time() - asked > EVERY:
                asked = time.time()
                s.write(b'ap_cmd lcd sense\r\n')
            buf += s.read(4096)
            *lines, buf = buf.split(b'\n')
            for line in lines:
                m = BAT.search(line)
                if m:
                    add(m)
                    heard, link = time.time(), 'ok'
            if time.time() - heard > 3 * EVERY + 5:
                link = 'silent'
        except (serial.SerialException, OSError):   # the cable was pulled out
            try:
                s.close()
            except Exception:
                pass
            s = None
            time.sleep(1)


class Page(BaseHTTPRequestHandler):
    def do_GET(self):
        path = self.path.split('?')[0]
        if path == '/data':
            with lock:
                step = max(1, len(rows) // 1500)
                r = rows[:-60:step] + rows[-60:]
            body, kind = json.dumps({'now': int(time.time()), 'link': link, 'rows': r}).encode(), 'application/json'
        elif path == '/':
            with open(os.path.join(HERE, 'battery_view.html'), 'rb') as f:
                body, kind = f.read(), 'text/html; charset=utf-8'
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', kind)
        self.send_header('Cache-Control', 'no-store')
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *a):
        pass


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    if os.path.exists(CSV):
        with open(CSV) as f:
            for l in f:
                try:
                    r = [int(x) for x in l.split(',')]
                except ValueError:
                    continue
                if len(r) in (5, 6):        # older ones do not know "full"
                    rows.append((r + [0])[:6])
    web = ThreadingHTTPServer(('127.0.0.1', PORT), Page)
    threading.Thread(target=reader, daemon=True).start()
    print(f'http://localhost:{PORT}', flush=True)
    web.serve_forever()
