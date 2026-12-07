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
            if (data.length >= 96) {
                this.port.postMessage({ feedback: 'Command is too long' });
                return;
            }
            for (let i = 0; i < data.length; ++i) {
                const code = data.charCodeAt(i);
                this.bytes[this.input + i] = code > 0 && code < 128 ? code : 63;
            }
            this.bytes[this.input + data.length] = 0;
            const address = this.engine.seed_submit();
            let feedback = '';
            for (let i = address; this.bytes[i]; ++i) feedback += String.fromCharCode(this.bytes[i]);
            this.report(feedback);
        };
    }

    report(feedback) {
        const state = new Uint32Array(this.engine.memory.buffer, this.engine.seed_status(), 9);
        const [bpm, bar, beat, cutoff, target, running, ramping, queued, hits] = state;
        this.port.postMessage({ status: { bpm, bar, beat, cutoff, target, running, ramping, queued, hits }, feedback });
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

registerProcessor('little-seed', SeedProcessor);
