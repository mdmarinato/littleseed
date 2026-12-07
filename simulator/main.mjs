import { mountBoard } from './board.mjs';

const field = document.querySelector('#command');
const feedback = document.querySelector('#feedback');
const help = document.querySelector('#help');
const transport = document.querySelector('#transport');
const position = document.querySelector('#position');
const cutoff = document.querySelector('#cutoff');
let state = { bpm: 130, bar: 1, beat: 1, cutoff: 40, target: 40 };
let lastLine = '';
let audio;
const board = mountBoard(key, () => submit('stop()'));

function display() {
    transport.textContent = state.running ? (state.queued ? 'Queued' : 'Playing') : 'Stopped';
    transport.classList.toggle('playing', !!state.running);
    position.textContent = state.running ? `${state.bpm} BPM · ${state.bar}.${state.beat} · KICK SUB` : '-- BPM · --.-';
    cutoff.textContent = `Cutoff ${state.cutoff}${state.ramping ? ` → ${state.target}` : ''}`;
    board.draw(field.value, field.selectionStart, state, feedback.textContent);
}

async function startAudio() {
    const context = new AudioContext();
    const url = URL.createObjectURL(new Blob([SEED_WORKLET], { type: 'text/javascript' }));
    try {
        const [, module] = await Promise.all([
            context.audioWorklet.addModule(url),
            WebAssembly.compile(Uint8Array.from(atob(SEED_WASM), char => char.charCodeAt(0))),
            context.resume(),
        ]);
        const node = new AudioWorkletNode(context, 'little-seed', {
            numberOfInputs: 0, outputChannelCount: [1], processorOptions: { module },
        });
        node.port.onmessage = ({ data }) => {
            if (data.status) state = data.status;
            if (data.feedback !== undefined) {
                feedback.textContent = data.feedback;
                help.hidden = data.feedback !== 'kick / cutoff / stop / help';
            }
            display();
        };
        node.addEventListener('processorerror', () => {
            audio = undefined;
            feedback.textContent = 'Audio engine stopped. Submit a command to restart it.';
            context.close();
            display();
        });
        node.connect(context.destination);
        return node;
    } catch (error) {
        await context.close();
        throw error;
    } finally {
        URL.revokeObjectURL(url);
    }
}

async function submit(text) {
    if (!text.trim()) return;
    try {
        audio ??= startAudio();
        const node = await audio;
        node.port.postMessage(text);
    } catch (error) {
        audio = undefined;
        feedback.textContent = 'Could not start audio in this browser.';
        display();
        console.error(error);
    }
}

function runLine() {
    if (!field.value.trim()) return;
    lastLine = field.value;
    field.value = '';
    display();
    submit(lastLine);
}

function key(value) {
    field.focus();
    const { selectionStart: start, selectionEnd: end } = field;
    if (value === 'Enter') runLine();
    else if (value === 'Escape') submit('stop()');
    else if (value === 'ArrowUp') {
        field.value = lastLine;
        field.setSelectionRange(lastLine.length, lastLine.length);
    } else if (value === 'ArrowLeft' || value === 'ArrowRight') {
        const target = value === 'ArrowLeft' ? Math.max(0, start - 1) : Math.min(field.value.length, end + 1);
        field.setSelectionRange(target, target);
    } else if (value === 'Backspace') {
        field.setRangeText('', start === end ? Math.max(0, start - 1) : start, end, 'end');
    } else if (value.length === 1 && field.value.length - (end - start) < field.maxLength) {
        field.setRangeText(value, start, end, 'end');
    }
    display();
}

document.querySelector('#prompt').addEventListener('submit', event => {
    event.preventDefault();
    runLine();
    field.focus();
});
field.addEventListener('input', display);
field.addEventListener('select', display);
field.addEventListener('keyup', display);
field.addEventListener('keydown', event => {
    if (event.key === 'ArrowUp' || event.key === 'Escape') {
        event.preventDefault();
        key(event.key);
    }
});
document.querySelector('#screen').addEventListener('keydown', event => {
    if (event.ctrlKey || event.metaKey || event.altKey || event.key === 'Tab' || event.key === 'Shift') return;
    event.preventDefault();
    key(event.key);
});
display();
