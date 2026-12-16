import { buildMix } from './mix.mjs';
import { pack, encode, decode, banks } from './project.mjs';

// Original A/B exercises, synthesized by the current engine on demand.
// Start on A8 to demonstrate four bars of nested rhythmic cycles.
export function studyProject(module) {
    const bank = {},
        song = [];
    const all = (n) => Array.from({ length: n }, (_, i) => i + 1),
        quarter = [1, 5, 9, 13],
        off = [3, 7, 11, 15],
        back = [5, 13];
    const vel = (id, steps, values) =>
        steps.map((x, i) => 'hit ' + id + ' ' + x + ' velocity ' + values[i % values.length]);
    const shift = (id, steps, val) =>
        steps.map((x, i) => 'hit ' + id + ' ' + x + ' shift ' + val[i % val.length]);
    const gate = (id, steps, val) => steps.map((x, i) => 'hit ' + id + ' ' + x + ' gate ' + val);
    const K = (steps = quarter) => ['kick', steps, 65, 16, '', 'sound 909', 'decay 41', 'tone 57'];
    const C = ['clap', back, 51, 16, '', 'sound 909'],
        H = ['closed_hat', [1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14, 16], 43, 16, '', 'sound 909'];
    const O = ['open_hat', off, 48, 16, '', 'sound 909', 'decay 32'];
    const B = (steps, n = 16, note = 'a1', bass = '808') => [
        'bass',
        steps,
        72,
        n,
        'sound=' + bass + ',note=' + note,
        'decay 35',
        'tone 69',
        'drive 23',
    ];
    function scene(n, b, bpm, bars, tracks, edits = []) {
        const id = String(n).padStart(2, '0') + (b ? 'b' : 'a'),
            key = banks[2 * n - 2 + Number(b)];
        const data = buildMix(module,id,bpm,tracks,edits);
        bank[key] = encode(data);
        song.push({ key, bars });
    }
    for (const b of [false, true]) {
        // Accent map
        scene(
            1,
            b,
            138,
            2,
            [K(), ['shaker', all(8), 78, 8, '', 'tone 62'], C, B([3, 7, 11, 15])],
            [...vel(2, all(8), b ? [87, 45, 68, 13, 93, 76, 35, 99] : [70])]
        );

        // Bass placement
        scene(
            2,
            b,
            125,
            2,
            [K(), B(b ? [2, 4, 7, 8, 11, 14, 16] : off, 16, 'd2', '303'), O, C],
            ['bass1 cutoff 53', 'bass1 resonance 42', 'bass1 slide 30', 'patch 2 mode 1', 'patch 2 env 32']
        );

        // Rest on the beat
        scene(
            3,
            b,
            140,
            2,
            [K(), B(b ? [2, 3, 4] : [1, 2, 3, 4], 4, 'f1'), O],
            ['bass1 decay 23', ...gate(2, [1, 2, 3, 4], 63), 'patch 2 release 5']
        );

        // Nested cycles
        scene(
            4,
            b,
            140,
            4,
            [
                K(),
                B([3], 4, 'a1'),
                ['shaker', [1, 4, 6, 8], 51, 8, ''],
                C,
                ['percussion', [7, 12], 49, b ? 32 : 16, '', 'tune 33'],
                ['lead', [2, 6, 11, 15], 42, b ? 64 : 16, 'notes=(a3,e4,g3,c4)', 'send 23', 'decay 42'],
            ],
            [...vel(3, [1, 4, 6, 8], [95, 42, 66, 30]), 'patch 5 pan 69', 'patch 6 pan 38', 'bus verb 22']
        );

        // Late bass
        scene(
            5,
            b,
            134,
            2,
            [K(), B([3, 4], 4, 'a1', '303'), O],
            [
                'bass1 cutoff 58',
                'bass1 resonance 47',
                'bass1 tone 64',
                'bass1 slide 0',
                'patch 2 release 4',
                ...gate(2, [3, 4], 63),
                ...shift(2, [3, 4], b ? [6, 19] : [0, 0]),
            ]
        );

        // Kick ducking
        scene(
            6,
            b,
            140,
            2,
            [
                K(),
                B([1, 2, 3, 4], 4, 'g1', '303'),
                C,
                ['snare', back, 34, 16, '', 'tune 43'],
                H,
                O,
                ['shaker', all(4), 53, 4, ''],
            ],
            [
                'bass1 cutoff 43',
                'bass1 decay 21',
                'bass1 slide 0',
                ...gate(2, all(4), 65),
                ...vel(7, all(4), [98, 46, 49, 41]),
                'patch 2 release 4',
                'patch 2 duck ' + (b ? 84 : 0),
            ]
        );

        // Acid answer
        scene(
            7,
            b,
            130,
            4,
            [
                K(),
                B([3, 4], 4, 'a1'),
                O,
                [
                    'lead',
                    b ? [13, 14, 16, 45, 46, 48] : [13, 16],
                    56,
                    64,
                    'note=e4',
                    'decay 24',
                    'drive 50',
                    'resonance 56',
                    'cutoff 42',
                    'send 10',
                ],
            ],
            [
                'patch 4 osc 2',
                'patch 4 mode 1',
                'patch 4 env 60',
                'bus sync 3',
                'bus verb 20',
                ...gate(4, [13, 14, 16, 45, 46, 48], 40),
            ]
        );

        // Ghost notes
        scene(
            8,
            b,
            145,
            2,
            [
                K(),
                B([2, 3, 4], 4, 'e1'),
                O,
                C,
                ['percussion', all(4), b ? 50 : 0, 4, '', 'tune 22', 'decay 27'],
                ['lead', [3, 8, 10, 14], 43, 16, 'notes=(g3,e3,b3,a3)', 'send 29', 'decay 29'],
            ],
            [
                ...vel(2, [2, 3, 4], [82, 61, 42]),
                ...vel(5, all(4), [98, 22, 58, 32]),
                'bass1 drive 53',
                'bass1 cutoff 25',
                'patch 2 mode 1',
                'patch 2 duck 55',
                'patch 5 pan 37',
                'bus sync 2',
                'bus verb 14',
            ]
        );

        // Detroit bounce
        scene(
            9,
            b,
            98,
            2,
            [
                K(b ? [1, 4, 7, 11, 14, 16] : quarter),
                C,
                ['snare', back, b ? 37 : 0, 16, '', 'tune 57'],
                ['closed_hat', [1, 3, 7, 9, 12, 15], 54, 16, ''],
                B([1, 7, 11, 15], 16, 'e1'),
                ['percussion', [8, 12], 35, 16, '', 'tune 74'],
            ],
            [
                ...shift(3, back, [15]),
                ...vel(4, [1, 3, 7, 9, 12, 15], [90, 42, 72, 97, 39, 62]),
                'bass1 decay 58',
                'hit 5 15 note b1',
                'patch 6 pan 66',
            ]
        );

        // Three beats
        scene(
            10,
            b,
            140,
            3,
            [
                K(),
                C,
                O,
                ['percussion', [1], 67, b ? 12 : 16, '', 'tune 42', 'decay 49'],
                B([1, 4, 7, 11], b ? 12 : 16, 'a1', '303'),
            ],
            [
                'bass1 cutoff 49',
                'bass1 resonance 47',
                'hit 5 7 note e2',
                'hit 5 11 note g1',
                'patch 5 duck 48',
                'patch 4 pan 57',
            ]
        );

        // Three steps
        scene(
            11,
            b,
            150,
            3,
            [
                K(),
                B([2, 3, 4], 4, 'e1'),
                O,
                ['percussion', [1], 74, b ? 3 : 4, '', 'tune 25', 'decay 46', 'drive 40'],
                ['closed_hat', all(4), 40, 4, '', 'sound 909'],
            ],
            [
                ...vel(5, all(4), [35, 55, 80, 63]),
                'bass1 drive 52',
                'bass1 cutoff 27',
                'kick1 drive 64',
                'bus distort 20',
                'patch 4 pan 67',
                'patch 2 duck 50',
            ]
        );

        // House shuffle
        scene(
            12,
            b,
            125,
            2,
            [K(), C, H, O, B([3, 7, 11, 15], 16, 'd2')],
            [
                ...shift(3, [2, 4, 6, 8, 10, 12, 14, 16], [b ? 21 : 0]),
                ...vel(3, H[1], [66, 99, 76]),
                'closed_hat1 level 77',
                'patch 3 pan 62',
                'patch 4 pan 38',
                'bass1 decay 48',
            ]
        );
    }
    song.sort((a, b) => a.key.localeCompare(b.key));
    return pack(decode(bank.A8), bank, song);
}
