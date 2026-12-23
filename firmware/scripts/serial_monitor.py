"""Live serial monitor for the BK7258 board (UART0 via CH340N).

  python firmware/scripts/serial_monitor.py [COMx]

- Shows the log with highlights (keys, VAD, speech-to-text, replies, errors) and hides the
  periodic counter spam (shown again with --all).
- Writes everything to firmware/out/serial.log so another tool (or Claude) can read it.
- Lines put into firmware/out/serial_cmd.txt are sent to the board as CLI commands, then the file is deleted.
- While firmware/out/serial_pause exists the port is released (e.g. for flashing) and reopened afterwards.
RTS and DTR are kept low: RTS drives the module reset through D4.
"""
import os, re, sys, time
import serial
from serial.tools import list_ports

sys.stdout.reconfigure(errors="replace")     # GBK consoles cannot print every byte

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'out')
LOG, CMD, PAUSE = (os.path.join(OUT, n) for n in ('serial.log', 'serial_cmd.txt', 'serial_pause'))
SHOW_ALL = '--all' in sys.argv
args = [a for a in sys.argv[1:] if not a.startswith('--')]

os.system('')  # enable ANSI colours in the Windows console
C = dict(r='\033[91m', g='\033[92m', y='\033[93m', b='\033[94m', m='\033[95m', c='\033[96m', d='\033[90m', x='\033[0m')
RULES = [
    (re.compile(r'GPIO \d+ (short|long|double) press'), 'm', '按键'),
    (re.compile(r'vad state|start record|stop record'), 'y', 'VAD'),
    (re.compile(r'MICLVL'), 'y', '麦克风'),
    (re.compile(r'"type":"stt"'), 'g', '识别'),
    (re.compile(r'"type":"tts","state":"sentence_start"'), 'c', '回复'),
    (re.compile(r'"type":"llm"'), 'c', '表情'),
    (re.compile(r'websocket (connected|disconnect)|STA got ip|dev is active|dialog start'), 'b', '状态'),
    (re.compile(r':E\(|\berror\b|fail', re.I), 'r', '错误'),
]
SPAM = re.compile(r'count_ut|# -\d+$|MP3_DECO|AUD_PIPE|AUD_ELE|http:D|AUD_MEM')
TXT = re.compile(r'"text":"([^"]*)"')


def find_port():
    if args:
        return args[0]
    for p in list_ports.comports():
        if p.vid == 0x1A86:
            return p.device
    return None


def show(line):
    if SPAM.search(line) and not SHOW_ALL:
        return
    for rx, col, tag in RULES:
        if rx.search(line):
            m = TXT.search(line)
            extra = f'  >>> {m.group(1)}' if m and tag in ('识别', '回复') else ''
            print(f"{C[col]}[{tag}] {line}{extra}{C['x']}")
            return
    print(f"{C['d']}{line}{C['x']}")


def main():
    os.makedirs(OUT, exist_ok=True)
    log = open(LOG, 'a', encoding='utf-8')
    print(f"{C['g']}串口监视器：日志写入 {os.path.abspath(LOG)}，Ctrl-C 退出{C['x']}")
    s, buf = None, b''
    while True:
        if os.path.exists(PAUSE):
            if s:
                s.close(); s = None
                print(f"{C['y']}== 已释放串口（烧录中）=={C['x']}")
            time.sleep(0.5); continue
        if s is None:
            port = find_port()
            try:
                s = serial.Serial()
                s.port, s.baudrate, s.timeout = port, 115200, 0.1
                s.rts = False; s.dtr = False
                s.open()
                print(f"{C['g']}== 已连接 {port} 115200 =={C['x']}")
            except Exception:
                s = None
                time.sleep(1); continue
        try:
            if os.path.exists(CMD):
                cmds = open(CMD, encoding='utf-8').read().splitlines()
                os.remove(CMD)
                for c in filter(None, (c.strip() for c in cmds)):
                    print(f"{C['m']}>> {c}{C['x']}")
                    s.write(c.encode() + b'\r\n')
            buf += s.read(4096)
        except Exception:
            print(f"{C['y']}== 串口断开，等待重连 =={C['x']}")
            try: s.close()
            except Exception: pass
            s = None; continue
        *lines, buf = buf.split(b'\n')
        for raw in lines:
            line = raw.decode('utf-8', 'replace').rstrip('\r')
            log.write(time.strftime('%H:%M:%S ') + line + '\n')
            show(line)
        log.flush()


if __name__ == '__main__':
    try:
        main()
    except KeyboardInterrupt:
        pass
