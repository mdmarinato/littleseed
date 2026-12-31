#!/usr/bin/env python3
"""Synthetic artifact-byte fixtures, no real media or package/publish action."""
import hashlib
import re
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / 'tools/package-release.py'
FILES = {
    'firmware': {'littleseed.sha256': ('littleseed.bin',),
                 'flash-profile.sha256': ('flash-profile/bootloader.bin', 'flash-profile/partitions.bin')},
    'offline': {'simulator.sha256': ('simulator.html',)},
    'demos': {'demos.sha256': ('littleseed.wav', 'littleseed-drone.wav', 'night-garden.wav',
                              'night-garden-master.wav', 'night-garden.mid', 'night-garden.seed',
                              'genres.seed', 'studies.seed', 'crossovers.seed')},
}


def run(*args, text=None, good=True):
    result = subprocess.run([sys.executable, '-B', str(SCRIPT), *map(str, args)],
                            input=text, text=True, capture_output=True)
    assert (result.returncode == 0) == good, result.stderr


def data(name):
    return ('synthetic fixture: ' + name).encode()


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    for folder, manifests in FILES.items():
        base = root / folder
        for manifest, names in manifests.items():
            lines = []
            for name in names:
                path = base / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data(name))
                lines.append(f'{hashlib.sha256(data(name)).hexdigest()}  {name}\n')
            (base / manifest).write_text(''.join(lines))
    out = root / 'good'
    run(root, out)
    expected = {'littleseed.bin', 'simulator.html', 'flash-profile.zip', 'demos.zip', 'SHA256SUMS.txt'}
    assert {p.name for p in out.iterdir()} == expected
    for name, names in [('flash-profile.zip', FILES['firmware']['flash-profile.sha256']),
                        ('demos.zip', FILES['demos']['demos.sha256'])]:
        with zipfile.ZipFile(out / name) as z:
            assert z.namelist() == list(names)
            assert all(z.read(member) == data(member) for member in names)
    for line in (out / 'SHA256SUMS.txt').read_text().splitlines():
        digest, name = line.split('  ')
        assert hashlib.sha256((out / name).read_bytes()).hexdigest() == digest
    # Every artifact member is checked before an output directory is created.
    for folder, manifests in FILES.items():
        for manifest, names in manifests.items():
            for name in names:
                path = root / folder / name
                path.write_bytes(b'tamper')
                bad = root / 'bad'
                run(root, bad, good=False)
                assert not bad.exists()
                path.write_bytes(data(name))
            path = root / folder / manifest
            text = path.read_text()
            for changed in (text + '\n', '', text.replace(names[0], '../unexpected', 1)):
                path.write_text(changed)
                run(root, root / 'bad', good=False)
                assert not (root / 'bad').exists()
            path.write_text(text)
    run(root, out, good=False)  # no overwriting the staged package
    assert {p.name for p in out.iterdir()} == expected
    # Version guard checks the actual source and application literal; this test
    # uses byte-only fixtures, never a fake executable or physical firmware.
    source = (ROOT / 'firmware/src/main.cpp').read_text()
    version = re.search(r'canvas\.print\("Audio ([0-9]+\.[0-9]+\.[0-9]+) / "\);', source).group(1)
    good_label = f'Audio {version} / '.encode() + b'\x00'
    wrong_version = '9.9.9' if version != '9.9.9' else '8.8.8'
    wrong_label = f'Audio {wrong_version} / '.encode() + b'\x00'
    binary = root / 'version-fixture.bin'
    binary.write_bytes(b'fixture\x00' + good_label + b'fixture')
    run('--check-built-version', binary)
    run('--check-version', 'v' + version, binary)
    run('--check-version', 'v' + wrong_version, binary, good=False)
    run('--check-version', version, binary, good=False)
    for payload in (b'no version', wrong_label, good_label + wrong_label, good_label[:-1]):
        binary.write_bytes(payload)
        run('--check-built-version', binary, good=False)
        run('--check-version', 'v' + version, binary, good=False)
    sha = '1' * 40
    for event in ('push', 'workflow_dispatch'):
        for suffix in ('', '@main', '@refs/heads/feature/next', '@refs/tags/v1.2.3'):
            run('--check-ci', sha, text=f'Build and tests:.github/workflows/ci.yml{suffix}:{event}:success:{sha}\n')
    for path in ('.github/workflows/ci.yml@', '.github/workflows/ci.yml@../main',
                 '.github/workflows/ci.yml@refs//heads/main', '.github/workflows/ci.yml@-main',
                 '.github/workflows/ci.yml@bad ref', '.github/workflows/ci.yml@bad:ref',
                 '.github/workflows/ci.yml.bak@main', '.github/workflows/ci.yml/evil@main',
                 '.github/workflows/other.yml@main', 'prefix/.github/workflows/ci.yml@main'):
        run('--check-ci', sha, text=f'Build and tests:{path}:push:success:{sha}\n', good=False)
    for name, path, event, result, actual in (
        ('Other', '.github/workflows/ci.yml', 'push', 'success', sha),
        ('Build and tests', '.github/workflows/other.yml', 'push', 'success', sha),
        ('Build and tests', '.github/workflows/ci.yml', 'pull_request', 'success', sha),
        ('Build and tests', '.github/workflows/ci.yml@main', 'pull_request', 'success', sha),
        ('Build and tests', '.github/workflows/ci.yml@main', 'push', 'failure', sha),
        ('Build and tests', '.github/workflows/ci.yml@refs/tags/v1.2.3', 'push', 'success', '2' * 40),
        ('Build and tests', '.github/workflows/ci.yml', 'push', 'failure', sha),
        ('Build and tests', '.github/workflows/ci.yml', 'push', 'success', '2' * 40),
    ):
        run('--check-ci', sha, text=f'{name}:{path}:{event}:{result}:{actual}\n', good=False)
print('Offline package release PASS: 13 exact input files, archive members/content, manifest tamper/missing/name/overwrite refusal, CI identity.')
