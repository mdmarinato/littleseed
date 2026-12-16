import { mountOrbit } from './orbit.mjs';
import { panels } from './panels.mjs';
// The studio only sends terminal commands. All sources, transport and meters
// come back from the same WASM engine used by the Cardputer view.
const $ = id => document.getElementById(id);
const colors = ['#ff9565', '#b799ff', '#f4cc73', '#61e2bb', '#7ebcfc', '#fda7c9', '#bbdf73', '#6fd7e9'];
const instruments = {
    kick: ['808', '909', 'sub'], clap: ['808', '909'], snare: ['808', '909'], closed_hat: ['808', '909'], open_hat: ['808', '909'],
    shaker: ['808', '909'], percussion: ['808', '909'], bass: ['303', '808'], lead: ['pulse', 'sine', 'triangle'],
    pad: ['triangle', 'sine', 'pulse'],
};
const names = ['C', 'C#', 'D', 'Eb', 'E', 'F', 'F#', 'G', 'Ab', 'A', 'Bb', 'B'];
const chord = value => names[(value - 1) % 12] + (value > 12 ? 'm' : '');
const title = name => name === 'closed_hat' ? 'Closed HH' : name === 'open_hat' ? 'Open HH' :
    name[0].toUpperCase() + name.slice(1);
const id = t => t.name + (t.trackId || 1);
const label = t => title(t.name) + (t.trackId > 1 ? ' ' + t.trackId : '');
const pressed = (el, on) => {
    if (el.getAttribute('aria-pressed') !== String(!!on)) el.setAttribute('aria-pressed', !!on);
};
function element(parent, tag, cls, text = '') {
    const el = document.createElement(tag);
    el.className = cls;
    el.textContent = text;
    parent.append(el);
    return el;
}
function button(parent, cls, text, name, action) {
    const el = element(parent, 'button', cls, text);
    el.setAttribute('aria-label', name);
    el.title = name;
    el.onclick = action;
    return el;
}
function slider(parent, name, action) {
    const input = element(parent, 'input', '');
    input.type = 'range';
    input.setAttribute('aria-label', name);
    input.oninput = () => action(input.value);
    return input;
}
function reflect(input, value) {
    if (document.activeElement !== input || !input.matches(':active')) input.value = value;
}

