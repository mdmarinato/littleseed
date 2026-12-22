#include "../firmware/src/session.h"
#include "../firmware/src/audio_stats.h"

#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>

using seed::Reply;
using seed::Terminal;

constexpr unsigned rate = 22050;

float render(Terminal& terminal, unsigned frames) {
    float peak = 0;
    for (unsigned i = 0; i < frames; ++i) {
        const float sample = terminal.sample();
        assert(std::isfinite(sample));
        assert(std::abs(sample) <= 1);
        if (std::abs(sample) > peak) peak = std::abs(sample);
    }
    return peak;
}

void parser() {
    Terminal engine(rate);
    assert(engine.submit("   ") == Reply::Empty);
    assert(engine.submit("help()") == Reply::Help);
    assert(engine.submit("kick(techno,39,sub)") == Reply::KickArguments);
    assert(engine.submit("kick(techno,241,sub)") == Reply::KickArguments);
    assert(engine.submit("kick(techno,130,unknown)") == Reply::KickArguments);
    assert(engine.submit("kick.cutoff(101-40,20s)") == Reply::CutoffArguments);
    assert(engine.submit("kick.cutoff(10-40,0s)") == Reply::CutoffArguments);
    assert(engine.submit("kick.cutoff(10-40,301s)") == Reply::CutoffArguments);
    assert(engine.submit("kick.cutoff(10-40,20)") == Reply::NeedsKick);
    assert(engine.submit("kick(techno,130,sub) &&") == Reply::Syntax);
    assert(engine.submit("kick(techno,130,sub) && stop()") == Reply::Syntax);
    assert(engine.submit(std::string(seed::lineCapacity, 'a').c_str()) == Reply::LineTooLong);
    assert(!engine.status().running);
    assert(engine.submit(" kick ( techno , 130 , sub ) ") == Reply::Started);
    assert(engine.submit("kick(techno,180,sub) && kick.cutoff(10-200,20s)") == Reply::CutoffArguments);
    assert(!engine.status().queued);
    for (int i = 0; i < 8; ++i) {
        assert(engine.submit("kick(techno,140,sub)") == Reply::Queued);
    }
    assert(engine.submit("kick(techno,180,sub)") == Reply::QueueFull);
}

void startupPrompt() {
    seed::StartupPrompt prompt;
    assert(!prompt.ready());
    assert(prompt.submit("kick()") == Reply::StartRequired);
    assert(prompt.submit("hotkey(fn+4, kick())") == Reply::StartRequired);
    assert(prompt.submit("littleseed start && kick()") == Reply::StartRequired);
    assert(prompt.submit("--help") == Reply::StartHelp);
    assert(prompt.submit("littleseed -h") == Reply::StartHelp);
    assert(!prompt.ready());
    assert(prompt.submit(" littleseed  start ") == Reply::SessionReady);
    assert(prompt.ready());
    assert(prompt.submit("kick()") == Reply::Empty);
    Terminal engine(rate);
    assert(engine.submit("-h") == Reply::Help);
    assert(engine.submit("littleseed --help") == Reply::Help);
    assert(engine.submit("--help && kick()") == Reply::Syntax);
}

void clock() {
    Terminal engine(rate);
    assert(render(engine, 256) == 0);
    assert(engine.submit("kick(techno,130,sub)") == Reply::Started);
    assert(engine.status().hits == 1);
    assert(render(engine, 512) > 0.1f);
    assert(engine.submit("kick(techno,140,sub) && kick.cutoff(10-40,20s)") == Reply::Queued);
    assert(engine.status().bpm == 130 && engine.status().cutoff == 40);
    const unsigned firstBeat = (rate * 60 + 129) / 130;
    render(engine, firstBeat - 512);
    assert(engine.status().hits == 1);
    engine.sample();
    assert(engine.status().hits == 2 && engine.status().beat == 2);
    assert(engine.status().bpm == 140 && engine.status().cutoff == 10);
    assert(engine.status().ramping && !engine.status().queued);

    Terminal longRun(rate);
    assert(longRun.submit("kick(techno,130,sub)") == Reply::Started);
    render(longRun, 60 * rate);
    assert(longRun.status().hits == 130);
    assert(longRun.status().bar == 33 && longRun.status().beat == 2);
    longRun.sample();
    assert(longRun.status().hits == 131);

    assert(engine.submit("kick(techno,110,sub)") == Reply::Queued);
    assert(engine.submit("stop()") == Reply::Stopped);
    assert(!engine.status().queued && !engine.status().ramping);
    assert(render(engine, rate) == 0);
    assert(engine.submit("kick(techno,130,sub)") == Reply::Started);
    assert(engine.status().beat == 1);
}

void automation() {
    Terminal sweep(rate);
    assert(sweep.submit("kick(techno,130,sub) && kick.cutoff(10-40,20)") == Reply::Started);
    assert(sweep.status().cutoff == 10 && sweep.status().ramping);
    render(sweep, 10 * rate);
    assert(sweep.status().cutoff == 25 && sweep.status().ramping);
    render(sweep, 10 * rate - 1);
    assert(sweep.status().ramping);
    sweep.sample();
    assert(sweep.status().cutoff == 40 && !sweep.status().ramping);
    Terminal open(rate), closed(rate);
    assert(open.submit("kick(techno,130,sub) && kick.cutoff(40-40,1s)") == Reply::Started);
    assert(closed.submit("kick(techno,130,sub) && kick.cutoff(10-10,1s)") == Reply::Started);
    assert(render(open, 1000) > 1.5f * render(closed, 1000));
}

void sessionTransport() {
    Terminal player(rate), reference(rate);
    assert(player.submit("kick1 808 techno1") == Reply::Started);
    assert(reference.submit("kick1 808 techno1") == Reply::Started);
    for (unsigned i = 0; i < 5000; ++i) assert(player.sample() == reference.sample());
    assert(player.submit("pause") == Reply::Paused);
    assert(!player.status().running && player.status().paused);
    assert(render(player, 1000) == 0);
    assert(player.submit("play") == Reply::Resumed);
    for (unsigned i = 0; i < 1000; ++i) assert(player.sample() == reference.sample());
    assert(player.submit("kick1 mute") == Reply::Updated);
    render(player, 1000);
    assert(player.mixerStatus().channels[0].performanceGain == 0);
    assert(player.submit("kick1 unmute") == Reply::Updated);
    assert(player.submit("stop") == Reply::Stopped && !player.status().running);
    assert(player.status().bar == 1 && player.status().beat == 1);
    assert(player.submit("master(level=80,clip=soft)") == Reply::Updated);
    assert(player.submit("master(delta=-5)") == Reply::Updated);
    assert(player.mixerStatus().masterLevel == 75 && player.status().softClip);
    assert(player.submit("play") == Reply::Resumed);
    assert(std::string(seed::patternName(player.mixerStatus().channels[0].pattern)) == "techno1");
    assert(player.submit("clap.808.house5") == Reply::QueuedBar);
    assert(player.submit("drone.additive.cosmic2") == Reply::DroneStarted);
    assert(player.submit("drone") == Reply::TrackMuted && player.status().droneMuted);
    assert(player.submit("stop") == Reply::Stopped && render(player, 256) == 0);
    assert(player.submit("play") == Reply::Resumed);
    assert(player.droneStatus().active && player.droneStatus().seed == 2 && player.status().droneMuted);
    assert(player.submit("drone") == Reply::TrackUnmuted);

    seed::Hotkeys pads;
    const auto plus = pads.match(seed::Hotkeys::Function | seed::Hotkeys::Shift, '=');
    assert(plus.execute && std::string(plus.command) == "master(delta=5)");
    assert(std::string(pads.configure("hotkey(fn+plus,master(delta=3))")) == "Hotkey saved");
    assert(std::string(pads.configure("hotkeys")).find("fn+plus  master(delta=3)") != std::string::npos);
    assert(std::string(pads.configure("hotkey(fn+4,kick.808.techno1)")) == "Hotkey saved");
}

void independentTracks() {
    Terminal engine(rate);
    assert(engine.submit("kick") == Reply::TrackRequired);
    assert(engine.submit("kick1") == Reply::LayerArguments);
    assert(engine.submit("kick1 808 techno4; kick2 sub techno4; bogus") == Reply::Syntax);
    assert(!engine.status().running);
    assert(engine.submit("tempo 240; kick1 808 techno4; kick2 sub house5; kick2 level 35") == Reply::Started);
    assert(engine.mixerStatus().channels[0].trackId == 1);
    assert(engine.mixerStatus().channels[1].trackId == 2);
    assert(engine.mixerStatus().channels[1].level == 35);
    render(engine, rate / 3);
    assert(engine.submit("kick2 pause") == Reply::Updated);
    const auto held = engine.mixerStatus().channels[1].step;
    const auto hits = engine.status().hits;
    render(engine, rate);
    assert(engine.mixerStatus().channels[1].step == held && engine.mixerStatus().channels[1].transport == 1);
    assert(engine.status().hits > hits);
    assert(engine.submit("kick2 play") == Reply::Updated);
    assert(engine.mixerStatus().channels[1].step == held);
    assert(engine.submit("kick2 stop") == Reply::Updated);
    assert(engine.mixerStatus().channels[1].step == 1 && engine.mixerStatus().channels[1].transport == 2);
    assert(engine.submit("stop") == Reply::Stopped);
    assert(engine.submit("play") == Reply::Resumed);
    assert(engine.mixerStatus().channels[1].transport == 2);
    assert(engine.submit("stop") == Reply::Stopped);
    assert(engine.submit("kick2 del") == Reply::Updated);
    assert(!engine.mixerStatus().channels[1].instrument);
    assert(engine.submit("kick2 sub techno4; kick2 follow; kit house2") == Reply::Updated);
    assert(engine.mixerStatus().channels[1].level == 100);
    assert(std::string(seed::patternName(engine.mixerStatus().channels[0].pattern)) == "techno4");
    assert(std::string(seed::patternName(engine.mixerStatus().channels[1].pattern)) == "house2");
    assert(engine.submit("drone1 additive cosmic2") == Reply::DroneStarted);
    assert(engine.submit("play") == Reply::Resumed && engine.droneStatus().active);
    assert(engine.submit("drone1 pause") == Reply::Updated && engine.status().droneTransport == 1);
    assert(engine.submit("drone1 stop") == Reply::Updated && !engine.droneStatus().active);
    assert(engine.submit("drone1 play") == Reply::Updated && engine.droneStatus().active);
    assert(engine.submit("drone1 del") == Reply::Updated && !engine.status().droneTrack);

    Terminal drones(rate);
    assert(drones.submit("drone1 additive cosmic1") == Reply::DroneStarted);
    assert(drones.submit("drone2 additive cosmic2") == Reply::DroneStarted);
    assert(drones.status().droneTrack && drones.status().extraDroneState == 1);
    assert(drones.submit("drone1 mute") == Reply::Updated);
    assert(render(drones, rate) > 0);
    assert(drones.submit("drone2 stop") == Reply::Updated && drones.status().extraDroneState == 3);
    assert(drones.submit("stop") == Reply::Stopped && drones.submit("play") == Reply::Resumed);
    assert(drones.status().extraDroneState == 3);
    assert(drones.submit("drone2 play") == Reply::Updated && drones.status().extraDroneState == 1);
    assert(drones.submit("drone2 del") == Reply::Updated && !drones.status().extraDroneState);
    assert(drones.status().droneTrack);

    char line[seed::lineCapacity] = "kick2 lev";
    assert(seed::completeCommand(line) && std::string(line) == "kick2 level ");
    seed::Hotkeys pads;
    assert(std::string(pads.configure("bind fn + kick2 play")) == "Hotkey saved");
    assert(std::string(pads.match(seed::Hotkeys::Function, '=').command) == "kick2 play");
}

