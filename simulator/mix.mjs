import { studioRate } from './project.mjs';
import { SeedEngine } from './engine.mjs';

// Build a stopped, editable pattern outside of the playback processor.
// Each track lists its role, one-based steps, level, cycle, options and edits.
export function buildMix(module, id, bpm, tracks, edits) {
    const core = new SeedEngine(module, studioRate);
    function run(x, expect = 'Session updated') {
        const r = core.command(x);
        if (r !== expect) throw Error([id, x, r, expect].join(' | '));
    }
    run('tempo(' + bpm + ')');
    for (const [role, steps, level, cycle, opts, ...settings] of tracks) {
        run(
            role + '(steps=(' + steps.join(',') + '),cycle=' + cycle + (opts ? ',' + opts : '') + ')',
            role === 'kick' ? 'Playing on beat 1' : 'Session updated'
        );
        if (role === 'kick') run('stop', 'Stopped');
        run(role + '1 level ' + level);
        for (const s of settings) run(role + '1 ' + s);
    }
    for (const line of ['bus limit 45', ...edits]) run(line);
    const data = core.save();
    if (!data) throw Error('Could not store mix ' + id);
    return data;
}
