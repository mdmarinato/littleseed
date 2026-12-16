import { mkdir, mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { build } from 'esbuild';
import { compileWasm } from './compile-wasm.mjs';

const root = dirname(fileURLToPath(import.meta.url));
const output = join(root, '..', 'build', 'simulator.html');
const revision = (await readFile(join(root, 'adv-emu.rev'), 'utf8')).trim();
if (!/^[a-f\d]{40}$/.test(revision)) throw new Error('Invalid ADV-emu revision');

const upstream = 'https://github.com/mdmarinato/adv-emu';
const vendor = join(root, 'vendor', 'adv-emu');
const work = await mkdtemp(join(tmpdir(), 'littleseed-wasm-'));

function escapeHtml(text) {
  return text.replaceAll('&', '&amp;').replaceAll('<', '&lt;').replaceAll('>', '&gt;');
}

try {
  const [template, style, panel, boardStyle, artwork, mit, gpl, agpl, worklet, wasm] = await Promise.all([
    readFile(join(root, 'page.html'), 'utf8'),
    readFile(join(root, 'style.css'), 'utf8'),
    readFile(join(vendor, 'panel.html'), 'utf8'),
    readFile(join(vendor, 'panel.css'), 'utf8'),
    readFile(join(vendor, 'assets', 'velxio', 'cardputer-adv.png')),
    readFile(join(root, '..', 'LICENSE'), 'utf8'),
    readFile(join(vendor, 'LICENSE'), 'utf8'),
    readFile(join(vendor, 'assets', 'velxio', 'LICENSE'), 'utf8'),
    readFile(join(root, 'worklet.js'), 'utf8'),
    compileWasm(join(work, 'terminal.wasm')),
  ]);

  const board = panel
    .trimEnd()
    .replace('assets/velxio/cardputer-adv.png', `data:image/png;base64,${artwork.toString('base64')}`);
  const { outputFiles } = await build({
    absWorkingDir: root,
    entryPoints: ['main.mjs'],
    alias: { 'adv-emu': vendor },
    bundle: true,
    format: 'esm',
    target: 'es2022',
    define: {
      SEED_WORKLET: JSON.stringify((await readFile(join(root, 'status.mjs'), 'utf8')).replace('export function', 'function') + (await readFile(join(root, 'engine.mjs'), 'utf8')).replace('export class', 'class') + '\n' + worklet),
      SEED_WASM: JSON.stringify(wasm.toString('base64')),
    },
    legalComments: 'inline',
    // Suppress absolute checkout paths in esbuild's file labels.
    minifyWhitespace: true,
    write: false,
  });

  const licensing = [
    'littleseed (MIT, see bundled notice)',
    `ADV-emu components (GPL-3.0-only): ${upstream}/tree/${revision}`,
    'Velxio board artwork (AGPL-3.0-or-later). Copyright 2025 David Montero Crespo.',
    mit,
    gpl,
    agpl,
  ].map(escapeHtml).join('\n\n');

  const html = template
    .replace('<!-- ADV_EMU_BOARD -->', () => board)
    .replace('/* SIMULATOR_STYLE */', () => boardStyle + style)
    .replace('<!-- LICENSES -->', () => licensing)
    .replace('// SIMULATOR_BUNDLE', () => outputFiles[0].text);

  if (process.argv.includes('--check')) {
    if (html !== await readFile(output, 'utf8')) {
      throw new Error('build/simulator.html is stale. Run npm --prefix simulator run build.');
    }
    console.log('Standalone simulator matches its pinned sources.');
  } else {
    await mkdir(dirname(output), { recursive: true });
    await writeFile(output, html);
    await writeFile(join(root, '..', 'build', 'terminal.wasm'), wasm);
    console.log('Wrote build/simulator.html');
  }
} finally {
  await rm(work, { recursive: true, force: true });
}
