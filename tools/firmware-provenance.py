#!/usr/bin/env python3
"""Stock build evidence, not a device qualification or reproducibility proof."""
import argparse
import hashlib
import json
import platform
import re
import shlex
import shutil
import subprocess
import sys
from contextlib import contextmanager
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCHEMA = 'littleseed.stock-build.v1'
CLI_VERSION, CORE_VERSION = '1.4.1', '3.3.10'
CLI_COMMIT = 'e39419312'
COMPILER_PACKAGES = {'esp-x32': '2601', 'esp32s3-libs': '3.3.10'}
COMPILER_VERSION = '14.2.0'
FQBN = 'esp32:esp32:esp32s3:FlashSize=4M,FlashMode=dio,CDCOnBoot=default,USBMode=hwcdc'
PROPERTIES = ['build.flash_freq=40m', 'build.img_freq=40m', 'build.boot_freq=80m']
# Clean, locally verified tag-at-HEAD identities; metadata version is separate.
LIBRARIES = {'M5Cardputer': ('1.2.0', '2d4fa6646e4e5b47e0af96214b003aa7b15b8d81', '1.1.1'),
             'M5GFX': ('0.2.21', '5268353cffabd2925b87ed9bcc05ded4e22cc3d1', '0.2.21'),
             'M5Unified': ('0.2.11', '28c6a1f03d05f3ff3216adc89b09c9328448ad53', '0.2.11')}
OUTPUTS = {'littleseed.bin': 'seed.ino.bin', 'flash-profile/bootloader.bin': 'seed.ino.bootloader.bin',
           'flash-profile/partitions.bin': 'seed.ino.partitions.bin'}
HASH = re.compile('[0-9a-f]{64}')


class EvidenceError(ValueError):
    """A bounded diagnostic that is safe to display without local paths."""


def require(ok, message):
    if not ok:
        raise EvidenceError(message)


@contextmanager
def stage(label):
    try:
        yield
    except EvidenceError as exc:
        raise EvidenceError(f'{label}: {exc}') from None
    except (OSError, ValueError, KeyError, StopIteration, TypeError, AttributeError):
        # Do not print arbitrary local paths, config/command data, or exception
        # values from the CLI/build files; name the bounded failing stage.
        raise EvidenceError(f'{label}: required build data missing or invalid') from None


def configured_directories(config_dump):
    # CLI 1.4.1 returns {"config":{}} when only defaults are in effect.
    # The default paths are not evidence of the actual installation; require
    # the same explicit config used for installation and compilation.
    config = config_dump.get('config') if isinstance(config_dump, dict) else None
    dirs = config.get('directories') if isinstance(config, dict) else None
    require(isinstance(dirs, dict) and all(isinstance(dirs.get(k), str) and dirs[k] and Path(dirs[k]).is_absolute()
            for k in ('data', 'downloads', 'user')),
            'Arduino CLI must report explicit absolute data/downloads/user directories; pass the build config with --config-file')
    return Path(dirs['data']), Path(dirs['downloads'])


def sha(path):
    h = hashlib.sha256()
    with path.open('rb') as source:
        for block in iter(lambda: source.read(1024 * 1024), b''):
            h.update(block)
    return h.hexdigest()


def artifact(path):
    require(path.is_file() and not path.is_symlink(), 'Missing/nonregular build artifact')
    return {'bytes': path.stat().st_size, 'sha256': sha(path)}


def command(args):
    result = subprocess.run([str(a) for a in args], capture_output=True, text=True)
    require(result.returncode == 0, 'Local provenance command failed')
    return result.stdout.strip()


def git(root, *args):
    return command(['git', '-C', root, *args])


def source_hashes(root):
    files = sorted((*root.glob('firmware/src/*.h'), *root.glob('firmware/src/*.cpp')))
    require(bool(files), 'Native source files missing')
    return {str(p.relative_to(root)): sha(p) for p in files}


def source_state(root):
    commit = git(root, 'rev-parse', 'HEAD')
    require(re.fullmatch('[0-9a-f]{40}', commit) and not git(root, 'status', '--porcelain', '--untracked-files=all'),
            'Provenance requires a clean committed checkout')
    return {'commit': commit, 'native_sources': source_hashes(root)}