void instruments() {
    const char* examples[] = {
        "kick(808,house)", "clap(house)", "snare(garage)", "closed_hat(psytrance)",
        "open_hat(house)", "shaker(psytrance)", "percussion(three_against_four)",
        "bass(303,shifted)", "lead(subculture_alt)", "pad(subculture)"
    };
    for (const auto* example : examples) {
        Terminal engine(rate);
        assert(engine.submit(example) == Reply::Started);
        assert(render(engine, rate * 2) > 0.025f);
    }
    Terminal shortcut(rate), call(rate);
    assert(shortcut.submit("kick.808.house && bass.303.shifted") == Reply::Started);
    assert(call.submit("kick(house,808) && bass(shifted,303)") == Reply::Started);
    for (unsigned i = 0; i < rate; ++i) assert(shortcut.sample() == call.sample());
    assert(shortcut.submit("kick.303.house") == Reply::Syntax);
    assert(shortcut.submit("kick.house.808") == Reply::Syntax);
    assert(shortcut.submit("kick.808.house.extra") == Reply::Syntax);
    assert(shortcut.submit("kick.808.techno") == Reply::QueuedBar);

    Terminal simple(rate), legacy(rate);
    assert(simple.submit("kick") == Reply::TrackRequired);
    assert(simple.submit("kick() && clap()") == Reply::Started);
    assert(legacy.submit("kick() && clap()") == Reply::Started);
    for (unsigned i = 0; i < 512; ++i) assert(simple.sample() == legacy.sample());
    assert(simple.submit("kick house") == Reply::KickArguments);
    assert(simple.submit("kick(pattern=house)") == Reply::QueuedBar);
    render(simple, rate * 2);
    assert(std::string(seed::patternName(simple.mixerStatus().channels[0].pattern)) == "house");
    assert(simple.submit("kick(sound=808)") == Reply::QueuedBar);
    render(simple, rate * 2);
    const auto kick = simple.mixerStatus().channels[0];
    assert(std::string(seed::patternName(kick.pattern)) == "house");
    assert(std::string(seed::soundName(kick.sound)) == "808");
    assert(simple.submit("drone.additive.cosmic1") == Reply::DroneStarted);
    assert(simple.submit("drone_stop") == Reply::DroneStopped);
    render(simple, rate);
    assert(simple.status().running && !simple.droneStatus().active);
    assert(simple.submit("stop") == Reply::Stopped);
    assert(!simple.status().running);

    Terminal engine(rate);
    assert(engine.submit(" tempo ( beats_per_minute = 120 ) && kit ( 808 ) ") == Reply::Updated);
    assert(!engine.status().running && engine.status().bpm == 120);
    assert(engine.submit("kick ( sub , techno )") == Reply::Started);
    assert(engine.submit("clap(steps=(1,17))") == Reply::LayerArguments);
    assert(engine.submit("clap(steps=(1,1))") == Reply::LayerArguments);
    assert(engine.submit("clap ( steps = ( 1 ) ) && bass ( 303 , note = 36 , steps = ( 2 ) )") == Reply::QueuedBar);
    assert(render(engine, rate * 2) > 0.1f);
    assert(engine.status().queued && engine.status().hits == 4);
    engine.sample();
    assert(!engine.status().queued && engine.status().bar == 2 && engine.status().hits == 5);
    assert(engine.submit("kick.cutoff ( seconds = 1 , to = 30 , from = 20 )") == Reply::Queued);
    assert(engine.submit("stop ( )") == Reply::Stopped);
    assert(render(engine, 512) == 0);

    Terminal acid(rate), drum(rate);
    assert(acid.submit("kit(303) && bass(steps=(1),note=36)") == Reply::Started);
    assert(drum.submit("kit(808) && bass(steps=(1),note=36)") == Reply::Started);
    float difference = 0;
    for (unsigned i = 0; i < 512; ++i) difference += std::abs(acid.sample() - drum.sample());
    assert(difference > 1);

    Terminal cycles(rate);
    assert(cycles.submit("tempo(120) && kick(steps=(1),cycle=12)") == Reply::Started);
    render(cycles, rate * 6);
    assert(cycles.status().hits == 4);
    cycles.sample();
    assert(cycles.status().hits == 5 && cycles.status().bar == 4);
}

void padVoicings() {
    Terminal player(rate);
    using Chord = std::array<unsigned, 3>;
    auto pitches = [&](unsigned channel, unsigned step) -> Chord {
        uint8_t notes[64 * 3];
        player.piano(channel, notes);
        return {notes[3 * step], notes[3 * step + 1], notes[3 * step + 2]};
    };

    assert(player.submit("chords c; pad1 sine house1; pad2 sine house1") == Reply::Started);
    const auto step = player.mixerStatus().channels[0].stepsLow;
    assert(step);
    unsigned hit = 0;
    while (!(step & (1u << hit))) ++hit;
    const Chord root{60, 64, 67};
    assert(pitches(1, hit) == root && pitches(2, hit) == root);
    seed::Hotkeys keys;
    seed::Session before, after;
    before.packKeys(keys);
    assert(before.save(player));

    assert(player.submit("pad1 voicing first") == Reply::Updated);
    assert((pitches(1, hit) == Chord{64, 67, 72}));
    assert(pitches(2, hit) == root);
    assert(player.submit("pad1 voicing second") == Reply::Updated);
    assert((pitches(1, hit) == Chord{67, 72, 76}));
    assert(player.submit("pad1 voicing open") == Reply::Updated);
    assert((pitches(1, hit) == Chord{60, 67, 76}));
    assert(player.submit("pad1 voicing lower") == Reply::LayerArguments);
    assert(player.submit("bass1 voicing first") == Reply::LayerArguments);
    assert((pitches(1, hit) == Chord{60, 67, 76}));

    after.packKeys(keys);
    assert(after.save(player));
    assert(before.size == after.size);
    for (unsigned i = 0; i < before.size; ++i) assert(before.bytes[i] == after.bytes[i]);
    const auto overrideNote = "hit 1 " + std::to_string(hit + 1) + " note 71";
    assert(player.submit(overrideNote.c_str()) == Reply::Updated);
    assert((pitches(1, hit) == Chord{71, 128, 128}));
    assert(after.load(player));
    assert(pitches(1, hit) == root);
    assert(player.submit("chords cm") == Reply::Updated);
    assert(player.submit("pad1 voicing open") == Reply::Updated);
    assert((pitches(1, hit) == Chord{60, 67, 75}));
    assert(player.submit("pad1 voicing root") == Reply::Updated);
    assert((pitches(1, hit) == Chord{60, 63, 67}));
    assert(player.submit("pad1 voicing first") == Reply::Updated);
    assert(player.submit("pad1 del") == Reply::Updated);
    assert(player.submit("pad1 sine house1") == Reply::Updated);
    assert((pitches(1, hit) == Chord{60, 63, 67}));

    char command[seed::lineCapacity] = "pad1 voi";
    assert(seed::completeCommand(command) && std::string(command) == "pad1 voicing ");
    char value[seed::lineCapacity] = "pad1 voicing fi";
    assert(seed::completeCommand(value) && std::string(value) == "pad1 voicing first ");
}

void pitchedEngines() {
    Terminal sine(rate), alias(rate), pulse(rate), triangle(rate);
    assert(sine.submit("lead1 sine house1") == Reply::Started);
    assert(alias.submit("lead1 synth house1") == Reply::Started);
    assert(pulse.submit("lead1 pulse house1") == Reply::Started);
    assert(triangle.submit("lead1 triangle house1") == Reply::Started);
    assert(std::string(seed::soundName(pulse.mixerStatus().channels[0].sound)) == "pulse");
    bool differentPulse = false, differentTriangle = false;
    for (unsigned i = 0; i < rate; ++i) {
        const float sample = sine.sample();
        assert(sample == alias.sample());
        differentPulse |= sample != pulse.sample();
        differentTriangle |= sample != triangle.sample();
    }
    assert(differentPulse && differentTriangle);
    assert(pulse.submit("pad2 triangle house2") == Reply::QueuedBar);
    assert(pulse.submit("clap1 303 house1") == Reply::LayerArguments);
}

