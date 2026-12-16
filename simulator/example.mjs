import { SeedEngine } from './engine.mjs';
import { encode, pack, studioRate } from './project.mjs';

// Four editable sections. The browser and release builder use the same score.
export function demoProject(module) {
    const core = new SeedEngine(module,studioRate);
    const bank = {};
    let current;
    function scene(key, lines) {
        for (const line of lines) {
            if (core.command(line) !== 'Session updated') throw Error('Demo command failed ' + line);
        }
        current = core.save();
        if (!current) throw Error('Demo snapshot failed');
        bank[key] = encode(current);
    }
    core.command('preset house');
    core.command('stop');
    scene('A1', [
        'kick1 mute', 'open_hat1 mute', 'bass1 mute', 'clap1 mute', 'pad1 level 96', 'pad1 drive 68',
        'patch 6 osc 4', 'patch 6 second 0', 'patch 6 blend 32', 'patch 6 detune 65',
        'patch 6 mode 1', 'pad1 cutoff 31', 'patch 6 env 52', 'patch 6 pan 60',
        'patch 3 pan 32', 'patch 4 pan 68', 'bus swing 13', 'bus verb 45',
        'bus sync 3', 'bus chorus 23', 'bus limit 42'
    ]);
    scene('A2', [
        'kick1 unmute', 'clap1 unmute', 'bass1 unmute', 'clap1 sound 909', 'kick1 sound 909', 'kick1 level 62', 'clap1 level 68', 'bass1 level 85',
        'patch 5 duck 40', 'hit 3 7 velocity 62', 'hit 3 15 shift -6', 'hit 3 11 chance 68',
        'lock 1 13 decay 65', 'lock 3 15 tune 63'
    ]);
    scene('A3', [
        'open_hat1 unmute', 'bass1 sound 303', 'bass1 slide 65', 'bass1 drive 37', 'bass1 accent 83',
        'bass1 send 25', 'hit 5 3 note d2', 'hit 5 7 note a1', 'hit 5 11 note f2', 'hit 5 15 note c2',
        'hit 5 7 gate 48', 'lock 5 3 cutoff 19', 'lock 5 7 resonance 74', 'lock 5 11 drive 80',
        'lock 5 15 slide 98', 'patch 5 mode 1', 'bass1 cutoff 36', 'patch 5 depth 30', 'patch 5 target 1'
    ]);
    scene('A4', [
        'kick1 mute', 'clap1 mute', 'open_hat1 mute', 'closed_hat1 mute', 'bass1 mute',
        'pad1 send 55', 'bus verb 72', 'bus chorus 42'
    ]);
    const song = [{key:'A1',bars:2},{key:'A2',bars:4},{key:'A3',bars:4},{key:'A4',bars:2}];
    return pack(Uint8Array.from(atob(bank.A3), c => c.charCodeAt(0)), bank, song);
}