export function mountStudio({command, edit, slotKey, analyser, batch, notify, transport}) {
    const editor = panels({command,batch,notify,transport});
    const orbit = mountOrbit({command, colors, label, id});
    let state, layout = '', voice = '', harmony = '', selection = 'bass1';
    let rows = [], dials = [];
    const selected = () => state.mixer.channels.find(t => id(t) === selection);
    function refresh() {
        const current = $('slot').value;
        $('slot').replaceChildren();
        for (let i = 1; i <= 4; ++i) {
            let saved = false;
            try { saved = !!localStorage.getItem(slotKey(i)); } catch { /* private browsing */ }
            $('slot').add(new Option('Slot ' + i + (saved ? ' •' : ''), i));
        }
        $('slot').value = current || '1';
    }
    refresh();
    function view(device) {
        $('studio').hidden = device;
        document.querySelector('.device').hidden = !device;
        document.querySelector('.workbench').classList.toggle('studio-mode', !device);
        pressed($('studio-view'), !device);
        pressed($('device-view'), device);
        if (device) $('command').focus({preventScroll: true});
        else if (state) update(state);
    }
    $('studio-view').onclick = () => view(false);
    $('device-view').onclick = () => view(true);
    $('guide').onclick = () => {
        if (!$('help').hidden) { $('help').hidden = true; return; }
        $('help').hidden = false;
        $('help').scrollIntoView({block: 'nearest'});
    };
    $('play').onclick = () => command(state?.running ? 'pause' : 'play');
    $('stop').onclick = () => command('stop');
    $('save').onclick = () => command('save ' + $('slot').value);
    $('load').onclick = () => command('load ' + $('slot').value);
    $('preset').onchange = () => {
        selection = $('preset').value === 'dusk' ? 'pad1' : 'bass1';
        command('preset ' + $('preset').value);
    };
    $('tempo').onchange = () => {
        if ($('tempo').value && $('tempo').checkValidity()) command('tempo ' + $('tempo').value);
        else $('tempo').value = state.bpm;
    };
    const returns = [['time', 'delay', 'delayMs'], ['repeat', 'feedback', 'feedback'], ['return', 'level', 'sendLevel']];
    for (const [name, param] of returns)
        $(name).oninput = () => command('send_master(' + param + '=' + $(name).value + ')');
    $('volume').oninput = () => command('vol ' + $('volume').value);
    $('clip').onclick = () => command('clip ' + (state.softClip ? 'hard' : 'soft'));
    $('edit-chords').onclick = () => edit('chords ' + (state.chords.map(chord).join(' ').toLowerCase() || 'am f c g'));
    $('engine').onchange = () => command(selection + ' sound ' + $('engine').value);
    $('remove').onclick = () => command(selection + ' del');
    for (const name of Object.keys(instruments)) $('new-track').add(new Option(title(name), name));
    $('new-track').value = 'pad';
    $('add').onclick = () => {
        const name = $('new-track').value;
        let n = 1;
        while (state.mixer.channels.some(track => id(track) === name + n)) ++n;
        command(name + n + ' ' + instruments[name][0] + ' house2');
    };
    function droneStrip(index) {
        const target = 'drone' + index;
        const name = 'Drone ' + index;
        const row = element($('drones'), 'div', 'drones');
        const toggle = button(row, '', name, 'Toggle ' + name, () =>
            command(target + (toggle.getAttribute('aria-pressed') === 'true' ? ' del' : ' additive ' + mood.value)));
        const mood = element(row, 'select', '');
        mood.setAttribute('aria-label', name + ' scene');
        for (const scene of ['cosmic', 'dark', 'classic', 'bright', 'sacred', 'minimal', 'industrial', 'nature'])
            mood.add(new Option(title(scene), scene));
        mood.value = index === 1 ? 'cosmic' : 'dark';
        mood.onchange = () => command(target + ' additive ' + mood.value);
        const level = slider(row, name + ' level', v => command(target + ' level ' + v));
        const mute = button(row, 'mute', 'M', 'Mute ' + name, () =>
            command(target + (mute.getAttribute('aria-pressed') === 'true' ? ' unmute' : ' mute')));
        const vary = button(row, '', '↻', 'Vary ' + name, () => command(target + ' mutate 35'));
        return (enabled, drone, gain, muted) => {
            pressed(toggle, enabled);
            pressed(mute, muted);
            mute.disabled = level.disabled = !enabled;
            vary.disabled = !enabled || !drone;
            if (drone && document.activeElement !== mood && drone.mood !== mood.value) mood.value = drone.mood;
            reflect(level, gain);
            level.title = name + ' level ' + gain + '%';
        };
    }
    const droneOne = droneStrip(1), droneTwo = droneStrip(2);

    function select(track) {
        selection = id(track);
        update(state);
    }

    function drawRow(track) {
        const target = id(track);
        const name = label(track);
        const row = element($('steps'), 'div', 'lane');
        const strip = element($('strips'), 'div', 'strip');
        const color = colors[track.channel - 1];
        row.style.setProperty('--track', color);
        strip.style.setProperty('--track', color);
        const key = button(row, 'track', name, 'Edit ' + name, () => select(track));
        const line = element(row, 'div', 'cells');
        const cells = Array.from({length: track.cycle}, (_, i) =>
            button(line, 'step', '', name + ' step ' + (i+1), event => {
                if (event.shiftKey || !$('piano').hidden) {
                    select(track);
                    if ($('piano').hidden) $('editor').click();
                    editor.selectStep(i+1);
                    if (event.shiftKey) return;
                }
                command(target + ' step ' + (i+1));
            }));
        const selectStrip = button(strip, 'strip-name', name, 'Select ' + name, () => select(track));
        const gain = element(strip, 'div', 'gain');
        const level = slider(gain, name + ' level', v => command(target + ' level ' + v));
        const meter = element(gain, 'span', 'vu');
        const db = element(strip, 'output', 'strip-db');
        const value = element(gain, 'output', '');
        const buttons = element(strip, 'div', 'switches');
        const toggle = (el, on, off) => command(target + ' ' + (el.getAttribute('aria-pressed') === 'true' ? off : on));
        const mute = button(buttons, 'mute', 'M', 'Mute ' + name, () => toggle(mute, 'mute', 'unmute'));
        const solo = button(buttons, 'solo', 'S', 'Solo ' + name, () => toggle(solo, 'solo', 'unsolo'));
        return data => {
            pressed(key, target === selection);
            pressed(selectStrip, target === selection);
            cells.forEach((cell, i) => {
                pressed(cell, ((i < 32 ? data.stepsLow : data.stepsHigh) >>> (i % 32)) & 1);
                cell.classList.toggle('current', !!state.running && data.step === i + 1);
            });
            reflect(level, data.level);
            value.value = level.value;
            db.value = (data.peak ? (20*Math.log10(data.peak/100)).toFixed(1) : '−∞') + ' dBFS';
            meter.style.setProperty('--peak', Math.min(data.peak * 1.8, 100) + '%');
            pressed(mute, !data.performanceTarget);
            pressed(solo, data.solo);
        };
    }

    function dial(track, parameter) {
        const box = element($('knobs'), 'label', 'dial');
        const text = parameter === 'resonance' ? 'Reso' : title(parameter);
        const face = element(box, 'span', 'face');
        const input = slider(face, label(track) + ' ' + parameter, v => {
            paint(v);
            command(id(track) + ' ' + parameter + ' ' + v);
        });
        element(box, 'span', '', text);
        const value = element(box, 'output', '');
        function paint(v) {
            face.style.setProperty('--angle', v * 2.7 + 'deg');
            value.value = parameter === 'tune' ? ((v - 50) * 0.24).toFixed(1) + ' st' : v;
        }
        input.title = 'Drag up or right to increase. Shift for fine control. Double-click to reset.';
        let origin;
        input.onpointerdown = event => {
            if (event.button !== 0) return;
            event.preventDefault();
            input.focus({ preventScroll: true });
            input.setPointerCapture(event.pointerId);
            origin = { position: event.clientX - event.clientY, value: +input.value };
        };
        input.onpointermove = event => {
            if (!origin || !input.hasPointerCapture(event.pointerId)) return;
            const travel = event.clientX - event.clientY - origin.position;
            const old = input.value;
            input.value = Math.round(origin.value + travel / (event.shiftKey ? 6 : 1.2));
            if (old !== input.value) input.oninput();
        };
        input.onlostpointercapture = () => { origin = null; };
        input.ondblclick = () => {
            input.value = ({tune:50, tone:50, decay:50, resonance:45, accent:35, cutoff:100})[parameter] ?? 0;
            input.oninput();
        };
        return data => { if (!origin) reflect(input, data[parameter]); paint(input.value); };
    }

    const canvas = $('scope');
    const ctx = canvas.getContext('2d');
    const samples = new Float32Array(1024);
    function draw() {
        if ($('studio').hidden) return;
        const node = analyser();
        if (node) node.getFloatTimeDomainData(samples);
        ctx.clearRect(0, 0, canvas.width, canvas.height);
        ctx.lineWidth = 2.5;
        ctx.strokeStyle = '#75e4bc';
        ctx.beginPath();
        for (let i = 0; i < samples.length; ++i) {
            ctx.lineTo(i * canvas.width / samples.length, canvas.height * (.5 - samples[i] * .48));
        }
        ctx.stroke();
    }
    function update(next) {
        state = next;
        if ($('studio').hidden) return;
        orbit.update(state);
        const tracks = state.mixer.channels;
        const signature = tracks.map(t => [t.channel, id(t), t.cycle].join(':')).join('/');
        if (layout !== signature || !$('steps').children.length) {
            layout = signature;
            $('steps').replaceChildren();
            $('strips').replaceChildren();
            if (tracks.length) {
                const labels = element($('steps'), 'div', 'lane counts');
                element(labels, 'span', '', 'Steps');
                const numbers = element(labels, 'div', 'cells');
                for (let i = 1; i <= Math.max(...tracks.map(t => t.cycle)); ++i)
                    element(numbers, 'span', '', String(i).padStart(2, '0'));
            } else element($('steps'), 'p', 'empty', 'Choose an instrument and add a track to begin.');
            rows = tracks.map(drawRow);
        }
        if (!selected()) selection = tracks.length ? id(tracks[0]) : '';
        rows.forEach((render, index) => render(tracks[index]));
        $('add').disabled = tracks.length >= 8;
        const track = selected();
        const signatureVoice = selection + '/' + track?.sound;
        if (signatureVoice !== voice) {
            voice = signatureVoice;
            $('knobs').replaceChildren();
            $('engine').replaceChildren();
            $('engine').disabled = $('remove').disabled = !track;
            $('voice-name').textContent = track ? label(track) + ' · Synth' : 'Synth';
            dials = [];
            if (track) {
                document.querySelector('.synth').style.setProperty('--track', colors[track.channel - 1]);
                for (const engine of instruments[track.name] || []) $('engine').add(new Option(engine, engine));
                $('engine').value = track.sound;
                const params = ['tune', 'attack', 'decay', 'tone', 'cutoff', 'drive', 'tremolo', 'send'];
                if (track.sound === '303') params.push('resonance', 'accent', 'slide');
                else if (['pad','bass','lead'].includes(track.name)) params.push('resonance');
                dials = params.map(param => dial(track, param));
            }
        }
        dials.forEach(render => render(track));
        editor.update(state,track);
        if ($('play').classList.contains('playing') !== !!state.running) $('play').textContent = state.running ? 'Pause' : 'Play';
        $('play').classList.toggle('playing', !!state.running);
        for (const [name, , property] of returns) {
            reflect($(name), state.mixer[property]);
            $(name + '-value').value = $(name).value + (name === 'time' ? 'ms' : '%');
        }
        $('clock').textContent = String(state.bar).padStart(2,'0') + '.' + state.beat + (state.queued ? ' •' : '');
        if (document.activeElement !== $('tempo')) $('tempo').value = state.bpm;
        reflect($('volume'), state.mixer.masterLevel);
        $('vol-value').value = $('volume').value + '%';
        $('clip').textContent = state.softClip ? 'Soft clip' : 'Hard clip';
        droneOne(state.droneTrack, state.drone, state.mixer.droneLevel, state.droneMuted);
        droneTwo(state.extraDroneState, state.secondDrone, state.mixer.extraDroneLevel, state.mixer.extraDroneMuted);
        if (harmony !== state.chords.join(',') || !$('chords').children.length) {
            harmony = state.chords.join(',');
            $('chords').replaceChildren();
            for (const note of state.chords) element($('chords'), 'span', '', chord(note));
            if (!state.chords.length) element($('chords'), 'small', '', 'Off');
        }
        Array.from($('chords').children).forEach((el, i) =>
            el.classList.toggle('active', !!state.chord && state.chordIndex === i));
        draw();
    }
    function preset(name, title = 'Custom mix') {
        $('preset').querySelector('[value=custom]').textContent = title;
        $('preset').value = name;
    }
    return { update, refresh, preset };
}
