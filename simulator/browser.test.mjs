import assert from 'node:assert/strict';
import { once } from 'node:events';
import { readFile } from 'node:fs/promises';
import { createServer } from 'node:http';
import test from 'node:test';
import { chromium } from 'playwright-core';
import { syntheticLegacySlot, legacySlotBpm } from '../tests/legacy-slot.mjs';
import { SeedEngine } from './engine.mjs';
import { decode, unpack } from './project.mjs';

test('the standalone simulator plays and edits a terminal sequence', async t => {
  const html = await readFile(new URL('../build/simulator.html', import.meta.url));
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
        window.engineRate = this.context.sampleRate;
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

  assert.equal(await page.locator('.download').count(),1);
  assert.equal(await page.getAttribute('.firmware .download','href'),'https://github.com/mdmarinato/littleseed/releases/latest/download/littleseed.bin');
  assert.equal(await page.locator('.firmware').textContent(),'Download 0.9.0 · OTA only');
  assert.equal(await page.textContent('#device-view'), 'Cardputer via ADV-emu');
  assert.equal(await page.getAttribute('#device-view', 'aria-pressed'), 'true');
  assert.ok(await page.locator('.device').isVisible());
  assert.ok(await page.locator('#studio').isHidden());
  assert.equal(await page.locator('.project-links a').count(),0);
  await page.click('#studio-view');
  for (const width of [360, 1366]) {
    await page.setViewportSize({ width, height: 640 });
    const prompt = await page.locator('#prompt').boundingBox();
    const tools = await page.locator('#studio').boundingBox();
    assert.ok(prompt.y + prompt.height < tools.y && prompt.y + prompt.height < 320);
    assert.ok(prompt.x >= 0 && prompt.x + prompt.width <= width);
  }

  const byName = name => page.getByLabel(name, {exact: true});
  const pressed = (name, active) => page.locator(`[aria-label="${name}"][aria-pressed="${active}"]`).waitFor();
  await pressed('Kick step 1', true);
  assert.equal(await page.evaluate(() => typeof window.readPeak), 'undefined');
  await page.click('#play');
  await page.waitForFunction(() => window.readPeak?.() > 0.04);
  await byName('Kick step 1').click();
  await pressed('Kick step 1', false);
  await byName('Solo Bass').click();
  await pressed('Solo Bass', true);
  await byName('Mute Clap').click();
  await pressed('Mute Clap', true);
  await byName('Bass resonance').fill('73');
  await byName('Bass level').fill('52');
  await page.fill('#time', '91');
  await page.fill('#volume', '68');
  await page.click('#save');
  await page.locator('#studio').getByText('Saved to slot 1', {exact: true}).waitFor();
  await page.reload();
  await page.click("#studio-view");
  await page.click('#load');
  await page.locator('#studio').getByText('Loaded slot 1. Press Play.', {exact: true}).waitFor();
  await pressed('Kick step 1', false);
  await pressed('Solo Bass', true);
  await pressed('Mute Clap', true);
  assert.equal(await byName('Bass resonance').inputValue(), '73');
  assert.equal(await byName('Bass level').inputValue(), '52');
  assert.equal(await page.inputValue('#time'), '91');
  assert.equal(await page.inputValue('#volume'), '68');
  assert.equal(await page.textContent('#play'), 'Play');
  await page.click('#edit-chords');
  await page.fill('#command', 'chords dm bb f c');
  await page.click('#run');
  await page.waitForFunction(() => document.querySelector('#chords').textContent === 'DmBbFC');
  await page.click('#play');
  await page.waitForFunction(() => window.readPeak?.() > 0.01);
  await page.selectOption('#engine', '808');
  await byName('Bass slide').waitFor({state: 'detached'});
  assert.equal(await byName('Bass resonance').inputValue(), '73');
  assert.equal(await page.evaluate(() => window.engineRate), 48000);
  await page.click('#library-toggle');
  const starter = async id => {
    await page.selectOption('#library-style', id);
    await page.click('#mix-a');
  };
  assert.equal(await page.textContent('#library-tempo'), 'preset acid');
  assert.equal(await page.textContent('#mix-a'), 'Load preset');
  await starter('house');
  await page.locator('.strip').nth(5).waitFor();
  await starter('dusk');
  await page.waitForFunction(() => document.querySelector('#tempo').value === '92');
  await pressed('Toggle Drone 1', true);
  await byName('Mute Drone 1').click();
  await pressed('Mute Drone 1', true);
  await byName('Drone 2 scene').selectOption('bright');
  await pressed('Toggle Drone 2', true);
  await starter('empty');
  await page.locator('#steps .empty').waitFor();
  await page.click('#add');
  await byName('Edit Pad').waitFor();
  await page.click('#remove');
  await page.locator('#steps .empty').waitFor();
  await page.setViewportSize({ width: 390, height: 844 });
  await page.reload();
  await page.click("#studio-view");
  await pressed('Kick step 1', true);
  await page.click('#library-toggle');
  await page.selectOption('#library-group','UK Underground');
  await page.selectOption('#library-style','Drum & Bass');
  assert.equal(await page.textContent('#current-mix'),'Acid Bloom');
  assert.equal(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), true);
  await page.click('#library-toggle');
  await page.setViewportSize({ width: 1366, height: 654 });

  // Orbit uses the live transport, including a three-beat track in 4/4.
  await page.click('#pages [data-page=orbit]');
  page.once('dialog', dialog => dialog.accept());
  await page.click('#studies');
  await page.waitForFunction(() => document.querySelector('#orbit-span').textContent === '4 bars');
  await byName('Highlight Lead').click();
  await pressed('Highlight Lead', true);
  await page.selectOption('#orbit-cue','C4');
  await page.waitForFunction(() => document.querySelector('#orbit-span').textContent === '3 bars');
  await page.waitForFunction(() => window.readPeak?.() > 0.01);
  await byName('Orbit mute Percussion').click();
  await pressed('Orbit mute Percussion', true);
  await page.click('#pages [data-page=seq]');
  await pressed('Mute Percussion', true);
  assert.equal(await page.textContent('#play'), 'Pause');
  await page.click('#library-toggle');
  await page.selectOption('#library-group','House');
  assert.equal(await page.inputValue('#tempo'),'140');
  assert.equal(await page.textContent('#current-mix'),'Custom session');
  await page.click('#mix-b');
  await page.waitForFunction(() => document.querySelector('#tempo').value === '125');
  assert.equal(await page.textContent('#current-mix'),'House · Classic B');
  assert.equal(await page.locator('#bank .occupied').count(),24);
  assert.ok(await page.evaluate(() => document.body.scrollWidth <= innerWidth));
  await page.click('#mix-a');
  await page.waitForFunction(() => document.querySelector('#current-mix').textContent === 'House · Classic A');
  await page.click('#undo');
  await page.waitForFunction(() => document.querySelector('#current-mix').textContent === 'House · Classic B');
  assert.equal(await page.getAttribute('#mix-b','aria-pressed'),'true');
  await page.click('#undo');
  await page.waitForFunction(() => document.querySelector('#tempo').value === '140');
  assert.equal(await page.textContent('#current-mix'),'Custom session');
  await pressed('Mute Percussion', true);
  await page.reload();
  await page.click("#studio-view");
  await pressed('Kick step 1', true);

  // Start from independently constructed v0.4 wire-format bytes.
  const legacyModule = await WebAssembly.compile(await readFile(new URL('../build/terminal.wasm', import.meta.url)));
  const previous = syntheticLegacySlot(legacyModule);
  await page.evaluate(value => localStorage.setItem('littleseed.v1.mix.1',value), previous);
  await page.click('#load');
  const notice = text => page.waitForFunction(s => document.querySelector('#notice').textContent.includes(s),text);
  await notice('Loaded slot 1');
  assert.equal(await byName('Bass resonance').inputValue(), '71');
  assert.equal(await page.inputValue('#tempo'), String(legacySlotBpm));
  await page.click('#editor');
  const pianoKey = byName('G1 step 3');
  await page.setViewportSize({ width: 360, height: 640 });
  const keyBox = await pianoKey.boundingBox();
  assert.ok(keyBox.width >= 36 && keyBox.height >= 36, JSON.stringify(keyBox));
  assert.ok((await byName('Velocity').boundingBox()).height >= 36);
  assert.ok(await page.locator('#notice').evaluate(node => {
    const original = node.textContent;
    node.textContent = 'Unable to load session ' + 'x'.repeat(80);
    const fits = node.scrollWidth <= node.clientWidth && node.scrollHeight <= node.clientHeight;
    node.textContent = original;
    return fits;
  }));
  await pianoKey.click();
  await page.waitForFunction(() => document.querySelector('#part-name').textContent.includes('G1'));
  await pressed('G1 step 3', true);
  await pressed('F1 step 3', false);
  await page.setViewportSize({ width: 1366, height: 654 });
  await byName('Velocity').fill('76');
  await byName('Timing').fill('-12');
  await page.fill('#lock-value','29');
  await page.click('#set-lock');
  await page.locator('#locks button').waitFor();
  await page.click('#undo');
  await notice('Edit undone');
  await page.locator('#locks button').waitFor({state:'detached'});
  await page.click('#redo');
  await page.locator('#locks button').waitFor();
  assert.equal(await page.locator('#locks button').textContent(), 'Cutoff 29');
  assert.equal(await byName('Timing').inputValue(), '-12');
  assert.equal(await byName('Velocity').inputValue(), '76');

  const tab = view => page.click('[data-page=' + view + ']');
  await tab('synth');
  await byName('Osc 1').selectOption('2');
  await byName('Blend').fill('55');
  await page.click('#save-patch');
  await notice('Timbre saved');
  await byName('Blend').fill('72');
  await page.click('#load-patch');
  await notice('Timbre recalled');
  assert.equal(await byName('Blend').inputValue(),'55');
  await tab('mixer');
  await byName('Pan').fill('78');
  await byName('Delay sync').selectOption('3');
  await page.waitForFunction(() => document.querySelector('#time').disabled);
  await tab('song');
  await page.click('#store');
  await notice('Stored A1');
  await page.click('#append');
  await page.click('#copy');
  await notice('Copied to A2');
  await page.click('#append');
  assert.equal(await page.locator('#playlist > div').count(), 2);
  await page.click('#undo');
  await page.waitForFunction(() => document.querySelector('#playlist').children.length === 1);
  await page.click('#redo');
  await page.waitForFunction(() => document.querySelector('#playlist').children.length === 2);
  await page.click('#play-song');
  await notice('Song playing');
  const songCommand = async text => {
    await page.fill('#command', text);
    await page.click('#run');
  };
  await songCommand('pause()');
  await notice('Paused');
  await songCommand('preset unknown');
  await notice('Use preset');
  assert.equal(await page.locator('#playlist .active').count(), 1);
  await songCommand('play()');
  await page.waitForFunction(() => window.readPeak?.() > 0.01);
  await page.waitForFunction(() => document.querySelector('#playlist .active strong')?.textContent.includes('A2'));
  await notice('Song finished');
  await page.click('#files');
  const download = async selector => {
    const [item] = await Promise.all([page.waitForEvent('download'), page.click(selector)]);
    assert.equal(await item.failure(), null);
    return readFile(await item.path());
  };
  const project = await download('#save-project');
  const exported = unpack(project.toString('utf8'), legacyModule);
  assert.deepEqual(exported.song.map(({key, bars}) => ({key, bars})), [{key:'A1',bars:1},{key:'A2',bars:1}]);
  const checkPart = new SeedEngine(legacyModule, 48000);
  for (const {key} of exported.song) {
    assert.ok(checkPart.load(decode(exported.bank[key])));
    assert.equal(checkPart.bpm(), legacySlotBpm);
  }
  await page.selectOption('#bounce','song');
  const midi = await download('#midi');
  assert.equal(midi.toString('ascii',0,4),'MThd');
  assert.ok(midi.includes(Buffer.from([0x93,31,97])), 'exported G1 velocity on channel 4');
  const wav = await download('#wav');
  assert.equal(wav.toString('ascii',0,4),'RIFF');
  assert.equal(wav.readUInt16LE(22),2);
  const frames = 2 * Math.round(48000 * 240 / legacySlotBpm);
  assert.equal(wav.readUInt32LE(24),48000);
  assert.equal(wav.readUInt16LE(20),1);
  assert.equal(wav.readUInt16LE(34),24);
  assert.equal(wav.length,44 + 6 * frames);
  assert.equal(wav.readUInt32LE(40),6 * frames);
  assert.ok(wav.subarray(44).some(v => v !== 0));
  const master = await download('#float');
  assert.equal(master.readUInt16LE(20),3);
  assert.equal(master.readUInt16LE(22),2);
  assert.equal(master.readUInt32LE(24),48000);
  assert.equal(master.readUInt16LE(34),32);
  assert.equal(master.toString('ascii',38,42),'fact');
  assert.equal(master.readUInt32LE(46),frames);
  assert.equal(master.toString('ascii',50,54),'data');
  assert.equal(master.length,58 + 8 * frames);
  assert.equal(master.readUInt32LE(54),8 * frames);
  for (let i = 0; i < 2 * frames; i++) {
    const sample = master.readFloatLE(58 + i * 4);
    assert.ok(Math.abs(wav.readIntLE(44 + i * 3,3) - sample * 8388608) <= 1.5);
  }
  await page.reload();
  await page.click("#studio-view");
  await page.click('#files');
  await page.setInputFiles('#project-file', { name:'mix.seed', mimeType:'application/json', buffer:project });
  await notice('Loaded project');
  await tab('live');
  assert.equal(await page.locator('#pads button:enabled').count(), 2);
  await page.evaluate(() => {
    const port = {state:'connected'};
    const access = {inputs:new Map([['virtual',port]])};
    Object.defineProperty(navigator,'requestMIDIAccess',{value: async () => access});
    window.controller = {port,access};
  });
  await page.click('#midi-connect');
  const sendMidi = (...data) => page.evaluate(data => window.controller.port.onmidimessage({data}), data);
  await sendMidi(144,36,100);
  await notice('Pattern playing');
  await page.waitForFunction(() => window.readPeak?.() > 0.01);
  const damaged = JSON.parse(project);
  const bytes = Buffer.from(damaged.current, 'base64');
  bytes[bytes.length - 1] ^= 1;
  damaged.current = bytes.toString('base64');
  await page.setInputFiles('#project-file', {
    name: 'damaged.seed', mimeType: 'application/json', buffer: Buffer.from(JSON.stringify(damaged))
  });
  await notice('Invalid session');
  assert.equal(await page.locator('#pads button:enabled').count(), 2);
  // Do not count the tail of a block that had already reached the worklet.
  await page.waitForTimeout(700);
  await page.waitForFunction(() => window.readPeak?.() > 0.01);
  const sent = Date.now();
  await sendMidi(178,7,64);
  await page.waitForFunction(() => document.querySelector('#volume').value === '50');
  t.diagnostic('Virtual CC7 to visible master control, including browser polling: ' + (Date.now()-sent) + ' ms');
  await sendMidi(176,74,127);
  await tab('mixer');
  await page.waitForFunction(() => document.querySelector('[aria-label="Reverb"]').value === '100');
  await tab('live');
  await sendMidi(252);
  await page.waitForFunction(() => document.querySelector('#play').textContent === 'Play');
  await sendMidi(251);
  await page.waitForFunction(() => document.querySelector('#play').textContent === 'Pause');
  await sendMidi(144,37,100);
  await notice('Pattern queued');
  assert.ok(await page.evaluate(() => {
    const {port,access} = window.controller;
    access.inputs.clear();
    access.onstatechange();
    return !port.onmidimessage;
  }));
  await page.evaluate(() => {
    const {port,access} = window.controller;
    access.inputs.set('virtual',port);
    access.onstatechange();
  });
  await sendMidi(250);
  await page.click('#midi-connect');
  assert.ok(await page.evaluate(() => !window.controller.port.onmidimessage));
  await page.click('#stop');
  await page.setViewportSize({ width: 390, height: 844 });
  for (const view of ['seq','synth','mixer','song','live']) {
    await tab(view);
    assert.equal(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth),true,view);
  }
  await page.setViewportSize({ width:1366, height:654 });
  await page.reload();
  assert.ok(await page.locator(".device").isVisible());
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

  assert.equal(await field.inputValue(), 'littleseed start');
  assert.equal(await page.locator('.status').isVisible(), false);
  assert.equal(await page.locator('#feedback').isVisible(), false);
  await submit('kick()');
  await feedback('Run littleseed start. See --help.');
  assert.equal(await field.inputValue(), 'littleseed start');
  assert.equal(await page.evaluate(() => typeof window.readPeak), 'undefined');
  await submit('-h');
  await feedback('Enter littleseed start to begin.');
  await field.press('Enter');
  await feedback('');
  assert.equal(await field.inputValue(), '');
  assert.equal(await page.locator('.status').isVisible(), false);

  await submit('--help');
  await feedback('Command help');
  assert.equal(await page.locator('#help').isVisible(), true);
  assert.deepEqual(await page.locator('#help-categories h3').allTextContents(),
    ['Play', 'Tracks', 'Sound', 'Rhythm', 'Mix', 'Drones', 'Sessions', 'Device']);
  await submit('help kick');
  await page.locator('#help code.match').waitFor();
  assert.equal(await page.locator('#help-categories section:visible').count(), 1);
  await field.press('Tab');
  assert.equal(await field.inputValue(), 'kick1 808 techno4');
  await field.fill('');
  assert.equal(await page.locator('#help code').filter({ hasText: /^kick1 808 techno4$/ }).count(), 1);
  const promptTop = (await field.boundingBox()).y;

  await field.fill('kick1 808 techno4; kick2 sub techno4');
  await field.press('Enter');
  await feedback('Playing on beat 1');
  await page.waitForFunction(() => window.readPeak?.() > 0.04);
  assert.equal((await field.boundingBox()).y, promptTop);
  assert.match(await page.locator('#mixer-channels').textContent(), /kick1.*kick2/);
  await field.fill('tempo 128; kick2 sound 9');
  await field.press('Tab');
  assert.equal(await field.inputValue(), 'tempo 128; kick2 sound 909 ');
  await field.fill('kick2 pau');
  await field.press('Tab');
  assert.equal(await field.inputValue(), 'kick2 pause ');
  await field.press('Enter');
  await page.waitForFunction(() => document.querySelector('#mixer-channels').textContent.includes('paused'));
  await submit('kick2 play');
  await page.waitForFunction(() => !document.querySelector('#mixer-channels').textContent.includes('paused'));
  await submit('drone1 additive cosmic1');
  await page.waitForFunction(() => document.querySelector('#drone-details').textContent.includes('drone1'));
  await submit('drone2 additive dark seed 73 root a2 voices 5');
  await page.waitForFunction(() => document.querySelector('#extra-drone').textContent.includes('playing · 73 · 110 Hz · dark'));
  assert.match(await page.locator('#extra-drone').textContent(), /5 voices/);
  await submit('drone2 save 0');
  await feedback('Session updated');
  await submit('drone2 stop');
  await page.waitForFunction(() => document.querySelector('#extra-drone').textContent.includes('stopped'));
  await submit('drone2 del');
  await page.waitForFunction(() => document.querySelector('#extra-drone').hidden);
  await submit('drone1 del');
  await page.waitForFunction(() => document.querySelector('#drone-session').hidden);
  await field.fill('unfinished');
  for (const result of ['Paused', 'Playing']) {
    await page.locator('[data-key="fn"]').click();
    await page.locator('[data-key="space"]').click();
    await feedback(result);
    assert.equal(await field.inputValue(), 'unfinished');
  }
  await submit('binds');
  await page.waitForFunction(() => document.querySelector('#feedback').textContent.includes('fn+minus  master(delta=-5)'));
  await page.locator('[data-key="fn"]').click();
  await page.locator('[data-key="-"]').click();
  await page.waitForFunction(() => document.querySelector('#master-setting').textContent.includes('95%'));
  await submit('bind fn + vol up 3');
  await feedback('Hotkey saved');
  await page.locator('[data-key="fn"]').click();
  await page.locator('[data-key="="]').click();
  await page.waitForFunction(() => document.querySelector('#master-setting').textContent.includes('98%'));
  await submit('master(level=100,clip=hard)');
  await page.waitForFunction(() => document.querySelector('#master-setting').textContent.includes('100%'));
  await submit('pause');
  await feedback('Paused');
  await page.waitForFunction(() => window.readPeak?.() === 0);
  await submit('play');
  await feedback('Playing');
  await page.waitForFunction(() => window.readPeak?.() > 0.04);
  await page.getByRole('button', { name: 'G0 (stop)' }).click();
  await feedback('Stopped');
  await page.waitForFunction(() => window.readPeak?.() === 0);
  await submit('play');
  await feedback('Playing');
  await page.waitForFunction(() => window.readPeak?.() > 0.04);
  await submit('stop()');
  await feedback('Stopped');

  const line = 'kick(techno,130,sub) && kick.cutoff(10-40,20s)';
  await submit(line);
  await feedback('Playing on beat 1');
  assert.equal((await field.boundingBox()).y, promptTop);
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
  await field.fill('draft');
  await field.press('ArrowUp');
  assert.equal(await field.inputValue(), 'kick(techno,140,sub)');
  await field.press('ArrowUp');
  assert.equal(await field.inputValue(), 'kick(techno,170,sub) && invalid()');
  await field.press('ArrowDown');
  await field.press('ArrowDown');
  assert.equal(await field.inputValue(), 'draft');
  await submit('cls');
  await feedback('');
  assert.match(await page.locator('#position').textContent(), /140 BPM/);
  await submit('stop()');
  await feedback('Stopped');
  assert.equal(await page.locator('#feedback').isVisible(), false);
  await page.waitForFunction(() => window.readPeak?.() === 0);

  await submit('kit(808) && kick(house) && bass(303, shifted) && clap(steps=(5,13))');
  await feedback('Playing on beat 1');
  await page.waitForFunction(() => window.readPeak?.() > 0.05);
  assert.match(await page.locator('#mixer-channels li[value="1"]').textContent(), /kick · 808 · house/);
  assert.match(await page.locator('#mixer-channels li[value="2"]').textContent(), /bass · 303 · shifted/);
  await submit('filter((kick,bass), cutoff=33) && fx(all, drive=12)');
  await feedback('Queued for next beat');
  await page.waitForFunction(() => document.querySelector('#cutoff').textContent === 'Cutoff 33');
  await submit('open_hat ( house )');
  await feedback('Queued for next bar');
  await submit('stop()');
  await feedback('Stopped');
  assert.equal(await page.locator('#mixer-feedback').isVisible(), false);

  await submit('key(c, minor) && bass(808) && lead() && pad()');
  await feedback('Playing on beat 1');
  await page.waitForFunction(() => window.readPeak?.() > 0.04);
  await submit('transpose(-12)');
  await feedback('Queued for next bar');
  await submit('stop()');
  await feedback('Stopped');
  await submit('key(off) && transpose(0)');
  await feedback('Session updated');

  await submit('groove(house,variation=rolling,seed=42) && kick(groove,channel=4) && bass(groove,303) && sidechain(source=kick,targets=(bass),send=0)');
  await feedback('Playing on beat 1');
  assert.match(await page.locator('#mixer-channels li[value="4"]').textContent(), /kick · 808 · groove · sidechain only/);
  assert.match(await page.locator('#mixer-channels li[value="1"]').textContent(), /bass · 303 · groove/);
  await submit('stop()');
  await feedback('Stopped');

  await submit('groove2 set techno broken seed 19; pad2 triangle groove2');
  await feedback('Playing on beat 1');
  await page.waitForFunction(() => document.querySelector('#mixer-channels').textContent.includes('pad2 · triangle · groove2'));
  await submit('grooves');
  await page.waitForFunction(() => document.querySelector('#feedback').textContent.includes('groove2 techno broken 19'));
  await submit('groove2 del');
  await page.waitForFunction(() => document.querySelector('#mixer-channels').textContent.includes('pad2 · triangle · frozen'));
  await submit('stop()');
  await feedback('Stopped');

  const virtualKey = name => page.locator(`#keypad [data-key="${name}"]`);
  await submit('kick(808)');
  await feedback('Playing on beat 1');
  await submit('mute(kick)');
  await page.waitForFunction(() => document.querySelector('#mixer-channels').textContent.includes('muted'));
  await submit('return(kick, seconds=1)');
  await page.waitForFunction(() => document.querySelector('#mixer-channels').textContent.includes('fading to 100%'));
  await submit('stop()');
  await feedback('Stopped');

  const drone = 'drone(seed=42, mood=dark, voices=4)';
  await submit(`hotkey(fn+4, ${drone})`);
  await feedback('Hotkey saved');
  await virtualKey('fn').click();
  await virtualKey('4').click();
  await feedback('Hotkey loaded. Press Enter to run.');
  assert.equal(await field.inputValue(), drone);
  assert.equal(await page.locator('#drone-session').isVisible(), false);
  await virtualKey('ctrl').click();
  await virtualKey('fn').click();
  await virtualKey('4').click();
  await feedback('Drone started');
  await page.waitForFunction(() => window.readPeak?.() > 0.015);
  assert.match(await page.locator('#drone-details').textContent(), /42 · .*dark.*4 voices/);
  await submit('stop()');
  await feedback('Stopped');
  await page.waitForFunction(() => document.querySelector('#drone-session').hidden);

  await submit('tempo(240) && kick(808)');
  await feedback('Playing on beat 1');
  await submit('drone(key=detected, seed=42)');
  await feedback('Listening before starting drone');
  assert.match(await page.locator('#key-analysis').textContent(), /Drums only/);
  assert.equal(await page.locator('#drone-session').isVisible(), false);
  await submit('pad(steps=(1),cycle=4)');
  await page.waitForFunction(() => document.querySelector('#drone-details').textContent.includes('110 Hz'));
  assert.match(await page.locator('#drone-details').textContent(), /major · equal/);
  assert.equal(await page.locator('#mixer-feedback').isVisible(), true);
  await submit('drone_stop()');
  await feedback('Drone stopped');
  await page.waitForFunction(() => document.querySelector('#drone-session').hidden);
  assert.equal(await page.locator('#mixer-feedback').isVisible(), true);
  await submit('stop()');
  await feedback('Stopped');
  await page.waitForFunction(() => document.querySelector('#drone-session').hidden);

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
  assert.ok(mobileTerminal.y + mobileTerminal.height <= mobileBoard.y, 'mobile terminal should precede the board');
  assert.equal(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), true);
  assert.deepEqual(externalRequests, []);
  assert.deepEqual(errors, []);
});
