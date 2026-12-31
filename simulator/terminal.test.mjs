import assert from 'node:assert/strict';
import { mkdtemp, rm } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { checkProjectCapacity, checkStereo } from '../tests/project.mjs';
import { syntheticLegacySlot, checkLegacySongBounce } from '../tests/legacy-slot.mjs';
import { commonPeriod, rhythmLength } from './orbit.mjs';
import { genres, genreMix } from './genres.mjs';
import { SeedEngine } from './engine.mjs';
import { readStatus } from './status.mjs';
import { createHash } from 'node:crypto';
import { studyProject } from './studies.mjs';
import { unpack } from './project.mjs';
import { compileWasm } from './compile-wasm.mjs';

test('WebAssembly renders the terminal transport and validates chains', async t => {
  const work = await mkdtemp(join(tmpdir(), 'seed-wasm-test-'));
  try {
    const wasm = await compileWasm(join(work, 'terminal.wasm'));
    const { instance, module } = await WebAssembly.instantiate(wasm);
    await t.test('synthetic v0.4 bare-base64 slot migrates exactly', () => syntheticLegacySlot(module));
    await t.test('synthetic legacy two-part bounce preserves exact frame count and PCM', () => checkLegacySongBounce(module));
    await t.test('64 patterns survive recall and invalid projects fail safely', () => checkProjectCapacity(module));
    await t.test('Stereo effects respect the limiter at four rates', () => checkStereo(module));
    await t.test('relative live moves match absolute levels and preserve the next-bar queue', () => {
      const relative = new SeedEngine(module, 48000);
      const absolute = new SeedEngine(module, 48000);
      for (const engine of [relative, absolute]) {
        assert.equal(engine.command('preset acid'), 'Preset playing');
        assert.equal(engine.command('bass1 cutoff 44'), 'Session updated');
        for (let i = 0; i < 8; ++i) assert.equal(engine.command('tempo 140'), 'Queued for next bar');
      }
      for (const [move, fixed] of [
        ['kick1 level down 15', 'kick1 level 85'],
        ['kick1 send up 20', 'kick1 send 20'],
        ['bass1 cutoff up 10', 'bass1 cutoff 54']
      ]) {
        assert.equal(relative.command(move), 'Session updated');
        assert.equal(absolute.command(fixed), 'Session updated');
      }
      assert.equal(relative.bpm(), 136);
      for (let i = 0; i < 750; ++i) {
        relative.render(); absolute.render();
        assert.deepEqual(relative.left, absolute.left);
        assert.deepEqual(relative.right, absolute.right);
      }
      assert.equal(relative.bpm(), 140);
    });
    await t.test('live steps bypass queued sweeps and follow a legacy beat change', () => {
      const mask = engine => readStatus(engine.core, address => engine.text(address)).mixer.channels[0].stepsLow;
      const effects = new SeedEngine(module, 48000);
      assert.equal(effects.command('kick(steps=(1,3))'), 'Playing on beat 1');
      for (let i = 0; i < 8; ++i)
        assert.equal(effects.command('kick.cutoff(10-40,1s)'), 'Queued for next beat');
      assert.equal(effects.command('kick1 step 2'), 'Session updated');
      assert.equal(mask(effects), 7);

      const edited = new SeedEngine(module, 48000);
      const reference = new SeedEngine(module, 48000);
      for (const engine of [edited, reference]) {
        assert.equal(engine.command('kick(steps=(1,3))'), 'Playing on beat 1');
        assert.equal(engine.command('kick(techno,140,sub)'), 'Queued for next beat');
      }
      assert.equal(edited.command('kick1 step 2'), 'Queued for next beat');
      assert.equal(mask(edited), 5);
      for (let i = 0; i < 375; ++i) {
        edited.render();
        reference.render();
      }
      assert.equal(edited.bpm(), 140);
      assert.equal(mask(edited), mask(reference) ^ 2);
    });
    await t.test('live undo preserves transport, queued changes and PCM', () => {
      const actual = new SeedEngine(module, 48000);
      const reference = new SeedEngine(module, 48000);
      for (const engine of [actual, reference]) {
        assert.equal(engine.command('preset acid'), 'Preset playing');
        assert.equal(engine.command('tempo 140'), 'Queued for next bar');
      }
      assert.equal(actual.command('bass1 cutoff down 17'), 'Session updated');
      assert.equal(actual.command('undo'), 'Live edit undone');
      assert.equal(actual.command('undo'), 'No live edit to undo');
      for (let i = 0; i < 750; ++i) {
        actual.render();
        reference.render();
        assert.deepEqual(actual.left, reference.left);
        assert.deepEqual(actual.right, reference.right);
      }
      assert.equal(actual.bpm(), 140);
    });
    await t.test('gesture commands record, replay and yield to manual control', () => {
      const guest = new SeedEngine(module, 48000);
      const send = () => readStatus(guest.core, address => guest.text(address)).mixer.channels[0].send;
      const tick = count => { for (let i = 0; i < count; ++i) guest.render(); };
      assert.equal(guest.command('tempo 240; kick1 808 house1'), 'Playing on beat 1');
      assert.equal(guest.command('gesture kick1 rec 1'), 'Gesture records from next bar');
      tick(376);
      assert.equal(guest.command('gesture kick1'), 'Gesture recording');
      tick(48);
      assert.equal(guest.command('kick1 send up 43'), 'Session updated');
      tick(327);
      assert.equal(guest.command('gesture kick1'), 'Gesture ready. Use gesture ... play');
      assert.equal(guest.command('gesture kick1 play'), 'Gesture plays from next bar');
      tick(375);
      assert.equal(send(), 0);
      tick(48);
      assert.equal(send(), 43);
      assert.equal(guest.command('kick1 send down 19'), 'Session updated');
      tick(375);
      assert.equal(send(), 24);
      const saved = guest.save();
      assert.ok(saved);
      assert.ok(guest.load(saved));
      assert.equal(guest.command('gesture kick1'), 'No gesture for this track');
    });
    await t.test('pad voicing keeps piano roll and generated MIDI together without changing saves', () => {
      const engine = new SeedEngine(module, 48000);
      const keys = () => {
        const address = engine.core.seed_piano(1);
        const notes = new Uint8Array(engine.core.memory.buffer, address, 64 * 3);
        for (let i = 0; i < notes.length; i += 3) {
          if (notes[i] !== 128) return Array.from(notes.subarray(i, i + 3));
        }
        return [];
      };
      assert.equal(engine.command('chords cm; pad1 sine house1'), 'Playing on beat 1');
      assert.deepEqual(keys(), [60, 63, 67]);
      const initial = engine.save();
      assert.equal(engine.command('pad1 voicing open'), 'Session updated');
      assert.deepEqual(keys(), [60, 67, 75]);
      assert.deepEqual(engine.save(), initial);
      engine.events();
      let notes = [];
      for (let i = 0; i < 800 && notes.length === 0; ++i) {
        engine.render();
        const events = engine.events();
        for (let j = 0; j < events.length; j += 6) notes.push(events[j + 3]);
      }
      assert.deepEqual(notes.slice(0, 3), [60, 67, 75]);
      assert.ok(engine.load(initial));
      assert.deepEqual(keys(), [60, 63, 67]);
    });
    await t.test('Orbit folds repeated gates and preserves high step bits', () => {
      assert.equal(rhythmLength({cycle:64,stepsLow:0x11111111,stepsHigh:0x11111111}),4);
      assert.equal(rhythmLength({cycle:64,stepsLow:0,stepsHigh:0x80000000}),64);
      assert.equal(rhythmLength({cycle:12,stepsLow:1}),12);
      assert.equal(commonPeriod([3,4,16]),3);
      assert.equal(commonPeriod([4,8,16,32,64]),4);
      const project = unpack(studyProject(module),module);
      assert.equal(project.song.length,24);
      assert.equal(project.song.at(-1).key,'C8');
    });
    await t.test('All genre pairs reopen and produce 60 distinct two-bar renders', () => {
      const renders = new Set();
      const player = new SeedEngine(module,22050);
      assert.equal(Object.keys(genres).length,10);
      for (const [genre, styles] of Object.entries(genres)) {
        assert.equal(styles.length,3);
        for (const [index, item] of styles.entries()) for (const b of [false,true]) {
          assert.ok(item.bpm >= item.low && item.bpm <= item.high);
          const frames = player.start({bytes:genreMix(module,genre,index,b),bars:2});
          assert.equal(player.bpm(),item.bpm);
          const hash = createHash('sha256');
          let peak = 0;
          for (let i=0; i<frames; i+=128) {
            player.render();
            hash.update(player.left);
            hash.update(player.right);
            for (let j=0; j<128; ++j)
              peak = Math.max(peak,Math.abs(player.left[j]),Math.abs(player.right[j]));
          }
          assert.ok(peak>0.01 && peak<=1,genre + ' ' + item.name);
          renders.add(hash.digest('hex'));
        }
      }
      assert.equal(renders.size,60);
    });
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

    assert.equal(submit('tempo (140) && kit ( 808 ) && kick ( house ) && bass ( 303 , shifted ) && clap ( steps = (5, 13) )'), 'Playing on beat 1');
    assert.equal(status()[0], 140);
    assert.ok(render().some(value => Math.abs(value) > 0.02));
    assert.equal(submit('open_hat ( house )'), 'Queued for next bar');
    assert.equal(submit('stop()'), 'Stopped');
    assert.equal(submit('bass(303, shifted) && filter(all, from=15, to=60, seconds=2) && fx((bass), drive=35)'), 'Playing on beat 1');
    assert.deepEqual(status().slice(3,7), [15, 60, 1, 1]);
    assert.equal(submit('filter((bass), mode=highpass, cutoff=20)'), 'Queued for next beat');
  } finally {
    await rm(work, { recursive: true, force: true });
  }
});
