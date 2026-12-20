import { buildMix } from './mix.mjs';

// Each digit denotes a step in a bar, from 0 (downbeat) to f (last sixteenth).
const four = '048c',
    off = '26ae',
    trip = '01345789bcdf',
    roll = '1235679abdef',
    full = '0123456789abcdef';
function style(name, low, bpm, high, base, change, setup, variation) {
    return { name, low, bpm, high, base, change, setup, variation };
}
export const genres = {
    Trance: [
        style(
            'Uplifting',
            136,
            138,
            140,
            'Offbeat bass',
            'Rolling bass',
            { root: 38, bass: off, lead: '02578ace', space: 38, pad: true },
            { bass: roll }
        ),
        style(
            'Progressive',
            128,
            130,
            134,
            'Soft chords',
            'Opening filter',
            { pad: true, padSteps: '048c', soft: true, space: 34 },
            { rise: 8 }
        ),
        style(
            'Vocal',
            130,
            134,
            138,
            'Vowel phrase',
            'Vocal chops',
            { lead: '047a', vocal: true, space: 30, root: 31 },
            { lead: '024678abef', chop: true }
        ),
    ],
    'Tech House': [
        style(
            'Minimal',
            124,
            126,
            128,
            'Short bass',
            'Extra clicks',
            { bass: '37ad', lead: '6e', gate: 33, filter: 39 },
            { perc: '13579bdf', click: true }
        ),
        style(
            'Latin',
            124,
            127,
            128,
            'Congas',
            'Clave',
            { root: 38, bass: '036aef', perc: '03679acf', conga: true, swing: 10 },
            { clave: true }
        ),
        style(
            'Peak Time',
            126,
            130,
            130,
            'Heavy bass and clap',
            'Snare fill',
            { root: 31, bass: '23679abe', drive: 54, hat: full },
            { fill: true }
        ),
    ],
    House: [
        style(
            'Classic',
            120,
            125,
            125,
            'Straight beat',
            'Late hats',
            { root: 38, bass: off, hat: trip, pad: true },
            { swing: 21 }
        ),
        style(
            'Deep',
            118,
            119,
            124,
            'Long chords',
            'Short chords',
            { root: 34, bass: '0259ace', pad: true, padSteps: '08', soft: true, swing: 11 },
            { short: true }
        ),
        style(
            'Funky',
            122,
            123,
            126,
            'Simple bass',
            'Octave bass',
            { root: 36, bass: '03679ad', swing: 14, perc: '37aef' },
            { octaves: true }
        ),
    ],
    Techno: [
        style(
            'Detroit',
            125,
            132,
            135,
            'Space chords',
            'Syncopated chords',
            { root: 36, pad: true, padSteps: four, space: 46, chorus: 36, short: true },
            { padSteps: '136ad' }
        ),
        style(
            'Hypnotic',
            128,
            134,
            136,
            'Short loop',
            'Slow modulation',
            { bass: '036', bassCycle: 8, lead: '27', leadCycle: 8, perc: '0', percCycle: 12 },
            { evolve: true }
        ),
        style(
            'Schranz',
            150,
            150,
            160,
            'Distorted kick',
            'Extra accents',
            { root: 28, bass: roll, perc: '0', percCycle: 4, percTone: 23, hat: full, drive: 62, distort: 18, duck: 60 },
            { percCycle: 3, accents: true }
        ),
    ],
    Psytrance: [
        style(
            'Progressive',
            134,
            136,
            138,
            'Spaced bass',
            'Galloping bass',
            { root: 35, bass: off, duck: 53, gate: 58 },
            { bass: roll }
        ),
        style(
            'Full-on',
            142,
            145,
            148,
            'Continuous bass',
            'Lead response',
            { root: 31, bass: full, lead: '269e', leadLevel: 0, duck: 65, gate: 55, hat: full },
            { leadLevel: 63 }
        ),
        style(
            'Darkpsy',
            148,
            154,
            160,
            'Dark textures',
            'Triplet effects',
            { root: 29, bass: roll, gate: 56, filter: 32, drive: 42, fm: 45, space: 37 },
            { triplets: true }
        ),
    ],
    Acid: [
        style(
            'Acid House',
            120,
            124,
            128,
            'Simple 303',
            'Slide',
            { bass: '023679abe', acid: true, filter: 48, swing: 14, gate: 100 },
            { slide: 88 }
        ),
        style(
            'Acid Techno',
            135,
            138,
            145,
            'Distorted 303',
            'Opening filter',
            { root: 31, bass: '123679abdf', drive: 63, acid: true, filter: 38, hat: full },
            { rise: 4 }
        ),
        style(
            'Acid Breaks',
            125,
            132,
            135,
            'Broken drums',
            'Ghost notes',
            { root: 38, kick: '036a', bass: '0367acef', acid: true, swing: 9 },
            { ghost: true }
        ),
    ],
    'Detroit Rap': [
        style(
            'Street',
            95,
            96,
            105,
            'Dark piano',
            'Late bass',
            { root: 29, kick: '037ad', bass: '037ad', piano: true, lead: '26be', filter: 25 },
            { lateBass: true }
        ),
        style(
            'Bounce',
            95,
            98,
            105,
            'Bounce',
            'Double clap',
            { root: 28, kick: '036a', bass: '069e', hat: '0268be' },
            { double: true }
        ),
        style(
            'Melodic',
            90,
            101,
            105,
            'Piano melody',
            'Bell response',
            { kick: '0358b', bass: '058b', piano: true, lead: '0369be' },
            { reply: true }
        ),
    ],
    'Boom Bap': [
        style(
            'Classic',
            86,
            92,
            96,
            'Kick and snare',
            'Swing',
            { kick: '068b', bass: '068b', hat: '01246789abce', leadLevel: 25 },
            { swing: 19 }
        ),
        style(
            'Jazz',
            80,
            88,
            95,
            'Piano chords',
            'Walking bass',
            {
                root: 38,
                kick: '0369',
                bass: '08',
                pad: true,
                piano: true,
                short: true,
                padSteps: '069',
                soft: true,
                swing: 16,
            },
            { walk: true, bass: four }
        ),
        style(
            'Lo-fi',
            70,
            82,
            90,
            'Hiss and low-pass',
            'Late drums',
            { root: 36, kick: '039', bass: '039c', soft: true, pad: true, dust: true, swing: 7, filter: 24 },
            { lateDrums: true }
        ),
    ],
    Trap: [
        style(
            'Atlanta',
            130,
            140,
            150,
            '808 and straight hats',
            'Hat bursts',
            { root: 29, kick: '036ae', bass: '036ae', hat: '02468ace' },
            { hat: '024678abcdef' }
        ),
        style(
            'Melodic',
            130,
            136,
            160,
            'Melody and 808',
            '808 slide',
            { kick: '058be', bass: '0578bef', lead: '0369ce', soft: true, pad: true, gate: 100 },
            { glide: true }
        ),
        style(
            'Dark',
            130,
            142,
            145,
            'Dark bells',
            'Space before 808',
            { root: 28, kick: '03ad', bass: '03ad', lead: '259e', bell: true, space: 38 },
            { bass: '03bd' }
        ),
    ],
    'UK Underground': [
        style(
            'UK Garage',
            130,
            132,
            135,
            'Two-step',
            'Deeper swing',
            { kick: '03a', bass: '0369b', hat: '2367abef', swing: 7, open: '2ae', soft: true },
            { swing: 26 }
        ),
        style(
            'Drum & Bass',
            170,
            172,
            175,
            'Long bass',
            'Gated bass',
            { root: 31, kick: '0a', bass: '08', hat: full, long: true, lead: '37a', drive: 32 },
            { cut: true }
        ),
        style(
            'Dubstep',
            138,
            140,
            142,
            'Deep sub',
            'Wobble',
            { root: 28, kick: '06a', bass: '06a', snare: '8', long: true, lead: '27be', hat: '02468ace' },
            { wobble: true }
        ),
    ],
};
const steps = (key) => Array.from(key, (x) => parseInt(x, 16) + 1);
export function genreMix(module, genre, index, b) {
    const item = genres[genre][index];
    const rap = ['Detroit Rap', 'Boom Bap', 'Trap'].includes(genre);
    const fast = ['Trance', 'Psytrance', 'Acid', 'Techno'].includes(genre);
    const o = {
        root: 33,
        kick: four,
        hat: '13579bdf',
        perc: rap ? '7f' : '37bf',
        open: rap ? '6e' : off,
        bass: '2367abe',
        lead: '369e',
        gate: rap ? 95 : 74,
        swing: 0,
        filter: 49,
        drive: rap ? 12 : 21,
        duck: rap ? 12 : 42,
        slide: 0,
        leadLevel: 44,
        space: 12,
        percTone: 50,
        ...item.setup,
        ...(b ? item.variation : {}),
    };
    const kit = rap || o.long ? '808' : '909';
    const snare = genre === 'Boom Bap' || genre === 'Trap' || genre === 'UK Underground';
    const pitches = o.walk
        ? [0, 3, 5, 7]
        : o.long
          ? [0, 0, 3]
          : fast && !o.acid
            ? [0, 0, 0, 0, 0, 0, 7, 0]
            : [0, 0, 7, 0, 3, 0, 7, -2];
    const bassNotes = pitches.map((x, i) => o.root + x + (o.octaves && i % 2 ? 12 : 0));
    const melody = [0, 7, 10, 3, 7, 12, 10, 7].map((x) => o.root + (o.vocal ? 24 : o.bell ? 36 : 24) + x);
    const tracks = [
        ['kick', steps(o.kick), rap ? 61 : 59, 16, '', 'sound ' + kit, 'decay ' + (rap ? 51 : 38), 'drive ' + o.drive],
        [snare ? 'snare' : 'clap', steps(o.snare || (genre === 'Trap' ? '8' : '4c')), 55, 16, '', 'sound ' + kit],
        ['closed_hat', steps(o.hat), o.soft ? 40 : 53, 16, '', 'sound ' + kit, 'decay ' + (o.soft ? 26 : 38)],
        [
            'bass',
            steps(o.bass),
            rap ? 84 : 76,
            o.bassCycle || 16,
            'sound=' + (fast ? '303' : '808') + ',notes=(' + bassNotes.join(',') + ')',
            'decay ' + (rap || o.long ? 86 : 36),
            'drive ' + o.drive,
            'resonance ' + (o.acid ? 73 : 34),
            'cutoff ' + o.filter,
            'slide ' + o.slide,
        ],
        [
            'lead',
            steps(o.lead),
            o.leadLevel,
            o.leadCycle || 16,
            'notes=(' + melody.join(',') + ')',
            'send 20',
            'decay ' + (o.soft || o.piano || o.bell ? 64 : 31),
            'tone ' + (o.soft ? 35 : 58),
        ],
        [
            o.fill || o.ghost ? 'snare' : 'percussion',
            steps(o.fill ? 'cdef' : o.ghost ? '37be' : o.triplets ? trip : o.perc),
            o.ghost ? 25 : o.conga ? 64 : 47,
            o.percCycle || 16,
            '',
            'tune ' + (o.click ? 90 : o.percTone),
            'decay ' + (o.click ? 8 : 36),
        ],
        ['open_hat', steps(o.open), o.soft ? 27 : 39, 16, '', 'sound ' + kit, 'decay 36'],
    ];
    const edit = [
        'patch 4 duck ' + o.duck,
        'patch 4 release ' + (rap ? 19 : 5),
        'patch 5 osc ' + (o.piano || o.bell ? 1 : o.soft ? 4 : fast ? 2 : 4),
        'patch 5 mode 1',
        'lead1 cutoff ' + (o.piano ? o.filter : o.soft ? 30 : 58),
        'patch 5 env 27',
        'patch 5 fm ' + (o.bell ? 68 : o.piano ? 13 : o.fm || 0),
        'patch 3 pan 37',
        'patch 6 pan 62',
        'patch 7 pan 66',
        'bus sync 3',
        'bus verb ' + o.space,
        'bus chorus ' + (o.chorus || 0),
        'bus distort ' + (o.distort || 0),
    ];
    edit.push('patch 5 second 0');
    if (!o.vocal && !o.dust && !o.bell && !o.piano) {
        edit.push(fast ? 'patch 5 blend 34' : 'patch 5 blend 44', 'patch 5 detune 59',
            o.soft ? 'lead1 attack 8' : 'lead1 attack 2', 'patch 5 release 21', 'patch 5 sustain 23');
        if (genre === 'Tech House') edit.push('patch 5 osc 2', 'lead1 cutoff 27', 'patch 5 env 34',
            'lead1 resonance 39', 'lead1 tone 37', 'lead1 send 28');
    }
    if (o.pad) {
        edit.push('patch 8 second 0', 'patch 8 mode 1', 'pad1 cutoff 41', 'patch 8 env 19');
        tracks.push(['pad', steps(o.padSteps || '0'), 59, 16, '', 'tone 43', 'send 28']);
        const roots = ['c', 'db', 'd', 'eb', 'e', 'f', 'gb', 'g', 'ab', 'a', 'bb', 'b'];
        edit.push(
            'chords ' + [0, 0, 8, 10].map((x, i) => roots[(o.root + x) % 12] + (i < 2 ? 'm' : '')).join(' '),
            'patch 8 osc ' + (o.piano ? 1 : 4),
            'patch 8 blend 24',
            'patch 8 detune 63',
            'patch 8 fm ' + (o.piano ? 13 : 0)
        );
        if (o.short) edit.push('patch 8 release 6', 'patch 8 sustain 64');
    }
    if (o.dust) {
        edit.push(
            'patch 5 osc 5',
            'lead1 level 18',
            'lead1 cutoff 26',
            'patch 5 sustain 72',
            'patch 5 release 80',
            'closed_hat1 tone 21',
            'snare1 tone 26'
        );
    }
    if (o.vocal) {
        // Formant-like filtered pulses. No sample or speech is embedded.
        edit.push(
            'patch 5 osc 3',
            'patch 5 mode 3',
            'lead1 resonance 92',
            'patch 5 env 0',
            'patch 5 sustain 65',
            'patch 5 release ' + (o.chop ? 2 : 33),
            'lead1 level 68',
            'lead1 attack 4'
        );
        steps(o.lead).forEach((i, j) =>
            edit.push('lock 5 ' + i + ' cutoff ' + [43, 52, 38, 46][j % 4], 'hit 5 ' + i + ' gate ' + (o.chop ? 42 : 100))
        );
    }
    if (o.reply) {
        tracks.push(['pad', [5, 12, 16], 70, 16, 'notes=(76,79,83)', 'send 34']);
        edit.push('patch 8 osc 1', 'patch 8 second 0', 'patch 8 fm 63', 'patch 8 release 17', 'patch 8 sustain 60');
    }
    if (o.conga) steps(o.perc).forEach((i, j) => edit.push('lock 6 ' + i + ' tune ' + (j % 2 ? 41 : 60)));
    if (o.clave) {
        // Retune a second percussion voice and program a 3–2 clave.
        edit.push('percussion2 808 techno1', 'percussion2 level 66', 'percussion2 tune 96', 'percussion2 decay 8');
        // techno1 percussion starts on steps 4, 12 and 16.
        for (const i of [1, 7, 11, 12, 13, 16]) edit.push('percussion2 step ' + i);
    }
    if (o.double)
        edit.push(
            'clap2 808 techno1',
            'clap2 level 49',
            'clap2 tone 65',
            'clap2 decay 21',
            'hit 8 5 shift 24',
            'hit 8 13 shift 24'
        );
    if (o.rise) {
        const row = steps(o.rise === 8 ? o.padSteps : o.bass);
        edit.push('patch ' + o.rise + ' mode 1');
        row.forEach((i, j) =>
            edit.push('lock ' + o.rise + ' ' + i + ' cutoff ' + Math.round(19 + (64 * j) / (row.length - 1)))
        );
    }
    if (o.evolve) edit.push('patch 5 target 1', 'patch 5 rate 6', 'patch 5 depth 76');
    if (o.triplets) {
        // 0, 1 + 1/3 and 3 - 1/3 sixteenths per beat, to 1% grid precision.
        for (const i of steps(trip)) if (i % 4 !== 1) edit.push('hit 6 ' + i + ' shift ' + (i % 4 === 2 ? 33 : -33));
        edit.push('percussion1 send 57', 'percussion1 drive 51');
    }
    for (const i of steps(o.hat)) {
        edit.push('hit 3 ' + i + ' velocity ' + (i % 4 === 3 ? 97 : i % 4 === 2 ? 80 : i % 4 === 1 ? 69 : 54));
        if (i % 2 === 0 && o.swing) edit.push('hit 3 ' + i + ' shift ' + o.swing);
    }
    for (const i of steps(o.bass)) {
        edit.push('hit 4 ' + i + ' gate ' + (o.cut ? 44 : o.gate));
        if (o.lateBass) edit.push('hit 4 ' + i + ' shift ' + (i === 4 ? 14 : 5));
    }
    if (o.long) edit.push('patch 4 sustain 85', 'patch 4 release ' + (o.cut ? 4 : 95));
    if (o.wobble)
        edit.push(
            'patch 4 osc 2',
            'patch 4 blend 45',
            'patch 4 mode 1',
            'patch 4 target 1',
            'patch 4 rate 39',
            'patch 4 depth 73',
            'bass1 cutoff 29'
        );
    if (o.glide) edit.push('hit 4 9 note 45', 'lock 4 9 slide 98', 'lock 4 16 slide 83', 'patch 4 release 43');
    if (o.accents) edit.push('lock 1 9 punch 87', 'lock 1 13 drive 94', 'hit 1 5 velocity 81');
    if (o.lateDrums) edit.push('hit 2 5 shift 11', 'hit 2 13 shift 14', 'hit 1 4 shift 7', 'hit 1 10 shift 9');
    return buildMix(module, genre + ' · ' + item.name, item.bpm, tracks, edit);
}

