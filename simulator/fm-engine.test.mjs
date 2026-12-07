import assert from 'node:assert/strict';
import test from 'node:test';
import { FMEngine } from './fm-engine.mjs';

function audioNode() {
    return {
        outputs: [],
        connect(target) {
            this.outputs.push(target);
            return target;
        },
        disconnect() {
            this.outputs.length = 0;
        },
    };
}

function audioParam() {
    return {
        ramps: [],
        setValueAtTime() {},
        linearRampToValueAtTime(value, time) { this.ramps.push([value, time]); },
        cancelAndHoldAtTime() {},
    };
}

test('connects FM modulators and an audible carrier before starting the voice', async t => {
    const context = {
        currentTime: 1,
        sampleRate: 44100,
        destination: audioNode(),
        createGain: () => ({ ...audioNode(), gain: audioParam() }),
        createBiquadFilter: () => ({ ...audioNode(), frequency: {}, Q: {} }),
        createDelay: () => ({ ...audioNode(), delayTime: {} }),
        createOscillator: () => ({
            ...audioNode(),
            frequency: {},
            start() { this.started = true; },
            stop(time) { this.stopTime = time; },
        }),
    };
    t.mock.method(context, 'createDelay');
    const browser = globalThis.window;
    globalThis.window = { AudioContext: class { constructor() { return context; } } };
    t.after(() => {
        if (browser === undefined) delete globalThis.window;
        else globalThis.window = browser;
    });

    const engine = new FMEngine();
    await engine.init();
    engine.noteOn(69, 0.8);
    const voice = engine.voices[0];
    assert.equal(engine.getActiveCount(), 1);
    assert.ok(voice.ops.every(({ oscillator }) => oscillator.started));
    assert.ok(voice.ops[3].envelope.outputs.includes(engine.masterGain));
    assert.ok(voice.ops[3].envelope.gain.ramps.some(([value]) => value > 0));
    assert.ok(!voice.ops[0].envelope.outputs.includes(engine.masterGain));
    assert.equal(context.createDelay.mock.callCount(), 3);
    assert.ok(voice.ops[0].envelope.outputs[0].gain.value > 0);
    assert.ok(voice.routing[1].outputs.includes(voice.ops[1].oscillator.frequency));

    engine.noteOff(69);
    assert.equal(engine.getActiveCount(), 0);
    assert.ok(voice.ops.every(({ oscillator }) => oscillator.stopTime > context.currentTime));
    const priorOscillator = voice.ops[0].oscillator;
    engine.noteOn(72);
    assert.equal(engine.voices.length, 1);
    assert.ok(priorOscillator.outputs.length === 0);
});
