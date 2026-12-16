class SeedProcessor extends AudioWorkletProcessor {
    constructor({ processorOptions }) {
        super();
        this.engine = new WebAssembly.Instance(processorOptions.module).exports;
        this.engine.seed_init(sampleRate);
        this.bytes = new Uint8Array(this.engine.memory.buffer);
        this.input = this.engine.seed_input();
        this.offset = 128;
        // Preserve the selected preview track until the first command arrives.
        this.framesUntilStatus = Infinity;
        this.port.onmessage = ({ data }) => {
            if (data.slot) {
                const { slot, operation, payload } = data;
                const addr = this.engine.seed_buffer();
                if (!payload || !payload.length || payload.length > this.engine.seed_capacity()) {
                    this.report('Invalid session');
                    return;
                }
                this.bytes.set(payload, addr);
                if (operation === 'save') {
                    const size = this.engine.seed_save(payload.length);
                    if (!size) this.report('Wait for queued changes before saving');
                    else this.port.postMessage({ saved: slot, payload: this.bytes.slice(addr, addr + size) });
                } else if (this.engine.seed_load(payload.length)) {
                    this.offset = 128;
                    this.port.postMessage({ loaded: slot, payload });
                    this.report();
                } else this.report('Invalid session');
                return;
            }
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
        this.framesUntilStatus = sampleRate / 20;
        this.port.postMessage({ status: readStatus(this.engine, address => this.readText(address)), feedback });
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
        }
        return true;
    }
}

registerProcessor('littleseed', SeedProcessor);