void numberedDroneScenes() {
    Terminal engine(rate);
    assert(engine.submit("drone1 additive cosmic4") == Reply::DroneStarted);
    assert(engine.submit("drone2 additive dark seed 73 root a2 voices 5 scale minor tuning equal safe on "
                         "journey 2 evolve 30 air 55 drift 30 time 20 bloom 10 space 25 sub 15 volume 50") == Reply::DroneStarted);
    const auto status = engine.droneStatus(true);
    assert(status.seed == 73 && status.root == 110 && status.voices == 5);
    assert(status.mood == seed::Dark && status.scale == seed::Minor && status.tuning == seed::Equal);
    assert(engine.submit("drone2 additive nature seed 1 seed 2") == Reply::DroneArguments);
    assert(engine.submit("drone2 additive dark root a2 key detected") == Reply::DroneArguments);
    assert(engine.submit("drone2 mutate 35") == Reply::Updated);
    assert(engine.submit("drone2 stop") == Reply::Updated);
    assert(engine.submit("drone2 save 0") == Reply::Updated);
    assert(engine.submit("drone1 load 0") == Reply::DroneSlotEmpty);
    assert(engine.submit("drone2 del") == Reply::Updated);
    assert(engine.submit("drone2 load 0") == Reply::DroneStarted);
    assert(engine.droneStatus(true).seed == 73 && engine.droneStatus().seed == 4);
    assert(engine.submit("drone2 additive sacred seed 81") == Reply::DroneStarted);
    assert(engine.submit("drone2 save 1") == Reply::Updated);
    assert(engine.submit("drone2 del") == Reply::Updated);
    assert(engine.submit("drone2 load 1") == Reply::DroneStarted);
    assert(engine.droneStatus(true).seed == 81 && engine.droneStatus(true).mood == seed::Sacred);
    char scene[seed::lineCapacity] = "drone2 additive na";
    assert(seed::completeCommand(scene) && std::string(scene) == "drone2 additive nature ");

    Terminal detection(rate);
    assert(detection.submit("drone1 additive cosmic key detected seed 11") == Reply::DroneListening);
    assert(detection.submit("drone2 additive bright key detected seed 22") == Reply::DroneListening);
    assert(detection.submit("drone2 del") == Reply::Updated && detection.droneWaiting());
    assert(detection.submit("drone2 additive bright key detected seed 22") == Reply::DroneListening);
    assert(detection.submit("bass(303,note=33,steps=(1,5,9,13))") == Reply::Started);
    render(detection, rate * 5);
    assert(!detection.droneWaiting());
    assert(detection.droneStatus().seed == 11 && detection.droneStatus(true).seed == 22);
    assert(detection.droneStatus().root == 110 && detection.droneStatus(true).root == 110);
    assert(detection.submit("analyze") == Reply::Analyzing);
    assert(detection.submit("drone2 additive classic key detected") == Reply::DroneListening);
    assert(detection.submit("analyze stop") == Reply::AnalysisFrozen && !detection.droneWaiting());
}

void trackEffects() {
    Terminal group(rate), separate(rate);
    assert(group.submit("filter ( targets = ( kick , bass ), cutoff = 32 ) && fx(all, drive=40, tremolo=30)") == Reply::Updated);
    assert(!group.status().running);
    assert(group.submit("kick() && bass(303)") == Reply::Started);
    assert(separate.submit("kick(cutoff=32, drive=40, tremolo=30) && bass(303, cutoff=32, drive=40, tremolo=30)") == Reply::Started);
    for (unsigned i = 0; i < rate; ++i) assert(group.sample() == separate.sample());

    Terminal dry(rate), filtered(rate), driven(rate);
    assert(dry.submit("closed_hat()") == Reply::Started);
    assert(filtered.submit("closed_hat(cutoff=0)") == Reply::Started);
    assert(driven.submit("closed_hat() && closed_hat.fx(tremolo=30, drive=80)") == Reply::Started);
    const float dryPeak = render(dry, rate / 8);
    assert(render(filtered, rate / 8) < dryPeak * 0.12f);
    assert(render(driven, rate / 8) > dryPeak);

    Terminal all(rate);
    assert(all.submit("filter(targets=(kick,kick), cutoff=0)") == Reply::EffectArguments);
    assert(all.submit("filter(all, from=10, to=50)") == Reply::EffectArguments);
    assert(all.submit("filter(all, cutoff=0) && fx(kick, drive=101)") == Reply::EffectArguments);
    assert(all.status().cutoff == 40);
    assert(all.submit("filter(mode=highpass, from=20, to=60, seconds=1, all) && bass(303)") == Reply::Started);
    assert(all.status().cutoff == 20 && all.status().ramping);
    render(all, rate / 2);
    assert(all.status().cutoff == 40 && all.status().ramping);
    render(all, rate / 2);
    assert(all.status().cutoff == 60 && !all.status().ramping);
    assert(all.submit("bass . cutoff ( 10 - 70 , 2 s )") == Reply::Queued);
    assert(all.submit("stop()") == Reply::Stopped);
    assert(render(all, 512) == 0);
}

void mixerAndGroove() {
    Terminal full(rate);
    assert(full.submit("tempo(120) && kick(channel=3) && bass()") == Reply::Started);
    auto mixer = full.mixerStatus();
    assert(std::string(seed::instrumentName(mixer.channels[2].instrument)) == "kick");
    assert(std::string(seed::instrumentName(mixer.channels[0].instrument)) == "bass");
    assert(full.submit("master(level=20) && clap(channel=3)") == Reply::ChannelUnavailable);
    assert(!full.status().queued && full.mixerStatus().masterLevel == 100);
    assert(full.submit("clap() && snare() && closed_hat() && open_hat() && shaker() && percussion()") == Reply::QueuedBar);
    assert(full.submit("lead()") == Reply::ChannelUnavailable);
    assert(full.submit("kick(steps=()) && pad()") == Reply::QueuedBar);
    render(full, rate * 2 + 1);
    mixer = full.mixerStatus();
    assert(std::string(seed::instrumentName(mixer.channels[2].instrument)) == "pad");
    assert(mixer.channels[7].instrument != 0);

    Terminal groove(rate), copy(rate), variation(rate);
    const char* line = "groove(house,variation=rolling,seed=42) && kick(groove) && bass(groove,303) && closed_hat(groove)";
    assert(groove.submit(line) == Reply::Started && copy.submit(line) == Reply::Started);
    assert(variation.submit("groove(house,variation=broken,seed=42) && kick(groove) && bass(groove,303)") == Reply::Started);
    const auto g = groove.mixerStatus();
    const auto v = variation.mixerStatus();
    assert(g.channels[0].stepsLow != v.channels[0].stepsLow);
    assert(g.channels[1].stepsLow != v.channels[1].stepsLow);
    assert(!(g.channels[0].stepsLow & g.channels[1].stepsLow));
    assert(!(v.channels[0].stepsLow & v.channels[1].stepsLow));
    for (unsigned i = 0; i < rate; ++i) assert(groove.sample() == copy.sample());

    Terminal noSend(rate), withSend(rate);
    assert(noSend.submit("kick(808)") == Reply::Started);
    assert(withSend.submit("send_master(level=100,delay=20,feedback=0) && kick(808) && send(channel=1,level=75)") == Reply::Started);
    for (unsigned i = 0; i < rate / 50; ++i) assert(noSend.sample() == withSend.sample());
    float echoDifference = 0;
    for (unsigned i = 0; i < rate / 10; ++i) echoDifference += std::abs(noSend.sample() - withSend.sample());
    assert(echoDifference > 2 && withSend.mixerStatus().sendPeak > 0);
    assert(withSend.submit("stop()") == Reply::Stopped);
    assert(render(withSend, 512) == 0 && withSend.mixerStatus().sendPeak == 0);

    Terminal ghost(rate), leaking(rate), dryBass(rate);
    assert(ghost.submit("kick() && sidechain(source=kick,targets=(bass),amount=100,send=0)") == Reply::Started);
    assert(render(ghost, 1024) == 0 && ghost.mixerStatus().channels[0].monitor == 0);
    assert(leaking.submit("kick() && sidechain(source=kick,targets=(bass),send=20)") == Reply::Started);
    assert(render(leaking, 1024) > 0.02f && leaking.mixerStatus().channels[0].monitor == 20);
    assert(ghost.submit("stop()") == Reply::Stopped);
    assert(ghost.submit("kick() && bass(303,steps=(1))") == Reply::Started);
    assert(dryBass.submit("bass(303,steps=(1))") == Reply::Started);
    float duckedEnergy = 0, dryEnergy = 0;
    for (unsigned i = 0; i < rate / 8; ++i) {
        duckedEnergy += std::abs(ghost.sample());
        dryEnergy += std::abs(dryBass.sample());
    }
    assert(duckedEnergy < dryEnergy * 0.75f);
}

void performanceCues() {
    Terminal engine(rate);
    assert(engine.submit("tempo(120) && kick(808,level=75)") == Reply::Started);
    assert(engine.submit("fade(kick,to=55,seconds=1)") == Reply::Queued);
    render(engine, rate * 2);
    assert(engine.mixerStatus().channels[0].performanceGain == 55);
    assert(engine.submit("mute(all)") == Reply::Queued);
    render(engine, rate);
    const auto muted = engine.mixerStatus().channels[0];
    assert(muted.performanceGain == 0 && muted.level == 75);
    const unsigned hits = engine.status().hits;
    assert(render(engine, rate) == 0 && engine.status().hits > hits);
    assert(engine.submit("return((kick,bass),seconds=2)") == Reply::Queued);
    render(engine, rate + rate / 4);
    const auto rising = engine.mixerStatus().channels[0];
    assert(rising.fading && rising.performanceGain > 0 && rising.performanceTarget == 55);
    assert(render(engine, rate * 2) > 0.1f);
    assert(engine.mixerStatus().channels[0].performanceGain == 55);
    assert(engine.submit("fade_out(kick) && return(kick,seconds=0)") == Reply::PerformanceArguments);
    assert(!engine.status().queued);
    assert(engine.submit("fade_out(kick,seconds=1)") == Reply::Queued);
    render(engine, rate * 2);
    assert(engine.mixerStatus().channels[0].performanceGain == 0);
    assert(engine.submit("fade_in(kick)") == Reply::Queued);
    render(engine, rate * 2);
    assert(engine.mixerStatus().channels[0].performanceGain == 55);
}

