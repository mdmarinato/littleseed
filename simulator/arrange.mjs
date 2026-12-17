import { studyProject } from './studies.mjs';
import { demoProject } from './example.mjs';
import { banks, encode, decode, pack, download, render } from './project.mjs';

const $ = id => document.getElementById(id);
function button(parent, text, action) {
    const el = document.createElement('button');
    el.textContent = text;
    el.onclick = action;
    parent.append(el);
    return el;
}

export function arrange({snapshot, transport, load, module, notify, command, analyser}) {
    let bank = {}, song = [], address = 'A1', exporting = false, songIndex = -1;
    const protect = async action => {
        try { await action(); } catch (error) { notify(error.message); }
    };
    const pad = key => ({bytes: decode(bank[key]), bars: 1, live: true});
    const sequence = () => {
        if (!song.length) throw Error('Add a pattern to Song first');
        return song.map(part => ({bytes:decode(bank[part.key]), bars:part.bars}));
    };
    const launch = key => {
        if (bank[key]) transport({operation:'cue', parts:[pad(key)]});
    };
    for (const key of banks) {
        button($('bank'), key, () => { address = key; refresh(); });
        button($('pads'), key, () => launch(key));
        $('destination').add(new Option(key,key));
    }
    $('destination').value = 'A2';
    const bars = [1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16];
    function modify(fn) {
        const before = structuredClone({ bank, song });
        fn();
        transport({operation:'arrange',edit:{ before, after:structuredClone({ bank, song }) }});
        refresh();
    }
    function refresh() {
        const cue = $('orbit-cue');
        cue.replaceChildren(new Option('Launch pad…', ''));
        for (const key of banks) if (bank[key]) cue.add(new Option(key, key));
        cue.hidden = cue.options.length === 1;
        $('address').textContent = address;
        $('bank-count').textContent = Object.keys(bank).length + ' / 64';
        banks.forEach((key,i) => {
            const cell = $('bank').children[i];
            cell.classList.toggle('occupied', !!bank[key]);
            cell.setAttribute('aria-pressed',key === address);
            $('pads').children[i].disabled = !bank[key];
        });
        $('store').textContent = bank[address] ? 'Replace mix' : 'Store mix';
        $('copy').disabled = $('recall').disabled = !bank[address];
        $('append').disabled = !bank[address] || song.length >= 64;
        $('play-song').disabled = !song.length;
        $('playlist').replaceChildren();
        song.forEach((part,i) => {
            const item = document.createElement('div');
            item.className = 'inline';
            const name = document.createElement('strong');
            name.textContent = String(i+1).padStart(2,'0') + ' · ' + part.key;
            item.append(name);
            const amount = document.createElement('select');
            amount.setAttribute('aria-label', 'Bars for section ' + (i+1));
            for (const count of bars) amount.add(new Option(count + (count === 1 ? ' bar' : ' bars'),count));
            amount.value = part.bars;
            amount.onchange = () => modify(() => { part.bars = +amount.value; });
            item.append(amount);
            const move = n => modify(() => { song.splice(i,1); song.splice(i+n,0,part); });
            button(item, '↑', () => move(-1)).disabled = i === 0;
            button(item, '↓', () => move(1)).disabled = i === song.length - 1;
            button(item, 'Remove', () => modify(() => song.splice(i,1)));
            $('playlist').append(item);
        });
        songIndex = -2;
    }
    refresh();
    $('orbit-cue').onchange = event => {
        launch(event.target.value);
        event.target.value = '';
    };
    $('studies').onclick = () => protect(async () => {
        if (!confirm('Load 12 A/B studies? This replaces the current mix and bank. Save your project first.')) return;
        await load(studyProject(await module()),'studies · A8');
    });
    $('demo').onclick = () => protect(async () => {
        if (!confirm('Load Night Garden? This replaces the current mix and pattern bank. Save your project first.')) return;
        await load(demoProject(await module()),'Night Garden');
    });
    $('store').onclick = () => protect(async () => {
        const key = address;
        const bytes = encode(await snapshot());
        modify(() => { bank[key] = bytes; });
        notify('Stored ' + key + ' · Save the project to keep it');
    });
    $('recall').onclick = () => protect(() => load(pack(decode(bank[address]),bank,song), 'pattern ' + address));
    $('copy').onclick = () => {
        modify(() => {
            bank[$('destination').value] = bank[address];
            address = $('destination').value;
        });
        notify('Copied to ' + address);
    };
    $('append').onclick = () => modify(() => song.push({key:address,bars:1}));
    $('play-song').onclick = () => protect(() => transport({operation:'song',parts:sequence()}));
    $('files').onclick = () => { $('file-tools').hidden = !$('file-tools').hidden; };
    $('close-files').onclick = () => { $('file-tools').hidden = true; };
    $('save-project').onclick = () => protect(async () => {
        download('littleseed.seed', pack(await snapshot(),bank,song), 'application/json');
        notify('Project exported');
    });
    $('open-project').onclick = () => $('project-file').click();
    $('project-file').onchange = () => protect(async () => {
        const [file] = $('project-file').files;
        if (!file) return;
        $('project-file').value = '';
        if (file.size > 1200000) throw Error('Project too large');
        await load(await file.text(), 'project');
    });
    $('bounce').onchange = () => { $('duration').hidden = $('bounce').value === 'song'; };
    for (const format of ['wav','float','midi']) $(format).onclick = () => protect(async () => {
        if (exporting || (!$('duration').hidden && (!$('bars').value || !$('bars').reportValidity()))) return;
        exporting = true;
        $('wav').disabled = $('float').disabled = $('midi').disabled = true;
        try {
            const parts = $('bounce').value === 'song' ? sequence() : [{bytes:await snapshot(), bars:+$('bars').value}];
            const result = await render(await module(), parts, format, n => notify('Rendering ' + n + '%'));
            const name = { wav: 'littleseed-24bit-48k.wav', float: 'littleseed-master-32float-48k.wav', midi: 'littleseed.mid' };
            download(name[format], result, format === 'midi' ? 'audio/midi' : 'audio/wav');
            notify(({ wav: '24-bit WAV', float: '32-bit float master', midi: 'MIDI' })[format] + ' exported');
        } finally {
            exporting = false;
            $('wav').disabled = $('float').disabled = $('midi').disabled = false;
        }
    });
    const canvas = $('spectrum');
    const ctx = canvas.getContext('2d');
    const bins = new Uint8Array(512);
    let midiAccess;
    const connected = new Set();
    function syncInputs() {
        const inputs = new Set(midiAccess?.inputs.values());
        for (const input of connected) {
            if (!inputs.has(input) || input.state === 'disconnected') {
                input.onmidimessage = null;
                connected.delete(input);
            }
        }
        for (const input of inputs) {
            if (input.state === 'disconnected' || connected.has(input)) continue;
            connected.add(input);
            input.onmidimessage = midiMessage;
        }
        $('midi-state').textContent = connected.size + (connected.size === 1 ? ' input' : ' inputs')
            + ' · Notes 36–99 launch pads · CC7 volume · CC74 reverb';
    }
    function midiMessage({data: [status, key, value]}) {
        if (status === 250 || status === 251) command('play');
        if (status === 252) command('pause');
        if ((status & 240) === 144 && value && key >= 36 && key < 100) launch(banks[key-36]);
        if ((status & 240) === 176 && key === 7) command('vol ' + Math.round(value * 100 / 127));
        if ((status & 240) === 176 && key === 74) command('bus verb ' + Math.round(value * 100 / 127));
    }
    $('midi-connect').onclick = () => protect(async () => {
        if (!navigator.requestMIDIAccess) throw Error('Web MIDI unavailable in this browser');
        if (midiAccess) {
            midiAccess.onstatechange = null;
            midiAccess = null;
            syncInputs();
            $('midi-connect').textContent = 'Connect MIDI';
            $('midi-state').textContent = 'MIDI disconnected';
            return;
        }
        $('midi-connect').disabled = true;
        try {
            midiAccess = await navigator.requestMIDIAccess();
        } finally {
            $('midi-connect').disabled = false;
        }
        midiAccess.onstatechange = syncInputs;
        syncInputs();
        $('midi-connect').textContent = 'Disconnect MIDI';
    });
    for (const key of '1234567890qwertyuiopasdfghjklzxcvbnm')
        $('hotkey').add(new Option('Alt + ' + key.toUpperCase(),key));
    $('bind-key').onclick = () => {
        const line = $('shortcut').value.trim();
        if (line && !line.includes('"')) command('hotkey(key=fn+' + $('hotkey').value + ', command="' + line + '")');
    };
    function update(state) {
        if (songIndex !== state.songIndex) {
            songIndex = state.songIndex;
            [...$('playlist').children].forEach((row,i) => row.classList.toggle('active', i === songIndex));
        }
        if ($('studio').dataset.page !== 'live') return;
        const peak = state.mixer.masterPeak;
        $('db').value = (peak ? (20*Math.log10(peak/100)).toFixed(1) : '−∞') + ' dBFS';
        const audio = analyser();
        if (audio) audio.getByteFrequencyData(bins);
        ctx.clearRect(0,0,canvas.width,canvas.height);
        for (let i = 0; i < 84; ++i) {
            const start = Math.floor(512 ** (i / 84)) - 1;
            const end = Math.floor(512 ** ((i+1) / 84));
            let max = 0;
            for (let j = start; j < end; ++j) max = Math.max(max,bins[j]);
            ctx.fillStyle = i < 28 ? '#76eaca' : i < 54 ? '#91c4ff' : '#bb9cfb';
            ctx.fillRect(i*10,174,7,-max*0.66);
        }
    }
    return {
        update,
        save: bytes => pack(bytes, bank, song),
        restore(project) { bank = project.bank; song = project.song; refresh(); },
    };
}