def check_sketch(root, build, source, workdir='arduino'):
    staged = build / workdir / 'seed'
    compiled = build / workdir / 'compiled/sketch'
    expected = {Path(name).name: root / name for name in source['native_sources']}
    expected['factory_data.h'] = build / 'factory_data.h'
    names = set(expected)
    for directory, extra in ((staged, set()), (compiled, {'seed.ino.cpp'})):
        actual = {p.name for p in directory.iterdir() if p.suffix in ('.cpp', '.h')}
        require(actual == names | extra, 'Stale or missing stock sketch source files')
    require((staged / 'seed.ino').read_bytes() == b'', 'Nonempty unexpected Arduino sketch')
    for name, path in expected.items():
        original = path.read_bytes()
        require((staged / name).read_bytes() == original, 'Copied stock sketch differs from current source')
        used = (compiled / name).read_bytes()
        first, _, rest = used.partition(b'\n')
        # Arduino CLI copies source with one #line directive; never retain its path.
        require(used == original or (first.startswith(b'#line 1 "') and first.endswith(b'"') and rest == original),
                'Compiled sketch copy differs from current source')
    return sha(expected['factory_data.h'])


def check_board(compiled):
    options = json.loads((compiled / 'build.options.json').read_text())
    require(options.get('fqbn') == FQBN and sorted(options.get('customBuildProperties', '').split(',')) == sorted(PROPERTIES)
            and options.get('compiler.optimization_flags') == '-Os', 'Build is not the exact stock board profile')
    return {'fqbn': FQBN, 'properties': PROPERTIES, 'optimization': '-Os',
            'partitions_csv_sha256': sha(compiled / 'partitions.csv'), 'sdkconfig_sha256': sha(compiled / 'sdkconfig')}


def metadata_version(path):
    lines = re.findall(r'^version=([0-9]+\.[0-9]+\.[0-9]+)$', (path / 'library.properties').read_text(), re.M)
    require(len(lines) == 1, 'Unrecognized library metadata version')
    return lines[0]


def check_libraries(libraries):
    result = {}
    for name, (tag, expected, reported) in LIBRARIES.items():
        directory = libraries / name
        head = git(directory, 'rev-parse', 'HEAD')
        require(head == expected and git(directory, 'rev-parse', f'refs/tags/{tag}^{{commit}}') == head
                and not git(directory, 'status', '--porcelain', '--untracked-files=all'), 'Wrong/dirty pinned library source')
        observed = metadata_version(directory)
        require(observed == reported, 'Library metadata differs from verified tagged source')
        result[name] = {'tag': tag, 'commit': head, 'library_properties_version': observed,
                        'library_properties_sha256': sha(directory / 'library.properties')}
    return result


def archive_evidence(downloads, metadata):
    name, checksum = metadata['archiveFileName'], metadata['checksum']
    require(re.fullmatch(r'[A-Za-z0-9_.-]+', name) and re.fullmatch(r'SHA-256:[0-9a-f]{64}', checksum), 'Invalid archive metadata')
    expected = checksum.split(':')[1]
    path = downloads / 'packages' / name
    observed = sha(path) if path.is_file() else None
    require(observed is None or observed == expected, 'Cached toolchain archive digest differs from installed metadata')
    return {'filename': name, 'metadata_sha256': expected, 'observed_sha256': observed,
            'status': 'cache-matches-installed-metadata' if observed else 'cache-unavailable'}


