import { mountLibrary } from './genres.mjs';
import { unpack, studioRate } from './project.mjs';
import { arrange } from './arrange.mjs';
import { readStatus } from './status.mjs';
import { mountStudio } from './studio.mjs';
import { mountBoard } from './board.mjs';

const field = document.querySelector('#command');
const feedback = document.querySelector('#feedback');
const help = document.querySelector('#help');
let helpExample = '';
function selectHelp(query) {
    const bytes = new TextEncoder().encode(query + '\0');
    if (bytes.length > padEngine.seed_input_capacity()) return;
    new Uint8Array(padEngine.memory.buffer).set(bytes, padEngine.seed_input());
    const index = padEngine.seed_help_lookup();
    const group = index < 0 ? -1 : padEngine.seed_help_group(index);
    helpExample = index < 0 ? '' : readPad(padEngine.seed_help_entry(index, false));
    for (const [i, section] of [...document.querySelectorAll('#help-categories section')].entries()) {
        section.hidden = group >= 0 && group !== i;
    }
    for (const item of help.querySelectorAll('code')) {
        item.classList.toggle('match', item.textContent === helpExample);
    }
}
const transportStatus = document.querySelector('.status');
const transportLabel = document.querySelector('#transport');
const position = document.querySelector('#position');
const cutoff = document.querySelector('#cutoff');
const mixer = document.querySelector('#mixer-feedback');
const mixerChannels = document.querySelector('#mixer-channels');
const masterMeter = document.querySelector('#master-meter');
const sendMeter = document.querySelector('#send-meter');
const droneSession = document.querySelector('#drone-session');
const droneDetails = document.querySelector('#drone-details');
const droneMeter = document.querySelector('#drone-meter');
const keyAnalysis = document.querySelector('#key-analysis');
const pitchNames = ['C', 'C♯', 'D', 'D♯', 'E', 'F', 'F♯', 'G', 'G♯', 'A', 'A♯', 'B'];
const mixerRows = new Map();
let state = { bpm: 130, bar: 1, beat: 1, cutoff: 40, target: 40 };
const history = [];
let historyIndex = 0;
let draft = '';
let ready = false;
let audio;
let preview;
let analyser;
const slotKey = slot => 'littleseed.v1.mix.' + slot;
const requests = new Map();
let sequence = 0;
const notify = text => {
    document.getElementById('notice').textContent = text;
    feedback.textContent = text;
    feedback.hidden = false;
};
function keys() {
    const size = padEngine.seed_pack_keys();
    return new Uint8Array(padEngine.memory.buffer, padEngine.seed_buffer(), size).slice();
}
let initialized = false;
async function transport(data) {
    if (!ready) {
        ready = true;
        if (field.value === field.defaultValue) field.value = '';
    }
    if (!state.mixer && !initialized && !['song','cue','load'].includes(data.operation)) studioCommand('pause');
    initialized = true;
    audio ??= startAudio();
    const node = await audio;
    node.port.postMessage(data);
}
async function snapshot() {
    await hotkeys;
    const request = ++sequence;
    return new Promise((resolve,reject) => {
        requests.set(request, {resolve,reject});
        transport({operation:'snapshot',keys:keys(),request}).catch(error => {
            requests.delete(request);
            reject(error);
        });
    });
}
async function load(text, slot) {
    const project = unpack(text, await wasm);
    await transport({operation:'load',slot,payload:project.bytes});
    arrangement.restore(project);
}
const arrangement = arrange({snapshot, transport, load, module: () => wasm, notify, command:studioCommand, analyser: () => analyser});
const studio = mountStudio({
    notify, transport, batch: lines => transport({operation:'batch',lines}),
    command: studioCommand,
    edit: editCommand,
    slotKey, analyser: () => analyser,
});
let padEngine;
const wasm = WebAssembly.compile(Uint8Array.from(atob(SEED_WASM), char => char.charCodeAt(0)));
const library = mountLibrary({module: () => wasm, transport, command:studioCommand, notify});
const hotkeys = wasm.then(module => {
    padEngine = new WebAssembly.Instance(module).exports;
    // Render an exact, silent preview using the same compiled preset as playback.
    const bytes = new Uint8Array(padEngine.memory.buffer);
    bytes.set(new TextEncoder().encode('preset acid\0'), padEngine.seed_input());
    padEngine.seed_submit();
    preview = readStatus(padEngine, readPad);
    preview.running = false;
    document.querySelector('#studio').inert = false;
    display();
    const sections = document.querySelector('#help-categories');
    for (let page = 0; page < 8; ++page) {
        const title = document.createElement('h3');
        title.textContent = readPad(padEngine.seed_help_title(page));
        const list = document.createElement('dl');
        for (let row = 0; row < padEngine.seed_help_count(); ++row) {
            if (padEngine.seed_help_group(row) !== page) continue;
            const term = document.createElement('dt');
            const command = document.createElement('code');
            command.textContent = readPad(padEngine.seed_help_entry(row, false));
            command.tabIndex = 0;
            command.setAttribute('role', 'button');
            const copy = () => editCommand(command.textContent);
            command.onclick = copy;
            command.onkeydown = event => { if (event.key === 'Enter') copy(); };
            term.append(command);
            const details = document.createElement('dd');
            details.textContent = readPad(padEngine.seed_help_entry(row, true));
            list.append(term, details);
        }
        const group = document.createElement('section');
        group.append(title, list);
        sections.append(group);
    }
});
const board = mountBoard(key, () => submit('stop'), pressPad);

