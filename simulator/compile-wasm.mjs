import { execFileSync } from 'node:child_process';
import { mkdir, readFile } from 'node:fs/promises';
import { resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const repository = fileURLToPath(new URL('../', import.meta.url));

export async function compileWasm(output) {
  const cache = resolve(repository, 'build', 'zig-cache');
  await mkdir(cache, { recursive: true });
  execFileSync(process.env.SEED_PYTHON ?? 'python3', [
    '-m', 'ziglang', 'c++', '-target', 'wasm32-freestanding',
    '-std=c++17', '-O2', '-fno-exceptions', '-fno-rtti', '-nostdlib',
    '-Wl,--no-entry', '-Wl,--export-memory', '-Wl,--strip-all',
    'firmware/src/studio.cpp', 'firmware/src/session.cpp', 'firmware/src/terminal.cpp', 'firmware/src/drone.cpp', 'firmware/src/key_analysis.cpp', 'simulator/wasm.cpp', '-o', output,
  ], {
    cwd: repository,
    env: { ...process.env, ZIG_GLOBAL_CACHE_DIR: process.env.ZIG_GLOBAL_CACHE_DIR ?? cache },
    stdio: 'inherit',
  });
  return readFile(output);
}