void dronesAndPads() {
    Terminal first(rate), duplicate(rate), other(rate);
    const char* scene = "drone(seed=42,mood=dark,voices=4,tuning=just,journey=1,volume=75)";
    assert(first.submit(scene) == Reply::DroneStarted && duplicate.submit(scene) == Reply::DroneStarted);
    assert(other.submit("drone(seed=43,mood=dark,voices=4,journey=1)") == Reply::DroneStarted);
    float peak = 0, difference = 0;
    for (unsigned frame = 0; frame < rate * 3; ++frame) {
        const float sample = first.sample();
        assert(sample == duplicate.sample() && std::isfinite(sample));
        peak = std::fmax(peak, std::abs(sample));
        difference += std::abs(sample - other.sample());
    }
    assert(peak > 0.025f && peak < 0.5f && difference > 1);
    assert(first.droneStatus().voices == 4 && first.droneStatus().root > 0);
    assert(first.submit("drone_mutate(amount=80)") == Reply::Updated);
    assert(first.submit("drone_save(slot=4)") == Reply::Updated);
    render(first, rate * 13);
    assert(first.droneStatus().phase == 1);
    assert(first.submit("stop()") == Reply::Stopped);
    render(first, rate / 10);
    assert(!first.status().running && render(first, 128) == 0);
    assert(first.submit("drone_load(4)") == Reply::DroneStarted && first.droneStatus().seed == 42);
    assert(first.submit("drone_load(5)") == Reply::DroneSlotEmpty);

    Terminal layered(rate), beats(rate);
    assert(layered.submit(scene) == Reply::DroneStarted);
    assert(layered.submit("kick.808.house") == Reply::Started);
    assert(beats.submit("kick.808.house") == Reply::Started);
    float layeredDifference = 0;
    for (unsigned i = 0; i < rate * 2; ++i) layeredDifference += std::abs(layered.sample() - beats.sample());
    assert(layeredDifference > 1 && layered.droneStatus().active);
    assert(layered.status().hits == beats.status().hits && layered.status().hits > 0);
    assert(layered.submit("drone_stop()") == Reply::DroneStopped);
    render(layered, rate);
    assert(!layered.droneStatus().active && layered.status().running);
    assert(layered.status().hits > beats.status().hits);

    seed::Hotkeys pads;
    assert(std::string(pads.configure("hotkey(key=fn+q, command=\"kick() && bass(303)\")")) == "Hotkey saved");
    const auto preview = pads.match(seed::Hotkeys::Function, 'q');
    const auto direct = pads.match(seed::Hotkeys::Function | seed::Hotkeys::Control, 'Q');
    assert(std::string(preview.command) == "kick() && bass(303)" && !preview.execute);
    assert(direct.command == preview.command && direct.execute);
    assert(std::string(pads.configure("hotkey(command=\"return(all)\", key=a+b)")) == "Hotkey saved");
    assert(std::string(pads.match(0, 'b', 'A').command) == "return(all)");
    assert(std::string(pads.configure("hotkey(key=fn+q+q, command=\"stop()\")")).find("Use hotkey") == 0);
    assert(std::string(pads.configure("hotkey(key=fn+q, command=\"\")")) == "Hotkey cleared");
    assert(!pads.match(seed::Hotkeys::Function, 'q').command);
    assert(std::string(pads.configure("hotkey ( fn + 4 , mute((kick,bass)) && return(pad) )")) == "Hotkey saved");
    assert(std::string(pads.match(seed::Hotkeys::Function, '4').command) == "mute((kick,bass)) && return(pad)");
    assert(pads.match(seed::Hotkeys::Function | seed::Hotkeys::Control, '4').execute);
    assert(std::string(pads.configure("hotkey(Aa+b, return(all))")) == "Hotkey saved");
    assert(pads.match(seed::Hotkeys::Shift, 'b').command);
    assert(std::string(pads.configure("hotkey(fn+4, mute(kick) && )")).find("Use hotkey") == 0);
    assert(std::string(pads.configure("hotkey(fn+4, clear)")) == "Hotkey cleared");
    assert(std::string(pads.configure("hotkey(fn+4, kick && clap)")) == "Hotkey saved");
    assert(std::string(pads.match(seed::Hotkeys::Function, '4').command) == "kick && clap");
}

void liveKeyDetection() {
    Terminal minor(rate);
    assert(minor.submit("analyze()") == Reply::Analyzing);
    assert(minor.submit("bass(808,note=40,steps=(1,5,9,13)) && pad(note=55,steps=(1),cycle=4) && lead(note=59,steps=(1,5,9,13))") == Reply::Started);
    render(minor, rate * 3);
    assert(minor.keyStatus().tonic == 4 && minor.keyStatus().mode == seed::KeyMinor);
    assert(minor.submit("analyze(stop)") == Reply::AnalysisFrozen);
    assert(minor.submit("stop()") == Reply::Stopped);
    assert(minor.submit("drone(key=detected,seed=42)") == Reply::DroneStarted);
    assert(minor.droneStatus().root == 82 && minor.droneStatus().scale == seed::Minor);
    assert(minor.droneStatus().tuning == seed::Equal);

    Terminal handoff(rate);
    assert(handoff.submit("tempo(120) && kick(808)") == Reply::Started);
    assert(handoff.submit("drone(key=detected,seed=42)") == Reply::DroneListening);
    render(handoff, rate * 4);
    assert(handoff.droneWaiting() && handoff.keyStatus().note == 128 && !handoff.droneStatus().active);
    assert(handoff.submit("pad(steps=(1),cycle=4)") == Reply::QueuedBar);
    render(handoff, rate * 5);
    assert(handoff.droneStatus().active && handoff.droneStatus().root == 110);
    assert(handoff.droneStatus().scale == seed::Major && !handoff.droneWaiting());
    assert(handoff.mixerStatus().channels[0].instrument && handoff.mixerStatus().channels[1].instrument);

    Terminal note(rate);
    assert(note.submit("bass(303,note=33,steps=(1,5,9,13))") == Reply::Started);
    assert(note.submit("drone(key=detected,seed=42)") == Reply::DroneListening);
    render(note, rate * 5);
    assert(note.droneStatus().active && note.droneStatus().root == 110);
    assert(note.droneStatus().scale == seed::Open && note.keyStatus().mode == seed::Uncertain);
}

void roomResponse() {
    seed::BusDSP room;
    uint8_t controls[seed::BusCount]{};
    controls[seed::Verb] = 80;
    float spread = 0;
    for (unsigned i = 0; i < 48000; ++i) {
        const float mono = room.process(i == 0 ? 1 : 0, 48000, controls);
        if (i == 0) assert(mono == 1 && room.side == 0);
        if (i > 40000) assert(std::abs(mono) + std::abs(room.side) < 0.001f);
        spread += std::abs(room.side);
    }
    assert(spread > 0.1f);
    room.reset();
    for (unsigned i = 0; i < 4096; ++i)
        assert(room.process(0, 48000, controls) == 0 && room.side == 0);
}

void sineQuality() {
    for (unsigned i=0; i<=4096; ++i) {
        const float phase = i / 4096.0f;
        assert(std::abs(seed::sine(phase) + std::cos(6.283185307179586 * phase)) < 0.000001);
    }
}

void namedNotes() {
    Terminal notes(rate), a(rate), c(rate);
    assert(notes.submit("tempo(120) && bass(808,steps=(1,5),notes=(a1,c2))") == Reply::Started);
    assert(a.submit("bass(808,note=33,steps=(1))") == Reply::Started);
    assert(c.submit("bass(808,note=c2,steps=(1))") == Reply::Started);
    float last = 0;
    for (unsigned i = 0; i < rate / 2; ++i) {
        last = notes.sample();
        assert(last == a.sample());
    }
    // The first two milliseconds include the outgoing A1 to avoid a click.
    assert(notes.sample() == last);
    c.sample();
    for (unsigned i = 1; i < rate/500; ++i) { notes.sample(); c.sample(); }
    for (unsigned i = 0; i < 512; ++i) assert(notes.sample() == c.sample());
    assert(notes.submit("bass(note=a1,notes=(c2))") == Reply::LayerArguments);
    assert(notes.submit("kick(note=a1)") == Reply::KickArguments);
    assert(notes.submit("drone(root=a2,scale=minor,tuning=equal)") == Reply::DroneStarted);
    assert(notes.droneStatus().root == 110 && notes.droneStatus().scale == seed::Minor);
}

void sessionHarmony() {
    const auto sameAudio = [](const char* setup, const char* expected) {
        Terminal actual(rate), reference(rate);
        assert(actual.submit(setup) == Reply::Started);
        assert(reference.submit(expected) == Reply::Started);
        for (unsigned i = 0; i < rate * 2; ++i) assert(actual.sample() == reference.sample());
    };
    sameAudio("key(c, major) && bass(808,steps=(1))", "bass(808,steps=(1),note=c2)");
    sameAudio("key(scale=minor, root=bb) && lead(steps=(1,2,3))", "lead(steps=(1,2,3),notes=(bb4,db5,f5))");
    sameAudio("key(minor, c) && transpose(2) && pad()", "key(root=d,scale=minor) && pad()");
    sameAudio("key(major, a) && pad()", "pad()");
    sameAudio("key(c, major) && lead(subculture_alt)", "lead(subculture_alt)");
    sameAudio("key(c, major) && lead(subculture)", "lead(subculture)");
    sameAudio("key(c, major) && bass(808,steps=(1,5),notes=(a1,e2))", "bass(808,steps=(1,5),notes=(a1,e2))");
    sameAudio("key(c, major) && transpose(semitones=-12) && bass(808,steps=(1),note=f2)",
              "bass(808,steps=(1),note=f1)");
    sameAudio("transpose(-24) && bass(808,steps=(1),note=1)", "bass(808,steps=(1),note=1)");
    sameAudio("transpose(+24) && lead(steps=(1),note=127)", "lead(steps=(1),note=127)");
    sameAudio("key(c, major) && transpose(-12) && kick() && clap()", "kick() && clap()");
    sameAudio("key(c, major) && key(off) && lead() && pad()", "lead() && pad()");

    Terminal live(rate), original(rate), shifted(rate);
    assert(live.submit("tempo(120) && bass(808,steps=(1,5,9,13))") == Reply::Started);
    assert(original.submit("tempo(120) && bass(808,steps=(1,5,9,13))") == Reply::Started);
    assert(shifted.submit("bass(808,steps=(1),note=c1)") == Reply::Started);
    assert(live.submit("key(c4, major)") == Reply::KeyArguments);
    assert(live.submit("key(c, major, root=d)") == Reply::KeyArguments);
    assert(live.submit("key(c, major) && transpose(-25)") == Reply::TransposeArguments);
    assert(!live.status().queued);
    assert(live.submit("key ( c , major ) && transpose(-12)") == Reply::QueuedBar);
    for (unsigned i = 0; i < rate * 2; ++i) assert(live.sample() == original.sample());
    assert(live.status().queued);
    for (unsigned i = 0; i < rate/500; ++i) { live.sample(); shifted.sample(); }
    for (unsigned i = 0; i < 512; ++i) assert(live.sample() == shifted.sample());
    assert(!live.status().queued);
}