function editCommand(text) {
    if (!ready && !document.querySelector('#studio').hidden) studioCommand('pause');
    field.value = text;
    field.focus();
    field.setSelectionRange(text.length, text.length);
    field.scrollIntoView({block: 'nearest'});
}

function readPad(address) {
    const bytes = new Uint8Array(padEngine.memory.buffer);
    let end = address;
    while (bytes[end]) ++end;
    return new TextDecoder().decode(bytes.subarray(address, end));
}

function pressPad(modifiers, first, second = '') {
    if (!padEngine || !first) return false;
    const address = padEngine.seed_hotkey_match(modifiers, first.charCodeAt(0), second ? second.charCodeAt(0) : 0);
    if (!address) return false;
    const command = readPad(address);
    if ((first === '=' || first === '-') && padEngine.seed_hotkey_execute()) {
        submit(command);
        return true;
    }
    field.value = command;
    field.focus();
    field.setSelectionRange(field.value.length, field.value.length);
    if (padEngine.seed_hotkey_execute()) runLine();
    else {
        feedback.textContent = 'Hotkey loaded. Press Enter to run.';
        display();
    }
    return true;
}

function displayMixer(status) {
    if (!status) return;
    mixer.hidden = !state.running && !state.paused && feedback.textContent !== 'Track settings';
    const active = new Set(status.channels.map(track => track.channel));
    for (const [channel, row] of mixerRows) {
        if (!active.has(channel)) {
            row.remove();
            mixerRows.delete(channel);
        }
    }
    for (const track of status.channels) {
        let row = mixerRows.get(track.channel);
        if (!row) {
            row = document.createElement('li');
            row.value = track.channel;
            const label = document.createElement('span');
            const meter = document.createElement('meter');
            meter.max = 100;
            row.append(label, meter);
            const later = [...mixerChannels.children].find(item => item.value > track.channel);
            mixerChannels.insertBefore(row, later ?? null);
            mixerRows.set(track.channel, row);
        }
        const name = track.trackId ? track.name + track.trackId : track.name.replaceAll('_', ' ');
        const pattern = track.pattern.replaceAll('_', ' ');
        const cue = track.transport === 1 ? ' · paused' : track.transport === 2 ? ' · stopped' : track.fading ? ` · fading to ${track.performanceTarget}%` : track.performanceGain === 0 ? ' · muted' : '';
        const label = `${name} · ${track.sound} · ${pattern}${track.monitor === 0 ? ' · sidechain only' : ''}${cue}`;
        if (row.firstChild.textContent !== label) row.firstChild.textContent = label;
        row.lastChild.value = track.peak;
        row.lastChild.setAttribute('aria-label', `${name} peak`);
        row.title = `Level ${track.level}% · Send ${track.send}% · Performance ${track.performanceGain}% · Step ${track.step}/${track.cycle}`;
    }
    masterMeter.value = status.masterPeak;
    masterMeter.title = `Level ${status.masterLevel}%`;
    sendMeter.value = status.sendPeak;
    sendMeter.title = `Level ${status.sendLevel}%`;
}

