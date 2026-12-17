import { SeedEngine } from '../simulator/engine.mjs';
import { banks, decode, encode, unpack, pack, render } from '../simulator/project.mjs';
import assert from 'node:assert/strict';

export async function checkProjectCapacity(module) {
    const player = new SeedEngine(module, 48000);
    const bank = {}, song = [];
    player.command('preset house');
    player.command('stop');
    for (const [index,key] of banks.entries()) {
        assert.equal(player.command('patch 5 detune ' + index), 'Session updated');
        bank[key] = encode(player.save());
        song.push({key, bars: 1});
    }
    const text = pack(player.save(), bank, song);
    const opened = unpack(text, module);
    assert.equal(Object.keys(opened.bank).length, 64);
    assert.equal(opened.song.length, 64);
    for (const [index,key] of banks.entries()) {
        assert.ok(player.load(decode(opened.bank[key])));
        assert.equal(player.bytes[player.core.seed_lane(5) + 3], index);
    }

    const bad = JSON.parse(text);
    bad.song[45].key = 'Z0';
    assert.throws(() => unpack(JSON.stringify(bad), module));
    bad.song[45].key = 'H5';
    bad.bank.H8 = bad.bank.H8.substring(4);
    assert.throws(() => unpack(JSON.stringify(bad), module));
    const part = {bytes: player.save(), bars: 1};
    const master = Buffer.from(await render(module, [part], 'float'));
    const reference = new SeedEngine(module, 48000);
    const frames = reference.start(part);
    assert.equal(master.length, 58 + frames * 8);
    for (let i = 0; i < frames; ++i) {
        if (i % 128 === 0) reference.render();
        assert.equal(master.readFloatLE(58 + 8 * i), reference.left[i % 128]);
        assert.equal(master.readFloatLE(62 + 8 * i), reference.right[i % 128]);
    }
    const pcm = await render(module, [part], 'wav');
    assert.deepEqual(pcm, await render(module, [part], 'wav'));
    assert.deepEqual(unpack(encode(part.bytes), module).bytes, part.bytes);
    await assert.rejects(() => render(module, [{...part,bars:NaN}], 'float'), /bar count/);
    player.command('tempo 127');
    player.command('bus verb 85');
    const first = {bytes: player.save(), bars: 1};
    const cut = Math.round(48000 * 240 / 127);
    assert.notEqual(cut % 128, 0);
    const songMaster = Buffer.from(await render(module, [first, part], 'float'));
    assert.equal(songMaster.length, 58 + (cut + frames) * 8);
    for (const pos of [58 + cut * 8, 62 + cut * 8]) {
        assert.equal(songMaster.readFloatLE(pos), songMaster.readFloatLE(pos - 8));
    }
    assert.deepEqual(songMaster.subarray(58 + (cut + 96) * 8), master.subarray(58 + 96 * 8));
    player.command('tempo 120');
    const bytes = player.save();
    const boundary = [...Array(9).fill({bytes,bars:16}), {bytes,bars:6}];
    const midi = Buffer.from(await render(module, boundary, 'midi'));
    assert.equal(midi.toString('ascii',0,4), 'MThd');
    await assert.rejects(() => render(module, [...boundary,{bytes,bars:1}], 'midi'), /five minutes/);
    const longSong = Array(12).fill({bytes: player.save(), bars: 16});
    await assert.rejects(() => render(module, longSong, 'wav'), /five minutes/);
}

export function checkStereo(module) {
    for (const rate of [22050, 44100, 48000, 96000]) {
        const synth = new SeedEngine(module, rate);
        synth.command('preset acid');
        synth.command('stop');
        const commands = [
            'bus verb 100', 'bus flanger 100', 'bus chorus 100', 'bus distort 100',
            'bus limit 51', 'bus sync 1', 'patch 4 mode 3', 'patch 4 depth 98', 'patch 4 env 99',
            'patch 4 pan 100', 'patch 4 fm 98', 'patch 4 osc 3', 'patch 4 second 4', 'bass1 resonance 100',
        ];
        for (const line of commands) assert.equal(synth.command(line), 'Session updated');
        synth.command('play');
        let spread = 0, peak = 0;
        for (let i = 0; i < rate * 3; i += 128) {
            synth.render();
            for (let j = 0; j < 128; ++j) {
                peak = Math.max(peak, Math.abs(synth.left[j]), Math.abs(synth.right[j]));
                spread += Math.abs(synth.left[j] - synth.right[j]);
            }
        }
        // Limit 51 targets an absolute sample ceiling of 1 - 51 * 0.005.
        assert.ok(spread > 0 && peak > 0 && peak <= 0.7451, 'Stereo peak at ' + rate);
    }
}