void numberedGrooves() {
    Terminal session(rate);
    assert(session.submit("grooves") == Reply::Grooves);
    assert(std::string(session.grooveList().rows[0]) == "groove1 house straight 0");
    assert(std::string(session.grooveList().rows[1]) == "groove2 Empty");
    assert(session.submit("pad1 triangle groove2") == Reply::GrooveUnavailable);
    assert(session.submit("groove4 set subculture straight seed 999999999") == Reply::Updated);
    assert(std::string(session.grooveList().rows[3]) == "groove4 subculture straight 999999999");
    assert(session.submit("groove4 del") == Reply::Updated);
    assert(session.submit("tempo 240; groove1 set house rolling seed 42; groove2 set garage straight seed 19; "
                          "kick1 808 groove1; bass1 303 groove1; pad1 triangle groove2; clap1 808 house2") == Reply::Started);
    auto before = session.mixerStatus();
    assert(std::string(seed::patternName(before.channels[0].pattern)) == "groove1");
    assert(std::string(seed::patternName(before.channels[2].pattern)) == "groove2");
    assert(!(before.channels[0].stepsLow & before.channels[1].stepsLow));
    assert(session.submit("groove1 set house broken seed 42") == Reply::QueuedBar);
    render(session, rate - 1);
    const auto waiting = session.mixerStatus();
    assert(waiting.channels[0].stepsLow == before.channels[0].stepsLow &&
           waiting.channels[1].stepsLow == before.channels[1].stepsLow);
    render(session, 4);
    const auto after = session.mixerStatus();
    assert(!session.status().queued);
    assert(after.channels[0].stepsLow != before.channels[0].stepsLow &&
           after.channels[1].stepsLow != before.channels[1].stepsLow);
    assert(!(after.channels[0].stepsLow & after.channels[1].stepsLow));
    for (unsigned i = 2; i < 4; ++i) assert(after.channels[i].stepsLow == before.channels[i].stepsLow);
    assert(session.submit("groove1 del; groove1 set techno rolling seed 91") == Reply::QueuedBar);
    render(session, rate);
    const auto frozen = session.mixerStatus();
    assert(std::string(seed::patternName(frozen.channels[0].pattern)) == "frozen");
    assert(frozen.channels[0].stepsLow == after.channels[0].stepsLow);
    assert(frozen.channels[1].stepsLow == after.channels[1].stepsLow);
    assert(session.submit("stop()") == Reply::Stopped);
    assert(std::string(session.grooveList().rows[0]) == "groove1 techno rolling 91");
    assert(session.submit("groove2 del; pad1 triangle groove2") == Reply::GrooveUnavailable);
    assert(std::string(session.grooveList().rows[1]) == "groove2 garage straight 19");
    assert(session.submit("groove1 del") == Reply::Updated);
    assert(std::string(session.grooveList().rows[0]) == "groove1 house straight 0");

    Terminal legacy(rate), numbered(rate);
    assert(legacy.submit("groove(house,variation=rolling,seed=42) && kick(groove,808) && bass(groove,303)") == Reply::Started);
    assert(numbered.submit("groove1 set house rolling seed 42; kick1 808 groove1; bass1 303 groove1") == Reply::Started);
    for (unsigned i = 0; i < rate; ++i) assert(legacy.sample() == numbered.sample());

    Terminal full(rate);
    assert(full.submit("pad1 pulse groove1; pad2 pulse groove1; pad3 pulse groove1; pad4 pulse groove1; "
                       "pad5 pulse groove1; pad6 pulse groove1; pad7 pulse groove1; pad8 pulse groove1") == Reply::Started);
    assert(full.submit("groove1 set house rolling seed 42; pad1 level 30; pad2 level 30; pad3 level 30; "
                       "pad4 level 30; pad5 level 30; pad6 level 30; pad7 level 30") == Reply::QueuedBar);
    assert(full.submit("groove2 set techno broken") == Reply::QueueFull);
}

void fullLoadSession() {
    // Exercise the Cardputer checklist without making hardware timing assumptions.
    Terminal engine(rate);
    assert(engine.submit("vol 30") == Reply::Updated);
    assert(engine.submit("clip soft") == Reply::Updated);
    assert(engine.submit("tempo 240") == Reply::Updated);
    for (unsigned id = 1; id <= 8; ++id) {
        const auto command = "pad" + std::to_string(id) + " pulse house2";
        assert(engine.submit(command.c_str()) == (id == 1 ? Reply::Started : Reply::QueuedBar));
    }
    assert(engine.submit("drone1 additive cosmic1 voices 6 space 100 bloom 100 journey 1") == Reply::DroneStarted);
    assert(engine.submit("drone2 additive cosmic2 voices 6 space 100 bloom 100 journey 1") == Reply::DroneStarted);
    assert(render(engine, 2 * rate) > 0.01f);
    const auto mixer = engine.mixerStatus();
    assert(mixer.masterLevel == 30 && engine.status().softClip && engine.status().bpm == 240);
    for (unsigned i = 0; i < 8; ++i) {
        const auto& channel = mixer.channels[i];
        assert(channel.trackId == i + 1 && channel.peak > 0);
        assert(std::string(seed::instrumentName(channel.instrument)) == "pad");
        assert(std::string(seed::soundName(channel.sound)) == "pulse");
    }
    assert(engine.droneStatus().voices == 6 && engine.droneStatus(true).voices == 6);
    assert(engine.submit("drone1 mutate 35") == Reply::Updated);
    assert(engine.submit("drone2 mutate 35") == Reply::Updated);
    assert(engine.submit("analyze") == Reply::Analyzing);
    assert(engine.submit("drone2 additive cosmic2 voices 6 space 100 bloom 100 journey 1 key detected")
           == Reply::DroneListening);
    assert(engine.droneWaiting() && engine.droneStatus(true).active);
    assert(render(engine, 4 * rate) > 0.01f);
    assert(!engine.droneWaiting() && engine.droneStatus(true).active && engine.droneStatus().active);
    assert(engine.submit("analyze") == Reply::Analyzing);
    assert(render(engine, rate) > 0.01f && engine.keyStatus().listening);
    assert(engine.submit("pause") == Reply::Paused);
    assert(render(engine, 256) == 0);
    assert(engine.submit("play") == Reply::Resumed);
    assert(render(engine, rate) > 0.01f);
    assert(engine.submit("stop") == Reply::Stopped);
    assert(render(engine, 256) == 0);
}

void audibleControls() {
    // An 808 step lock glides to a second pitch. A previous 303 global
    // setting alone must leave that same 808 phrase unchanged.
    for (unsigned hz : {22050u, 44100u, 48000u}) {
        Terminal base(hz), legacy(hz), locked(hz);
        for (auto* engine : {&base,&legacy,&locked}) {
            engine->submit("tempo(140);bass(sound=808,steps=(1,2),notes=(33,45))");
            assert(engine->submit("bass1 decay 96") == Reply::Updated);
        }
        assert(legacy.submit("bass1 slide 96") == Reply::Updated);
        assert(locked.submit("lock 1 2 slide 96") == Reply::Updated);
        double energy = 0;
        for (unsigned i=0; i<hz/4; ++i) {
            const float sample = base.sample();
            assert(legacy.sample()==sample);
            const float diff = locked.sample()-sample;
            if (i < hz/10) assert(diff == 0);
            energy += static_cast<double>(diff) * diff;
        }
        assert(std::isfinite(energy) && energy > 0.01);
    }

    // Compare the actual PCM with a synchronized, unedited mix. The two-second
    // window includes the interval jumps that exercise the glide on the 303.
    for (unsigned hz : {22050u, 44100u, 48000u}) {
        for (const char* command : {"bass1 tune 52", "bass1 attack 14", "bass1 decay 75", "bass1 tone 30",
                                    "bass1 cutoff 25", "bass1 drive 70", "bass1 tremolo 64", "bass1 send 94",
                                    "bass1 resonance 95", "bass1 accent 10", "bass1 slide 1", "bass1 sound 808",
                                    "kick1 sound sub", "kick1 step 3"}) {
            Terminal original(hz), edited(hz);
            assert(original.submit("preset acid") == Reply::PresetStarted);
            assert(edited.submit("preset acid") == Reply::PresetStarted);
            assert(edited.submit(command) == Reply::Updated);
            double energy = 0;
            for (unsigned i = 0; i < 2 * hz; ++i) {
                const float delta = original.sample() - edited.sample();
                energy += static_cast<double>(delta) * delta;
            }
            assert(std::isfinite(energy) && energy > 0.00001);
        }
    }
}

