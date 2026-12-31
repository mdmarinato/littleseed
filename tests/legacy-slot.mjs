import assert from 'node:assert/strict';
import { SeedEngine } from '../simulator/engine.mjs';
import { encode, unpack, render } from '../simulator/project.mjs';
import { readStatus } from '../simulator/status.mjs';

export const legacySlotBpm = 137;

// Construct a synthetic v0.4 bare-base64 slot independently from the current
// original stock exercise: no archived session or musical transcription input.
export function syntheticLegacySlot(module) {
    const player = new SeedEngine(module, 48000);
    for (const [command, reply] of [
        ['preset acid', 'Preset playing'], ['stop', 'Stopped'],
        [`tempo ${legacySlotBpm}`, 'Session updated'], ['bass1 resonance 71', 'Session updated'],
    ]) assert.equal(player.command(command), reply);
    const current = player.save();
    // Session v1 predates the v2 studio tail: 7 bus bytes, eight lanes with
    // 20 base + eight zero edit bitmap bytes, one zero lock count, then FNV.
    const body = current.slice(0, -4 - (7 + 8 * (20 + 8) + 1));
    body[3] = 1;
    let hash = 2166136261;
    for (const byte of body) hash = Math.imul(hash ^ byte, 16777619) >>> 0;
    const legacy = new Uint8Array(body.length + 4);
    legacy.set(body);
    new DataView(legacy.buffer).setUint32(body.length, hash, true);
    const text = encode(legacy);
    const project = unpack(text, module);
    assert.deepEqual(project.bytes, legacy);
    assert.deepEqual(project.bank, {});
    assert.deepEqual(project.song, []);
    const recalled = new SeedEngine(module, 48000);
    assert.ok(recalled.load(project.bytes));
    assert.deepEqual(recalled.save(), current);
    assert.equal(recalled.bpm(), legacySlotBpm);
    assert.equal(readStatus(recalled.core, a => recalled.text(a)).mixer.channels.find(c => c.name === 'bass').resonance, 71);
    return text;
}

// Both exported containers must describe the same exact two-bar duration
// at the explicit synthetic fixture tempo; this is not inferred from output.
export async function checkLegacySongBounce(module) {
    const bytes = unpack(syntheticLegacySlot(module), module).bytes;
    const parts = [{bytes, bars: 1}, {bytes, bars: 1}];
    const frames = 2 * Math.round(48000 * 240 / legacySlotBpm);
    const wav = Buffer.from(await render(module, parts, 'wav'));
    const master = Buffer.from(await render(module, parts, 'float'));
    assert.equal(wav.length, 44 + 6 * frames);
    assert.equal(wav.readUInt32LE(40), 6 * frames);
    assert.equal(master.length, 58 + 8 * frames);
    assert.equal(master.readUInt32LE(46), frames);
    assert.equal(master.readUInt32LE(54), 8 * frames);
    for (let i = 0; i < 2 * frames; ++i)
        assert.ok(Math.abs(wav.readIntLE(44 + i * 3, 3) - master.readFloatLE(58 + i * 4) * 8388608) <= 1.5);
}
