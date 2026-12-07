export class FMEngine {
    constructor() {
        this.ctx = null;
        this.masterGain = null;
        this.voices = [];
        this.maxVoices = 16;
        this.sampleRate = 44100;
        this.currentAlgo = 0;
        this.enabled = false;

        // 16 DX7-style algorithms (4 operators)
        this.algorithms = [
            {name: "4-OP STACK", ops: [[],[0],[1],[2]], out: [3], fb: 0},
            {name: "3+1 PAR", ops: [[],[0],[1],[],], out: [2,3], fb: 0},
            {name: "2+2 PAR", ops: [[],[0],[],[2]], out: [1,3], fb: 0},
            {name: "2+1+1", ops: [[],[0],[],[],], out: [1,2,3], fb: 0},
            {name: "4 PAR", ops: [[],[],[],[],], out: [0,1,2,3], fb: 0},
            {name: "FB OP1→2", ops: [[],[0],[1],[2]], out: [3], fb: 1},
            {name: "FB OP1→3", ops: [[],[0],[1],[2]], out: [3], fb: 2},
            {name: "FB OP1→4", ops: [[],[0],[1],[2]], out: [3], fb: 3},
            {name: "DUAL XMOD", ops: [[],[0],[3],[1]], out: [1,3], fb: 0},
            {name: "OP4 MOD ALL", ops: [[3],[3],[3],[]], out: [0,1,2,3], fb: 0},
            {name: "RING MOD 1+2", ops: [[],[0],[],[2]], out: [1,3], fb: 0},
            {name: "FB LOOP", ops: [[],[0,3],[1],[2,0]], out: [3], fb: 0},
            {name: "FM+AM HYBRID", ops: [[],[0],[1,3],[2]], out: [2,3], fb: 0},
            {name: "PAR XMOD", ops: [[],[0],[],[2,0]], out: [1,3], fb: 0},
            {name: "CASCADE", ops: [[],[0],[1],[2]], out: [3], fb: 0},
            {name: "ALL XMOD", ops: [[3,2],[0,3],[1,0],[2,1]], out: [0,1,2,3], fb: 0},
        ];

        this.voiceParams = {
            algorithm: 0,
            operators: [
                { ratio: 1.0, level: 0.85, attack: 0.008, decay: 0.25, sustain: 0.45, release: 0.45, wave: 'sine', fb: 0 },
                { ratio: 2.0, level: 0.65, attack: 0.008, decay: 0.20, sustain: 0.35, release: 0.35, wave: 'sine', fb: 0 },
                { ratio: 3.0, level: 0.45, attack: 0.015, decay: 0.30, sustain: 0.25, release: 0.50, wave: 'sine', fb: 0 },
                { ratio: 4.0, level: 0.30, attack: 0.010, decay: 0.40, sustain: 0.15, release: 0.55, wave: 'sine', fb: 0 },
            ],
            masterVol: 0.78,
            cutoff: 0.64, resonance: 0.12, lfoFreq: 5, lfoDepth: 0,
            attack: 0.012, release: 0.28
        };
    }

    async init() {
        this.ctx = new (window.AudioContext || window.webkitAudioContext)({ sampleRate: this.sampleRate });
        this.masterGain = this.ctx.createGain();
        this.masterGain.gain.value = this.voiceParams.masterVol;

        // Filter
        this.filter = this.ctx.createBiquadFilter();
        this.filter.type = 'lowpass';
        this.filter.frequency.value = 20000;
        this.filter.Q.value = 1;
        this.masterGain.connect(this.filter).connect(this.ctx.destination);

        this.enabled = true;
    }

    async resume() {
        if (this.ctx.state === 'suspended') await this.ctx.resume();
        return this.ctx.state === 'running';
    }

    noteOn(midiNote, velocity = 1.0) {
        if (!this.enabled) {
            // Auto-init if not ready yet
            this.init().then(() => this.noteOn(midiNote, velocity));
            return;
        }

        // Voice stealing
        let voice = this.voices.find(v => !v.active);
        if (!voice && this.voices.length >= this.maxVoices) {
            voice = this.voices.reduce((o, v) => v.startTime < o.startTime ? v : o);
        }
        if (!voice) {
            voice = this.createVoice();
            this.voices.push(voice);
        }
        this.startVoice(voice, midiNote, velocity);
    }

    noteOff(midiNote) {
        const voice = this.voices.find(v => v.active && v.note === midiNote);
        if (voice) this.releaseVoice(voice);
    }

    allNotesOff() {
        this.voices.forEach(v => { if (v.active) this.releaseVoice(v); });
    }

    createVoice() {
        return { ops: [], routing: [], active: false, note: 0, startTime: 0 };
    }

    connectModulation(voice, sources, target, depth) {
        const modGain = this.ctx.createGain();
        const delay = this.ctx.createDelay();
        modGain.gain.value = depth;
        // Some algorithms route a signal back into an earlier operator.
        delay.delayTime.value = 1 / this.ctx.sampleRate;
        for (const source of sources) voice.ops[source].envelope.connect(modGain);
        modGain.connect(delay).connect(voice.ops[target].oscillator.frequency);
        voice.routing.push(modGain, delay);
    }

    startVoice(voice, midiNote, velocity) {
        this.stopVoice(voice);
        const now = this.ctx.currentTime;
        const frequency = 440 * 2 ** ((midiNote - 69) / 12);
        const algorithm = this.algorithms[this.currentAlgo];
        voice.active = true;
        voice.note = midiNote;
        voice.startTime = now;

        voice.ops = this.voiceParams.operators.map(params => {
            const oscillator = this.ctx.createOscillator();
            const envelope = this.ctx.createGain();
            oscillator.type = params.wave;
            oscillator.frequency.value = frequency * params.ratio;
            oscillator.connect(envelope);
            const level = params.level * velocity;
            envelope.gain.setValueAtTime(0, now);
            envelope.gain.linearRampToValueAtTime(level, now + params.attack);
            envelope.gain.linearRampToValueAtTime(level * params.sustain, now + params.attack + params.decay);
            return { oscillator, envelope, release: params.release };
        });

        for (const carrier of algorithm.out) voice.ops[carrier].envelope.connect(this.masterGain);
        algorithm.ops.forEach((sources, target) => {
            if (sources.length) this.connectModulation(voice, sources, target, frequency / sources.length);
        });
        const feedback = this.voiceParams.operators[0].fb;
        if (feedback > 0) this.connectModulation(voice, [0], algorithm.fb, feedback * 200);
        for (const { oscillator } of voice.ops) oscillator.start(now);
    }

    releaseVoice(voice) {
        const now = this.ctx.currentTime;
        for (const { oscillator, envelope, release } of voice.ops) {
            const gain = envelope.gain;
            if (gain.cancelAndHoldAtTime) {
                gain.cancelAndHoldAtTime(now);
            } else {
                const level = gain.value;
                gain.cancelScheduledValues(now);
                gain.setValueAtTime(level, now);
            }
            gain.linearRampToValueAtTime(0, now + release);
            oscillator.stop(now + release);
        }
        voice.active = false;
    }

    stopVoice(voice) {
        for (const { oscillator, envelope } of voice.ops) {
            oscillator.stop();
            oscillator.disconnect();
            envelope.disconnect();
        }
        for (const node of voice.routing) node.disconnect();
        voice.ops = [];
        voice.routing = [];
        voice.active = false;
    }

    setMasterVolume(v) { this.voiceParams.masterVol = v; if (this.masterGain) this.masterGain.gain.value = v; }
    setAlgorithm(i) { this.currentAlgo = Math.max(0, Math.min(this.algorithms.length - 1, i)); }
    setOpParam(op, param, val) { if (this.voiceParams.operators[op]) this.voiceParams.operators[op][param] = val; }
    setGlobalParam(param, val) { this.voiceParams[param] = val; }
    getActiveCount() { return this.voices.filter(v => v.active).length; }
}
