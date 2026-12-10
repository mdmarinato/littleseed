class SeedProcessor extends AudioWorkletProcessor {
    constructor({ processorOptions }) {
        super();
        this.engine = new WebAssembly.Instance(processorOptions.module).exports;
        this.engine.seed_init(sampleRate);
        this.bytes = new Uint8Array(this.engine.memory.buffer);
        this.input = this.engine.seed_input();
        this.offset = 128;
        this.framesUntilStatus = 0;
        this.port.onmessage = ({ data }) => {
            if (data.length >= this.engine.seed_input_capacity()) {
                this.port.postMessage({ feedback: 'Command is too long' });
                return;
            }
            for (let i = 0; i < data.length; ++i) {
                const code = data.charCodeAt(i);
                this.bytes[this.input + i] = code > 0 && code < 128 ? code : 63;
            }
            this.bytes[this.input + data.length] = 0;
            const address = this.engine.seed_submit();
            this.report(this.readText(address));
        };
    }

    readText(address) {
        let text = '';
        for (let i = address; this.bytes[i]; ++i) text += String.fromCharCode(this.bytes[i]);
        return text;
    }

    report(feedback) {
        const state = new Uint32Array(this.engine.memory.buffer, this.engine.seed_status(), 16);
        const [bpm, bar, beat, cutoff, target, running, ramping, queued, hits, paused, stopped, softClip, droneMuted, droneTrack, droneTransport, extraDroneState] = state;
        const mixer = new Uint32Array(this.engine.memory.buffer, this.engine.seed_mixer(), 132);
        const channels = [];
        for (let i = 0; i < 8; ++i) {
            const [instrument, level, send, peak, monitor, pattern, sound, cycle, step, stepsLow, stepsHigh,
                performanceGain, performanceTarget, fading, trackId, transport] = mixer.subarray(i * 16, (i + 1) * 16);
            if (!instrument) continue;
            channels.push({ channel: i + 1, level, send, peak, monitor, cycle, step, stepsLow, stepsHigh,
                performanceGain, performanceTarget, fading, trackId, transport,
                name: this.readText(this.engine.seed_instrument_name(instrument)),
                pattern: this.readText(this.engine.seed_pattern_name(pattern)),
                sound: this.readText(this.engine.seed_sound_name(sound)),
            });
        }
        const [masterLevel, sendLevel, masterPeak, sendPeak] = mixer.subarray(128);
        const droneStatus = slot => {
            const [active, seed, root, voices, mood, scale, tuning, phase, seconds, peak] =
                new Uint32Array(this.engine.memory.buffer, this.engine.seed_drone(slot), 10);
            return active && !stopped ? { seed, root, voices, seconds, peak,
                mood: this.readText(this.engine.seed_drone_mood(mood)), scale: this.readText(this.engine.seed_drone_scale(scale)),
                tuning: this.readText(this.engine.seed_drone_tuning(tuning)), phase: this.readText(this.engine.seed_drone_phase(phase)),
            } : null;
        };
        const [listening, note, tonic, mode, confidence] =
            new Uint32Array(this.engine.memory.buffer, this.engine.seed_key(), 5);
        this.port.postMessage({ status: { bpm, bar, beat, cutoff, target, running, ramping, queued, hits, paused, stopped, softClip, droneMuted, droneTrack, droneTransport, extraDroneState,
            mixer: { channels, masterLevel, sendLevel, masterPeak, sendPeak }, drone: droneStatus(0), secondDrone: droneStatus(1),
            key: { listening, note, tonic, mode, confidence }, droneWaiting: this.engine.seed_drone_waiting() }, feedback });
    }

    process(inputs, outputs) {
        const channel = outputs[0][0];
        if (!channel) return true;
        for (let i = 0; i < channel.length; ++i) {
            if (this.offset === 128) {
                this.block = new Float32Array(this.engine.memory.buffer, this.engine.seed_render(), 128);
                this.offset = 0;
            }
            channel[i] = this.block[this.offset++];
        }
        this.framesUntilStatus -= channel.length;
        if (this.framesUntilStatus <= 0) {
            this.report();
            this.framesUntilStatus = sampleRate / 20;
        }
        return true;
    }
}

registerProcessor('littleseed', SeedProcessor);
