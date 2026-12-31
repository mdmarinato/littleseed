#!/usr/bin/env python3
"""Offline staging of the five existing Launcher draft-release assets."""
import hashlib
import re
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

FIRMWARE = ('littleseed.bin',)
PROFILE = ('flash-profile/bootloader.bin', 'flash-profile/partitions.bin')
SIMULATOR = ('simulator.html',)
DEMOS = ('littleseed.wav', 'littleseed-drone.wav', 'night-garden.wav',
         'night-garden-master.wav', 'night-garden.mid', 'night-garden.seed',
         'genres.seed', 'studies.seed', 'crossovers.seed')
PRODUCTS = ('littleseed.bin', 'simulator.html', 'flash-profile.zip', 'demos.zip')


def verify_ci(run, sha):
    if not re.fullmatch('[0-9a-f]{40}', sha):
        raise ValueError('Invalid expected SHA')
    # PR head_sha can refer to source while checkout used the merge ref.
    # The Actions REST path may include @main or @refs/tags/<tag>.
    # Check the exact workflow filename before validating that optional ref.
    fields = run.split(':')
    if len(fields) != 5:
        raise ValueError('Invalid CI run identity')
    name, path, event, conclusion, actual = fields
    workflow, separator, ref = path.partition('@')
    if (name != 'Build and tests' or workflow != '.github/workflows/ci.yml'
            or event not in ('push', 'workflow_dispatch') or conclusion != 'success' or actual != sha):
        raise ValueError('CI must be the named successful push/dispatch at the exact tagged commit')
    if separator and (not ref or ref.startswith('-') or subprocess.run(
            ['git', 'check-ref-format', '--allow-onelevel', ref],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode != 0):
        raise ValueError('Invalid workflow reference')


VERSION = r'[0-9]+\.[0-9]+\.[0-9]+'


def verify_firmware_version(binary, tag=None):
    # Source is the exact checked-out native diagnostics screen; do not infer
    # the version from a filename or the release's display title.
    source = Path(__file__).resolve().parents[1] / 'firmware/src/main.cpp'
    labels = re.findall(r'canvas\.print\("Audio (' + VERSION + r') / "\);', source.read_text())
    if len(labels) != 1:
        raise ValueError('Native firmware must have one explicit numeric diagnostics version')
    version = labels[0]
    if tag is not None and tag != 'v' + version:
        raise ValueError(f'Tag does not match source firmware version {version}')
    if not binary.is_file() or binary.is_symlink() or not 0 < binary.stat().st_size <= 4 * 1024 * 1024:
        raise ValueError('Invalid application image')
    # Verify the actual NUL-terminated diagnostics literal in the application,
    # not an uncompiled source or arbitrary substring. This is a version
    # check, not proof of target behavior or the full firmware's provenance.
    compiled = set(re.findall(rb'Audio ([0-9]+\.[0-9]+\.[0-9]+) / \x00', binary.read_bytes()))
    if compiled != {version.encode('ascii')}:
        raise ValueError(f'Application diagnostics version does not match source {version}')
    print(f'Application diagnostics version verified: {version}')


def digest(stream):
    h = hashlib.sha256()
    for block in iter(lambda: stream.read(65536), b''):
        h.update(block)
    return h.hexdigest()


def file_hash(path):
    if not path.is_file() or path.is_symlink():
        raise ValueError(f'Expected regular artifact: {path.name}')
    with path.open('rb') as stream:
        return digest(stream)


def verify_manifest(folder, manifest, names):
    source = folder / manifest
    if not source.is_file() or source.is_symlink() or source.stat().st_size > 4096:
        raise ValueError(f'Invalid artifact manifest: {manifest}')
    lines = source.read_text(encoding='ascii').splitlines()
    if len(lines) != len(names):
        raise ValueError(f'Unexpected entry count: {manifest}')
    hashes = {}
    for line, name in zip(lines, names):
        if not re.fullmatch(r'[0-9a-f]{64}  ' + re.escape(name), line):
            raise ValueError(f'Unexpected manifest name: {manifest}')
        expected = line[:64]
        if file_hash(folder / name) != expected:
            raise ValueError(f'Artifact digest mismatch: {name}')
        hashes[name] = expected
    return hashes


def archive(target, folder, hashes):
    with zipfile.ZipFile(target, 'x', compression=zipfile.ZIP_DEFLATED) as z:
        for name in hashes:
            z.write(folder / name, name)
    with zipfile.ZipFile(target) as z:
        if z.namelist() != list(hashes):
            raise ValueError(f'Unexpected ZIP names: {target.name}')
        for name, expected in hashes.items():
            with z.open(name) as stream:
                if digest(stream) != expected:
                    raise ValueError(f'Packaged digest mismatch: {name}')


def stage(root, output):
    firmware, offline, demos = (root / name for name in ('firmware', 'offline', 'demos'))
    fw_hash = verify_manifest(firmware, 'littleseed.sha256', FIRMWARE)
    profile_hash = verify_manifest(firmware, 'flash-profile.sha256', PROFILE)
    sim_hash = verify_manifest(offline, 'simulator.sha256', SIMULATOR)
    demo_hash = verify_manifest(demos, 'demos.sha256', DEMOS)
    output.mkdir()  # no replacement; all input manifests checked first
    for name, folder, expected in ((FIRMWARE[0], firmware, fw_hash), (SIMULATOR[0], offline, sim_hash)):
        with (output / name).open('xb') as dest, (folder / name).open('rb') as source:
            shutil.copyfileobj(source, dest)
        if file_hash(output / name) != expected[name]:
            raise ValueError(f'Packaged digest mismatch: {name}')
    archive(output / 'flash-profile.zip', firmware, profile_hash)
    archive(output / 'demos.zip', demos, demo_hash)
    manifest = output / 'SHA256SUMS.txt'
    with manifest.open('x', encoding='ascii') as dest:
        for name in PRODUCTS:
            dest.write(f'{file_hash(output / name)}  {name}\n')
    verify_manifest(output, manifest.name, PRODUCTS)


def main(args):
    if len(args) == 2 and args[0] == '--check-ci':
        verify_ci(sys.stdin.read().rstrip('\n'), args[1])
    elif len(args) == 2 and args[0] == '--check-built-version':
        verify_firmware_version(Path(args[1]))
    elif len(args) == 3 and args[0] == '--check-version':
        verify_firmware_version(Path(args[2]), args[1])
    elif len(args) == 2:
        stage(Path(args[0]), Path(args[1]))
    else:
        raise ValueError('Usage: package-release.py BUILD_DIR NEW_OUTPUT_DIR | --check-ci SHA | --check-built-version BIN | --check-version TAG BIN')


if __name__ == '__main__':
    try:
        main(sys.argv[1:])
    except (OSError, ValueError, zipfile.BadZipFile) as e:
        print(f'Release packaging refused: {e}', file=sys.stderr)
        sys.exit(1)
