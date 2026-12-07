import assert from 'node:assert/strict';
import { once } from 'node:events';
import { readFile } from 'node:fs/promises';
import { createServer } from 'node:http';
import test from 'node:test';
import { chromium } from 'playwright-core';

test('the standalone simulator plays and edits a terminal sequence', async t => {
  const html = await readFile(new URL('../docs/simulator.html', import.meta.url));
  const server = createServer((request, response) => {
    if (request.url !== '/simulator.html') {
      response.writeHead(404).end();
      return;
    }
    response.writeHead(200, { 'Content-Type': 'text/html; charset=utf-8' }).end(html);
  });
  server.listen(0, '127.0.0.1');
  t.after(() => new Promise(resolve => server.close(resolve)));
  await once(server, 'listening');

  const browser = await chromium.launch(process.env.CHROMIUM_PATH
    ? { executablePath: process.env.CHROMIUM_PATH }
    : { channel: 'chrome' });
  t.after(() => browser.close());

  const page = await browser.newPage({ viewport: { width: 1366, height: 654 } });
  page.setDefaultTimeout(10000);
  const errors = [];
  page.on('pageerror', error => errors.push(error.message));
  page.on('console', message => {
    if (message.type() === 'error') errors.push(message.text());
  });

  // Observe PCM after the worklet without replacing the simulator's audio path.
  await page.addInitScript(() => {
    const connect = AudioNode.prototype.connect;
    AudioNode.prototype.connect = function (destination, ...args) {
      if (this instanceof AudioWorkletNode && destination === this.context.destination) {
        const analyser = this.context.createAnalyser();
        const samples = new Float32Array(analyser.fftSize);
        connect.call(this, analyser);
        window.readPeak = () => {
          analyser.getFloatTimeDomainData(samples);
          return samples.reduce((peak, sample) => Math.max(peak, Math.abs(sample)), 0);
        };
      }
      return connect.call(this, destination, ...args);
    };
  });

  const url = `http://127.0.0.1:${server.address().port}/simulator.html`;
  const externalRequests = [];
  await page.route('**/*', route => {
    if (route.request().url().startsWith('http') && route.request().url() !== url) {
      externalRequests.push(route.request().url());
      return route.abort();
    }
    return route.continue();
  });
  assert.equal((await page.goto(url)).status(), 200);

  const board = page.locator('.board');
  const boardBox = await board.boundingBox();
  const screenBox = await page.locator('#screen').boundingBox();
  assert.ok(boardBox.width >= 680, 'desktop board should dominate the layout');
  assert.ok(boardBox.y + boardBox.height <= 654, 'desktop board should fit the viewport');
  assert.ok(screenBox.width >= 170, 'desktop LCD should scale with the board');

  const field = page.locator('#command');
  const feedback = text => page.waitForFunction(value => document.querySelector('#feedback').textContent === value, text);
  const submit = async text => {
    await field.fill(text);
    await field.press('Enter');
  };

  await submit('help()');
  await feedback('kick / cutoff / stop / help');
  assert.equal(await page.locator('#help').isVisible(), true);

  const line = 'kick(techno,130,sub) && kick.cutoff(10-40,20s)';
  await submit(line);
  await feedback('Playing on beat 1');
  await page.waitForFunction(() => window.readPeak?.() > 0.04);
  await page.waitForFunction(() => {
    const text = document.querySelector('#cutoff').textContent;
    return Number(text.match(/^Cutoff (\d+)/)?.[1]) > 10 && text.endsWith('→ 40');
  });

  await field.press('ArrowUp');
  assert.equal(await field.inputValue(), line);
  await submit('kick(techno,170,sub) && invalid()');
  await feedback('Unknown command or separator');
  assert.match(await page.locator('#position').textContent(), /130 BPM/);
  await submit('kick(techno,140,sub)');
  await feedback('Queued for next beat');
  await page.waitForFunction(() => /140 BPM/.test(document.querySelector('#position').textContent));
  await field.press('Escape');
  await feedback('Stopped');
  await page.waitForFunction(() => window.readPeak?.() === 0);

  const virtualKey = name => page.locator(`#keypad [data-key="${name}"]`);
  for (const [button, text] of [['k', 'k'], ['i', 'ki'], ['c', 'kic'], ['k', 'kick']]) {
    await virtualKey(button).click();
    await page.waitForFunction(value => document.querySelector('#command').value === value, text);
  }
  await virtualKey('shift').click();
  await page.waitForFunction(() => document.querySelector('[data-key="shift"]').getAttribute('aria-pressed') === 'true');
  await virtualKey('9').click();
  await page.waitForFunction(() => document.querySelector('#command').value === 'kick(');

  await page.setViewportSize({ width: 390, height: 844 });
  const mobileBoard = await board.boundingBox();
  const mobileTerminal = await page.locator('.terminal').boundingBox();
  assert.ok(mobileBoard.width >= 360, 'mobile board should use the available width');
  assert.ok(mobileTerminal.y >= mobileBoard.y + mobileBoard.height, 'mobile terminal should stack below the board');
  assert.equal(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), true);
  assert.deepEqual(externalRequests, []);
  assert.deepEqual(errors, []);
});
