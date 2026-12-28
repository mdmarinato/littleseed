const $ = id => document.getElementById(id);
const page = () => $('studio').dataset.page;
const bus = ['swing', 'sync', 'verb', 'chorus', 'flanger', 'distort', 'limit'];
const patch = ['osc','second','blend','detune','sustain','release','mode','rate','depth','target','width','fm',
    'low','mid','high','comp','pan','duck','punch','env'];
const classic = ['tune','attack','decay','tone','resonance','accent','slide','cutoff','drive','tremolo','send','level'];
const parameters = [...patch, ...classic];
const waves = ['Sine','Saw','Pulse','Triangle','Noise'];
const choices = {
    osc: ['Engine', ...waves], second: waves, mode: ['Legacy', 'Low-pass', 'High-pass', 'Band-pass'],
    target: ['Pitch','Cutoff','Level','Pulse width'], sync: ['Free','1/4','1/8','1/16','1/32']
};
const captions = {
    osc:'Osc 1', second:'Osc 2', width:'PWM', fm:'FM', target:'LFO to', rate:'LFO rate',
    mode:'Filter', env:'Filter env', comp:'Compressor', duck:'Kick duck', punch:'Transient', shift:'Timing',
    sync:'Delay sync', limit:'Limiter', verb:'Reverb', distort:'Distortion', low:'Low EQ', mid:'Mid EQ', high:'High EQ'
};
const noteNames = ['C','C#','D','D#','E','F','F#','G','G#','A','A#','B'];
const noteName = note => noteNames[note % 12] + (Math.floor(note / 12) - 1);
const title = name => captions[name] || name[0].toUpperCase() + name.slice(1);
const pitch = track => ['bass','pad','lead'].includes(track?.name);
const target = t => t.name + (t.trackId || 1);
const valueFor = (t, key) => patch.includes(key) ? t.lane[patch.indexOf(key)] : t[key];
const max = key => choices[key] ? choices[key].length - 1 : key === 'swing' ? 75 : key === 'shift' ? 49 : 100;
function control(parent, name, send) {
    const box = document.createElement('label');
    box.textContent = title(name);
    const output = document.createElement('output');
    const input = document.createElement(choices[name] ? 'select' : 'input');
    input.setAttribute('aria-label', title(name));
    if (choices[name]) choices[name].forEach((value,i) => input.add(new Option(value, i)));
    else {
        input.type = 'range';
        input.max = max(name);
        input.min = name === 'shift' ? -49 : 0;
        box.append(output);
    }
    const display = () => {
        const n = +input.value;
        output.value = name === 'rate' ? (0.05 + 0.0015*n*n).toFixed(2) + ' Hz' :
            ['low','mid','high','pan'].includes(name) ? (n - 50) * 2 :
            name === 'detune' ? ((n-50)*1.004).toFixed(0) + ' ct' :
            name === 'gate' && !n ? 'Auto' : name === 'release' ? Math.round(3 + 9.97*n) + ' ms' : n;
    };
    input.oninput = () => { display(); send(name, +input.value); };
    box.append(input);
    parent.append(box);
    return value => {
        if (!input.matches(':active') && +input.value !== value) input.value = value;
        display();
    };
}
function section(parent, name, keys, send) {
    const group = document.createElement('fieldset');
    group.className = 'group';
    const heading = document.createElement('legend');
    heading.textContent = name;
    group.append(heading);
    parent.append(group);
    const controls = keys.map(key => control(group,key,send));
    return read => controls.forEach((render,i) => render(read(keys[i])));
}