function display() {
    transportStatus.hidden = !state.mixer;
    feedback.hidden = !feedback.textContent || (!state.running && feedback.textContent === 'Stopped');
    transportLabel.textContent = state.paused ? 'Paused' : state.running ? 'Playing' : 'Stopped';
    const hasTracks = !!state.mixer?.channels.length;
    position.textContent = (state.drone || state.secondDrone) && !hasTracks ? 'Drone' : `${state.bpm} BPM · ${state.bar}.${state.beat}`;
    cutoff.hidden = !state.ramping;
    cutoff.textContent = `Cutoff ${state.cutoff}${state.ramping ? ` → ${state.target}` : ''}`;
    document.querySelector('#master-setting').textContent = state.mixer ? `Master ${state.mixer.masterLevel}% · ${state.softClip ? 'Soft clip' : 'Hard clip'}` : '';
    droneSession.hidden = !state.drone && !state.droneTrack && !state.extraDroneState;
    droneDetails.hidden = !state.drone && !state.droneTrack;
    document.querySelector('#drone-meter-label').hidden = droneDetails.hidden;
    const extraDrone = document.querySelector('#extra-drone');
    const describeDrone = ({ seed, root, mood, scale, tuning, voices }) =>
        `${seed} · ${root} Hz · ${mood} · ${scale} · ${tuning} · ${voices} voices`;
    extraDrone.hidden = !state.extraDroneState;
    extraDrone.textContent = state.extraDroneState
        ? `drone2 · ${['', 'playing', 'paused', 'stopped', 'muted'][state.extraDroneState]}` : '';
    if (state.secondDrone) extraDrone.textContent += ` · ${describeDrone(state.secondDrone)}`;
    if (!state.drone && state.droneTrack) {
        droneDetails.textContent = 'drone1 · stopped';
        droneMeter.value = 0;
    }
    if (state.drone) {
        const { phase, peak } = state.drone;
        droneDetails.textContent = `${state.droneTrack ? 'drone1 · ' : ''}${describeDrone(state.drone)} · ${state.droneTransport === 1 ? 'Paused' : state.droneMuted ? 'Muted' : phase}`;
        droneMeter.value = state.droneMuted ? 0 : peak;
    }
    const tone = state.key;
    keyAnalysis.hidden = !tone || (!tone.listening && (!state.running || tone.note === 128));
    if (tone && !keyAnalysis.hidden) {
        const channels = state.mixer?.channels ?? [];
        const percussionOnly = channels.length > 0 && channels.every(track => !['bass', 'lead', 'pad'].includes(track.name));
        const dominant = tone.note === 128 ? (percussionOnly ? 'Drums only · waiting for pitched audio' : 'Waiting for pitched audio') :
            `Note ${pitchNames[tone.note % 12]}${Math.floor(tone.note / 12) - 1}`;
        const suggestion = tone.mode ? ` · ${pitchNames[tone.tonic]} ${tone.mode === 1 ? 'major' : 'minor'} · confidence ${tone.confidence}%` : ' · scale unclear';
        keyAnalysis.textContent = (state.droneWaiting ? 'Drone waiting · ' : '') + dominant + (tone.note === 128 ? '' : suggestion);
    }
    displayMixer(state.mixer);
    if (state.mixer || preview) {
        const view = state.mixer ? state : preview;
        studio.update(view);
        arrangement.update(view);
    }
    board.draw(field.value, field.selectionStart, state, feedback.hidden ? '' : feedback.textContent);
}

