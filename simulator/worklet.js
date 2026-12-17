class SeedProcessor extends AudioWorkletProcessor {
    constructor({ processorOptions }) {
        super();
        this.player = new SeedEngine(processorOptions.module, sampleRate);
        this.engine = this.player.core;
        this.offset = 128;
        this.framesUntilStatus = Infinity;
        this.history = [];
        this.future = [];
        this.index = -1;
        this.mix = 'custom';
        this.remaining = Infinity;
        this.port.onmessage = ({ data }) => this.receive(data);
    }

    remember(bytes, key = '') {
        if (!bytes) return;
        if (!key || this.lastKey !== key || currentFrame - this.lastFrame > sampleRate / 2) {
            this.history.push(bytes instanceof Uint8Array ? { bytes, mix: this.mix } : bytes);
            if (this.history.length > 32) this.history.shift();
        }
        this.lastKey = key;
        this.lastFrame = currentFrame;
        this.future.length = 0;
    }

    endSong() {
        this.parts = this.cue = null;
        this.index = -1;
        this.remaining = Infinity;
        this.paused = false;
    }

    nextPart() {
        if (this.cue) {
            this.parts = [this.cue];
            this.cue = null;
            this.index = -1;
        }
        const part = this.parts[++this.index];
        const consumed = this.offset;
        this.offset = 128;
        if (!part) {
            this.endSong();
            this.player.command('stop');
            this.report('Song finished');
            return;
        }
        this.remaining = this.player.start(part, consumed);
        this.mix = 'custom';
        if (part.live || !this.remaining) this.endSong();
        this.framesUntilStatus = 0;
    }

    receive(data) {
        const player = this.player;
        if (data.operation === 'arrange') {
            this.remember(data.edit);
            this.report();
            return;
        }
        if (data.operation === 'genre') {
            const old = player.save();
            if (!old) return this.report('Wait for pending edits before loading a genre');
            if (!player.load(data.payload, this.offset)) return this.report('Invalid genre mix');
            this.endSong();
            this.remember(old);
            this.offset = 128;
            player.command('play');
            this.mix = data.title;
            this.report('Mix loaded');
            return;
        }
        if (data.operation === 'batch') {
            this.remember(player.save());
            for (const line of data.lines) player.command(line);
            this.report('Timbre recalled');
            return;
        }
        if (data.operation === 'snapshot') {
            this.port.postMessage({ request: data.request, bytes: player.save(data.keys) });
            return;
        }
        if (data.operation === 'song' || data.operation === 'cue') {
            if (data.operation === 'cue' && this.engine.seed_until_bar()) {
                this.cue = data.parts[0];
                // The native clock has already rendered the unconsumed frames.
                this.remaining = this.engine.seed_until_bar() + 128 - this.offset;
                this.report('Pattern queued for next bar');
                return;
            }
            this.endSong();
            this.parts = data.parts;
            this.nextPart();
            this.report(data.operation === 'song' ? 'Song playing' : 'Pattern playing');
            return;
        }
        if (data.operation === 'undo' || data.operation === 'redo') {
            const back = data.operation === 'undo';
            const from = back ? this.history : this.future;
            const to = back ? this.future : this.history;
            if (from.at(-1)?.before) {
                const edit = from.pop();
                to.push(edit);
                this.port.postMessage({ arrangement: back ? edit.before : edit.after });
                this.lastKey = '';
                this.report(back ? 'Edit undone' : 'Edit restored');
                return;
            }
            const current = player.save();
            if (!current || !from.length) return this.report('No available change. Check the queue.');
            const playing = !!this.engine.seed_until_bar();
            if (!player.load(from.at(-1).bytes, this.offset)) return this.report('Invalid history entry');
            to.push({ bytes: current, mix: this.mix });
            this.mix = from.pop().mix;
            this.endSong();
            this.lastKey = '';
            this.offset = 128;
            if (playing) player.command('play');
            this.report(back ? 'Edit undone' : 'Edit restored');
            return;
        }
        if (data.slot) {
            const { slot, operation, payload } = data;
            if (operation === 'save') {
                const bytes = player.save(payload);
                if (!bytes) this.report('Wait for queued changes before saving');
                else this.port.postMessage({ saved: slot, payload: bytes });
            } else if (player.load(payload)) {
                this.endSong();
                this.history.length = this.future.length = 0;
                this.mix = 'custom';
                this.offset = 128;
                this.port.postMessage({ loaded: slot, payload });
                this.report();
            } else this.report('Invalid session');
            return;
        }
        const text = data.trim();
        const transport = /^(play|pause|stop)(?:\s*\(\s*\))?$/.exec(text);
        const preset = /^preset\s+(acid|house|dusk|empty)$/.exec(text);
        const edit = !transport && !/^(?:help|mix|clear|cls|tracks|grooves|analyze)$/.test(text);
        const old = edit && this.framesUntilStatus !== Infinity ? player.save() : null;
        const feedback = player.command(text);
        if (old) {
            const after = player.save();
            if (!after || old.length !== after.length || old.some((v,i) => after[i] !== v)) {
                const key = /^(?:hit|lock|patch|bus|vol|\w+\d+ \w+) .*?-?\d+$/.test(text) && !text.includes(' step ')
                    ? text.slice(0, text.lastIndexOf(' ')) : '';
                this.remember(old, key);
            }
        }
        // Invalid commands must leave the arranger alone. Both spellings of
        // pause/play freeze and resume the same sample countdown.
        if (preset || transport?.[1] === 'stop') this.endSong();
        else if (transport) this.paused = transport[1] === 'pause';
        if (preset) this.mix = preset[1];
        this.report(feedback);
    }

    report(feedback) {
        this.framesUntilStatus = sampleRate / 20;
        const status = readStatus(this.engine, address => this.player.text(address));
        // The live processor owns this engine. Offline MIDI uses its own instance.
        // Send trigger channels, not an audio-rate message for every event.
        const left = this.engine.seed_until_bar();
        const phase = 16 - left * status.bpm / (15 * sampleRate);
        status.fraction = left ? phase - Math.floor(phase) : 0;
        const events = this.player.events();
        status.fired = 0;
        for (let i = 0; i < events.length; i += 6) status.fired |= 1 << (events[i + 1] - 1);
        status.songIndex = this.index;
        status.mix = this.mix;
        status.undo = this.history.length;
        status.redo = this.future.length;
        this.port.postMessage({ status, feedback });
    }

    process(inputs, outputs) {
        const [left, right] = outputs[0];
        if (!left) return true;
        for (let i = 0; i < left.length; ++i) {
            if (this.remaining <= 0 && !this.paused) this.nextPart();
            if (this.offset === 128) {
                this.player.render();
                this.offset = 0;
            }
            left[i] = this.player.left[this.offset];
            if (right) right[i] = this.player.right[this.offset];
            ++this.offset;
            if (!this.paused) --this.remaining;
        }
        this.framesUntilStatus -= left.length;
        if (this.framesUntilStatus <= 0) this.report();
        return true;
    }
}

registerProcessor('littleseed', SeedProcessor);
