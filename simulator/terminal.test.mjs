import assert from 'node:assert/strict';
import { mkdtemp, rm } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { compileWasm } from './compile-wasm.mjs';

test('WebAssembly renders the terminal transport and validates chains', async () => {
  const work = await mkdtemp(join(tmpdir(), 'seed-wasm-test-'));
  try {
    const wasm = await compileWasm(join(work, 'terminal.wasm'));
    const { instance } = await WebAssembly.instantiate(wasm);
    const core = instance.exports;
    core.seed_init(48000);
    const bytes = new Uint8Array(core.memory.buffer);
    const input = core.seed_input();
    const submit = line => {
      bytes.set(new TextEncoder().encode(line + '\0'), input);
      const start = core.seed_submit();
      let end = start;
      while (bytes[end]) ++end;
      return new TextDecoder().decode(bytes.subarray(start, end));
    };
    const status = () => Array.from(new Uint32Array(core.memory.buffer, core.seed_status(), 9));
    const render = () => new Float32Array(core.memory.buffer, core.seed_render(), 128);

    assert.ok(render().every(value => value === 0));
    assert.match(submit('kick(techno,130,sub) && bogus()'), /Unknown command/);
    assert.equal(status()[5], 0);
    assert.equal(submit('kick(techno,130,sub) && kick.cutoff(10-40,20s)'), 'Playing on beat 1');
    assert.deepEqual(status(), [130, 1, 1, 10, 40, 1, 1, 0, 1]);
    assert.ok(render().some(value => Math.abs(value) > 0.02));
    assert.equal(submit('kick(techno,140,sub)'), 'Queued for next beat');
    assert.equal(status()[0], 130);
    for (let i = 0; i < 175; ++i) render();
    assert.equal(status()[0], 140);
    assert.equal(status()[2], 2);
    assert.equal(submit('stop()'), 'Stopped');
    assert.ok(render().every(value => value === 0));
  } finally {
    await rm(work, { recursive: true, force: true });
  }
});
