#!/usr/bin/env python3
"""Compile-only, separate native qualification profiles; never flash or publish."""
import argparse
import importlib.util
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('firmware_provenance', ROOT / 'tools/firmware-provenance.py')
proof = importlib.util.module_from_spec(spec)
spec.loader.exec_module(proof)
PROFILES = {
    'stock': (), 'ble-only': ('SEED_BLE_MIDI_PROBE',), 'usb-only': ('SEED_USB_MIDI_PROBE',),
    'sd-rtos': ('SEED_SD_READ_PROBE', 'SEED_RTOS_TAKE_PROBE'), 'slot-info': ('SEED_SESSION_INSPECT_PROBE',),
}
MARKERS = {
    'stock': (), 'ble-only': ('BLE follower selected', 'BLE MIDI incompatible'),
    'usb-only': ('USB MIDI monitoring', 'USB MIDI unavailable'),
    'sd-rtos': ('Use sample sdcheck 1-4', 'SAMPLE POS Ch%u %s', 'Snap pending'),
    'slot-info': ('Use slot info 1-4', 'Stop before slot info'),
}
PROGRAM_MAX, GLOBAL_MAX = 1310720, 327680


def profile_command(profile, source, cli, config, libraries, jobs):
    flags = PROFILES[profile]
    env = {k: v for k, v in os.environ.items() if not k.startswith('SEED_') and k not in ('MAKEFLAGS', 'MFLAGS')}
    env['ARDUINO_CLI'] = str(cli)
    env['SEED_BUILD_JOBS'] = str(jobs)
    cmd = [str(source / 'tools/build-arduino.sh'), '--libraries', str(libraries)]
    if config:
        cmd += ['--config-file', str(config)]
    if profile == 'usb-only':
        env['SEED_USB_MIDI_PROBE'] = '1'
    elif flags:
        cmd += ['--build-property', 'compiler.cpp.extra_flags=' + ' '.join('-D' + flag for flag in flags)]
    return cmd, env


def profile_locations(profile, build):
    usb = profile == 'usb-only'
    workdir = 'arduino-usb-midi-probe' if usb else 'arduino'
    app = 'littleseed-usb-midi-probe.bin' if usb else 'littleseed.bin'
    flash = 'flash-profile-usb-midi-probe' if usb else 'flash-profile'
    return workdir, {app: 'seed.ino.bin', f'{flash}/bootloader.bin': 'seed.ino.bootloader.bin',
                     f'{flash}/partitions.bin': 'seed.ino.partitions.bin'}


def check_profile_options(profile, compiled):
    flags = PROFILES[profile]
    expected = list(proof.PROPERTIES)
    if flags:
        expected.append('compiler.cpp.extra_flags=' + ' '.join('-D' + flag for flag in flags))
    fqbn = proof.FQBN.replace('USBMode=hwcdc', 'USBMode=default') if profile == 'usb-only' else proof.FQBN
    options = json.loads((compiled / 'build.options.json').read_text())
    proof.require(options.get('fqbn') == fqbn and sorted(options.get('customBuildProperties', '').split(',')) == sorted(expected)
                  and options.get('compiler.optimization_flags') == '-Os', 'Wrong FQBN/options for isolated profile')
    commands = json.loads((compiled / 'compile_commands.json').read_text())
    actual, main = set(), []
    for c in commands:
        args = c.get('arguments') or shlex.split(c['command'])
        defs = {a[2:].split('=')[0] for a in args if a.startswith('-DSEED_')}
        defs |= {a.split('=')[0] for i, a in enumerate(args) if i and args[i-1] == '-D' and a.startswith('SEED_')}
        actual |= defs
        if Path(c['file']).name == 'main.cpp' and Path(c['file']).parent.name == 'sketch':
            main.append(defs)
    proof.require(actual == set(flags) and main == [set(flags)], 'Wrong/combined native profile compiler defines')
    return {'fqbn': fqbn, 'properties': expected, 'defines': list(flags)}


def check_markers(profile, binary):
    content = binary.read_bytes()
    present = {key: [m for m in markers if m.encode() + b'\x00' in content] for key, markers in MARKERS.items()}
    proof.require(present[profile] == list(MARKERS[profile]) and not any(v for k, v in present.items() if k != profile),
                  'Missing expected or leaked foreign profile diagnostic literals')
    return {'expected_present': present[profile], 'foreign_absent': [m for k, markers in MARKERS.items() if k != profile for m in markers]}


def check_size(log):
    text = log.read_text(errors='replace')
    program = re.findall(r'Sketch uses (\d+) bytes \(\d+%\) of program storage space\. Maximum is (\d+) bytes\.', text)
    globals_ = re.findall(r'Global variables use (\d+) bytes \(\d+%\) of dynamic memory, leaving (\d+) bytes for local variables\. Maximum is (\d+) bytes\.', text)
    proof.require(len(program) == 1 and len(globals_) == 1, 'Missing/ambiguous actual compile size report')
    used, limit = map(int, program[0]); global_used, free, ram = map(int, globals_[0])
    proof.require(limit == PROGRAM_MAX and ram == GLOBAL_MAX and 0 < used <= limit and 0 <= global_used <= ram and global_used + free == ram,
                  'Unexpected partition/RAM size report or overflow')
    return {'program_bytes': used, 'partition_limit_bytes': limit, 'partition_margin_bytes': limit-used,
            'static_globals_bytes': global_used, 'nominal_global_limit_bytes': ram, 'nominal_remaining_bytes': free}


