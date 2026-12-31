#!/usr/bin/env python3
"""Offline profile-planning and evidence/refusal fixtures, no compiler/device."""
import importlib.util
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('qualification', ROOT / 'tools/qualify-profiles.py')
q = importlib.util.module_from_spec(spec)
spec.loader.exec_module(q)


def rejects(fn):
    try:
        fn()
    except ValueError:
        return
    raise AssertionError('Invalid profile accepted')


with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    # Exercise the invocation against a fake observer, not Arduino or any device.
    fake = tmp / 'fake'; (fake / 'tools').mkdir(parents=True)
    builder = fake / 'tools/build-arduino.sh'
    builder.write_text('#!/usr/bin/env python3\nimport json,os,sys\nprint(json.dumps([sys.argv[1:],{k:v for k,v in os.environ.items() if k.startswith("SEED_")}]))\n')
    builder.chmod(0o755)
    os.environ['SEED_USB_MIDI_PROBE'] = '1'
    os.environ['SEED_INHERITED_PROBE'] = '1'
    for profile, flags in q.PROFILES.items():
        cmd, env = q.profile_command(profile, fake, tmp / 'cli', tmp / 'config', tmp / 'libraries', 2)
        argv, found = json.loads(subprocess.check_output(cmd, env=env, text=True))
        assert argv[:4] == ['--libraries', str(tmp/'libraries'), '--config-file', str(tmp/'config')]
        assert 'upload' not in argv and 'flash' not in argv
        assert found == ({'SEED_BUILD_JOBS': '2', 'SEED_USB_MIDI_PROBE': '1'} if profile == 'usb-only' else {'SEED_BUILD_JOBS': '2'})
        assert argv[4:] == (['--build-property', 'compiler.cpp.extra_flags=' + ' '.join('-D'+f for f in flags)] if flags and profile != 'usb-only' else [])
    # Actual archive of exact committed local build inputs (not a checkout/compile).
    archive = tmp / 'archive'; archive.mkdir()
    commit = q.proof.git(ROOT, 'rev-parse', 'HEAD')
    q.archive_source(commit, archive)
    assert (archive/'firmware/src/main.cpp').read_bytes() == subprocess.check_output(['git','-C',str(ROOT),'show',commit+':firmware/src/main.cpp'])
    assert (archive/'tools/build-arduino.sh').stat().st_mode & 0o100
    assert not (archive/'.git').exists() and not (archive/'downloads').exists()

    for profile, flags in q.PROFILES.items():
        source = tmp / profile; native = source/'firmware/src'; native.mkdir(parents=True)
        (native/'main.cpp').write_bytes(b'// synthetic source\n')
        build = source/'build'; work, outputs = q.profile_locations(profile, build)
        staged = build/work/'seed'; staged.mkdir(parents=True)
        compiled = build/work/'compiled'; (compiled/'sketch').mkdir(parents=True)
        (build/'factory_data.h').write_bytes(b'// synthetic factory\n')
        for name, src in [('main.cpp',native/'main.cpp'),('factory_data.h',build/'factory_data.h')]:
            (staged/name).write_bytes(src.read_bytes()); (compiled/'sketch'/name).write_bytes(src.read_bytes())
        (staged/'seed.ino').write_bytes(b''); (compiled/'sketch/seed.ino.cpp').write_bytes(b'// preprocessed')
        props = list(q.proof.PROPERTIES)
        if flags: props.append('compiler.cpp.extra_flags='+' '.join('-D'+f for f in flags))
        opts = {'fqbn': q.proof.FQBN.replace('USBMode=hwcdc','USBMode=default') if profile=='usb-only' else q.proof.FQBN,
                'customBuildProperties': ','.join(props), 'compiler.optimization_flags':'-Os'}
        (compiled/'build.options.json').write_text(json.dumps(opts))
        commands = [{'file': str(compiled/'sketch/main.cpp'), 'arguments':['compiler',*('-D'+f for f in flags)]}]
        (compiled/'compile_commands.json').write_text(json.dumps(commands))
        app = next(iter(outputs)); marker_bytes = b'\x00'.join(m.encode() for m in q.MARKERS[profile])+b'\x00'
        for name, original in outputs.items():
            target = build/name; target.parent.mkdir(parents=True, exist_ok=True)
            data = b'fixture\x00'+marker_bytes if name==app else b'fixture'+name.encode()
            target.write_bytes(data); (compiled/original).write_bytes(data)
        log = source/'compile.log'; size = 'Sketch uses 1000 bytes (1%) of program storage space. Maximum is 1310720 bytes.\nGlobal variables use 100 bytes (0%) of dynamic memory, leaving 327580 bytes for local variables. Maximum is 327680 bytes.\n'
        log.write_text(size)
        evidence = q.inspect(profile, source, log)
        assert evidence['board']['defines'] == list(flags) and evidence['size_report']['partition_margin_bytes']==1309720
        # Foreign probe markers may never leak into any other image.
        foreign = next(m for k, ms in q.MARKERS.items() if k!=profile for m in ms)
        (build/app).write_bytes(b'fixture\x00'+marker_bytes+foreign.encode()+b'\x00')
        rejects(lambda: q.check_markers(profile,build/app))
        (build/app).write_bytes(b'fixture\x00'+marker_bytes)
        if flags:
            (build/app).write_bytes(b'no markers'); rejects(lambda: q.check_markers(profile,build/app))
            (build/app).write_bytes(b'fixture\x00'+marker_bytes)
        (compiled/'compile_commands.json').write_text(json.dumps([dict(commands[0],arguments=commands[0]['arguments']+['-DSEED_FOREIGN_PROBE'])]))
        rejects(lambda: q.check_profile_options(profile,compiled))
        (compiled/'compile_commands.json').write_text(json.dumps(commands))
        opts['fqbn']=opts['fqbn'].replace('FlashSize=4M','FlashSize=8M'); (compiled/'build.options.json').write_text(json.dumps(opts))
        rejects(lambda:q.check_profile_options(profile,compiled))
        opts['fqbn']=q.proof.FQBN.replace('USBMode=hwcdc','USBMode=default') if profile=='usb-only' else q.proof.FQBN
        (compiled/'build.options.json').write_text(json.dumps(opts))
        log.write_text(size.replace('1310720','2621440')); rejects(lambda:q.check_size(log)); log.write_text(size)
        (compiled/outputs[app]).write_bytes(b'changed'); rejects(lambda:q.inspect(profile,source,log))
print('Compile-only profile fixtures PASS: 5 separate invocations, exact source archive, stock board/defines, marker isolation, size and output refusal.')
