// Build level-matched reference clips without touching the shared session data.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { genres, genreMix } from '../simulator/genres.mjs';
import { render } from '../simulator/project.mjs';

const module = await WebAssembly.compile(await readFile('build/terminal.wasm'));
const folder = 'build/audition';
await mkdir(folder, {recursive: true});

function ffmpeg(input, ...args) {
    const result = spawnSync('ffmpeg', ['-hide_banner','-nostats','-y','-i','pipe:0', ...args], {input});
    if (result.error) throw result.error;
    assert.equal(result.status, 0, result.stderr.toString());
    return result.stderr.toString();
}

const results = [];
for (const [genre, styles] of Object.entries(genres)) {
    for (const [index, style] of styles.entries()) for (const alt of [false,true]) {
        const bytes = genreMix(module,genre,index,alt);
        const wav = Buffer.from(await render(module, [{bytes,bars:4}], 'float'));
        let peak = 0, jump = 0;
        for (let j = 58; j < wav.length; j += 4) {
            const x = wav.readFloatLE(j);
            peak = Math.max(peak, Math.abs(x));
            if (j >= 66) jump = Math.max(jump, Math.abs(x - wav.readFloatLE(j - 8)));
        }
        assert.ok(peak > .01 && peak < 1, genre + ' ' + style.name);
        const meter = ffmpeg(wav, '-af','ebur128=peak=true','-f','null','-').split('Summary:').at(-1);
        const lufs = Number(meter.match(/I:\s+([-\d.]+) LUFS/)[1]);
        const truePeak = Number(meter.match(/Peak:\s+([-\d.]+) dBFS/)[1]);
        const gain = Math.round((-20 - lufs) * 10) / 10;
        assert.ok(truePeak + gain <= -1, 'Insufficient true peak headroom');
        const variation = alt ? 'B' : 'A';
        const file = String(results.length+1).padStart(2,'0') + ' ' + genre + ' - ' + style.name + ' ' + variation + '.flac';
        ffmpeg(wav, '-af', 'volume=' + gain + 'dB', '-sample_fmt', 's32', folder + '/' + file);
        results.push({genre,style:style.name,variation,bpm:style.bpm,lufs,truePeak,gain,peak,jump,file});
    }
}
assert.equal(results.length,60);
await writeFile(folder + '/levels.json', JSON.stringify(results,null,2) + '\n');
console.log('60 four-bar stereo clips at -20 LUFS, preserving tempo and dynamics.');
