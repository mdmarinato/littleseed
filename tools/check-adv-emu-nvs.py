"""Checks disposable ADV-emu NVS without touching real storage."""
import argparse
import hashlib
from pathlib import Path
import sys
import time

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("runner", type=Path)
parser.add_argument("qemu", type=Path)
parser.add_argument("build", type=Path)
args = parser.parse_args()
runner, qemu, build = (path.resolve() for path in (args.runner, args.qemu, args.build))
sys.path.insert(0, str(runner))
from server.flash import Profile, build_flash
from server.run import Session

app = (build / 'littleseed.bin').read_bytes()
profile = Profile.read(build / 'flash-profile')
blank = build_flash(app, 'app', profile)
presets = ('preset acid', 'preset house', 'preset dusk', 'genre A1')

def wait(check, reason, timeout=15):
    start = time.monotonic()
    while time.monotonic() - start < timeout:
        match = check()
        if match:
            return match
        time.sleep(.03)
    raise AssertionError(reason)

def line(s, command, settle=.35):
    s.input((command + '\n').encode())
    time.sleep(settle)

def start(image, kind):
    s = Session(str(qemu), profile, 'usb-serial-jtag', True)
    try:
        s.start(image, kind)
        wait(lambda: s.state()['bridgeDetected'], 'No bridge')
        line(s, 'littleseed start', 1.1)
        return s
    except Exception:
        s.stop()
        raise

def fingerprint(s, slot):
    line(s, 'stop')
    line(s, f'load {slot}')
    begin = s.state()['audioCursor']
    time.sleep(.45)
    assert s.state()['audioCursor'] == begin, f'Slot {slot} started without play'
    line(s, 'play', 0)
    blocks = wait(lambda: (chunks if len(chunks:=s.state(begin)['audio'])>=48 else None),
                f'Slot {slot} did not play a sample sequence')
    pcm = b''.join(bytes.fromhex(part) for part in blocks[:48])
    if all(abs(v-128)<=8 for v in pcm):
        raise AssertionError(f'Slot {slot} was silent')
    return hashlib.sha256(pcm).hexdigest()

def attest(s):
    result = s.state()
    assert result['romBoots'] == 1 and result['guestAssertions'] == 0

s = start(app, 'app')
try:
    for slot, preset in enumerate(presets, 1):
        line(s,preset)
        line(s,'stop')
        line(s,f'save {slot}', .6)
    before=[fingerprint(s,slot) for slot in range(1, 5)]
    assert len(set(before)) == 4, before
    attest(s)
    image = s.monitor(lambda d: (d/'flash.bin').read_bytes())
    assert image != blank and len(image) == len(blank)
except Exception:
    print(s.state()['serial'],file=sys.stderr)
    raise
finally:
    s.stop()
s = start(image, 'flash')
try:
    after=[fingerprint(s,slot) for slot in range(1, 5)]
    assert before == after, (before,after)
    attest(s)
    for slot,digest in enumerate(after, 1):
        print(slot,digest)
    print('Four distinct NVS slots reproduced identical opening PCM through a cold QEMU restart; load did not auto-play.')
except Exception:
    print(s.state()['serial'],file=sys.stderr)
    raise
finally:
    s.stop()
