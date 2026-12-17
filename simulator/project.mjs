import { SeedEngine } from './engine.mjs';

export const studioRate = 48000;
export const encode = bytes => btoa(String.fromCharCode(...bytes));
export const decode = text => Uint8Array.from(atob(text), ch => ch.charCodeAt(0));
export const banks = Array.from({length: 64}, (_, i) => String.fromCharCode(65 + Math.floor(i / 8)) + (1 + i % 8));

export function pack(bytes, bank, song) {
    return JSON.stringify({ format: 'littleseed', version: 1, current: encode(bytes), bank, song });
}

export function unpack(text, module) {
    if (text.length > 1200000) throw Error('Project too large');
    // 0.4 browser slots contain a base64-encoded session without a container.
    const project = text.trimStart()[0] === '{' ? JSON.parse(text) :
        {format: 'littleseed', version: 1, current: text, bank: {}, song: []};
    const { current, bank, song } = project;
    const assert = valid => { if (!valid) throw Error('Invalid session'); };
    assert(project.format === 'littleseed' && project.version === 1 && bank && typeof bank === 'object' &&
        !Array.isArray(bank) && Array.isArray(song) && song.length <= 64);
    const test = new SeedEngine(module, studioRate);
    const validate = data => {
        assert(typeof data === 'string' && data.length <= 16384);
        const bytes = decode(data);
        assert(test.load(bytes));
        return bytes;
    };
    for (const [key, data] of Object.entries(bank)) {
        assert(banks.includes(key));
        validate(data);
    }
    for (const part of song)
        assert(part && banks.includes(part.key) && bank[part.key] && Number.isInteger(part.bars) &&
            part.bars > 0 && part.bars <= 16);
    return { bytes: validate(current), bank, song };
}

export function download(name, data, type) {
    const url = URL.createObjectURL(new Blob([data], { type }));
    const a = document.createElement('a');
    a.href = url;
    a.download = name;
    a.click();
    setTimeout(() => URL.revokeObjectURL(url), 10000);
}

// Stereo WAV. PCM uses 3 packed bytes per channel. IEEE float uses
// WAVEFORMATEX with cbSize=0 and a fact chunk counting sample frames.
function wav(frames, rate, floating) {
    const stride = floating ? 8 : 6;
    const headerSize = floating ? 58 : 44;
    const size = frames * stride;
    const view = new DataView(new ArrayBuffer(headerSize + size));
    const header = (i, s) => [...s].forEach((c, j) => view.setUint8(i + j, c.charCodeAt(0)));
    header(0, 'RIFF');
    view.setUint32(4, view.byteLength - 8, true);
    header(8, 'WAVEfmt ');
    view.setUint32(16, floating ? 18 : 16, true);
    view.setUint16(20, floating ? 3 : 1, true);
    view.setUint16(22, 2, true);
    view.setUint32(24, rate, true);
    view.setUint32(28, rate * stride, true);
    view.setUint16(32, stride, true);
    view.setUint16(34, floating ? 32 : 24, true);
    if (floating) {
        view.setUint16(36, 0, true);
        header(38, 'fact');
        view.setUint32(42, 4, true);
        view.setUint32(46, frames, true);
    }
    header(headerSize - 8, 'data');
    view.setUint32(headerSize - 4, size, true);

    // TPDF dither on the final PCM conversion only. Keep exact silence
    // silent and use a local sequence so repeated bounces are reproducible.
    let seed = 0x41ce51ed;
    function uniform() {
        seed ^= seed << 13;
        seed ^= seed >>> 17;
        seed ^= seed << 5;
        return (seed >>> 0) / 4294967296;
    }
    let cursor = headerSize;
    function pcm(x) {
        const q = x === 0 ? 0 : Math.round(x * 8388608 + uniform() - uniform());
        const n = Math.max(-8388608, Math.min(8388607, q));
        view.setInt16(cursor, n, true);
        view.setInt8(cursor + 2, n >> 16);
        cursor += 3;
    }
    return {
        buffer: view.buffer,
        write(left, right) {
            if (floating) {
                view.setFloat32(cursor, left, true);
                view.setFloat32(cursor + 4, right, true);
                cursor += stride;
            } else {
                pcm(left);
                pcm(right);
            }
        },
    };
}

function midi(events, lastTick) {
    const stream = [];
    function delta(n) {
        const bytes = [n & 127];
        while ((n >>>= 7)) bytes.unshift(128 | (n & 127));
        stream.push(...bytes);
    }
    events.sort((a,b) => a[0] - b[0] || a[1] - b[1]);
    let tick = 0;
    for (const [at, , ...message] of events) {
        delta(at - tick);
        stream.push(...message);
        tick = at;
    }
    delta(Math.max(0, lastTick - tick));
    stream.push(255,47,0);
    const file = new Uint8Array(22 + stream.length);
    file.set([77,84,104,100, 0,0,0,6, 0,0,0,1, 1,224, 77,84,114,107]);
    new DataView(file.buffer).setUint32(18, stream.length);
    file.set(stream, 22);
    return file;
}

// Render in an independent engine so exporting cannot rewind the live transport.
// MIDI is derived from actual triggered notes, including probability and timing.
export async function render(module, parts, format, progress = () => {}) {
    if (!['wav','float','midi'].includes(format)) throw Error('Unknown export format');
    const rate = studioRate;
    const player = new SeedEngine(module, rate);
    let frames = 0;
    for (const part of parts) {
        if (!Number.isInteger(part.bars) || part.bars < 1 || part.bars > 16) throw Error('Invalid bar count');
        if (!player.load(part.bytes)) throw Error('Invalid session');
        frames += Math.round(part.bars * rate * 240 / player.bpm());
    }
    if (!frames || frames > rate * 300) throw Error('Choose a duration between one bar and five minutes');
    const audio = format === 'midi' ? null : wav(frames, rate, format === 'float');
    const events = [];
    let start = 0, ticks = 0, blocks = 0, consumed = 0;
    for (const part of parts) {
        const size = player.start(part, consumed);
        consumed = size % 128 || 128;
        const tempo = Math.round(60000000 / player.bpm());
        const length = part.bars * 1920;
        events.push([ticks, 0, 255,81,3,tempo >>> 16, (tempo >>> 8) & 255, tempo & 255]);
        for (let i = 0; i < size; i += 128) {
            player.render();
            const notes = player.events();
            if (audio) {
                for (let j = 0; j < Math.min(size - i,128); ++j) {
                    audio.write(player.left[j], player.right[j]);
                }
            } else {
                for (let j = 0; j < notes.length; j += 6) {
                    const [frame, channel, role, note, velocity, gate] = notes.subarray(j,j+6);
                    if (i + frame >= size) continue;
                    const ch = role < 7 ? 9 : channel - 1;
                    const at = Math.min(length - 1, Math.round((i + frame) * length / size));
                    const end = Math.min(length, at + Math.max(1, Math.round(gate * length / size)));
                    events.push([ticks + at, 2, 144 | ch, note, Math.round(1.27 * velocity)]);
                    events.push([ticks + end, 1, 128 | ch, note, 0]);
                }
            }
            if (++blocks % 256 === 0) {
                progress(Math.floor((start + i) * 100 / frames));
                await new Promise(resolve => setTimeout(resolve, 0));
            }
        }
        start += size;
        ticks += length;
    }
    return audio ? audio.buffer : midi(events, ticks);
}
