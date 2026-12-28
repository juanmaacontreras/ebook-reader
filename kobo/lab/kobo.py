#!/usr/bin/env python3
"""A simulated Kobo: its own program on this PC, with our interface inside, a pretend Wi-Fi and a pretend Atril. No root, no network.

  kobo.py build                    the add-on (KoboRoot.tgz) and its drawings' program, with the Kobo's own toolchain
  kobo.py new ID [KEY=VALUE…]      a Kobo with an account and two books of Atril, and the add-on just built. STOCK=1: without it;
                                   TZ=file: another clock (a /etc/localtime); the rest is for atril.ts (WORDS, HISTORY, PACKAGE, OLD)
  kobo.py do ID OUT.png STEP…      what a person does, and a picture with each "=" (the list, in README.md)
  kobo.py eink ID OUT.png "NAME: STEP; STEP"…   how many times the e-ink blinks at each act, and what it showed each time that it went over all of it
kobo.py log ID                   what the add-on said, and what it asked Atril for
  kobo.py stop ID | start ID       off, and on again as it was
  kobo.py tests | gallery DIR      the C++ tests and every screen drawn with samples, on the Kobo's own Qt
"""
import hashlib, json, os, re, shutil, signal, sqlite3, struct, subprocess, sys, time, zlib
HERE = os.path.dirname(os.path.abspath(__file__)); KOBO = os.path.dirname(HERE); LAB = os.environ.get('ATRIL_LAB') or os.path.expanduser('~/.cache/atril-kobo')
W, H = 1072, 1448; QUIET = dict(stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
ACCOUNT = '11111111-2222-4333-8444-555555555555'; ATRIL = 'http://192.168.1.50:8123/functions/v1/kobo/token-de-prueba-0123456789'      # as in atril.ts


def tool(*cmd, at=KOBO, **k):
    """A command of the toolchain, with a folder as /src."""
    return subprocess.run(['bwrap', '--bind', f'{LAB}/tc', '/', '--dev', '/dev', '--proc', '/proc', '--tmpfs', '/tmp', '--bind', at, '/src', '--unshare-net', '--unshare-pid', '--chdir', '/src',
                           '--setenv', 'PATH', '/tc/arm-nickel-linux-gnueabihf/bin:/usr/bin:/bin', '--setenv', 'HOME', '/tmp', *cmd], **k)

def arm(*cmd, show=()):
    """An ARM program, with the Kobo's libraries and Qt's off-screen plugin. `show`: folders it can see."""
    r = f'{LAB}/rootfs'; see = [x for d in (KOBO, *show) for x in ('--bind', d, d)]
    return subprocess.run(['bwrap', *[x for d in ('usr', 'lib', 'etc', 'bin') for x in ('--ro-bind', f'{r}/{d}', f'/{d}')], '--proc', '/proc', '--dev', '/dev', '--tmpfs', '/tmp', '--ro-bind', f'{LAB}/qemu', '/qemu',
                           '--ro-bind', f'{LAB}/tc/tc/arm-nickel-linux-gnueabihf/arm-nickel-linux-gnueabihf/sysroot/usr/plugins/platforms', '/plugins/platforms', *see, '--chdir', KOBO, '--unshare-net', '--unshare-pid',
                           '--setenv', 'LD_LIBRARY_PATH', '/usr/local/Qt-5.2.1-arm/lib:/usr/local/Kobo:/usr/lib:/lib', '--setenv', 'QT_PLUGIN_PATH', '/plugins:/usr/local/Trolltech/QtEmbedded-4.6.2-arm/plugins', '--setenv', 'QT_QPA_PLATFORM', 'offscreen', '/qemu', *cmd])

def build(): r = tool('make', '-j8', 'all', 'gallery', capture_output=True, text=True); said = [l for l in r.stderr.split('\n') if 'error' in l or 'warning' in l]; print('\n'.join(said) or 'built'); return r.returncode
def tests():
    if tool('make', 'build/tests', 'TESTS_CXX=arm-nickel-linux-gnueabihf-g++', 'TESTS_PC=arm-nickel-linux-gnueabihf-pkg-config', stdout=subprocess.DEVNULL).returncode: return 1
    return arm('build/tests').returncode
def gallery(out): os.makedirs(out, exist_ok=True); return sum(arm('build/gallery', os.path.abspath(out), *dark, show=(os.path.abspath(out),)).returncode for dark in ([], ['--dark']))

def ours():
    """What the simulated Kobo needs of ours, compiled once: the stand-in for its screen, and a look inside Nickel (probe.cc)."""
    src = max(os.path.getmtime(f'{HERE}/{f}') for f in ('inside/shim.c', 'probe.cc')); vm = f'{LAB}/vm'
    if not os.path.exists(f'{vm}/probe.tgz') or os.path.getmtime(f'{vm}/probe.tgz') < src:
        os.makedirs(vm, exist_ok=True); [shutil.copy(f, vm) for f in (f'{HERE}/probe.cc', f'{HERE}/inside/shim.c', *(f'{KOBO}/NickelHook/{n}' for n in ('nh.c', 'nhplugin.h', 'NickelHook.h')))]
        open(f'{vm}/nhplugin.json', 'w').write('{"Keys": ["probe"]}')        # its own: of two with the same name, Qt loads only one
        tool('sh', '-ec', '''P=arm-nickel-linux-gnueabihf-; F="-O2 -march=armv7-a -mfpu=neon -mfloat-abi=hard -mthumb -fPIC -pthread"; Q="$(${P}pkg-config --cflags --libs Qt5Core Qt5Gui Qt5Widgets)"
            ${P}gcc $F -shared -o shim.so shim.c -ldl; moc nhplugin.h -o nhplugin.moc; ${P}gcc -std=gnu11 $F -c nh.c; ${P}g++ -xc++ -std=gnu++11 $F $Q -I. -c nhplugin.moc -o nhplugin.o; ${P}g++ -std=gnu++11 $F $Q -I. -c probe.cc
            D=root/usr/local/Kobo/imageformats; mkdir -p $D; ${P}g++ -shared -o $D/libprobe.so nh.o probe.o nhplugin.o -Wl,-soname,libprobe.so -Wl,-rpath,/usr/local/Kobo $Q -pthread -ldl; tar czf probe.tgz --owner=root --group=root -C root usr''', at=vm, check=True, stdout=subprocess.DEVNULL)
    for n in os.listdir(f'{HERE}/inside'): shutil.copy(f'{HERE}/inside/{n}', vm)
    return vm

def hardware(at):
    """The parts of the disk where a Clara BW says what it is."""
    fields = {0: 113, 1: 12, 4: 17, 5: 11, 7: 18, 8: 3, 9: 30, 10: 6, 14: 1, 16: 4, 17: 2, 19: 2, 27: 16, 29: 12, 31: 5, 32: 1, 38: 10, 45: 11, 63: 8, 13: 9}
    values = bytes(fields.get(k, 0) for k in range(77)); img = bytearray(1 << 20); block = b'HW CONFIG v3.8\0' + bytes([77]) + values; img[512:512 + len(block)] = block; img[2048:2048 + 13] = b'VM0000000001\n'
    open(f'{at}/hwcfg.img', 'wb').write(img); open(f'{at}/mmcblk0.img', 'wb').write(bytes(1 << 20))


class Kobo:
    def __init__(s, id): s.id = id; s.at = f'{LAB}/st/{id}'; s.over = f'{LAB}/ov/{id}'; s.shots = []

    # --- its programs: Nickel in a small world of its own, a bus, a pretend Wi-Fi and a pretend Atril
    def pid(s, name):
        try: p = int(open(f'{s.at}/{name}.pid').read())
        except (OSError, ValueError): return None
        return p if os.path.exists(f'/proc/{p}') else None
    def run(s, name, *cmd, env=None):
        p = subprocess.Popen(cmd, env=env, stdin=subprocess.DEVNULL, stdout=open(f'{s.at}/{name}.log', 'w'), stderr=subprocess.STDOUT, start_new_session=True); open(f'{s.at}/{name}.pid', 'w').write(str(p.pid))
    def within(s, *cmd, files=False, **k):
        """A command in its network; with `files`, one of its own."""
        c = open(f'/proc/{s.pid("nickel")}/task/{s.pid("nickel")}/children').read().split()[0]
        if files: cmd = ('env', '-i', 'PATH=/sbin:/bin:/usr/sbin:/usr/bin', 'LD_LIBRARY_PATH=/usr/local/Kobo', 'HOME=/', 'chroot', f'{s.over}/merged', '/bin/busybox', 'sh', '-c', ' '.join(cmd))
        return subprocess.run(['nsenter', '-t', c, '-U', '-n', *(('-m', '-p', '-u', '-i') if files else ()), '--preserve-credentials', *cmd], **k)
    def until(s, true, limit=30):
        t = time.time()
        while time.time() - t < limit:
            if true(): return True
            time.sleep(.1)
        return False
    def text(s, name):
        try: return open(f'{s.at}/{name}', errors='replace').read()
        except OSError: return ''

    def start(s, env=()):
        s.stop(); vm = ours()
        for d in ('onboard/.kobo', 'aux', 'pkg'): os.makedirs(f'{s.at}/{d}', exist_ok=True)
        os.makedirs(f'{s.over}/upper/etc', exist_ok=True); shutil.copy(dict(e.split('=', 1) for e in env).get('TZ', '/etc/localtime'), f'{s.over}/upper/etc/localtime')
        for n in ('nickel.log', 'syslog.txt', 'eink.log', 'bus', 'atril.log'):
            if os.path.exists(f'{s.at}/{n}'): os.remove(f'{s.at}/{n}')
        for n in ('event0', 'event1'):
            if not os.path.exists(f'{s.at}/{n}'): os.mkfifo(f'{s.at}/{n}')
        hardware(s.at); open(f'{s.at}/fb0.raw', 'wb').write(bytes(W * H * 4)); open(f'{s.at}/bus.conf', 'w').write(open(f'{HERE}/inside/bus.conf').read().replace('@SOCK@', f'{s.at}/bus'))
        s.run('bus', 'dbus-daemon', f'--config-file={s.at}/bus.conf', '--nofork', '--nopidfile', '--nosyslog'); s.until(lambda: os.path.exists(f'{s.at}/bus'))
        s.run('wifi', sys.executable, f'{HERE}/wifi.py', s.at)
        s.run('nickel', 'unshare', '--user', '--map-root-user', '--mount', '--pid', '--fork', '--net', '--uts', '--ipc', '--kill-child', 'bash', f'{HERE}/inside/enter.sh', env=dict(os.environ, ATRIL_LAB=LAB, OVER=s.over, STATE=s.at, VM=vm))
        def up():
            try: return b'192.168.1.50' in s.within('ip', 'addr', 'show', 'wlan0', capture_output=True).stdout
            except (OSError, IndexError): return False
        if not s.until(up): sys.exit(f'it did not start: {s.at}/nickel.log')
        c = open(f'/proc/{s.pid("nickel")}/task/{s.pid("nickel")}/children').read().split()[0]
        s.run('atril', 'nsenter', '-t', c, '-U', '-n', '--preserve-credentials', f'{LAB}/deno', 'run', '-A', '--unstable-net', '--no-lock', f'{HERE}/atril.ts', env=dict(os.environ, DENO_DIR=f'{LAB}/deno-cache', ATRIL_LAB=LAB, **dict(e.split('=', 1) for e in env)))
        s.until(lambda: 'listening' in s.text('atril.log'))
    def stop(s):
        for n in ('nickel', 'atril', 'wifi', 'bus'):
            p = s.pid(n)
            if p: os.kill(p, signal.SIGKILL if n == 'nickel' else signal.SIGTERM); s.until(lambda: s.pid(n) is None or open(f'/proc/{p}/stat').read().split()[2] == 'Z', 3)
            if os.path.exists(f'{s.at}/{n}.pid'): os.remove(f'{s.at}/{n}.pid')
    def forget(s): s.stop(); subprocess.run(['chmod', '-R', 'u+rwX', s.at, s.over], stderr=subprocess.DEVNULL); shutil.rmtree(s.at, ignore_errors=True); shutil.rmtree(s.over, ignore_errors=True)
    def new(s, env=()):
        s.forget(); shutil.copytree(f'{LAB}/base', f'{s.at}/onboard'); os.makedirs(f'{s.at}/pkg'); own = 'STOCK=1' not in env
        for d in ('atril', 'probe'): os.makedirs(f'{s.at}/onboard/.adds/{d}')
        if own: open(f'{s.at}/onboard/.adds/atril/log', 'w').close(); shutil.copy(f'{KOBO}/KoboRoot.tgz', f'{s.at}/pkg/')
        ours(); shutil.copy(f'{LAB}/vm/probe.tgz', f'{s.at}/onboard/.kobo/KoboRoot.tgz'); s.start(env)
        s.until(lambda: re.search(r'view: [A-Z]', s.text('onboard/.adds/atril/log'))) if own else s.still(); time.sleep(3)

    # --- what it shows
    def screen(s, of='fb0.raw'): b = open(f'{s.at}/{of}', 'rb').read(); return bytes((g * 150 + r * 77 + u * 29) >> 8 for u, g, r in zip(b[0::4], b[1::4], b[2::4]))
    def still(s, limit=60):
        """Until something was drawn and it stays the same."""
        look = lambda: hashlib.md5(open(f'{s.at}/fb0.raw', 'rb').read()).digest(); last, since, t = None, time.time(), time.time()
        while time.time() - t < limit:
            time.sleep(.2); h = look()
            if h != last: last, since = h, time.time()
            elif time.time() - since > 2 and h != hashlib.md5(bytes(W * H * 4)).digest(): return True
        return False
    def picture(s, out):
        rows = b''.join(b'\0' + b''.join(p[y * W:(y + 1) * W] + b'\x78' * 24 for p in s.shots) for y in range(H)); part = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
        open(out, 'wb').write(b'\x89PNG\r\n\x1a\n' + part(b'IHDR', struct.pack('>IIBBBBB', (W + 24) * len(s.shots), H, 8, 0, 0, 0, 0)) + part(b'IDAT', zlib.compress(rows, 6)) + part(b'IEND', b''))

    # --- the finger and the button, with the words of its touch panel (a landscape sensor under a portrait screen)
    def say(s, to, events): t = int(time.time()); f = os.open(f'{s.at}/{to}', os.O_WRONLY | os.O_NONBLOCK); os.write(f, b''.join(struct.pack('<iiHHi', t, 0, *e) for e in events)); os.close(f)
    @staticmethod
    def raw(x, y): return int(min(max(y, 0), H - 1)), int(W - 1 - min(max(x, 0), W - 1))
    def touch(s, x, y): x, y = s.raw(x, y); s.say('event1', [(3, 0x2f, 0), (3, 0x39, 100), (3, 0x35, x), (3, 0x36, y), (3, 0x30, 10), (3, 0x3a, 100), (1, 0x14a, 1), (3, 0, x), (3, 1, y), (0, 0, 0)])
    def move(s, x, y): x, y = s.raw(x, y); s.say('event1', [(3, 0x35, x), (3, 0x36, y), (3, 0, x), (3, 1, y), (0, 0, 0)])
    def lift(s): s.say('event1', [(3, 0x39, -1), (1, 0x14a, 0), (0, 0, 0)])
    def tap(s, x, y, ms=80): s.touch(x, y); time.sleep(ms / 1000); s.lift()
    def hold(s, x, y): s.tap(x, y, 1200)
    def swipe(s, x, y, x2, y2, stay=0):
        s.touch(x, y)
        for k in range(1, 13): time.sleep(.025); s.move(x + (x2 - x) * k / 12, y + (y2 - y) * k / 12)
        time.sleep(stay); s.lift()
    def drag(s, *a): s.swipe(*a, stay=2.5)
    def pinch(s, x, y, d1, d2):
        ends = lambda k: [s.raw(x + n * .6 * (d1 + (d2 - d1) * k / 14) / 2, y + n * .8 * (d1 + (d2 - d1) * k / 14) / 2) for n in (-1, 1)]; a, b = ends(0)
        s.say('event1', [e for n, p in ((0, a), (1, b)) for e in ((3, 0x2f, n), (3, 0x39, 200 + n), (3, 0x35, p[0]), (3, 0x36, p[1]), (3, 0x30, 10), (3, 0x3a, 100))] + [(1, 0x14a, 1), (0, 0, 0)])
        for k in range(1, 15): time.sleep(.03); s.say('event1', [e for n, p in enumerate(ends(k)) for e in ((3, 0x2f, n), (3, 0x35, p[0]), (3, 0x36, p[1]))] + [(0, 0, 0)])
        s.say('event1', [(3, 0x2f, 0), (3, 0x39, -1), (3, 0x2f, 1), (3, 0x39, -1), (1, 0x14a, 0), (0, 0, 0)])
    def power(s): s.say('event0', [(1, 116, 1), (0, 0, 0)]); time.sleep(.1); s.say('event0', [(1, 116, 0), (0, 0, 0)])
    def type(s, words):
        for c in words:
            if c == ' ': s.tap(430, 1354)
            for row, y in (('qwertyuiop', 995), ('asdfghjklñ', 1115), ('zxcvbnm', 1235)):
                if c in row: s.tap(70 + 103 * row.index(c), y)
            time.sleep(.2)
    def key(s, words):
        for c in words:
            for row, y, x in (('1234567890', 871, 70), ('qwertyuiop', 991, 70), ('asdfghjklñ', 1111, 70), ('zxcvbnm', 1232, 225)):
                if c in row: s.tap(x + 103 * row.index(c), y)
            time.sleep(.2)

    # --- the world around it
    def wifi(s, how): os.kill(s.pid('wifi'), {'drop': signal.SIGUSR1, 'on': signal.SIGUSR1, 'off': signal.SIGUSR2}[how])       # drop: goes away and comes back by itself
    def cable(s, how): s.within(f'echo "usb {how}" > /tmp/nickel-hardware-status', files=True)                                   # "plug add" (a PC), "ac add" (a charger), "plug remove"
    def atril(s, what, body): return s.within('curl', '-s', '-X', 'POST', '--data-binary', body if isinstance(body, str) else json.dumps(body), f'http://192.168.1.50:8123/admin/{what}', capture_output=True, text=True).stdout
    def probe(s, *words):
        d = f'{s.at}/onboard/.adds/probe'
        if os.path.exists(f'{d}/out'): os.remove(f'{d}/out')
        open(f'{d}/cmd.new', 'w').write(' '.join(words)); os.rename(f'{d}/cmd.new', f'{d}/cmd'); s.until(lambda: os.path.exists(f'{d}/out'), 5); return s.text('onboard/.adds/probe/out')

    def do(s, step):
        what, *a = step.split(' ', 1); rest = a[0] if a else ''
        if step == '=': s.shots.append(s.screen())
        elif step[0] == '+': time.sleep(float(step[1:]))
        elif what in ('tap', 'hold', 'swipe', 'drag', 'pinch'): getattr(s, what)(*map(float, rest.split()))
        elif what in ('wifi', 'cable', 'type', 'key'): getattr(s, what)(rest)
        elif what == 'power': s.power()
        elif what == 'probe': print(s.probe(rest), end='')
        elif what in ('place', 'mark', 'unmark', 'book', 'status', 'name', 'word', 'touch', 'slow', 'down'): s.atril(what, rest)
        else: sys.exit(f'no such step: {step}')

    def eink(s, *acts):
        """What each act sends to the e-ink: BLINK is the black one (the whole screen, GC16 or its dark GCK16), "whole" goes over all of it without (REAGL)"""
        frames = f'{s.at}/frames'; shutil.rmtree(frames, ignore_errors=True); os.makedirs(frames)
        for act in acts:
            name, steps = act.split(':', 1); since = time.monotonic(); [s.do(x.strip()) for x in steps.split(';')]; said = []
            for t, w, h, x, y, wf, mode, n in re.findall(r'([\d.]+) (\d+)x(\d+)\+(\d+)\+(\d+) wf=(\d+) (\w+) marker=(\d+)', s.text('eink.log')):
                if float(t) < since: continue
                full = mode == 'FULL'; blink = full and wf in ('2', '8'); said.append(f'{float(t) - since:.1f} s ' + ('BLINK' if blink else 'whole' if full else f'{w}x{h}+{x}+{y}'))
                if full: s.shots.append(s.screen(f'frames/{n}.raw'))
            print(f'{name:28} {sum("BLINK" in x for x in said)} | ' + ', '.join(said), flush=True)
        shutil.rmtree(frames)

    def log(s):
        print('\n'.join(l for l in s.text('onboard/.adds/atril/log').split('\n') if ' view: ' not in l)); print('\n'.join(l[:700] for l in s.text('atril.log').split('\n') if '/atril' in l or l.startswith('   ->') or 'sync' in l)); print(s.text('onboard/.adds/atril/crash'))


def links():
    """The update leaves out what a Kobo makes for itself when it installs: a link with the name each library is asked for by (its SONAME)."""
    for d in ('lib', 'usr/lib'):
        for f in sorted(os.listdir(f'{LAB}/rootfs/{d}')):
            at = f'{LAB}/rootfs/{d}'
            if '.so' not in f or os.path.islink(f'{at}/{f}') or not os.path.isfile(f'{at}/{f}'): continue
            b = open(f'{at}/{f}', 'rb').read()
            if b[:5] != b'\x7fELF\x01': continue
            table, size, n = *struct.unpack_from('<I', b, 32), *struct.unpack_from('<2H', b, 46); parts = [struct.unpack_from('<10I', b, table + i * size) for i in range(n)]
            for p in parts:
                for k in range(p[4], p[4] + p[5], 8) if p[1] == 6 else ():
                    tag, value = struct.unpack_from('<2I', b, k)
                    if tag != 14: continue
                    start = parts[p[6]][4] + value; name = b[start:b.index(b'\0', start)].decode()
                    if not os.path.exists(f'{at}/{name}'): os.path.islink(f'{at}/{name}') and os.remove(f'{at}/{name}'); os.symlink(f, f'{at}/{name}')

def first():
    """The state every simulated Kobo begins with: its first start, an account, and the books of books/, which our interface asks for."""
    links(); k = Kobo('first'); k.forget(); conf, db = f'{k.at}/onboard/.kobo/Kobo/Kobo eReader.conf', f'{k.at}/onboard/.kobo/KoboReader.sqlite'
    os.makedirs(os.path.dirname(conf)); os.makedirs(f'{k.at}/onboard/.kobo/dict'); shutil.copy(f'{LAB}/dl/dicthtml-es.zip', f'{k.at}/onboard/.kobo/dict/')
    open(conf, 'w').write('[ApplicationPreferences]\nSideloadedMode=true\nCurrentLocale=es\n\n[DeveloperSettings]\nEnableDebugServices=true\n'); print('its first start'); k.start(); k.still(); k.stop()
    c = open(conf, encoding='latin1').read().replace('SideloadedMode=true\n', 'ReadABookShown2=true\nReturningReaderDialogShown=true\n'); open(conf, 'w', encoding='latin1').write(c + f'\n[OneStoreServices]\napi_endpoint={ATRIL}\n')
    d = sqlite3.connect(db); d.execute("INSERT INTO user(UserID, UserKey, UserDisplayName, UserEmail, IsOneStoreAccount) VALUES (?, 'a2V5', 'Prueba', 'prueba@example.com', 1)", (ACCOUNT,)); d.execute('DELETE FROM content'); d.commit(); d.close()
    def books():
        d = sqlite3.connect(f'file:{db}?mode=ro', uri=True)
        try: return d.execute("select count(*) from content where ContentType = '6' and ___UserID <> '' and IsDownloaded = 'true' and ___FileSize > 0").fetchone()[0]
        except sqlite3.Error: return 0
        finally: d.close()
    os.makedirs(f'{k.at}/onboard/.adds/atril'); shutil.copy(f'{KOBO}/KoboRoot.tgz', f'{k.at}/pkg/'); print('its books, from the pretend Atril'); k.start(); got = k.until(lambda: books() >= 2, 90); time.sleep(6); k.still(); k.stop()
    if not got: sys.exit(f'the books did not arrive: {k.at}/atril.log')
    shutil.rmtree(f'{LAB}/base', ignore_errors=True); shutil.rmtree(f'{k.at}/onboard/.adds'); shutil.move(f'{k.at}/onboard', f'{LAB}/base'); k.forget()


if __name__ == '__main__':
    a = sys.argv[1:]
    if not a or a[0] not in ('build', 'tests', 'gallery', 'first', 'new', 'do', 'eink', 'log', 'start', 'stop'): sys.exit(__doc__)
    if a[0] in ('build', 'tests', 'first'): sys.exit(globals()[a[0]]())
    if a[0] == 'gallery': sys.exit(gallery(a[1]))
    k = Kobo(a[1])
    if a[0] in ('new', 'start'): getattr(k, a[0])(a[2:])
    elif a[0] == 'do': [k.do(x) for x in a[3:]]; k.shots and k.picture(a[2])
    elif a[0] == 'eink': k.eink(*a[3:]); k.shots and k.picture(a[2])
    else: getattr(k, a[0])()