const starters = { acid: 'Acid Bloom', house: 'House Lights', dusk: 'Dusk Drift', empty: 'Empty session' };

export function mountLibrary({ module, transport, command, notify }) {
    const $ = id => document.getElementById(id);
    const toggle = $('library-toggle'), panel = $('library-tools');
    const group = $('library-group'), style = $('library-style');
    const a = $('mix-a'), b = $('mix-b');
    let current;
    const locations = new Map();
    for (const [genre, styles] of Object.entries(genres)) {
        group.querySelector('optgroup').append(new Option(genre, genre));
        for (const { name } of styles) {
            for (const letter of ['A', 'B']) locations.set(title(letter, genre, name), { genre, name });
        }
    }

    function title(letter, genre = group.value, name = style.value) {
        return genre + ' · ' + name + ' ' + letter;
    }
    function describe() {
        const item = genres[group.value]?.[style.selectedIndex];
        $('style-label').textContent = item ? 'Style' : 'Preset';
        $('library-tempo').textContent = item ? item.bpm + ' BPM (' + item.low + '–' + item.high + ')' : 'preset ' + style.value;
        a.textContent = item ? 'A · ' + item.base : style.value === 'empty' ? 'Start empty' : 'Load preset';
        b.hidden = !item;
        if (item) b.textContent = 'B · ' + item.change;
        a.setAttribute('aria-pressed', current === (item ? title('A') : style.value));
        b.setAttribute('aria-pressed', current === title('B'));
    }
    function refresh(selected) {
        style.replaceChildren();
        if (group.value === 'starters') {
            for (const [key, name] of Object.entries(starters)) style.add(new Option(name, key));
        } else {
            for (const item of genres[group.value]) style.add(new Option(item.name, item.name));
        }
        if (selected) style.value = selected;
        describe();
    }
    // Browsing leaves the live mix alone. Only the audio processor confirms a load.
    function setMix(mix) {
        current = mix;
        $('current-mix').textContent = starters[mix] || (mix === 'custom' ? 'Custom session' : mix);
        if (starters[mix]) {
            group.value = 'starters';
            refresh(mix);
        } else if (locations.has(mix)) {
            const { genre, name } = locations.get(mix);
            group.value = genre;
            refresh(name);
        } else describe();
    }
    group.onchange = () => refresh();
    style.onchange = describe;
    setMix('acid');
    toggle.onclick = () => {
        panel.hidden = !panel.hidden;
        toggle.setAttribute('aria-expanded', !panel.hidden);
    };
    panel.addEventListener('keydown', event => {
        if (event.key === 'Escape') {
            toggle.click();
            toggle.focus();
        }
    });
    for (const button of [a, b]) {
        button.onclick = async () => {
            if (group.value === 'starters') return command('preset ' + style.value);
            const genre = group.value, index = style.selectedIndex;
            const name = title(button === b ? 'B' : 'A');
            try {
                const payload = genreMix(await module(), genre, index, button === b);
                await transport({ operation: 'genre', payload, title: name });
            } catch (error) {
                notify(error.message);
            }
        };
    }
    return { setMix };
}