def toolchain(cli, config, compiled, libraries):
    invocation = [cli] + (['--config-file', config] if config else [])
    with stage('Arduino CLI identity'):
        version = json.loads(command(invocation + ['version', '--format', 'json']))
        require(version.get('VersionString') == CLI_VERSION and version.get('Commit') == CLI_COMMIT,
                'Unexpected Arduino CLI version/commit')
    with stage('Arduino directory configuration'):
        data, downloads = configured_directories(json.loads(command(invocation + ['config', 'dump', '--format', 'json'])))
    with stage('installed ESP32 core metadata'):
        cores = json.loads(command(invocation + ['core', 'list', '--format', 'json']))['platforms']
        require(any(c.get('id') == 'esp32:esp32' and c.get('installed_version') == CORE_VERSION for c in cores), 'Unexpected ESP32 core version')
        core = data / 'packages/esp32/hardware/esp32' / CORE_VERSION
        package = next(p for p in json.loads((core / 'installed.json').read_text())['packages'] if p['name'] == 'esp32')
        plat = next(p for p in package['platforms'] if p['architecture'] == 'esp32' and p['version'] == CORE_VERSION)
        dependencies = {d['name']: d['version'] for d in plat['toolsDependencies']}
        require({name: dependencies[name] for name in COMPILER_PACKAGES} == COMPILER_PACKAGES, 'Unexpected pinned compiler/SDK packages')
    with stage('compiled toolchain/source units'):
        compiler_dir = (data / 'packages/esp32/tools/esp-x32' / dependencies['esp-x32']).resolve()
        commands = json.loads((compiled / 'compile_commands.json').read_text())
        tools, units = {}, {name: 0 for name in LIBRARIES}
        core_units = 0
        for c in commands:
            args = c.get('arguments') or shlex.split(c['command'])
            require(not any('SEED_' in a and ('-D' in a or a.startswith('SEED_')) for a in args), 'Experimental build define in stock command')
            tool = Path(args[0]).resolve()
            name = Path(args[0]).name
            require(name in ('xtensa-esp32s3-elf-gcc', 'xtensa-esp32s3-elf-g++') and tool.is_relative_to(compiler_dir), 'Unexpected selected compiler')
            if name not in tools:
                observed = command([tool, '-dumpfullversion'])
                require(observed == COMPILER_VERSION, 'Unexpected compiler version')
                tools[name] = {'version': observed, 'sha256': sha(tool)}
            source = (Path(c['directory']) / c['file']).resolve()
            core_units += source.is_relative_to(core.resolve())
            for lib in units:
                units[lib] += source.is_relative_to((libraries / lib).resolve())
        require(len(tools) == 2 and core_units and all(units.values()), 'Missing compiled pinned sources')
    with stage('cached archive evidence'):
        archives = {'esp32-core': archive_evidence(downloads, plat)}
        # Installed core metadata specifies exact tool dependencies. Cache filename
        # selection is verified for the CI/local Linux x86-64 host, otherwise unknown.
        for dep in ('esp-x32', 'esp32s3-libs'):
            entry = next(t for t in package['tools'] if t['name'] == dep and t['version'] == dependencies[dep])
            if platform.system() == 'Linux' and platform.machine() == 'x86_64':
                system = next(t for t in entry['systems'] if t['host'] == 'x86_64-pc-linux-gnu')
                archives[dep] = archive_evidence(downloads, system)
            else:
                archives[dep] = {'status': 'host-cache-selection-unavailable', 'observed_sha256': None}
        cli_archive = downloads / 'arduino-cli_1.4.1_Linux_64bit.tar.gz'
        archives['arduino-cli'] = {'observed_sha256': sha(cli_archive) if cli_archive.is_file() else None,
                                   'status': 'observed-cache-only' if cli_archive.is_file() else 'cache-unavailable'}
    with stage('toolchain executable/board digests'):
        return {'arduino_cli': {'version': CLI_VERSION, 'commit': version['Commit'], 'sha256': sha(cli)},
                'esp32_core': {'version': CORE_VERSION, 'platform_txt_sha256': sha(core / 'platform.txt'),
                               'boards_txt_sha256': sha(core / 'boards.txt')},
                'compiler_packages': {name: dependencies[name] for name in ('esp-x32', 'esp32s3-libs')},
                'compiler_executables': tools, 'archives': archives, 'compiled_library_units': units,
                'compiled_core_units': core_units}


def capture(root, build, libraries, cli, config):
    with stage('committed native source'):
        source = source_state(root)
    with stage('copied/compiled stock sketch'):
        factory = check_sketch(root, build, source)
    compiled = build / 'arduino/compiled'
    with stage('stock board configuration'):
        board = check_board(compiled)
    with stage('pinned library sources'):
        libs = check_libraries(libraries)
    with stage('stock application/flash-profile artifacts'):
        outputs = {name: artifact(build / name) for name in OUTPUTS}
        require(all(outputs[name] == artifact(compiled / original) for name, original in OUTPUTS.items()), 'Copied stock output differs from compiler artifact')
    return {'schema': SCHEMA, 'source': source, 'factory_data_sha256': factory, 'board': board,
            'libraries': libs, 'toolchain': toolchain(cli, config, compiled, libraries), 'outputs': outputs}


