// Shared by the live worklet and the offline renderer.
export class SeedEngine {
    constructor(module, rate) {
        this.core = new WebAssembly.Instance(module).exports;
        this.core.seed_init(rate);
        this.bytes = new Uint8Array(this.core.memory.buffer);
        this.rate = rate;
    }
    text(i) {
        let result = '';
        while (this.bytes[i]) result += String.fromCharCode(this.bytes[i++]);
        return result;
    }
    command(line) {
        if (line.length >= this.core.seed_input_capacity()) return 'Command is too long';
        const index = this.core.seed_input();
        for (let i = 0; i < line.length; ++i) {
            const c = line.charCodeAt(i);
            this.bytes[index + i] = c && c < 128 ? c : 63;
        }
        this.bytes[index + line.length] = 0;
        return this.text(this.core.seed_submit());
    }
    save(keys) {
        const c = this.core;
        if (keys) this.bytes.set(keys, c.seed_buffer());
        const length = c.seed_save(keys ? keys.length : c.seed_pack_keys());
        return length ? this.bytes.slice(c.seed_buffer(), c.seed_buffer() + length) : null;
    }
    load(bytes) {
        const c = this.core;
        if (!bytes?.length || bytes.length > c.seed_capacity()) return false;
        this.bytes.set(bytes, c.seed_buffer());
        if (!c.seed_load(bytes.length)) return false;
        c.seed_take_events();
        return true;
    }
    start(part) {
        if (!this.load(part.bytes)) return 0;
        this.command('play');
        return Math.round(part.bars * this.rate * 240 / this.bpm());
    }
    bpm() { return new Uint32Array(this.bytes.buffer, this.core.seed_status(), 1)[0]; }
    render() {
        const left = this.core.seed_render();
        if (!this.left) {
            this.left = new Float32Array(this.bytes.buffer, left, 128);
            this.right = new Float32Array(this.bytes.buffer, this.core.seed_right(), 128);
        }
    }
    events() {
        const count = this.core.seed_take_events();
        return new Uint32Array(this.bytes.buffer, this.core.seed_events(), count * 6);
    }
}