void studioSessions() {
    Terminal engine(rate);
    seed::Session slot;
    seed::Hotkeys keys, recalled;
    assert(std::string(keys.configure("bind fn + kick1 mute")) == "Hotkey saved");
    assert(engine.submit("preset acid") == Reply::PresetStarted);
    assert(engine.status().chordCount == 4 && engine.status().chord == 22);
    assert(engine.status().bpm == 136 && engine.status().softClip);
    assert(engine.controls(4).synth.accent == 85 && engine.controls(4).synth.slide == 64);
    assert(engine.submit("preset bad") == Reply::PresetArguments && engine.status().running);
    assert(engine.submit("chords am b c d e f g a b") == Reply::ChordArguments);
    assert(engine.submit("chords am f c g") == Reply::QueuedBar);
    slot.packKeys(keys);
    assert(!slot.save(engine));
    assert(render(engine, 2 * rate) > 0.1f);
    assert(engine.status().chordIndex == 0 && !engine.status().queued);
    render(engine, 2 * rate);
    assert(engine.status().chordIndex == 1 && engine.status().chord == 6);
    const unsigned steps = engine.mixerStatus().channels[3].stepsLow ^ 2;
    for (auto command : {"bass1 step 2", "bass1 solo", "bass1 resonance 83", "bass1 tune 69",
                         "bass1 level 74", "bass1 cutoff 50", "bass1 tone 45", "bass1 decay 60",
                         "bass1 attack 12", "bass1 send 31", "bass1 sound 808", "bass1 sound 303",
                         "kick1 mute", "send_master(delay=70,feedback=50,level=80)", "vol 46"}) {
        assert(engine.submit(command) == Reply::Updated);
    }
    assert(engine.mixerStatus().channels[3].stepsLow == steps);
    assert(engine.submit("bass1 step 17") == Reply::LayerArguments);
    assert(render(engine, 2 * rate) > 0.01f);
    assert(slot.save(engine));
    const auto length = slot.size;
    assert(engine.submit("preset house") == Reply::PresetStarted);
    assert(engine.status().bpm == 124 && engine.mixerStatus().channels[5].instrument);
    assert(render(engine, rate) > 0.1f);
    slot.bytes[40] ^= 1;
    assert(!slot.load(engine) && engine.status().bpm == 124 && engine.status().running);
    slot.bytes[40] ^= 1;
    --slot.size;
    assert(!slot.load(engine) && engine.status().bpm == 124);
    slot.size = length;
    assert(slot.load(engine) && slot.restoreKeys(recalled));
    assert(std::string(recalled.match(seed::Hotkeys::Function, '=').command) == "kick1 mute");
    assert(!engine.status().running && render(engine, 256) == 0);
    assert(engine.status().bpm == 136 && engine.chordAt(1) == 6);
    const auto mixer = engine.mixerStatus();
    assert(mixer.delayMs == 70 && mixer.feedback == 50 && mixer.sendLevel == 80);
    assert(mixer.masterLevel == 46 && mixer.channels[0].performanceTarget == 0);
    assert(mixer.channels[3].level == 74 && mixer.channels[3].send == 31);
    assert(mixer.channels[3].stepsLow == steps && engine.controls(4).cutoff == 50);
    const auto synth = engine.controls(4).synth;
    assert(synth.solo && synth.resonance == 83 && synth.tune == 69 && synth.attack == 12);
    assert(synth.tone == 45 && synth.decay == 60);
    assert(engine.submit("play") == Reply::Resumed);
    assert(engine.status().bar == 1 && engine.status().chord == 22);
    assert(render(engine, rate) > 0.01f);
    assert(engine.submit("bass1 mute") == Reply::Updated);
    render(engine, 2 * rate);
    assert(render(engine, rate / 2) < 0.001f);
    assert(engine.submit("bass1 unsolo") == Reply::Updated);
    assert(render(engine, rate) > 0.01f);

    assert(engine.submit("preset dusk") == Reply::PresetStarted);
    assert(engine.status().bpm == 92 && engine.mixerStatus().channels[2].instrument);
    assert(engine.droneStatus().active && render(engine, rate) > 0.01f);
    assert(engine.submit("drone1 save 2") == Reply::Updated);
    slot.packKeys(keys);
    assert(slot.save(engine));
    assert(engine.submit("preset empty") == Reply::SessionReset && !engine.status().running);
    assert(!engine.mixerStatus().channels[0].instrument && engine.status().chordCount == 0);
    assert(slot.load(engine));
    assert(engine.submit("play") == Reply::Resumed && engine.droneStatus().active);
    assert(engine.submit("drone1 load 2") == Reply::DroneStarted);
}

void liveEditsWithPendingArrangement() {
    Terminal live(rate);
    assert(live.submit("preset acid") == Reply::PresetStarted);
    for (unsigned bpm = 141; bpm <= 148; ++bpm) {
        const auto command = std::string("tempo ") + std::to_string(bpm);
        assert(live.submit(command.c_str()) == Reply::QueuedBar);
    }
    assert(live.submit("kick1 level 23") == Reply::Updated);
    assert(live.submit("kick1 mute") == Reply::Updated);
    assert(live.submit("bass1 cutoff 19") == Reply::Updated);
    assert(live.mixerStatus().channels[0].level == 23);
    assert(live.mixerStatus().channels[0].performanceTarget == 0);
    assert(live.controls(4).cutoff == 19);
    assert(live.status().queued && live.status().bpm == 136);
    assert(live.submit("tempo 151") == Reply::QueueFull);
    assert(live.submit("kick1 level 45; tempo 151") == Reply::QueueFull);
    assert(live.mixerStatus().channels[0].level == 23);
    seed::Hotkeys keys;
    assert(std::string(keys.configure("bind fn 4 kick1 level up 5")) == "Hotkey saved");
    const auto fader = keys.match(seed::Hotkeys::Function | seed::Hotkeys::Control, '4');
    assert(fader.execute && fader.command);
    assert(live.submit(fader.command) == Reply::Updated);
    assert(live.mixerStatus().channels[0].level == 28);
    assert(live.submit("kick1 level down 40") == Reply::Updated);
    assert(live.mixerStatus().channels[0].level == 0);
    assert(live.submit("kick1 level up 101") == Reply::LayerArguments);
    assert(live.submit("kick1 level down 0") == Reply::LayerArguments);
    assert(live.submit("kick1 send 90") == Reply::Updated);
    assert(live.submit("kick1 send up 15") == Reply::Updated);
    assert(live.mixerStatus().channels[0].send == 100);
    assert(live.submit("bass1 cutoff down 5") == Reply::Updated);
    assert(live.controls(4).cutoff == 14 && live.status().queued);
    assert(live.submit("kick1 level 45") == Reply::Updated);
    assert(render(live, 3 * rate) > 0.01f);
    assert(!live.status().queued && live.status().bpm == 148);

    Terminal edited(rate), reference(rate);
    for (auto* engine : {&edited, &reference}) {
        assert(engine->submit("groove1 set techno rolling seed 42; percussion1 808 groove1") == Reply::Started);
        assert(engine->mixerStatus().channels[0].cycle == 12);
        assert(engine->submit("percussion1 808 house1") == Reply::QueuedBar);
    }
    assert(edited.submit("percussion1 step 15") == Reply::QueuedBar);
    assert(edited.mixerStatus().channels[0].cycle == 12);
    render(edited, 3 * rate);
    render(reference, 3 * rate);
    const auto changed = edited.mixerStatus().channels[0];
    const auto normal = reference.mixerStatus().channels[0];
    assert(changed.cycle == 16 && !edited.status().queued);
    assert(changed.stepsLow == (normal.stepsLow ^ (1u << 14)));
    std::puts("Live edits: full structural queue leaves mixer responsive; step edits follow a pending pattern.");
}

void liveStepsWithPendingBeat() {
    Terminal effects(rate);
    assert(effects.submit("kick(steps=(1,3))") == Reply::Started);
    for (unsigned i = 0; i < 8; ++i)
        assert(effects.submit("kick.cutoff(10-40,1s)") == Reply::Queued);
    const auto original = effects.mixerStatus().channels[0].stepsLow;
    const auto applied = effects.submit("kick1 step 2");
    if (applied != Reply::Updated) std::fprintf(stderr, "Step with eight queued sweeps: %s\n", seed::message(applied));
    assert(applied == Reply::Updated);
    assert(effects.mixerStatus().channels[0].stepsLow == (original ^ 2));
    assert(effects.submit("kick1 step 17") == Reply::LayerArguments);
    assert(effects.submit("kick1 step 3; kick.cutoff(20-50,1s)") == Reply::QueueFull);
    render(effects, rate);
    assert(!effects.status().queued && effects.mixerStatus().channels[0].stepsLow == (original ^ 2));

    Terminal edited(rate), reference(rate);
    for (auto* t : {&edited, &reference}) {
        assert(t->submit("kick(steps=(1,3))") == Reply::Started);
        assert(t->submit("kick(techno,140,sub)") == Reply::Queued);
    }
    const auto deferred = edited.submit("kick1 step 2");
    if (deferred != Reply::Queued) std::fprintf(stderr, "Step with a queued legacy pattern: %s\n", seed::message(deferred));
    assert(deferred == Reply::Queued);
    assert(edited.mixerStatus().channels[0].stepsLow == original);
    render(edited, rate);
    render(reference, rate);
    assert((edited.mixerStatus().channels[0].stepsLow ^ reference.mixerStatus().channels[0].stepsLow) == 2);
    assert(!edited.status().queued && edited.status().bpm == 140);
    std::puts("Live steps: effect-only queues do not block edits; legacy pattern changes keep them on the incoming beat.");
}