async function startAudio() {
    let context;
    try {
        context = new AudioContext({ sampleRate: studioRate });
    } catch (error) {
        if (error.name !== 'NotSupportedError') throw error;
        context = new AudioContext();
    }
    document.getElementById('live-rate').textContent = context.sampleRate / 1000 + ' kHz · Float32';
    const url = URL.createObjectURL(new Blob([SEED_WORKLET], { type: 'text/javascript' }));
    try {
        const [, module] = await Promise.all([
            context.audioWorklet.addModule(url),
            wasm,
            context.resume(),
        ]);
        const node = new AudioWorkletNode(context, 'littleseed', {
            numberOfInputs: 0, outputChannelCount: [2], processorOptions: { module },
        });
        node.port.onmessage = ({ data }) => {
            if (data.arrangement) arrangement.restore(data.arrangement);
            if (data.request) {
                const pending = requests.get(data.request);
                requests.delete(data.request);
                if (data.bytes) pending?.resolve(data.bytes);
                else pending?.reject(Error('Wait for queued changes before saving'));
                return;
            }
            if (data.saved) {
                try {
                    localStorage.setItem(slotKey(data.saved), arrangement.save(data.payload));
                    feedback.textContent = 'Saved to slot ' + data.saved;
                    studio.refresh();
                } catch { feedback.textContent = 'Storage unavailable. Session not saved.'; }
            }
            if (data.loaded) {
                new Uint8Array(padEngine.memory.buffer).set(data.payload, padEngine.seed_buffer());
                padEngine.seed_restore_keys(data.payload.length);
                feedback.textContent = 'Loaded ' + (/^[1-4]$/.test(data.loaded) ? 'slot ' : '') + data.loaded + '. Press Play.';
            }
            if (data.status && data.status.mix !== state.mix) {
                library.setMix(data.status.mix);
                studio.selectMix(data.status.mix);
            }
            const detectedDrone = state.droneWaiting && !data.status?.droneWaiting && (data.status?.drone || data.status?.secondDrone);
            if (data.status) state = data.status;
            if (data.feedback !== undefined) {
                feedback.textContent = data.feedback;
                help.hidden = data.feedback !== 'Command help';
            } else if (detectedDrone) feedback.textContent = 'Drone started';
            if (data.loaded || data.saved || data.feedback !== undefined)
                document.getElementById('notice').textContent = feedback.textContent;
            display();
        };
        node.addEventListener('processorerror', () => {
            audio = undefined;
            initialized = false;
            for (const pending of requests.values()) pending.reject(Error('Audio engine stopped'));
            requests.clear();
            feedback.textContent = 'Audio engine stopped. Submit a command to restart it.';
            context.close();
            display();
        });
        analyser = context.createAnalyser();
        analyser.fftSize = 1024;
        node.connect(analyser);
        node.connect(context.destination);
        return node;
    } catch (error) {
        await context.close();
        throw error;
    } finally {
        URL.revokeObjectURL(url);
    }
}

function studioCommand(text) {
    if (!preview) return;
    if (!ready) {
        ready = true;
        if (field.value === field.defaultValue) field.value = '';
    }
    if (!state.mixer && !initialized && !/^(preset |load |help)/.test(text)) {
        initialized = true;
        submit('preset acid');
        if (text === 'play') return;
        submit('pause');
        if (text === 'pause') return;
    }
    submit(text);
}

