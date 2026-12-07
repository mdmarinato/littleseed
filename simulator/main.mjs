import { mountBoard } from './board.mjs';
import { FMEngine } from './fm-engine.mjs';
import { UIManager } from './ui.mjs';

const engine = new FMEngine();
await engine.init();
const ui = new UIManager(engine, mountBoard());

async function enableAudio() {
  if (!await engine.resume()) return;
  document.getElementById('audioWarning').classList.add('hidden');
  document.getElementById('audioStatus').textContent = 'Running';
  document.getElementById('audioDot').classList.add('active');
}

for (const event of ['pointerdown', 'keydown', 'click']) {
  document.addEventListener(event, () => enableAudio().catch(console.error));
}

window.littleSeed = { engine, ui };