void oneLiveUndo() {
    Terminal actual(rate), reference(rate);
    for (auto* t : {&actual, &reference}) {
        assert(t->submit("preset acid") == Reply::PresetStarted);
        assert(t->submit("tempo 140") == Reply::QueuedBar);
    }
    assert(actual.submit("undo") == Reply::NoLiveEdit);
    assert(actual.submit("kick1 level down 19") == Reply::Updated);
    assert(actual.mixerStatus().channels[0].level == 81);
    assert(actual.submit("mix") == Reply::Tracks);
    assert(actual.submit("undo nonsense") == Reply::Syntax);
    assert(actual.submit("undo") == Reply::LiveEditUndone);
    assert(actual.mixerStatus().channels[0].level == 100);
    assert(actual.submit("undo") == Reply::NoLiveEdit);
    assert(actual.submit("bass1 send up 20") == Reply::Updated);
    assert(actual.submit("undo") == Reply::LiveEditUndone);
    assert(actual.mixerStatus().channels[3].send == 18);
    const auto cutoff = actual.controls(4).cutoff;
    assert(actual.submit("bass1 cutoff down 11") == Reply::Updated);
    assert(actual.submit("undo") == Reply::LiveEditUndone);
    assert(actual.controls(4).cutoff == cutoff);
    for (unsigned i = 0; i < 3 * rate; ++i) assert(actual.sample() == reference.sample());
    assert(actual.status().bpm == 140 && !actual.status().queued);

    assert(actual.submit("kick1 level 65") == Reply::Updated);
    assert(actual.submit("tempo 145") == Reply::QueuedBar);
    render(actual, 3 * rate);
    assert(actual.submit("undo") == Reply::NoLiveEdit);
    assert(actual.mixerStatus().channels[0].level == 65);

    Terminal linked(rate);
    assert(linked.submit("groove1 set techno rolling seed 42; percussion1 808 groove1") == Reply::Started);
    const auto original = linked.mixerStatus().channels[0];
    assert(linked.submit("percussion1 step 5") == Reply::Updated);
    assert(linked.mixerStatus().channels[0].stepsLow == (original.stepsLow ^ 16));
    assert(linked.submit("percussion1 step 64") == Reply::LayerArguments);
    assert(linked.submit("undo") == Reply::LiveEditUndone);
    const auto restored = linked.mixerStatus().channels[0];
    assert(restored.stepsLow == original.stepsLow && restored.pattern == original.pattern);
    assert(linked.submit("percussion1 step 6") == Reply::Updated);
    assert(linked.submit("stop") == Reply::Stopped);
    assert(linked.submit("undo") == Reply::NoLiveEdit);
    assert(linked.submit("preset acid") == Reply::PresetStarted);
    assert(linked.submit("kick1 level 55") == Reply::Updated);
    assert(linked.submit("preset empty") == Reply::SessionReset);
    assert(linked.submit("undo") == Reply::NoLiveEdit);

    char complete[seed::lineCapacity] = "und";
    assert(seed::completeCommand(complete) && std::string(complete) == "undo ");
    seed::Hotkeys keys;
    assert(std::string(keys.configure("bind fn 6 undo")) == "Hotkey saved");
    const auto bound = keys.match(seed::Hotkeys::Function | seed::Hotkeys::Control, '6');
    assert(bound.execute && bound.command && std::string(bound.command) == "undo");
    std::puts("Undo: live mixer settings and linked rhythm restored without rewinding, including hotkey and queue barriers.");
}

void rejectedSessionKeepsLiveGroove() {
    Terminal candidate(rate), untouched(rate), saved(rate);
    seed::Session good;
    seed::Hotkeys keys;
    assert(saved.submit("preset acid") == Reply::PresetStarted);
    assert(saved.submit("lock 4 3 cutoff 24") == Reply::Updated);
    good.packKeys(keys);
    assert(good.save(saved));

    auto badChecksum = good;
    badChecksum.bytes[badChecksum.size - 1] ^= 1;
    auto truncated = good;
    --truncated.size;
    auto invalidLock = good;
    // The sole v2 lock's cutoff value immediately precedes the checksum.
    const unsigned end = invalidLock.size - 4;
    assert(invalidLock.bytes[end - 1] == 24);
    invalidLock.bytes[end - 1] = 255;
    // Require validation to reject the semantic error even with a valid checksum.
    uint32_t hash = 2166136261u;
    for (unsigned i = 0; i < end; ++i) hash = (hash ^ invalidLock.bytes[i]) * 16777619u;
    for (unsigned i = 0; i < 4; ++i) invalidLock.bytes[end + i] = hash >> (i * 8);

    for (auto* engine : {&candidate, &untouched}) {
        assert(engine->submit("preset acid") == Reply::PresetStarted);
        assert(engine->submit("chords am f c g") == Reply::QueuedBar);
    }
    auto compare = [&](unsigned frames) {
        float peak = 0;
        for (unsigned i = 0; i < frames; ++i) {
            const auto sample = candidate.sample();
            assert(sample == untouched.sample());
            if (std::abs(sample) > peak) peak = std::abs(sample);
        }
        assert(peak > 0.01f);
    };
    compare(512);
    for (auto* damaged : {&badChecksum, &truncated, &invalidLock}) {
        assert(!damaged->load(candidate));
        assert(candidate.status().running && candidate.status().queued);
    }
    compare(3 * rate);  // Cross the bar boundary, including queued chord changes.
    assert(!candidate.status().queued && candidate.status().chordCount == 4);
    assert(candidate.status().bar == untouched.status().bar);

    assert(good.load(candidate) && good.load(untouched));
    assert(!candidate.status().running && render(candidate, 256) == 0);
    assert(candidate.submit("play") == Reply::Resumed);
    assert(untouched.submit("play") == Reply::Resumed);
    compare(rate);
    std::puts("Session recovery: three rejected loads left live PCM and queued chords unchanged; valid load resumed.");
}

void performanceStudio() {
    Terminal drums(rate);
    assert(drums.submit("tempo 120; kick1 909 house2") == Reply::Started);
    assert(std::string(seed::soundName(drums.mixerStatus().channels[0].sound)) == "909");
    assert(drums.submit("stop") == Reply::Stopped);
    assert(drums.submit("hit 1 1 chance 0") == Reply::Updated);
    assert(drums.submit("hit 1 5 shift -25") == Reply::Updated);
    assert(drums.submit("hit 1 5 shift -50") == Reply::StudioArguments);
    assert(drums.submit("hit 1 5 chance 101") == Reply::StudioArguments);
    assert(drums.submit("hit 1 17 velocity 10") == Reply::StudioArguments);
    assert(drums.submit("lock 1 5 cutoff 30") == Reply::Updated);
    assert(drums.submit("lock 1 5 cutoff 45") == Reply::Updated);
    assert(drums.studio().count == 1 && drums.studio().locks[0].value == 45);
    assert(drums.submit("play") == Reply::Resumed);
    assert(render(drums, rate * 45 / 100) == 0 && drums.status().hits == 0);
    assert(render(drums, rate * 4 / 100) > 0.01f && drums.status().hits == 1);
    assert(drums.submit("lock 1 5 cutoff off") == Reply::Updated && !drums.studio().count);
    assert(drums.submit("hit 1 5 clear") == Reply::Updated && !drums.studio().lanes[0].steps[4].edited());

    Terminal mix(48000);
    assert(mix.submit("preset acid") == Reply::PresetStarted);
    assert(mix.submit("bus sync 5") == Reply::StudioArguments);
    assert(mix.submit("patch 4 osc 8") == Reply::StudioArguments);
    assert(mix.submit("hit 4 3 note g1") == Reply::Updated);
    uint8_t grid[192];
    mix.piano(4, grid);
    assert(grid[6] == 31 && grid[7] == 128);
    for (auto line : {"hit 4 3 velocity 65", "hit 4 3 gate 80", "hit 4 3 chance 90", "hit 4 3 shift 12",
                      "lock 4 3 resonance 79", "lock 4 3 osc 5", "bus swing 15", "bus sync 2", "bus verb 50",
                      "bus distort 27", "bus limit 46", "bus flanger 45", "bus chorus 70",
                      "patch 4 osc 2", "patch 4 second 2", "patch 4 detune 60", "patch 4 blend 30",
                      "patch 4 sustain 45", "patch 4 release 25", "patch 4 mode 3", "patch 4 env 44",
                      "patch 4 depth 42", "patch 4 target 1", "patch 4 width 30", "patch 4 fm 10",
                      "patch 4 low 60", "patch 4 mid 70", "patch 4 high 25", "patch 4 comp 20",
                      "patch 4 duck 65", "patch 4 pan 80", "patch 4 punch 12"})
        assert(mix.submit(line) == Reply::Updated);
    float spread = 0;
    for (unsigned i = 0; i < 96000; ++i) {
        const auto sample = mix.sample();
        assert(std::abs(sample) + std::abs(mix.side()) <= 0.7701f);
        spread += std::abs(mix.side());
    }
    assert(spread > 1);
    seed::Hotkeys keys;
    seed::Session slot;
    slot.packKeys(keys);
    assert(slot.save(mix));
    assert(mix.submit("preset empty") == Reply::SessionReset);
    assert(slot.load(mix));
    const auto& studio = mix.studio();
    assert(studio.count == 2 && studio.bus[seed::Chorus] == 70);
    assert(studio.lanes[3].patch[seed::Detune] == 60);
    const auto& hit = studio.lanes[3].steps[2];
    assert(hit.note == 31 && hit.velocity == 65 && hit.gate == 80 && hit.chance == 90 && hit.shift == 62);
    for (unsigned n = 0; n < 126; ++n) {
        const auto line = "lock 1 " + std::to_string(n / 8 + 1) + " " + seed::parameterNames[12 + n % 8] + " 50";
        assert(mix.submit(line.c_str()) == Reply::Updated);
    }
    assert(mix.submit("lock 2 1 send 50") == Reply::LocksFull);
    assert(mix.submit("kick1 del") == Reply::Updated && mix.studio().count == 2);
    assert(mix.submit("bass1 del") == Reply::Updated && mix.studio().count == 0);
    assert(!mix.studio().lanes[3].steps[2].edited());
}

void liveEdits() {
    Terminal t(rate);
    assert(t.submit("drone1 additive cosmic1") == Reply::DroneStarted);
    assert(t.submit("pause") == Reply::Paused);
    assert(t.submit("kick1 808 techno4") == Reply::Updated);
    assert(t.submit("play") == Reply::Resumed);
    render(t, 2 * rate);
    assert(t.status().bar > 1 && t.pulse(0) > 0);

    // The second hit is scheduled early. Rewind before it reaches the speaker.
    t.submit("preset empty");
    assert(t.submit("tempo 120; kick1 808 house1") == Reply::Started);
    assert(t.submit("rhythm 1 16 2") == Reply::Updated);
    assert(t.submit("hit 1 2 shift -25") == Reply::Updated);
    render(t, 1450);
    assert(t.submit("kick1 stop") == Reply::Updated);
    render(t, 1500);
    assert(t.submit("kick1 play") == Reply::Updated);
    auto hits = t.status().hits;
    render(t, 1800);
    assert(t.status().hits == hits);
    render(t, 400);
    assert(t.status().hits == hits + 1);
}

