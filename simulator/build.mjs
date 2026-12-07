import { execFileSync } from 'node:child_process';
import { mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { build } from 'esbuild';
import { compileWasm } from './compile-wasm.mjs';

const root = dirname(fileURLToPath(import.meta.url));
const output = join(root, '..', 'docs', 'simulator.html');
const revision = (await readFile(join(root, 'adv-emu.rev'), 'utf8')).trim();
if (!/^[a-f\d]{40}$/.test(revision)) throw new Error('Invalid ADV-emu revision');

const upstream = 'https://github.com/mdmarinato/adv-emu';
const checkout = await mkdtemp(join(tmpdir(), 'little-seed-adv-emu-'));

function git(...args) {
  execFileSync('git', ['-C', checkout, ...args], { stdio: 'inherit' });
}

function between(text, start, end) {
  const from = text.indexOf(start);
  const to = text.indexOf(end, from + start.length);
  if (from < 0 || to < 0) throw new Error(`Missing upstream panel markers: ${start}, ${end}`);
  return text.slice(from, to);
}

function escapeHtml(text) {
  return text.replaceAll('&', '&amp;').replaceAll('<', '&lt;').replaceAll('>', '&gt;');
}

try {
  git('init', '--quiet');
  git('fetch', '--quiet', '--depth=1', `${upstream}.git`, revision);
  git('checkout', '--quiet', '--detach', revision);
  const [template, style, panel, boardStyle, artwork, mit, gpl, agpl, worklet, wasm] = await Promise.all([
    readFile(join(root, 'page.html'), 'utf8'),
    readFile(join(root, 'style.css'), 'utf8'),
    readFile(join(checkout, 'index.html'), 'utf8'),
    readFile(join(checkout, 'css', 'style.css'), 'utf8'),
    readFile(join(checkout, 'assets', 'velxio', 'cardputer-adv.png')),
    readFile(join(root, '..', 'LICENSE'), 'utf8'),
    readFile(join(checkout, 'LICENSE'), 'utf8'),
    readFile(join(checkout, 'assets', 'velxio', 'LICENSE'), 'utf8'),
    readFile(join(root, 'worklet.js'), 'utf8'),
    compileWasm(join(checkout, 'terminal.wasm')),
  ]);

  const board = between(panel, '<div class="device-stage">', '<div class="device-footer">')
    .trimEnd()
    .replace('assets/velxio/cardputer-adv.png', `data:image/png;base64,${artwork.toString('base64')}`);
  const boardCss = between(boardStyle, '.device-stage {', '.control, .toolbar select {');
  const { outputFiles } = await build({
    absWorkingDir: root,
    entryPoints: ['main.mjs'],
    alias: { 'adv-emu': checkout },
    bundle: true,
    format: 'esm',
    target: 'es2022',
    define: {
      SEED_WORKLET: JSON.stringify(worklet),
      SEED_WASM: JSON.stringify(wasm.toString('base64')),
    },
    legalComments: 'inline',
    // Suppress absolute checkout paths in esbuild's file labels.
    minifyWhitespace: true,
    write: false,
  });

  const licensing = [
    'Little Seed (MIT, see bundled notice)',
    `ADV-emu components (GPL-3.0-only): ${upstream}/tree/${revision}`,
    'Velxio board artwork (AGPL-3.0-or-later). Copyright 2025 David Montero Crespo.',
    mit,
    gpl,
    agpl,
  ].map(escapeHtml).join('\n\n');

  const html = template
    .replace('<!-- ADV_EMU_BOARD -->', () => board)
    .replace('/* SIMULATOR_STYLE */', () => boardCss + style)
    .replace('<!-- LICENSES -->', () => licensing)
    .replace('// SIMULATOR_BUNDLE', () => outputFiles[0].text);

  if (process.argv.includes('--check')) {
    if (html !== await readFile(output, 'utf8')) {
      throw new Error('docs/simulator.html is stale. Run npm --prefix simulator run build.');
    }
    console.log('Standalone simulator matches its pinned sources.');
  } else {
    await writeFile(output, html);
    console.log('Wrote docs/simulator.html');
  }
} finally {
  await rm(checkout, { recursive: true, force: true });
}
