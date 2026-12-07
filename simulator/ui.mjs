export class UIManager {
    constructor(engine, board) {
        this.engine = engine;
        this.board = board;
        this.heldNotes = new Map();
        this.page = 'perform';
        this.octave = 4;
        this.seqPlaying = false;
        this.seqRecording = false;
        this.seqStep = 0;
        this.seqData = Array(4).fill().map(() => Array(16).fill(0)); // 0=off, 1=on, 2=accent
        this.bpm = 120;
        this.seqTimer = null;
        this.knobs = {};
        this.dragKnob = null;
        this.lastY = 0;
        this.keyMap = this.buildKeyMap();
        this.init();
    }

    buildKeyMap() {
        const map = {};
        // Row 1 (numbers)
        '`1234567890-='.split('').forEach((k, i) => map[k] = 48 + i);
        // Row 2 (qwerty)
        'qwertyuiop[]\\'.split('').forEach((k, i) => map[k] = 62 + i);
        // Row 3 (asdf)
        'asdfghjkl;\''.split('').forEach((k, i) => map[k] = 77 + i);
        // Row 4 (zxcv)
        'zxcvbnm,./'.split('').forEach((k, i) => map[k] = 90 + i);
        map['z'] = -2; // Octave down
        map['x'] = -3; // Octave up
        return map;
    }

    init() {
        this.buildOperatorGrid();
        this.buildSequencerGrid();
        this.buildMixerStrips();
        this.initKnobs();
        this.bindEvents();
        this.startRenderLoop();
        this.startSequencerTimer();
    }

    buildOperatorGrid() {
        const grid = document.getElementById('operatorGrid');
        grid.innerHTML = '';
        for (let i = 0; i < 4; i++) {
            const p = this.engine.voiceParams.operators[i];
            const panel = document.createElement('div');
            panel.className = 'op-panel';
            panel.innerHTML = `
                <div class="op-header">
                    <span class="op-title">OP${i+1}</span>
                    <button class="op-toggle active" data-op="${i}">ON</button>
                </div>
                <div class="op-param"><span class="name">Ratio</span><input type="range" data-op="${i}" data-param="ratio" min="0.5" max="8" step="0.1" value="${p.ratio}"><span class="val" id="op${i}ratio">${p.ratio.toFixed(1)}</span></div>
                <div class="op-param"><span class="name">Level</span><input type="range" data-op="${i}" data-param="level" min="0" max="1" step="0.01" value="${p.level}"><span class="val" id="op${i}level">${Math.round(p.level*100)}%</span></div>
                <div class="op-param"><span class="name">Attack</span><input type="range" data-op="${i}" data-param="attack" min="0.001" max="2" step="0.001" value="${p.attack}"><span class="val" id="op${i}attack">${(p.attack*1000).toFixed(0)}ms</span></div>
                <div class="op-param"><span class="name">Decay</span><input type="range" data-op="${i}" data-param="decay" min="0.01" max="5" step="0.01" value="${p.decay}"><span class="val" id="op${i}decay">${(p.decay*1000).toFixed(0)}ms</span></div>
                <div class="op-param"><span class="name">Sustain</span><input type="range" data-op="${i}" data-param="sustain" min="0" max="1" step="0.01" value="${p.sustain}"><span class="val" id="op${i}sustain">${Math.round(p.sustain*100)}%</span></div>
                <div class="op-param"><span class="name">Release</span><input type="range" data-op="${i}" data-param="release" min="0.01" max="5" step="0.01" value="${p.release}"><span class="val" id="op${i}release">${(p.release*1000).toFixed(0)}ms</span></div>
                <div class="op-param"><span class="name">Wave</span><select data-op="${i}" data-param="wave"><option value="sine" ${p.wave==='sine'?'selected':''}>Sine</option><option value="triangle" ${p.wave==='triangle'?'selected':''}>Tri</option><option value="sawtooth" ${p.wave==='sawtooth'?'selected':''}>Saw</option><option value="square" ${p.wave==='square'?'selected':''}>Sqr</option></select></div>
            `;
            grid.appendChild(panel);
        }
    }

    buildSequencerGrid() {
        const grid = document.getElementById('sequencerGrid');
        grid.innerHTML = '';
        const names = ['BASS', 'LEAD', 'PAD', 'DRUM'];
        names.forEach((name, t) => {
            const label = document.createElement('div');
            label.className = 'seq-track-name';
            label.textContent = name;
            grid.appendChild(label);
            for (let s = 0; s < 16; s++) {
                const step = document.createElement('div');
                step.className = 'seq-step' + (this.seqData[t][s] ? ' active' : '') + (this.seqData[t][s] === 2 ? ' accent' : '');
                step.dataset.track = t; step.dataset.step = s;
                grid.appendChild(step);
            }
        });
    }

    buildMixerStrips() {
        const container = document.getElementById('mixerStrips');
        const channels = [
            {id: 'ch1', name: 'CH 1', vol: 0.85, pan: 0},
            {id: 'ch2', name: 'CH 2', vol: 0.65, pan: -0.3},
            {id: 'ch3', name: 'CH 3', vol: 0.45, pan: 0.3},
            {id: 'master', name: 'MASTER', vol: this.engine.voiceParams.masterVol, pan: 0}
        ];
        container.innerHTML = '';
        channels.forEach(ch => {
            const strip = document.createElement('div');
            strip.className = 'mixer-strip';
            strip.innerHTML = `
                <div class="mixer-fader-wrap">
                    <div class="mixer-fader-track" data-ch="${ch.id}">
                        <div class="mixer-fader-fill" style="height:${ch.vol*100}%"></div>
                        <div class="mixer-fader-knob" data-ch="${ch.id}"></div>
                    </div>
                </div>
                <div class="mixer-label">${ch.name}</div>
                <div class="mixer-value" id="val-${ch.id}">${Math.round(ch.vol*100)}%</div>
                ${ch.pan !== 0 ? `<div class="mixer-pan">Pan ${ch.pan>0?'+':''}${Math.round(ch.pan*100)}</div>` : ''}
            `;
            container.appendChild(strip);
        });
    }

    initKnobs() {
        document.querySelectorAll('.knob-canvas').forEach(c => {
            const p = c.dataset.param;
            this.knobs[p] = { canvas: c, value: this.getKnobDefault(p), min: 0, max: 1 };
            this.drawKnob(p);
            c.addEventListener('mousedown', e => this.startDrag(p, e));
            c.addEventListener('touchstart', e => { e.preventDefault(); this.startDrag(p, e.touches[0]); }, { passive: false });
        });
        window.addEventListener('mousemove', e => this.drag(e));
        window.addEventListener('mouseup', () => this.endDrag());
        window.addEventListener('touchmove', e => this.drag(e.touches[0]), { passive: false });
        window.addEventListener('touchend', () => this.endDrag());
    }

    getKnobDefault(p) {
        const d = { masterVolume: 0.78, cutoff: 0.64, resonance: 0.12, lfoDepth: 0, attack: 0.0024, release: 0.056 };
        return d[p] || 0.5;
    }

    drawKnob(p) {
        const k = this.knobs[p]; if (!k) return;
        const ctx = k.canvas.getContext('2d'), w = 60, h = 60, cx = 30, cy = 30, r = 26;
        ctx.clearRect(0,0,w,h);
        ctx.beginPath(); ctx.arc(cx,cy,r,0,Math.PI*2); ctx.fillStyle='#0a0a0a'; ctx.fill();
        ctx.strokeStyle='#1f1f1f'; ctx.lineWidth=2; ctx.stroke();
        const sa = -Math.PI*0.75, ea = sa + Math.PI*1.5 * k.value;
        ctx.beginPath(); ctx.arc(cx,cy,r-4,sa,ea); ctx.strokeStyle='#FF9500'; ctx.lineWidth=4; ctx.lineCap='round'; ctx.stroke();
        const ia = sa + Math.PI*1.5 * k.value;
        ctx.beginPath(); ctx.moveTo(cx,cy); ctx.lineTo(cx+Math.cos(ia)*(r-8),cy+Math.sin(ia)*(r-8)); ctx.strokeStyle='#fff'; ctx.lineWidth=2; ctx.stroke();
        ctx.beginPath(); ctx.arc(cx,cy,4,0,Math.PI*2); ctx.fillStyle='#1f1f1f'; ctx.fill();
    }

    startDrag(p, e) { this.dragKnob = p; this.lastY = e.clientY; e.preventDefault(); }
    drag(e) {
        if (!this.dragKnob) return;
        const dy = this.lastY - e.clientY; this.lastY = e.clientY;
        const k = this.knobs[this.dragKnob];
        k.value = Math.max(k.min, Math.min(k.max, k.value + dy * 0.004));
        this.drawKnob(this.dragKnob);
        this.applyKnob(this.dragKnob, k.value);
        this.updateKnobDisplay(this.dragKnob, k.value);
        e.preventDefault();
    }
    endDrag() { this.dragKnob = null; }

    applyKnob(p, v) {
        switch(p) {
            case 'masterVolume': this.engine.setMasterVolume(v); break;
            case 'cutoff': this.engine.setGlobalParam('cutoff', v); this.engine.filter.frequency.value = 200 + v * 19800; this.engine.filter.Q.value = 1 + this.engine.voiceParams.resonance * 20; break;
            case 'resonance': this.engine.setGlobalParam('resonance', v); this.engine.filter.Q.value = 1 + v * 20; break;
            case 'lfoDepth': this.engine.setGlobalParam('lfoDepth', v); break;
            case 'attack': this.engine.setGlobalParam('attack', v / 1000); document.getElementById('attackSlider').value = v; break;
            case 'release': this.engine.setGlobalParam('release', v / 1000); document.getElementById('releaseSlider').value = v; break;
        }
    }

    updateKnobDisplay(p, v) {
        const el = document.getElementById('val-' + p);
        if (el) el.textContent = Math.round(v * 100) + '%';
    }

    bindEvents() {
        // Page tabs
        document.querySelectorAll('.page-tab').forEach(t => t.addEventListener('click', () => this.switchPage(t.dataset.page)));

        // Octave buttons
        document.querySelectorAll('.vk-octave-btn').forEach(b => b.addEventListener('click', () => {
            this.octave = parseInt(b.dataset.octave);
            document.querySelectorAll('.vk-octave-btn').forEach(x => x.classList.toggle('active', x === b));
        }));

        // Algorithm
        document.getElementById('algoSelect').addEventListener('input', e => {
            this.engine.setAlgorithm(parseInt(e.target.value));
            document.getElementById('algoName').textContent = this.engine.algorithms[this.engine.currentAlgo].name;
        });

        // Operator params
        document.querySelectorAll('#operatorGrid input, #operatorGrid select').forEach(el => {
            el.addEventListener('input', e => {
                const op = parseInt(e.target.dataset.op), param = e.target.dataset.param;
                let val = e.target.type === 'checkbox' ? e.target.checked : parseFloat(e.target.value);
                if (param === 'wave') val = e.target.value;
                this.engine.setOpParam(op, param, val);
                const disp = document.getElementById(`op${op}${param}`);
                if (disp) disp.textContent = param.includes('attack')||param.includes('decay')||param.includes('release') ? (val*1000).toFixed(0)+'ms' : param==='ratio' ? val.toFixed(1) : Math.round(val*100)+'%';
            });
        });
        document.querySelectorAll('.op-toggle').forEach(b => b.addEventListener('click', () => {
            b.classList.toggle('active');
        }));

        // Sliders (Perform)
        document.getElementById('attackSlider').addEventListener('input', e => {
            const v = parseInt(e.target.value);
            this.engine.setGlobalParam('attack', v / 1000);
            document.getElementById('val-attack').textContent = v + 'ms';
        });
        document.getElementById('releaseSlider').addEventListener('input', e => {
            const v = parseInt(e.target.value);
            this.engine.setGlobalParam('release', v / 1000);
            document.getElementById('val-release').textContent = v + 'ms';
        });

        // Sequencer
        document.getElementById('seqPlay').addEventListener('click', () => this.toggleSeq());
        document.getElementById('seqRecord').addEventListener('click', () => this.seqRecording = !this.seqRecording);
        document.getElementById('seqStop').addEventListener('click', () => this.stopSeq());
        document.getElementById('seqClear').addEventListener('click', () => { this.seqData = Array(4).fill().map(() => Array(16).fill(0)); this.buildSequencerGrid(); });
        document.getElementById('bpmSlider').addEventListener('input', e => { this.bpm = parseInt(e.target.value); document.getElementById('bpmValue').textContent = this.bpm; this.restartSeqTimer(); });
        document.getElementById('sequencerGrid').addEventListener('click', e => {
            if (e.target.classList.contains('seq-step')) {
                const t = parseInt(e.target.dataset.track), s = parseInt(e.target.dataset.step);
                this.seqData[t][s] = (this.seqData[t][s] + 1) % 3;
                e.target.classList.toggle('active', this.seqData[t][s] > 0);
                e.target.classList.toggle('accent', this.seqData[t][s] === 2);
            }
        });

        // Mixer faders
        document.querySelectorAll('.mixer-fader-track').forEach(track => {
            track.addEventListener('mousedown', e => this.startFaderDrag(track, e));
            track.addEventListener('touchstart', e => { e.preventDefault(); this.startFaderDrag(track, e.touches[0]); }, { passive: false });
        });
        window.addEventListener('mousemove', e => this.dragFader(e));
        window.addEventListener('mouseup', () => this.endFaderDrag());
        window.addEventListener('touchmove', e => this.dragFader(e.touches[0]), { passive: false });
        window.addEventListener('touchend', () => this.endFaderDrag());

        // MIDI toggles
        ['midiUsbDev','midiUsbHost','midiBle','stereoOut','autoOta'].forEach(id => {
            document.getElementById(id).addEventListener('click', e => e.target.classList.toggle('active'));
        });
        document.getElementById('midiChannel').addEventListener('input', e => document.getElementById('midiChValue').textContent = e.target.value);
        document.getElementById('clockSource').addEventListener('change', e => document.getElementById('clockSrc').textContent = e.target.options[e.target.selectedIndex].text);

        // System
        document.getElementById('brightness').addEventListener('input', e => document.getElementById('brightness').value = e.target.value);
        document.getElementById('sleepTimeout').addEventListener('input', e => document.getElementById('sleepTimeout').value = e.target.value);
        document.getElementById('factoryReset').addEventListener('click', () => {
            if (confirm('Factory reset? This clears all presets and settings.')) { this.engine.allNotesOff(); alert('Factory reset simulated.'); }
        });

        document.getElementById('btn-reset').addEventListener('click', () => {
            this.stopSeq();
            this.releaseNotes();
            this.switchPage('perform');
        });
    }

    switchPage(p) {
        this.page = p;
        document.querySelectorAll('.page-tab').forEach(t => t.classList.toggle('active', t.dataset.page === p));
        document.querySelectorAll('.page').forEach(pg => pg.classList.toggle('active', pg.id === 'page-' + p));
    }

    cyclePage() {
        const pages = ['perform','synth','sequencer','mixer','midi','system'];
        this.switchPage(pages[(pages.indexOf(this.page)+1)%pages.length]);
    }

    readBoard() {
        const { keyboard, buttons } = this.board;
        if (buttons.wasPressed('SIDE')) this.cyclePage();
        if (buttons.wasPressed('G0') || keyboard.wasPressed('space')) {
            this.releaseNotes();
            return;
        }
        for (const [key, note] of this.heldNotes) {
            if (!keyboard.isPressed(key)) {
                this.engine.noteOff(note);
                this.heldNotes.delete(key);
            }
        }
        for (const key of keyboard.pressedKeys()) {
            if (!keyboard.wasPressed(key)) continue;
            const action = this.keyMap[key];
            if (action === -2 || action === -3) {
                this.octave = Math.max(2, Math.min(6, this.octave + (action === -2 ? -1 : 1)));
                this.updateOctaveBtns();
            } else if (action >= 0) {
                const note = action + (this.octave - 4) * 12;
                this.heldNotes.set(key, note);
                this.engine.noteOn(note, 0.8);
            }
        }
    }

    releaseNotes() {
        this.engine.allNotesOff();
        this.heldNotes.clear();
    }

    updateOctaveBtns() { document.querySelectorAll('.vk-octave-btn').forEach(b => b.classList.toggle('active', parseInt(b.dataset.octave) === this.octave)); }

    toggleSeq() { this.seqPlaying = !this.seqPlaying; document.getElementById('seqPlay').classList.toggle('active', this.seqPlaying); document.getElementById('seqPlay').textContent = this.seqPlaying ? '⏸ Pause' : '▶ Play'; }
    stopSeq() { this.seqPlaying = false; this.seqStep = 0; document.getElementById('seqPlay').classList.remove('active'); document.getElementById('seqPlay').textContent = '▶ Play'; this.updateSeqDisplay(); }
    restartSeqTimer() { clearInterval(this.seqTimer); this.startSequencerTimer(); }
    startSequencerTimer() { this.seqTimer = setInterval(() => this.seqTick(), 60000 / this.bpm / 4); }
    seqTick() {
        if (!this.seqPlaying) return;
        this.seqData.forEach((track, t) => {
            if (track[this.seqStep]) {
                const notes = [36, 60, 72, 36];
                this.engine.noteOn(notes[t], 0.7);
                setTimeout(() => this.engine.noteOff(notes[t]), 80);
            }
        });
        this.seqStep = (this.seqStep + 1) % 16;
        this.updateSeqDisplay();
    }
    updateSeqDisplay() {
        document.querySelectorAll('.seq-step').forEach(s => s.classList.remove('playing'));
        document.querySelectorAll(`.seq-step[data-step="${this.seqStep}"]`).forEach(s => s.classList.add('playing'));
    }

    faderDragTarget = null;
    startFaderDrag(track, e) { this.faderDragTarget = track; e.preventDefault(); }
    dragFader(e) {
        if (!this.faderDragTarget) return;
        const rect = this.faderDragTarget.getBoundingClientRect();
        const y = e.clientY - rect.top;
        const h = rect.height;
        let v = 1 - y / h; v = Math.max(0, Math.min(1, v));
        const ch = this.faderDragTarget.dataset.ch;
        this.setFader(ch, v);
        e.preventDefault();
    }
    endFaderDrag() { this.faderDragTarget = null; }
    setFader(ch, v) {
        const fill = document.querySelector(`.mixer-fader-track[data-ch="${ch}"] .mixer-fader-fill`);
        const knob = document.querySelector(`.mixer-fader-track[data-ch="${ch}"] .mixer-fader-knob`);
        const val = document.getElementById(`val-${ch}`);
        if (fill) fill.style.height = (v * 100) + '%';
        if (knob) knob.style.bottom = (v * 100) + '%';
        if (val) val.textContent = Math.round(v * 100) + '%';
        if (ch === 'master') this.engine.setMasterVolume(v);
    }

    startRenderLoop() {
        const loop = () => {
            this.readBoard();
            this.board.update();
            this.renderDeviceScreen();
            this.updateStatus();
            requestAnimationFrame(loop);
        };
        loop();
    }

    renderDeviceScreen() {
        const canvas = document.getElementById('screen');
        const ctx = canvas.getContext('2d');
        const w = 240, h = 135; // Landscape: 240x135 (firmware orientation)
        ctx.fillStyle = '#000'; ctx.fillRect(0,0,w,h);

        // Status bar (top)
        ctx.fillStyle = '#111'; ctx.fillRect(0,0,w,16);
        ctx.strokeStyle = '#1f1f1f'; ctx.beginPath(); ctx.moveTo(0,16); ctx.lineTo(w,16); ctx.stroke();
        ctx.fillStyle = '#fff'; ctx.font = '9px monospace'; ctx.textAlign = 'left';
        const pageNames = { perform:'PERFORM', synth:'SYNTH', sequencer:'SEQ', mixer:'MIXER', midi:'MIDI', system:'SYSTEM' };
        ctx.fillText(pageNames[this.page], 4, 11);
        ctx.textAlign = 'right'; ctx.fillStyle = '#666'; ctx.fillText('SIM', w-4, 11);

        // Content
        switch(this.page) {
            case 'perform': this.drawPerformScreen(ctx,w,h); break;
            case 'synth': this.drawSynthScreen(ctx,w,h); break;
            case 'sequencer': this.drawSeqScreen(ctx,w,h); break;
            case 'mixer': this.drawMixerScreen(ctx,w,h); break;
            case 'midi': this.drawMidiScreen(ctx,w,h); break;
            case 'system': this.drawSysScreen(ctx,w,h); break;
        }

        // Footer tabs (bottom)
        ctx.fillStyle = '#111'; ctx.fillRect(0,h-18,w,18);
        ctx.strokeStyle = '#1f1f1f'; ctx.beginPath(); ctx.moveTo(0,h-18); ctx.lineTo(w,h-18); ctx.stroke();
        const tabs = ['PERF','SYNTH','SEQ','MIX','MIDI','SYS'];
        const tw = w/6;
        tabs.forEach((t,i) => {
            const active = ['perform','synth','sequencer','mixer','midi','system'].indexOf(this.page) === i;
            ctx.fillStyle = active ? '#FF9500' : 'transparent';
            ctx.fillRect(i*tw, h-18, tw, 18);
            ctx.fillStyle = active ? '#000' : '#555';
            ctx.font = '7px monospace'; ctx.textAlign = 'center';
            ctx.fillText(t, i*tw + tw/2, h-5);
        });
    }

    drawPerformScreen(ctx,w,h) {
        // Mini keyboard (top area)
        const kw = 12, kh = 22, sx = 4, sy = 20;
        const white = [0,2,4,5,7,9,11,12,14,16,17,19,21,23];
        for(let i=0;i<14;i++) {
            const x = sx + i*kw, note = 60 + (this.octave-4)*12 + white[i];
            const on = this.engine.voices.some(v=>v.active&&v.note===note);
            ctx.fillStyle = on ? '#FF9500' : '#fff'; ctx.fillRect(x,sy,kw-1,kh);
            ctx.strokeStyle = '#1f1f1f'; ctx.strokeRect(x,sy,kw-1,kh);
        }
        const black = [1,3,6,8,10,13,15,18,20,22];
        for(let i=0;i<10;i++) {
            let wi = 0; while(wi<14 && white[wi]<black[i]) wi++;
            const x = sx + wi*kw - 5, note = 60 + (this.octave-4)*12 + black[i];
            const on = this.engine.voices.some(v=>v.active&&v.note===note);
            ctx.fillStyle = on ? '#cc7700' : '#000'; ctx.fillRect(x,sy,10,14);
            ctx.strokeStyle = '#1f1f1f'; ctx.strokeRect(x,sy,10,14);
        }

        // Knobs (right side)
        const knobs = [
            {l:'VOL', v:this.engine.voiceParams.masterVol},
            {l:'CUT', v:this.engine.voiceParams.cutoff},
            {l:'RES', v:this.engine.voiceParams.resonance},
            {l:'ENV', v:0.5},
            {l:'LFO', v:this.engine.voiceParams.lfoDepth}
        ];
        knobs.forEach((k,i) => {
            const x = w-30, y = 22 + i*22; this.drawMiniKnob(ctx,x,y,14,k.l,k.v);
        });

        // Status line (bottom)
        ctx.fillStyle = '#111'; ctx.fillRect(4,h-28,w-8,22);
        ctx.fillStyle = '#fff'; ctx.font = '8px monospace'; ctx.textAlign = 'left';
        ctx.fillText('TRK 1  PTN:01  BPM:'+this.bpm, 8, h-16);
        const lvl = Math.min(1, this.engine.getActiveCount()/8);
        this.drawMiniMeter(ctx, 8, h-10, 160, 6, lvl);
    }

    drawMiniKnob(ctx,x,y,r,label,val) {
        ctx.beginPath(); ctx.arc(x,y,r,0,Math.PI*2); ctx.fillStyle='#0a0a0a'; ctx.fill();
        ctx.strokeStyle='#1f1f1f'; ctx.stroke();
        const sa=-Math.PI*0.75, ea=sa+Math.PI*1.5*val;
        ctx.beginPath(); ctx.arc(x,y,r-3,sa,ea); ctx.strokeStyle='#FF9500'; ctx.lineWidth=3; ctx.lineCap='round'; ctx.stroke();
        ctx.fillStyle='#fff'; ctx.font='7px monospace'; ctx.textAlign='center'; ctx.fillText(label,x,y+r+8);
    }

    drawMiniMeter(ctx,x,y,w,h,val) {
        ctx.fillStyle='#0a0a0a'; ctx.fillRect(x,y,w,h); ctx.strokeStyle='#1f1f1f'; ctx.strokeRect(x,y,w,h);
        const fw = Math.max(1,w*val);
        ctx.fillStyle = val>0.9?'#ff3b30':val>0.7?'#FF9500':'#34c759';
        ctx.fillRect(x+1,y+1,fw-2,h-2);
    }

    drawSynthScreen(ctx,w,h) {
        ctx.fillStyle='#fff'; ctx.font='9px monospace'; ctx.textAlign='left';
        ctx.fillText('ALGO: '+this.engine.algorithms[this.engine.currentAlgo].name, 4, 20);
        for(let i=0;i<4;i++) {
            const y = 30 + i*24, p=this.engine.voiceParams.operators[i];
            ctx.fillStyle='#FF9500'; ctx.fillText(`OP${i+1}`, 4, y);
            ctx.fillStyle='#aaa'; ctx.font='7px monospace';
            ctx.fillText(`R:${p.ratio.toFixed(1)} L:${Math.round(p.level*100)}% A:${Math.round(p.attack*1000)}ms`, 4, y+10);
            ctx.fillText(`D:${Math.round(p.decay*1000)}ms S:${Math.round(p.sustain*100)}% R:${Math.round(p.release*1000)}ms`, 4, y+18);
        }
    }

    drawSeqScreen(ctx,w,h) {
        const sw = 10, sh = 10, gap = 2, sx = 40, sy = 20;
        const names = ['BAS','LED','PAD','DRM'];
        ctx.fillStyle='#fff'; ctx.font='8px monospace'; ctx.textAlign='left';
        names.forEach((n,t) => {
            ctx.fillText(n, 4, sy + t*(sh+gap+2) + 7);
            for(let s=0;s<16;s++) {
                const x = sx + s*(sw+gap), y = sy + t*(sh+gap+2);
                if (s===this.seqStep && this.seqPlaying) { ctx.fillStyle='#FF9500'; ctx.fillRect(x,y,sw,sh); }
                else if (this.seqData[t][s]) { ctx.fillStyle = this.seqData[t][s]===2?'#FF9500':'#333'; ctx.fillRect(x,y,sw,sh); }
                else { ctx.strokeStyle='#1f1f1f'; ctx.strokeRect(x,y,sw,sh); }
            }
        });
        ctx.fillStyle='#fff'; ctx.font='8px monospace'; ctx.textAlign='right';
        ctx.fillText(this.bpm+' BPM  '+(this.seqPlaying?'PLAY':'STOP'), w-4, h-6);
    }

    drawMixerScreen(ctx,w,h) {
        const chans = [{n:'CH1',v:0.85},{n:'CH2',v:0.65},{n:'CH3',v:0.45},{n:'MST',v:this.engine.voiceParams.masterVol}];
        chans.forEach((c,i) => {
            const x = 30 + i*50, y = 20, fw = 14, fh = 80;
            ctx.fillStyle='#0a0a0a'; ctx.fillRect(x,y,fw,fh); ctx.strokeStyle='#1f1f1f'; ctx.strokeRect(x,y,fw,fh);
            const fh2 = fh*c.v; ctx.fillStyle='#FF9500'; ctx.fillRect(x+1,y+fh-fh2+1,fw-2,fh2-2);
            ctx.fillStyle='#fff'; ctx.font='7px monospace'; ctx.textAlign='center';
            ctx.fillText(c.n, x+fw/2, y-4);
            ctx.fillStyle='#FF9500'; ctx.fillText(Math.round(c.v*100)+'%', x+fw/2, y+fh+12);
        });
    }

    drawMidiScreen(ctx,w,h) {
        ctx.fillStyle='#fff'; ctx.font='9px monospace'; ctx.textAlign='left';
        ctx.fillText('USB Dev: Connected', 4, 22);
        ctx.fillText('USB Host: Ready', 4, 34);
        ctx.fillText('BLE MIDI: Advertising', 4, 46);
        ctx.fillText('Channel: 1', 4, 58);
        ctx.fillText('Clock: Auto', 4, 70);
    }

    drawSysScreen(ctx,w,h) {
        ctx.fillStyle='#fff'; ctx.font='9px monospace'; ctx.textAlign='left';
        ctx.fillText('Little Seed v1.0.0', 4, 22);
        ctx.fillText('Brightness: 78%', 4, 44);
        ctx.fillText('Sleep: 5 min', 4, 58);
        ctx.fillText('Stereo: On', 4, 72);
        ctx.fillText('OTA Auto: On', 4, 86);
        ctx.fillStyle='#ff3b30'; ctx.fillText('Hold A+B 3s: Reset', 4, 106);
    }

    updateStatus() {
        document.getElementById('activeVoices').textContent = this.engine.getActiveCount()+'/16';
        document.getElementById('performVoices').textContent = this.engine.getActiveCount()+'/16';
        document.getElementById('batteryLevel').textContent = '85%';
    }
}