async function submit(text) {
    if (!ready || !text.trim()) return;
    try {
        if (/^\s*(?:hotkey\s*\(|hotkeys\s*$|bind\s|binds\s*$)/.test(text)) {
            await hotkeys;
            const bytes = new TextEncoder().encode(text + '\0');
            if (bytes.length > padEngine.seed_input_capacity()) feedback.textContent = 'Command is too long';
            else {
                new Uint8Array(padEngine.memory.buffer).set(bytes, padEngine.seed_input());
                feedback.textContent = readPad(padEngine.seed_hotkey_configure());
            }
            notify(feedback.textContent);
            display();
            return;
        }
        const slotCommand = /^(save|load)\s+([1-4])$/.exec(text.trim());
        if (slotCommand) {
            const [, operation, slot] = slotCommand;
            if (operation === 'save') {
                await transport({slot,operation,payload:keys()});
            } else {
                try {
                    const saved = localStorage.getItem(slotKey(slot));
                    if (!saved) { notify('Slot is empty'); return; }
                    await load(saved, slot);
                } catch { notify('Invalid session'); }
            }
            return;
        }
        if (/^(save|load)\b/.test(text.trim())) {
            feedback.textContent = 'Use save 1-4 or load 1-4';
            display();
            return;
        }
        audio ??= startAudio();
        const node = await audio;
        initialized = true;
        if (/^(help\b|--help|-h|littleseed .*?-h)/.test(text.trim())) selectHelp(text);
        node.port.postMessage(text);
    } catch (error) {
        audio = undefined;
        feedback.textContent = 'Could not start audio in this browser.';
        display();
        console.error(error);
    }
}

async function runLine() {
    if (!field.value.trim()) return;
    const line = field.value;
    field.value = '';
    if (!document.querySelector('#studio').hidden && line !== field.defaultValue && !state.mixer) {
        await hotkeys;
        studioCommand(line);
        return;
    }
    if (!ready) {
        await hotkeys;
        const bytes = new TextEncoder().encode(line + '\0');
        if (bytes.length <= padEngine.seed_input_capacity()) {
            new Uint8Array(padEngine.memory.buffer).set(bytes, padEngine.seed_input());
            const address = padEngine.seed_startup_submit();
            ready = !!padEngine.seed_startup_ready();
            feedback.textContent = ready ? '' : readPad(address);
        } else feedback.textContent = 'Run littleseed start. See --help.';
        if (!ready && !field.value) field.value = field.defaultValue;
        display();
        return;
    }
    if (history.at(-1) !== line) {
        history.push(line);
        if (history.length > 8) history.shift();
    }
    historyIndex = history.length;
    display();
    submit(line);
}

function key(value) {
    field.focus();
    const { selectionStart: start, selectionEnd: end } = field;
    if (value === 'TogglePlayback') studioCommand(state.running ? 'pause' : 'play');
    else if (value === 'Tab') completeLine();
    else if (value === 'Enter') runLine();
    else if (value === 'Escape') submit('stop');
    else if (value === 'ArrowUp' || value === 'ArrowDown') {
        if (ready) {
            const next = historyIndex + (value === 'ArrowUp' ? -1 : 1);
            if (next < 0 || next > history.length) return;
            if (historyIndex === history.length) draft = field.value;
            historyIndex = next;
            field.value = history[historyIndex] ?? draft;
        } else field.value = field.defaultValue;
        field.setSelectionRange(field.value.length, field.value.length);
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
function completeLine() {
    if (!ready || !padEngine || field.selectionEnd !== field.value.length) return false;
    if (!help.hidden && !field.value && helpExample) {
        editCommand(helpExample);
        display();
        return true;
    }
    const bytes = new TextEncoder().encode(field.value + '\0');
    if (bytes.length > padEngine.seed_input_capacity()) return false;
    const address = padEngine.seed_input();
    new Uint8Array(padEngine.memory.buffer).set(bytes, address);
    if (!padEngine.seed_complete()) return false;
    field.value = readPad(address);
    field.setSelectionRange(field.value.length, field.value.length);
    display();
    return true;
}

field.addEventListener('input', display);
field.addEventListener('select', display);
field.addEventListener('keyup', display);
field.addEventListener('keydown', event => {
    if (event.key === 'Tab' && !event.shiftKey && completeLine()) event.preventDefault();
    if (event.key === 'ArrowUp' || event.key === 'ArrowDown' || event.key === 'Escape') {
        event.preventDefault();
        key(event.key);
    }
});
document.querySelector('#screen').addEventListener('keydown', event => {
    if (event.ctrlKey || event.metaKey || event.altKey || event.key === 'Tab' || event.key === 'Shift') return;
    event.preventDefault();
    key(event.key);
});
const down = new Set();
const letter = code => ({Equal:'=', Minus:'-'})[code] ?? /^(?:Key([A-Z])|Digit(\d))$/.exec(code)?.slice(1).find(Boolean)?.toLowerCase();
window.addEventListener('keydown', event => {
    if (event.code === 'Space' && (event.altKey || event.target === document.body)) {
        event.preventDefault();
        if (!event.repeat) studioCommand(state.running ? 'pause' : 'play');
        return;
    }
    if (event.key === '?' && event.target === document.body) {
        event.preventDefault();
        document.querySelector('#guide').click();
        return;
    }
    const input = letter(event.code);
    if (!input || (!event.altKey && event.target !== field && event.target?.id !== 'screen' && event.target !== document.body)) return;
    down.add(input);
    const modifiers = (event.altKey ? 1 : 0) | (event.ctrlKey ? 2 : 0) | (event.shiftKey ? 4 : 0) | (event.metaKey ? 16 : 0);
    if (down.size <= 2 && !event.repeat && pressPad(modifiers, ...down)) {
        event.preventDefault();
        event.stopPropagation();
    }
}, true);
window.addEventListener('keyup', event => down.delete(letter(event.code)));
window.addEventListener('blur', () => down.clear());
field.setSelectionRange(field.value.length, field.value.length);
display();