export function panels({command, batch, notify, transport}) {
    let track, state, octave = 2, step = 1, signature = '', lastLocks = '', roll = [];
    const hit = text => command('hit ' + track.channel + ' ' + step + ' ' + text);
    const change = (key, n) => command('patch ' + track.channel + ' ' + key + ' ' + n);
    const master = (key,n) => command('bus ' + key + ' ' + n);
    const edit = (key,n) => hit(key + ' ' + n);
    const timing = ['velocity','gate','chance','shift'].map(name => control($('timing'), name, edit));
    const swing = control($('timing'), 'swing', master);
    const osc = $('oscillators');
    const synth = [
        section(osc,'Oscillators',['osc','second','blend','detune','width','fm'],change),
        section(osc,'Envelope & filter',['sustain','release','mode','env'],change),
        section(osc,'Modulation',['target','rate','depth'],change)
    ];
    const mixer = section($('mix-controls'),'Channel',['pan','low','mid','high','comp','duck','punch'],change);
    const effects = section($('bus-controls'),'Master effects',bus.slice(1),master);
    for (let i = -1; i <= 9; ++i) $('octave').add(new Option(i,i));
    for (let i = 1; i <= 16; ++i) $('patch-bank').add(new Option('P' + String(i).padStart(2,'0'),i));
    const patchKey = () => 'littleseed.patch.' + $('patch-bank').value;
    $('save-patch').onclick = () => {
        try {
            const keys = [...patch.slice(0,12), 'env', ...classic.slice(0,10)];
            const values = Object.fromEntries(keys.map(k => [k, valueFor(track,k)]));
            localStorage.setItem(patchKey(), JSON.stringify({name: track.name, sound: track.sound, values}));
            notify('Timbre saved to P' + $('patch-bank').value);
        } catch { notify('Timbre storage unavailable'); }
    };
    $('load-patch').onclick = () => {
        try {
            const sound = JSON.parse(localStorage.getItem(patchKey()));
            if (!sound) return notify('Empty timbre');
            if (sound.name !== track.name) return notify('Select a ' + sound.name + ' track');
            const commands = [target(track) + ' sound ' + sound.sound];
            for (const [key,n] of Object.entries(sound.values)) {
                if (!parameters.includes(key) || !Number.isInteger(n) || n < 0 || n > max(key)) continue;
                if ((!pitch(track) && key === 'resonance') || (track.name !== 'bass' && ['accent','slide'].includes(key))) continue;
                commands.push((patch.includes(key) ? 'patch ' + track.channel : target(track)) + ' ' + key + ' ' + n);
            }
            batch(commands);
        } catch { notify('Invalid timbre'); }
    };
    const selectStep = n => {
        step = n;
        $('hit').value = n;
        refresh();
    };
    for (const key of parameters) $('lock-param').add(new Option(title(key),key));
    function lockValue() {
        if (!track) return;
        const key = $('lock-param').value;
        $('lock-value').max = max(key);
        $('lock-value').value = locks().find(a => a[0] === key)?.[1] ?? valueFor(track,key);
    }
    $('lock-param').value = 'cutoff';
    $('lock-param').onchange = lockValue;
    const lock = value => command(['lock',track.channel,step,$('lock-param').value,value].join(' '));
    $('set-lock').onclick = () => {
        if ($('lock-value').value !== '' && $('lock-value').reportValidity()) lock(+$('lock-value').value);
    };
    $('unlock').onclick = () => lock('off');
    $('note-off').onclick = () => hit('note off');
    $('clear-hit').onclick = () => hit('clear');
    $('hit').onchange = () => selectStep(+$('hit').value);
    $('octave').onchange = () => { octave = +$('octave').value; refresh(); };
    $('editor').onclick = () => {
        $('piano').hidden = !$('piano').hidden;
        $('editor').setAttribute('aria-pressed', !$('piano').hidden);
        refresh();
    };
    function locks() {
        const list = [];
        for (let i = 0; i < state.locks.length; i += 4) {
            if (state.locks[i] === track.channel && state.locks[i+1] === step - 1)
                list.push([parameters[state.locks[i+2]], state.locks[i+3]]);
        }
        return list;
    }
    function buildRoll() {
        const grid = $('roll');
        grid.replaceChildren();
        grid.style.setProperty('--count', track.cycle);
        roll = [];
        const bottom = (octave+1) * 12;
        if (!pitch(track)) return;
        for (let n = Math.min(bottom + 12,127); n >= bottom; --n) {
            const row = document.createElement('div');
            row.className = 'piano-line' + (noteName(n).includes('#') ? ' accidental' : '');
            const caption = document.createElement('span');
            caption.textContent = noteName(n);
            row.append(caption);
            for (let i = 0; i < track.cycle; ++i) {
                const cell = document.createElement('button');
                cell.setAttribute('aria-label', noteName(n) + ' step ' + (i+1));
                cell.onclick = () => {
                    selectStep(i+1);
                    hit('note ' + (track.lane[20 + 5*i] === n && cell.getAttribute('aria-pressed') === 'true' ? 'off' : n));
                };
                row.append(cell);
                roll.push({cell,n,i});
            }
            grid.append(row);
        }
    }
    function refresh() {
        if (!track || $('piano').hidden || page() !== 'seq') return;
        const key = [target(track),track.cycle,octave].join('/');
        if (key !== signature) {
            signature = key;
            $('hit').replaceChildren();
            for (let i = 1; i <= track.cycle; ++i) $('hit').add(new Option(i,i));
            step = Math.min(step,track.cycle);
            $('hit').value = step;
            $('octave').value = octave;
            $('octave').parentElement.hidden = $('note-off').hidden = !pitch(track);
            buildRoll();
        }
        const base = 20 + (step - 1)*5;
        const note = track.lane[base];
        $('part-name').textContent = target(track) + ' · ' + (note === 128 ? 'Auto' : noteName(note));
        timing.forEach((render,i) => render(track.lane[base+1+i] - (i === 3 ? 50 : 0)));
        swing(state.bus[0]);
        for (const {cell,n,i} of roll) {
            const enabled = (i < 32 ? track.stepsLow : track.stepsHigh) >>> (i%32) & 1;
            const current = track.notes[3*i] === n || track.notes[3*i+1] === n || track.notes[3*i+2] === n;
            const active = enabled && current ? 'true' : 'false';
            if (cell.getAttribute('aria-pressed') !== active) cell.setAttribute('aria-pressed', active);
            cell.classList.toggle('generated', current && track.lane[20+i*5] === 128);
            cell.classList.toggle('selected', step === i+1);
            cell.classList.toggle('now', !!state.running && track.step === i+1);
        }
        const current = locks();
        const serial = key + step + JSON.stringify(current);
        if (lastLocks !== serial) {
            lastLocks = serial;
            $('locks').replaceChildren();
            for (const [param,value] of current) {
                const el = document.createElement('button');
                el.textContent = title(param) + ' ' + (choices[param]?.[value] ?? value);
                el.onclick = () => { $('lock-param').value = param; lockValue(); };
                $('locks').append(el);
            }
            lockValue();
        }
    }
    function update(next, selected) {
        if (targetSafe(selected) !== targetSafe(track)) {
            step = 1;
            octave = selected?.name === 'bass' ? 1 : selected?.name === 'lead' ? 4 : 3;
            signature = '';
        }
        track = selected;
        state = next;
        $('editor').disabled = !track;
        if (!track && !$('piano').hidden) $('editor').click();
        $('undo').disabled = !state.undo;
        $('redo').disabled = !state.redo;
        $('patch-controls').hidden = $('mix-controls').hidden = !track;
        if (track) {
            const read = name => valueFor(track,name);
            if (page() === 'synth') {
                osc.hidden = !pitch(track);
                for (const render of synth) render(read);
            }
            if (page() === 'mixer') {
                $('mix-controls').querySelector('legend').textContent = target(track) + ' · Channel';
                mixer(read);
            }
            refresh();
        }
        if (page() === 'mixer') effects(key => state.bus[bus.indexOf(key)]);
        $('time').disabled = !!state.bus[1];
    }
    const targetSafe = t => t && target(t);
    for (const button of $('pages').children) button.onclick = () => {
        $('studio').dataset.page = button.dataset.page;
        for (const tab of $('pages').children) tab.setAttribute('aria-pressed', tab === button);
        if (state) update(state,track);
    };
    $('studio').dataset.page = 'seq';
    $('undo').onclick = () => transport({operation:'undo'});
    $('redo').onclick = () => transport({operation:'redo'});
    $('expand').onclick = async () => {
        try {
            if (document.fullscreenElement) await document.exitFullscreen();
            else await document.documentElement.requestFullscreen();
        } catch { notify('Fullscreen unavailable'); }
    };
    window.addEventListener('keydown', e => {
        if ($('studio').hidden || e.target.matches('input,textarea') || !(e.ctrlKey || e.metaKey)) return;
        if (e.code === 'KeyZ' || e.code === 'KeyY') {
            e.preventDefault();
            if (!e.repeat) $(e.shiftKey || e.code === 'KeyY' ? 'redo' : 'undo').click();
        }
    });
    return { update, selectStep };
}