def inspect(profile, source, log):
    build = source / 'build'
    workdir, outputs = profile_locations(profile, build)
    compiled = build / workdir / 'compiled'
    factory = proof.check_sketch(source, build, {'native_sources': proof.source_hashes(source)}, workdir)
    board = check_profile_options(profile, compiled)
    sizes = check_size(log)
    evidence = {name: proof.artifact(build / name) for name in outputs}
    proof.require(all(evidence[name] == proof.artifact(compiled / original) for name, original in outputs.items()), 'Copied profile output differs from compiler artifact')
    app = next(iter(outputs))
    proof.require(0 < evidence[app]['bytes'] <= PROGRAM_MAX, 'Application image exceeds unchanged stock partition')
    markers = check_markers(profile, build / app)
    return {'board': board, 'size_report': sizes, 'factory_data_sha256': factory, 'markers': markers,
            'outputs': evidence, 'log_sha256': proof.sha(log)}


def archive_source(commit, directory):
    # Only the committed build inputs, no working-tree edits, no clone or network.
    with tempfile.TemporaryFile() as archive:
        subprocess.run(['git', '-C', str(ROOT), 'archive', '--format=tar', commit,
                        'Makefile', 'data', 'firmware', 'tools'], stdout=archive, check=True)
        archive.seek(0)
        with tarfile.open(fileobj=archive, mode='r:') as tar:
            tar.extractall(directory, filter='data')


def qualified_tools(cli, config, libraries):
    args = [cli] + (['--config-file', config] if config else [])
    version = json.loads(proof.command(args + ['version', '--format', 'json']))
    proof.require(version.get('VersionString') == proof.CLI_VERSION and version.get('Commit') == proof.CLI_COMMIT, 'Unqualified Arduino CLI')
    cores = json.loads(proof.command(args + ['core', 'list', '--format', 'json']))['platforms']
    proof.require(any(c.get('id') == 'esp32:esp32' and c.get('installed_version') == proof.CORE_VERSION for c in cores), 'Unqualified core')
    proof.check_libraries(libraries)


def run_profile(profile, commit, directory, cli, config, libraries, jobs):
    directory.mkdir()
    source = directory / 'source'; source.mkdir()
    archive_source(commit, source)
    log = directory / 'compile.log'
    cmd, env = profile_command(profile, source, cli, config, libraries, jobs)
    with log.open('xb') as output:
        result = subprocess.run(cmd, env=env, cwd=source, stdout=output, stderr=subprocess.STDOUT)
    if result.returncode:
        return {'status': 'compile-refused', 'exit_code': result.returncode, 'log_sha256': proof.sha(log)}
    try:
        evidence = inspect(profile, source, log)
        artifacts = directory / 'artifacts'; artifacts.mkdir()
        names = (f'littleseed-{profile}.bin', f'bootloader-{profile}.bin', f'partitions-{profile}.bin')
        for (original, expected), name in zip(evidence['outputs'].items(), names):
            shutil.copyfile(source / 'build' / original, artifacts / name)
            proof.require(proof.artifact(artifacts / name) == expected, 'Copied qualification artifact changed')
        return {'status': 'compile-only-pass', **evidence, 'distinct_artifacts': list(names)}
    except (ValueError, OSError, KeyError, TypeError) as error:
        return {'status': 'evidence-refused', 'reason': str(error) if isinstance(error, ValueError) else 'Build evidence missing/invalid', 'log_sha256': proof.sha(log)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', required=True, help='Exact 40-character locally available commit SHA')
    parser.add_argument('--profile', choices=PROFILES, action='append', required=True)
    parser.add_argument('--output', type=Path, required=True, help='New local qualification directory')
    parser.add_argument('--libraries', type=Path, required=True)
    parser.add_argument('--arduino-cli', default='arduino-cli')
    parser.add_argument('--config-file', type=Path)
    parser.add_argument('--jobs', type=int, choices=range(1, 9), default=2)
    a = parser.parse_args()
    proof.require(re.fullmatch('[0-9a-f]{40}', a.source) and proof.git(ROOT, 'rev-parse', f'{a.source}^{{commit}}') == a.source, 'Exact local commit required')
    proof.require(len(set(a.profile)) == len(a.profile), 'Duplicate profile selection')
    cli = shutil.which(a.arduino_cli)
    proof.require(cli is not None, 'Arduino CLI unavailable')
    cli = Path(cli).resolve(); config = a.config_file.resolve() if a.config_file else None; libraries = a.libraries.resolve()
    qualified_tools(cli, config, libraries)
    out = a.output.resolve(); out.mkdir()
    report = {'source_sha': a.source, 'compile_only': True, 'physical_qualified': False, 'profiles': {}}
    for profile in a.profile:
        try:
            entry = run_profile(profile, a.source, out / profile, cli, config, libraries, a.jobs)
        except (OSError, ValueError, subprocess.CalledProcessError) as error:
            entry = {'status': 'setup-refused', 'reason': str(error) if isinstance(error, ValueError) else 'Local setup refused'}
        report['profiles'][profile] = entry
        (out / 'report.json.tmp').write_text(json.dumps(report, indent=2) + '\n')
        (out / 'report.json.tmp').replace(out / 'report.json')
        print(profile, entry['status'], flush=True)
    return 0 if all(v['status'] == 'compile-only-pass' for v in report['profiles'].values()) else 1


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (ValueError, OSError, KeyError, TypeError) as error:
        print('Qualification refused:', str(error) if isinstance(error, ValueError) else 'Missing/invalid setup', file=sys.stderr)
        sys.exit(1)