void completion() {
    auto check = [](std::string input, std::string expected = "") {
        char line[seed::lineCapacity]{};
        input.copy(line, sizeof line - 1);
        assert(seed::completeCommand(line) == !expected.empty());
        assert(line == (expected.empty() ? input : expected));
    };
    check("bass1 cutoff d", "bass1 cutoff down ");
    check("kick1 mute; bass1 send u", "kick1 mute; bass1 send up ");
    check("aud", "audio ");
    check("audio re", "audio reset ");
    check("help aud", "help audio ");
    check("help dro", "help drone ");
    check("kick1 9", "kick1 909 ");
    check("kit house5", "kit house5 ");
    check("kick1 808 house1;  bass2 sound 3", "kick1 808 house1;  bass2 sound 303 ");
    check("tempo 128 && groove3 set psy", "tempo 128 && groove3 set psytrance ");
    check("groove1 set house rol", "groove1 set house rolling ");
    check("hit 3 12 vel", "hit 3 12 velocity ");
    check("lock 1 4 cut", "lock 1 4 cutoff ");
    check("patch 1 bl", "patch 1 blend ");
    check("bus fla", "bus flanger ");
    check("drone1 80");
    check("kick1 add");
    check("clap1 303");
    check("kick1 808 tech");
    check("bass1 303 cosmic1");
    check("drone1 additive house2");
    check("kick1 level groove2");
    check(std::string(seed::lineCapacity - 4, ' ') + "tem");
}

void audioStats() {
    seed::AudioStats stats;
    assert(!stats.mean());
    stats.record(false, 0, 0, true, 1000);
    stats.record(true, 0, 0, true, 2000);
    stats.observeDepth(2);
    stats.record(true, 1, 0, false, 5000);
    stats.record(true, 0, 0, true, 6000);
    assert(stats.blocks == 3 && stats.serviceTotal == 13000 && stats.serviceMax == 6000);
    assert(stats.queueUnderruns == 1 && stats.rejectedBlocks == 1);
    stats.observeDepth(2);
    stats.record(false, 1, 0, true, 10000);
    stats.record(true, 0, 0, true, 1000);
    assert(stats.queueUnderruns == 1 && stats.serviceMax == 6000);
    stats.observeDepth(2);
    stats.record(true, 0, 0, true, 1000);
    assert(stats.queueUnderruns == 2);
    assert(stats.emptyBlocks == 3 && stats.lateBlocks == 0);
    assert(stats.mean() == 3000 && !stats.overGoal);

    seed::AudioStats timed;
    for (unsigned i=0; i<99; ++i) timed.record(true,1,1,true,2010,0,10,1700,200,300);
    timed.record(true,1,1,true,20000,15,20,19000,400,0);
    assert(timed.p99() == 2500 && timed.peakScene == 15 && timed.commandTime == 1010);
    assert(timed.renderTime == 187300 && timed.snapshotTime == 20200 && timed.waitTime == 29700);
    seed::AudioStats margin;
    margin.record(true, 1, 1, true, seed::audioGoalMicros - 1);
    margin.record(true, 1, 1, true, seed::audioGoalMicros);
    margin.record(true, 1, 1, true, seed::audioBlockMicros);
    assert(margin.overGoal == 2 && !margin.lateBlocks);
    margin = {};
    assert(!margin.overGoal && !margin.blocks);

    // A slow producer can miss the budget without ever filling both slots.
    seed::AudioStats slow;
    slow.record(true, 0, 0, true, seed::audioBlockMicros);
    slow.record(true, 1, 0, true, seed::audioBlockMicros + 1);
    slow.record(true, 0, 0, true, seed::audioBlockMicros + 2);
    assert(!slow.everPrimed && !slow.queueUnderruns);
    assert(slow.emptyBlocks == 2 && slow.lateBlocks == 2);
    assert(slow.mean() == seed::audioBlockMicros + 1);
    slow.record(false, 0, 0, true, 50000);
    assert(slow.blocks == 3 && slow.emptyBlocks == 2 && slow.lateBlocks == 2);
}

void liveGestureLoop() {
    // 9600 Hz at 240 BPM makes each sixteenth exactly 600 sample frames.
    constexpr unsigned samplesPerStep = 600, bar = 16 * samplesPerStep;
    Terminal t(9600);
    auto level = [&]() { return t.mixerStatus().channels[0].level; };
    auto send = [&]() { return t.mixerStatus().channels[0].send; };
    auto cutoff = [&]() { return t.controls(1).cutoff; };
    assert(t.submit("gesture bass1 rec 1") == Reply::TrackRequired);
    assert(t.submit("tempo 240; bass1 303 house1; kick1 808 house1") == Reply::Started);
    assert(t.submit("bass1 level 45") == Reply::Updated);
    assert(t.submit("bass1 send 15") == Reply::Updated);
    assert(t.submit("bass1 cutoff 55") == Reply::Updated);
    assert(t.submit("gesture bass1 rec 0") == Reply::GestureArguments);
    assert(t.submit("gesture bass1 rec 5") == Reply::GestureArguments);
    assert(t.submit("gesture bass1rec 1") == Reply::GestureArguments);
    assert(t.submit("gesture bass1 rec 1") == Reply::GestureArmed);
    assert(t.submit("gesture bass1 clear play") == Reply::GestureArguments);
    assert(t.submit("gesture bass1") == Reply::GestureArmed);
    render(t, bar + 1);
    assert(t.submit("gesture bass1") == Reply::GestureRecording);
    render(t, 2 * samplesPerStep);
    for (unsigned i = 0; i < 8; ++i) assert(t.submit("tempo 240") == Reply::QueuedBar);
    assert(t.submit("bass1 level up 10") == Reply::Updated);
    assert(t.submit("bass1 level 70") == Reply::Updated);
    assert(t.submit("bass1 level 77") == Reply::Updated);
    assert(t.submit("undo") == Reply::LiveEditUndone);
    assert(t.submit("bass1 cutoff down 20") == Reply::Updated);
    assert(t.submit("bass1 send up 20") == Reply::Updated);
    assert(level() == 70 && cutoff() == 35 && send() == 35);
    assert(t.submit("pause") == Reply::Paused);
    assert(render(t, bar) == 0);
    assert(t.submit("bass1 level 90") == Reply::Updated);
    assert(t.submit("play") == Reply::Resumed);
    render(t, bar - 2 * samplesPerStep);
    assert(t.submit("gesture bass1") == Reply::GestureReady);
    assert(level() == 90);
    assert(t.submit("gesture bass1 play") == Reply::GestureQueued);
    render(t, bar);
    assert(t.submit("gesture bass1") == Reply::GesturePlaying);
    assert(level() == 45 && cutoff() == 55 && send() == 15);
    render(t, 2 * samplesPerStep - 1);
    assert(level() == 45 && cutoff() == 55 && send() == 15);
    render(t, 1);
    assert(level() == 70 && cutoff() == 35 && send() == 35);
    assert(t.submit("bass1 cutoff 80") == Reply::Updated);
    assert(t.submit("tempo 120") == Reply::QueuedBar);
    render(t, bar - 2 * samplesPerStep);
    assert(t.status().bpm == 120 && level() == 45 && cutoff() == 80 && send() == 15);
    render(t, 4 * samplesPerStep - 1);
    assert(level() == 45 && cutoff() == 80 && send() == 15);
    render(t, 1);
    assert(level() == 70 && cutoff() == 80 && send() == 35);
    assert(t.submit("gesture bass1 play") == Reply::GestureQueued);
    render(t, 2 * (bar - 2 * samplesPerStep));
    assert(level() == 45 && cutoff() == 55 && send() == 15);
    assert(t.submit("gesture bass1 off") == Reply::GestureReady);
    render(t, 4 * samplesPerStep);
    assert(level() == 45 && cutoff() == 55 && send() == 15);

    seed::Session slot;
    seed::Hotkeys keys;
    slot.packKeys(keys);
    assert(slot.save(t));
    auto invalid = slot;
    invalid.bytes[invalid.size - 1] ^= 1;
    assert(!invalid.load(t) && t.submit("gesture bass1") == Reply::GestureReady);
    assert(slot.load(t) && t.submit("gesture bass1") == Reply::GestureEmpty);
    assert(t.submit("play") == Reply::Resumed);
    assert(t.submit("gesture bass1 rec 1") == Reply::GestureArmed);
    render(t, 2 * bar + 1);
    assert(t.submit("bass1 send 36") == Reply::Updated);
    render(t, 2 * bar);
    assert(t.submit("gesture bass1") == Reply::GestureReady);
    assert(t.submit("bass1 del") == Reply::Queued);
    render(t, 2 * bar);
    assert(t.submit("bass1 303 house1") == Reply::QueuedBar);
    render(t, 2 * bar);
    assert(t.submit("gesture bass1") == Reply::GestureEmpty);
    std::puts("Gestures: capture, quantized loop, tempo, pause, override, recall and delete passed.");
}

int main() {
    parser();
    startupPrompt();
    clock();
    automation();
    instruments();
    pitchedEngines();
    padVoicings();
    numberedDroneScenes();
    sessionTransport();
    independentTracks();
    trackEffects();
    mixerAndGroove();
    numberedGrooves();
    fullLoadSession();
    studioSessions();
    rejectedSessionKeepsLiveGroove();
    liveEditsWithPendingArrangement();
    liveStepsWithPendingBeat();
    oneLiveUndo();
    liveGestureLoop();
    audibleControls();
    performanceStudio();
    liveEdits();
    completion();
    audioStats();
    performanceCues();
    dronesAndPads();
    liveKeyDetection();
    roomResponse();
    sineQuality();
    namedNotes();
    sessionHarmony();
    std::puts("Terminal: parser, audio, grooves, harmony, mixer, performance cues, drone sessions, and hotkeys passed.");
}