def verify_record(record, source, directory):
    require(record.get('schema') == SCHEMA and record.get('source') == source, 'Provenance source revision/files mismatch')
    require(HASH.fullmatch(record.get('factory_data_sha256', '')), 'Missing generated factory evidence')
    board = record['board']
    require(board.get('fqbn') == FQBN and board.get('properties') == PROPERTIES and board.get('optimization') == '-Os'
            and all(HASH.fullmatch(board.get(k, '')) for k in ('partitions_csv_sha256', 'sdkconfig_sha256')), 'Provenance stock board mismatch')
    for name, (tag, commit, reported) in LIBRARIES.items():
        lib = record['libraries'][name]
        require((lib.get('tag'), lib.get('commit'), lib.get('library_properties_version')) == (tag, commit, reported)
                and HASH.fullmatch(lib.get('library_properties_sha256', '')), 'Provenance pinned library mismatch')
    require(set(record['libraries']) == set(LIBRARIES), 'Unexpected provenance libraries')
    tools = record['toolchain']
    require(tools['arduino_cli']['version'] == CLI_VERSION and tools['arduino_cli']['commit'] == CLI_COMMIT and tools['esp32_core']['version'] == CORE_VERSION and tools['compiler_packages'] == COMPILER_PACKAGES
            and HASH.fullmatch(tools['arduino_cli']['sha256']) and all(HASH.fullmatch(tools['esp32_core'][k]) for k in ('platform_txt_sha256', 'boards_txt_sha256')),
            'Provenance toolchain mismatch')
    require(set(tools['compiler_executables']) == {'xtensa-esp32s3-elf-gcc', 'xtensa-esp32s3-elf-g++'}
            and all(t['version'] == COMPILER_VERSION and HASH.fullmatch(t['sha256']) for t in tools['compiler_executables'].values()), 'Missing compiler executable evidence')
    require(set(tools['compiled_library_units']) == set(LIBRARIES) and all(type(n) is int and n > 0 for n in tools['compiled_library_units'].values()), 'Missing compiled library evidence')
    require(type(tools['compiled_core_units']) is int and tools['compiled_core_units'] > 0, 'Missing compiled core evidence')
    archives = tools['archives']
    require(set(archives) == {'arduino-cli', 'esp32-core', 'esp-x32', 'esp32s3-libs'}, 'Missing archive availability evidence')
    for name, evidence in archives.items():
        observed, status = evidence['observed_sha256'], evidence['status']
        if name == 'arduino-cli':
            require((observed is None and status == 'cache-unavailable') or
                    (isinstance(observed, str) and HASH.fullmatch(observed) and status == 'observed-cache-only'), 'Invalid CLI archive evidence')
        elif status == 'host-cache-selection-unavailable' and name != 'esp32-core':
            require(observed is None, 'Invalid unavailable archive evidence')
        else:
            expected = evidence['metadata_sha256']
            require(HASH.fullmatch(expected) and re.fullmatch(r'[A-Za-z0-9_.-]+', evidence['filename']) and
                    ((observed is None and status == 'cache-unavailable') or
                     (observed == expected and status == 'cache-matches-installed-metadata')), 'Invalid cached archive evidence')
    require(record['outputs'] == {name: artifact(directory / name) for name in OUTPUTS}, 'Provenance application/flash-profile artifact mismatch')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='action', required=True)
    emit = sub.add_parser('emit')
    emit.add_argument('--build', type=Path, default=Path('build'))
    emit.add_argument('--libraries', type=Path, default=Path('build/libraries'))
    emit.add_argument('--arduino-cli', default='arduino-cli')
    emit.add_argument('--config-file', type=Path)
    emit.add_argument('--output', type=Path, required=True)
    verify = sub.add_parser('verify')
    verify.add_argument('--artifact', type=Path, required=True)
    options = parser.parse_args()
    if options.action == 'emit':
        cli = shutil.which(options.arduino_cli)
        require(cli is not None, 'Arduino CLI unavailable')
        record = capture(ROOT, options.build.resolve(), options.libraries.resolve(), Path(cli), options.config_file)
        with stage('final stock record validation'):
            verify_record(record, source_state(ROOT), options.build.resolve())
        with stage('write provenance manifest'):
            with options.output.open('x', encoding='utf-8') as output:
                json.dump(record, output, sort_keys=True, indent=2)
                output.write('\n')
        print('Stock build provenance emitted; no physical/reproduction claim.')
    else:
        with stage('selected provenance source/artifacts'):
            path = options.artifact / 'firmware-provenance.json'
            require(path.is_file() and path.stat().st_size <= 65536, 'Missing/oversized firmware provenance')
            verify_record(json.loads(path.read_text()), source_state(ROOT), options.artifact)
        print('Stock build provenance matches the checked-out source and selected artifacts.')


if __name__ == '__main__':
    try:
        main()
    except EvidenceError as exc:
        print(f'Provenance refused: {exc}', file=sys.stderr)
        sys.exit(1)
    except (OSError, ValueError, KeyError, StopIteration, TypeError, AttributeError):
        print('Provenance refused: required build data missing or invalid.', file=sys.stderr)
        sys.exit(1)
