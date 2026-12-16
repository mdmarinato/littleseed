import { readFile, writeFile } from 'node:fs/promises';
import { demoProject } from './example.mjs';
import { decode, unpack, render } from './project.mjs';

const folder = new URL('../build/',import.meta.url);
const wasm = await WebAssembly.compile(await readFile(new URL('terminal.wasm',folder)));
const text = demoProject(wasm);
const {bank,song} = unpack(text,wasm);
const parts = song.map(part => ({bytes:decode(bank[part.key]),bars:part.bars}));
const track = 'night-garden';
await writeFile(new URL(track+'.seed',folder),text);
await writeFile(new URL(track+'.wav',folder),new Uint8Array(await render(wasm,parts,'wav')));
await writeFile(new URL(track+'-master.wav',folder),new Uint8Array(await render(wasm,parts,'float')));
await writeFile(new URL(track+'.mid',folder),await render(wasm,parts,'midi'));
console.log('Rendered Night Garden as an editable project, 24-bit PCM, 32-bit float and MIDI.');
