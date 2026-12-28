#!/usr/bin/env python3
"""Sign out/app_pack.rbl for online updates, into out/release/, and publish it.

    python scripts/release.py "what is new, one short line"
    python scripts/release.py --publish      puts out/release/ into the public repository: all devices will offer it
    python scripts/release.py --new-key      once: makes the key and app/ap/main/ota/update_key.h

The private key stays outside the repository (~/.mac-desk-ai/update_key.pem, or MAC_DESK_KEY). Whoever has it can
install firmware on every device; if it is lost, devices take new firmware only by USB. So keep a copy in a safe place.

update.txt: line 1 = signature (ECDSA P-256 of the SHA-256 of all that follows, r and s in hex), then JSON.
"""
import glob, hashlib, json, os, re, shutil, subprocess, sys, urllib.request
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, utils

FW = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
KEY = os.environ.get('MAC_DESK_KEY') or os.path.expanduser('~/.mac-desk-ai/update_key.pem')
KEY_H = os.path.join(FW, 'app/ap/main/ota/update_key.h')
COMMON = os.path.join(FW, 'app/ap/main/common/common.h')
DEVICE, LAYOUT, PARTITION = 'mac-desk-ai-bk7258', 1, 2856 * 1024     # as in update.c and auto_partitions.csv

REPO = 'NingZiXi/mac-desk-ai-releases'
HOSTS = ('gcore', 'testingcf', 'fastly', 'cdn')                     # .jsdelivr.net, as in common.h


def public(key):
    return key.public_key().public_bytes(serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint)


def new_key():
    if os.path.exists(KEY):
        sys.exit(f'{KEY} exists. Devices in use only accept that key.')
    key = ec.generate_private_key(ec.SECP256R1())
    os.makedirs(os.path.dirname(KEY), exist_ok=True)
    with open(KEY, 'xb') as f:
        f.write(key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
    p = public(key)
    rows = '\n'.join('    ' + ' '.join(f'0x{b:02x},' for b in p[i:i + 13]) for i in range(0, len(p), 13))
    with open(KEY_H, 'w', newline='\n') as f:
        f.write('// Public key of the firmware updates, made by scripts/release.py --new-key\n'
                f'static const uint8_t update_pub[{len(p)}] = {{\n{rows}\n}};\n')
    print(f'private key: {KEY}\nMake a copy of it and never commit it.')


def publish():
    src, repo = os.path.join(FW, 'out/release'), os.path.join(FW, 'out/releases')
    info = open(os.path.join(src, 'update.txt'), 'rb').read()
    new = json.loads(info[129:])
    git = lambda *a: subprocess.run(['git', '-C', repo, *a], check=True)
    if not os.path.isdir(repo):
        subprocess.run(['git', 'clone', f'https://github.com/{REPO}.git', repo], check=True)
    git('pull', '-q', '--ff-only')
    if os.path.exists(os.path.join(repo, new['file'])):
        sys.exit(f"{new['version']} is out already; the servers keep a file for good, so take a new version number")
    old = json.loads(open(os.path.join(repo, 'update.txt'), 'rb').read()[129:])['file'] if os.path.exists(os.path.join(repo, 'update.txt')) else ''
    for f in glob.glob(os.path.join(repo, '*.rbl')):        # the previous one stays: update.txt may be cached for hours
        if os.path.basename(f) != old:
            os.remove(f)
    for name in (new['file'], 'update.txt'):
        shutil.copyfile(os.path.join(src, name), os.path.join(repo, name))
    git('add', '-A')
    git('commit', '-qm', f"{new['version']}：{new['notes']}")
    git('push', '-q')
    ask = lambda url: urllib.request.urlopen(urllib.request.Request(url, headers={'User-Agent': 'curl/8'}), timeout=60).read()
    ask(f'https://purge.jsdelivr.net/gh/{REPO}@main/update.txt')
    for h in HOSTS:
        try:
            base = f'https://{h}.jsdelivr.net/gh/{REPO}@main/'
            same = ask(base + 'update.txt') == info
            pack = hashlib.sha256(ask(base + new['file'])).hexdigest() == new['sha256']
            print(f"{h}: update.txt {'new' if same else 'still the old one, up to 12 hours'}, package {'ok' if pack else 'WRONG'}")
        except OSError as e:
            print(f'{h}: {e}')


def main():
    if sys.argv[1:] == ['--publish']:
        return publish()
    if sys.argv[1:] == ['--new-key']:
        return new_key()
    notes = sys.argv[1] if len(sys.argv) > 1 else ''
    key = serialization.load_pem_private_key(open(KEY, 'rb').read(), None)
    if [int(x, 16) for x in re.findall(r'0x(..),', open(KEY_H).read())] != list(public(key)):
        sys.exit('the key does not belong to update_key.h: devices would refuse this')
    version = re.search(r'USER_AGENT_VER\s+"([\d.]+)"', open(COMMON, encoding='utf8').read()).group(1)
    pack = os.path.join(FW, 'out/app_pack.rbl')
    if os.path.getmtime(pack) < os.path.getmtime(COMMON):
        sys.exit('out/app_pack.rbl is older than common.h: build first')
    data = open(pack, 'rb').read()
    if data[:4] != b'RBL\0' or len(data) > PARTITION:
        sys.exit(f'not an update package or too big: {len(data)} of {PARTITION} bytes')
    if sum(1 if ord(c) < 128 else 2 for c in notes) > 24:
        sys.exit('the screen has room for 12 Chinese characters of notes')

    name = f'mac-desk-ai-{version}.rbl'
    body = json.dumps({'device': DEVICE, 'layout': LAYOUT, 'version': version, 'file': name, 'size': len(data),
                       'sha256': hashlib.sha256(data).hexdigest(), 'notes': notes}, ensure_ascii=False, indent=1).encode()
    r, s = utils.decode_dss_signature(key.sign(body, ec.ECDSA(hashes.SHA256())))
    out = os.path.join(FW, 'out/release')
    os.makedirs(out, exist_ok=True)
    shutil.copyfile(pack, os.path.join(out, name))
    with open(os.path.join(out, 'update.txt'), 'wb') as f:
        f.write(f'{r:064x}{s:064x}\n'.encode() + body)
    print(f'{version}: {len(data)} bytes -> {out}')


main()
