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
parser.add_argument("--songs", action="store_true", help="also verify factory song recipe persistence")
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

def opening_pcm(s, begin, label):
    blocks = wait(lambda: (chunks if len(chunks:=s.state(begin)['audio'])>=48 else None),
                f'{label} did not play a sample sequence')
    pcm = b''.join(bytes.fromhex(part) for part in blocks[:48])
    assert any(abs(v-128)>8 for v in pcm), f'{label} was silent'
    return hashlib.sha256(pcm).hexdigest()

def fingerprint(s, slot):
    line(s, 'stop')
    line(s, f'load {slot}')
    begin = s.state()['audioCursor']
    time.sleep(.45)
    assert s.state()['audioCursor'] == begin, f'Slot {slot} started without play'
    line(s, 'play', 0)
    return opening_pcm(s, begin, f'Mix slot {slot}')

def songs(s):
    results = []
    for slot in (1, 2):
        line(s, 'stop')
        begin = s.state()['audioCursor']
        line(s, f'song play {slot}', 0)
        results.append(opening_pcm(s, begin, f'Song slot {slot}'))
    assert len(set(results)) == 2, results
    return results

def preview(s, slots):
    line(s, 'stop')
    begin = s.state()['audioCursor']
    before = s.monitor(lambda d: hashlib.sha256((d/'flash.bin').read_bytes()).digest())
    for slot in slots:
        line(s, f'song show {slot}')
    after = s.monitor(lambda d: hashlib.sha256((d/'flash.bin').read_bytes()).digest())
    assert before == after, 'Showing a song changed disposable flash'
    assert s.state()['audioCursor'] == begin, 'Showing a song started stopped playback'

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
    if args.songs:
        line(s, 'stop')
        begin = s.state()['audioCursor']
        line(s, 'song play 1')
        line(s, 'song save 1 study A7 A8', .6)
        line(s, 'song save 2 genre A1 B2', .6)
        line(s, 'song save 2 genre X1', .6)
        assert s.state()['audioCursor'] == begin, 'Saving or playing a missing song started audio'
        preview(s, (1, 2, 3))  # populated and empty
        song_before = songs(s)
        begin = s.state()['audioCursor']
        line(s, 'song show 1')
        assert s.state()['audioCursor'] > begin, 'Song preview stopped the playing song'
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
    if args.songs:
        preview(s, (1, 2, 3))
        song_after = songs(s)
        assert song_before == song_after, (song_before, song_after)
        print('Two song recipes reopened across a cold restart; previews did not change flash or start stopped playback.')
    attest(s)
    for slot,digest in enumerate(after, 1):
        print(slot,digest)
    print('Four distinct NVS slots reproduced identical opening PCM through a cold QEMU restart; load did not auto-play.')
except Exception:
    print(s.state()['serial'],file=sys.stderr)
    raise
finally:
    s.stop()
