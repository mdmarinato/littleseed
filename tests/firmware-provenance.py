#!/usr/bin/env python3
"""Synthetic readback/identity test; no compile, network, media or device."""
import copy
import hashlib
import importlib.util
import json
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('provenance', ROOT / 'tools/firmware-provenance.py')
p = importlib.util.module_from_spec(spec)
spec.loader.exec_module(p)


def rejects(fn):
    try:
        fn()
    except ValueError:
        return
    raise AssertionError('Invalid provenance accepted')


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    # Arduino CLI 1.4.1 default-only config dump is {"config":{}}.
    for default in ({'config': {}}, {}, {'config': {'directories': {'data': 'relative'}}}):
        try:
            with p.stage('Arduino directory configuration'):
                p.configured_directories(default)
        except p.EvidenceError as exc:
            assert 'Arduino directory configuration:' in str(exc) and '--config-file' in str(exc)
        else:
            raise AssertionError('Implicit/default directory evidence accepted')
    directories = {key: str(root / key) for key in ('data', 'downloads', 'user')}
    assert p.configured_directories({'config': {'directories': directories}}) == (root/'data', root/'downloads')
    try:
        with p.stage('installed ESP32 core metadata'):
            raise KeyError('/private/token/never-print')
    except p.EvidenceError as exc:
        assert str(exc) == 'installed ESP32 core metadata: required build data missing or invalid'
    else:
        raise AssertionError('Missing core metadata accepted')
    native = root / 'firmware/src'
    native.mkdir(parents=True)
    (native / 'main.cpp').write_bytes(b'// fixture\n')
    build = root / 'build'
    staged = build / 'arduino/seed'
    compiled = build / 'arduino/compiled'
    staged.mkdir(parents=True)
    (compiled / 'sketch').mkdir(parents=True)
    (build / 'factory_data.h').write_bytes(b'// synthetic factory fixture\n')
    for name, src in [('main.cpp', native / 'main.cpp'), ('factory_data.h', build / 'factory_data.h')]:
        (staged / name).write_bytes(src.read_bytes())
        (compiled / 'sketch' / name).write_bytes(b'#line 1 "/private/path/never-serialize"\n' + src.read_bytes())
    (staged / 'seed.ino').write_bytes(b'')
    (compiled / 'sketch/seed.ino.cpp').write_bytes(b'// generated')
    source = {'commit': '1' * 40, 'native_sources': p.source_hashes(root)}
    factory = p.check_sketch(root, build, source)
    assert factory == p.sha(build / 'factory_data.h')
    (staged / 'stale.cpp').write_bytes(b'')
    rejects(lambda: p.check_sketch(root, build, source))
    (staged / 'stale.cpp').unlink()
    (staged / 'main.cpp').write_bytes(b'stale')
    rejects(lambda: p.check_sketch(root, build, source))
    (staged / 'main.cpp').write_bytes((native / 'main.cpp').read_bytes())
    (compiled / 'sketch/main.cpp').write_bytes(b'#line 1 "/private"\nstale')
    rejects(lambda: p.check_sketch(root, build, source))
    (compiled / 'sketch/main.cpp').write_bytes((native / 'main.cpp').read_bytes())
    for name in ('partitions.csv', 'sdkconfig'):
        (compiled / name).write_bytes(name.encode())
    options = {'fqbn': p.FQBN, 'customBuildProperties': ','.join(p.PROPERTIES), 'compiler.optimization_flags': '-Os', 'private': '/private/path'}
    (compiled / 'build.options.json').write_text(json.dumps(options))
    board = p.check_board(compiled)
    options['fqbn'] = options['fqbn'].replace('hwcdc', 'default')
    (compiled / 'build.options.json').write_text(json.dumps(options))
    rejects(lambda: p.check_board(compiled))
    digest = hashlib.sha256(b'fixture').hexdigest()
    downloads = root / 'downloads'
    (downloads / 'packages').mkdir(parents=True)
    metadata = {'archiveFileName': 'fixture.zip', 'checksum': 'SHA-256:' + digest}
    unavailable = p.archive_evidence(downloads, metadata)
    assert unavailable['observed_sha256'] is None and unavailable['status'] == 'cache-unavailable'
    (downloads / 'packages/fixture.zip').write_bytes(b'fixture')
    available = p.archive_evidence(downloads, metadata)
    assert available['observed_sha256'] == digest and available['status'] == 'cache-matches-installed-metadata'
    (downloads / 'packages/fixture.zip').write_bytes(b'tamper')
    rejects(lambda: p.archive_evidence(downloads, metadata))
    rejects(lambda: p.archive_evidence(downloads, dict(metadata, archiveFileName='../private')))
    for name in p.OUTPUTS:
        target = build / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(b'byte-only fixture: ' + name.encode())
    record = {'schema': p.SCHEMA, 'source': source, 'factory_data_sha256': factory, 'board': board,
              'libraries': {n: {'tag': t, 'commit': c, 'library_properties_version': v, 'library_properties_sha256': digest}
                            for n, (t, c, v) in p.LIBRARIES.items()},
              'toolchain': {'arduino_cli': {'version': p.CLI_VERSION, 'commit': p.CLI_COMMIT, 'sha256': digest},
                            'esp32_core': {'version': p.CORE_VERSION, 'platform_txt_sha256': digest, 'boards_txt_sha256': digest},
                            'compiler_packages': p.COMPILER_PACKAGES,
                            'compiler_executables': {n: {'version': p.COMPILER_VERSION, 'sha256': digest} for n in ('xtensa-esp32s3-elf-gcc', 'xtensa-esp32s3-elf-g++')},
                            'compiled_library_units': dict.fromkeys(p.LIBRARIES, 1), 'compiled_core_units': 1,
                            'archives': {'arduino-cli': {'observed_sha256': None, 'status': 'cache-unavailable'},
                                         'esp32-core': available, 'esp-x32': unavailable, 'esp32s3-libs': unavailable}},
              'outputs': {name: p.artifact(build / name) for name in p.OUTPUTS}}
    p.verify_record(record, source, build)
    assert 'private/path' not in json.dumps(record) and tmp not in json.dumps(record)
    for change in (lambda r: r['source'].update(commit='2'*40),
                   lambda r: r['source']['native_sources'].update({'firmware/src/main.cpp': '0'*64}),
                   lambda r: r['board'].update(fqbn='wrong'),
                   lambda r: r['libraries']['M5Cardputer'].update(library_properties_version='1.2.0'),
                   lambda r: r['toolchain']['arduino_cli'].update(version='1.0.0'),
                   lambda r: r['toolchain']['archives']['esp-x32'].update(observed_sha256='0'*64),
                   lambda r: r['toolchain']['compiler_packages'].update({'esp-x32': 'wrong'})):
        bad = copy.deepcopy(record)
        change(bad)
        rejects(lambda: p.verify_record(bad, source, build))
    for name in p.OUTPUTS:
        target = build / name
        original = target.read_bytes()
        target.write_bytes(b'mismatch')
        rejects(lambda: p.verify_record(record, source, build))
        target.write_bytes(original)
print('Stock provenance fixture PASS: copied/compiled source, stock settings, archive availability, private-path exclusion, source/artifact/identity rejection.')
