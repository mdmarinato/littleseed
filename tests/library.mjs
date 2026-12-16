// Test the independent C++ score compiler against the unchanged Studio API.
import assert from 'node:assert/strict';
import { readFile, writeFile } from 'node:fs/promises';
import { compileWasm } from '../simulator/compile-wasm.mjs';
import { genreMix, genres } from '../simulator/genres.mjs';
import { studyProject } from '../simulator/studies.mjs';
import { banks, decode, encode, pack, unpack } from '../simulator/project.mjs';
import { SeedEngine } from '../simulator/engine.mjs';

const module = await WebAssembly.compile(await compileWasm('build/library.wasm'));
const records = await readFile('build/library.bin');
let pos = 0;
const studies = unpack(studyProject(module), module);
const styles = Object.entries(genres).flatMap(([name, list]) => list.map((_, index) => [name,index]));
const crosses = [
    ['B6', ['percussion(steps=(1,4,7,11,13))','percussion1 tune 95','percussion1 decay 8','percussion1 level 74']],
    ['G8', ['percussion(steps=(1),cycle=12)','percussion1 level 79','percussion1 tune 32']],
    ['A1', ['patch 4 mode 1','bass1 drive 57','bass1 resonance 69','lock 4 3 cutoff 18','lock 4 7 cutoff 31',
        'lock 4 11 cutoff 58','lock 4 15 cutoff 76']],
    ['G3', ['patch 4 osc 2','patch 4 blend 51','patch 4 mode 1','patch 4 target 1','patch 4 rate 39',
        'patch 4 depth 68','bass1 cutoff 30']],
    ['E5', Array.from({ length: 8 }, (_, i) => 'hit 3 ' + (i * 2 + 2) + ' shift 18')],
    ['H1', ['snare(steps=(9))','kick(steps=(1,7,12,14))','hit 2 9 shift 12','closed_hat(steps=(1,5,9,13))']],
];
function genre(i) {
    return genreMix(module,...styles[i >> 1],!!(i % 2));
}
function cross(i) {
    const [key, edits] = crosses[i >> 1];
    const engine = new SeedEngine(module,44100);
    assert.ok(engine.load(genre(banks.indexOf(key))));
    if (key === 'G3') assert.equal(engine.command('tempo(140)'), 'Session updated');
    if (i % 2) for (const line of edits) assert.equal(engine.command(line),'Session updated');
    return engine.save();
}
for (const [name, size, reference] of [
    ['genres',60,genre],
    ['studies',32,i => decode(studies.bank[banks[i]])],
    ['crossovers',12,cross],
]) {
    const bank = {}, song = [];
    for (let i = 0; i < size; ++i) {
        const length = records.readUInt16LE(pos), bars = records[pos+2], key = banks[i];
        pos += 3;
        const data = records.subarray(pos,pos+length);
        pos += length;
        if (name === 'studies' && i >= 24) continue; // Additional native exercises.
        assert.equal(encode(data),encode(reference(i)),name + ' ' + key);
        if (name === 'studies') assert.equal(bars,studies.song[i].bars);
        bank[key] = encode(data);
        song.push({ key, bars });
    }
    const project = pack(decode(name === 'studies' ? bank.A8 : bank.A1),bank,song);
    assert.equal(unpack(project,module).song.length,song.length);
    await writeFile('build/' + name + '.seed', project);
    console.log(name + ' · ' + song.length + ' C++ sessions match Studio byte for byte');
}
assert.equal(pos,records.length);
