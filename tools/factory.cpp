// Build editable session records on the host. The board reads them directly
// from flash, without parsing dozens of text commands on the audio thread.
#include "../firmware/src/session.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace {
using std::string;
using std::to_string;
struct Pair {
    const char *name, *a, *b;
    unsigned bpm, bars;
};

struct Mix {
    seed::Terminal engine{22050};
    void run(const string& line, seed::Reply expected = seed::Reply::Updated) {
        auto reply = engine.submit(line.c_str());
        if (reply != expected) {
            std::fprintf(stderr, "%s -> %s\n", line.c_str(), seed::message(reply));
            std::exit(1);
        }
    }
    void edits(std::initializer_list<string> commands) {
        for (auto& line : commands) run(line);
    }
    void tempo(unsigned bpm) { run("tempo(" + to_string(bpm) + ")"); }
    void add(string role, string steps, unsigned level, unsigned cycle = 16,
             string options = "", std::initializer_list<string> settings = {}) {
        const bool kick = role == "kick";
        run(role + "(steps=(" + steps + "),cycle=" + to_string(cycle) +
            (options.empty() ? "" : "," + options) + ")", kick ? seed::Reply::Started : seed::Reply::Updated);
        if (kick) run("stop", seed::Reply::Stopped);
        run(role + "1 level " + to_string(level));
        for (auto& s : settings) run(role + "1 " + s);
    }
    seed::Session save() {
        seed::Session session;
        seed::Hotkeys keys;
        session.packKeys(keys);
        if (!session.save(engine)) std::abort();
        return session;
    }
};

// One hex digit per sixteenth, starting at zero.
std::vector<int> positions(const string& pattern) {
    std::vector<int> result;
    for (char c : pattern) result.push_back(c <= '9' ? c - '0' + 1 : c - 'a' + 11);
    return result;
}
string list(const std::vector<int>& values) {
    string result;
    for (auto v : values) result += (result.empty() ? "" : ",") + to_string(v);
    return result;
}
string steps(const string& pattern) { return list(positions(pattern)); }

constexpr Pair genres[] = {
    {"Trance / Uplifting", "Offbeat bass", "Rolling bass", 138, 2},
    {"Trance / Progressive", "Soft chords", "Opening filter", 130, 2},
    {"Trance / Vocal", "Vowel phrase", "Vocal chops", 134, 2},
    {"Tech House / Minimal", "Short bass", "Extra clicks", 126, 2},
    {"Tech House / Latin", "Congas", "Clave", 127, 2},
    {"Tech House / Peak Time", "Heavy bass and clap", "Snare fill", 130, 2},
    {"House / Classic", "Straight beat", "Late hats", 125, 2},
    {"House / Deep", "Long chords", "Short chords", 119, 2},
    {"House / Funky", "Simple bass", "Octave bass", 123, 2},
    {"Techno / Detroit", "Space chords", "Syncopated chords", 132, 2},
    {"Techno / Hypnotic", "Short loop", "Slow modulation", 134, 3},
    {"Techno / Schranz", "Distorted kick", "Extra accents", 150, 3},
    {"Psytrance / Progressive", "Spaced bass", "Galloping bass", 136, 2},
    {"Psytrance / Full-on", "Continuous bass", "Lead response", 145, 2},
    {"Psytrance / Darkpsy", "Dark textures", "Triplet effects", 154, 2},
    {"Acid / Acid House", "Simple 303", "Slide", 124, 2},
    {"Acid / Acid Techno", "Distorted 303", "Opening filter", 138, 2},
    {"Acid / Acid Breaks", "Broken drums", "Ghost notes", 132, 2},
    {"Detroit Rap / Street", "Dark piano", "Late bass", 96, 2},
    {"Detroit Rap / Bounce", "Bounce", "Double clap", 98, 2},
    {"Detroit Rap / Melodic", "Piano melody", "Bell response", 101, 2},
    {"Boom Bap / Classic", "Kick and snare", "Swing", 92, 2},
    {"Boom Bap / Jazz", "Piano chords", "Walking bass", 88, 2},
    {"Boom Bap / Lo-fi", "Hiss and low-pass", "Late drums", 82, 2},
    {"Trap / Atlanta", "808 and straight hats", "Hat bursts", 140, 2},
    {"Trap / Melodic", "Melody and 808", "808 slide", 136, 2},
    {"Trap / Dark", "Dark bells", "Space before 808", 142, 2},
    {"UK Underground / UK Garage", "Two-step", "Deeper swing", 132, 2},
    {"UK Underground / Drum & Bass", "Long bass", "Gated bass", 172, 2},
    {"UK Underground / Dubstep", "Deep sub", "Wobble", 140, 2},
};

void genre(Mix& m, unsigned index, bool b) {
    const unsigned family = index / 3;
    const bool rap = family >= 6 && family <= 8;
    const bool fast = family == 0 || (family >= 3 && family <= 5);
    const bool snare = family >= 7;
    int root = 33, gate = rap ? 95 : 74, swing = 0, filter = 49, drive = rap ? 12 : 21;
    int duck = rap ? 12 : 42, slide = 0, leadLevel = 44, space = 12, percTone = 50;
    int rise = 0, chorus = 0, distort = 0, fm = 0, bassCycle = 16, leadCycle = 16, percCycle = 16;
    string kick = "048c", hat = "13579bdf", perc = rap ? "7f" : "37bf", open = rap ? "6e" : "26ae";
    string bass = "2367abe", lead = "369e", padSteps = "0", back = family == 8 ? "8" : "4c";
    bool pad = false, soft = false, vocal = false, chop = false, click = false, conga = false, clave = false;
    bool fill = false, shortPad = false, octaves = false, evolve = false, accents = false, triplets = false;
    bool acid = false, ghost = false, piano = false, lateBass = false, flam = false, reply = false;
    bool walk = false, dust = false, lateDrums = false, glide = false, bell = false, sustain = false;
    bool cut = false, wobble = false;
    switch (index) {
    case 0: // Uplifting
        root = 38; bass = "26ae"; lead = "02578ace"; space = 38; pad = true;
        if (b) { bass = "1235679abdef"; }
        break;
    case 1: // Progressive
        pad = true; padSteps = "048c"; soft = true; space = 34;
        if (b) { rise = 8; }
        break;
    case 2: // Vocal
        lead = "047a"; vocal = true; space = 30; root = 31;
        if (b) { lead = "024678abef"; chop = true; }
        break;
    case 3: // Minimal
        bass = "37ad"; lead = "6e"; gate = 33; filter = 39;
        if (b) { perc = "13579bdf"; click = true; }
        break;
    case 4: // Latin
        root = 38; bass = "036aef"; perc = "03679acf"; conga = true; swing = 10;
        if (b) { clave = true; }
        break;
    case 5: // Peak Time
        root = 31; bass = "23679abe"; drive = 54; hat = "0123456789abcdef";
        if (b) { fill = true; }
        break;
    case 6: // Classic
        root = 38; bass = "26ae"; hat = "01345789bcdf"; pad = true;
        if (b) { swing = 21; }
        break;
    case 7: // Deep
        root = 34; bass = "0259ace"; pad = true; padSteps = "08"; soft = true; swing = 11;
        if (b) { shortPad = true; }
        break;
    case 8: // Funky
        root = 36; bass = "03679ad"; swing = 14; perc = "37aef";
        if (b) { octaves = true; }
        break;
    case 9: // Detroit
        root = 36; pad = true; padSteps = "048c"; space = 46; chorus = 36; shortPad = true;
        if (b) { padSteps = "136ad"; }
        break;
    case 10: // Hypnotic
        bass = "036"; bassCycle = 8; lead = "27"; leadCycle = 8; perc = "0"; percCycle = 12;
        if (b) { evolve = true; }
        break;
    case 11: // Schranz
        root = 28; bass = "1235679abdef"; perc = "0"; percCycle = 4; percTone = 23; hat = "0123456789abcdef"; drive = 62; distort = 18; duck = 60;
        if (b) { percCycle = 3; accents = true; }
        break;
    case 12: // Progressive
        root = 35; bass = "26ae"; duck = 53; gate = 58;
        if (b) { bass = "1235679abdef"; }
        break;
    case 13: // Full-on
        root = 31; bass = "0123456789abcdef"; lead = "269e"; leadLevel = 0; duck = 65; gate = 55; hat = "0123456789abcdef";
        if (b) { leadLevel = 63; }
        break;
    case 14: // Darkpsy
        root = 29; bass = "1235679abdef"; gate = 56; filter = 32; drive = 42; fm = 45; space = 37;
        if (b) { triplets = true; }
        break;
    case 15: // Acid House
        bass = "023679abe"; acid = true; filter = 48; swing = 14; gate = 100;
        if (b) { slide = 88; }
        break;
    case 16: // Acid Techno
        root = 31; bass = "123679abdf"; drive = 63; acid = true; filter = 38; hat = "0123456789abcdef";
        if (b) { rise = 4; }
        break;
    case 17: // Acid Breaks
        root = 38; kick = "036a"; bass = "0367acef"; acid = true; swing = 9;
        if (b) { ghost = true; }
        break;
    case 18: // Street
        root = 29; kick = "037ad"; bass = "037ad"; piano = true; lead = "26be"; filter = 25;
        if (b) { lateBass = true; }
        break;
    case 19: // Bounce
        root = 28; kick = "036a"; bass = "069e"; hat = "0268be";
        if (b) { flam = true; }
        break;
    case 20: // Melodic
        kick = "0358b"; bass = "058b"; piano = true; lead = "0369be";
        if (b) { reply = true; }
        break;
    case 21: // Classic
        kick = "068b"; bass = "068b"; hat = "01246789abce"; leadLevel = 25;
        if (b) { swing = 19; }
        break;
    case 22: // Jazz
        root = 38; kick = "0369"; bass = "08"; pad = true; piano = true; shortPad = true; padSteps = "069"; soft = true; swing = 16;
        if (b) { walk = true; bass = "048c"; }
        break;
    case 23: // Lo-fi
        root = 36; kick = "039"; bass = "039c"; soft = true; pad = true; dust = true; swing = 7; filter = 24;
        if (b) { lateDrums = true; }
        break;
    case 24: // Atlanta
        root = 29; kick = "036ae"; bass = "036ae"; hat = "02468ace";
        if (b) { hat = "024678abcdef"; }
        break;
    case 25: // Melodic
        kick = "058be"; bass = "0578bef"; lead = "0369ce"; soft = true; pad = true; gate = 100;
        if (b) { glide = true; }
        break;
    case 26: // Dark
        root = 28; kick = "03ad"; bass = "03ad"; lead = "259e"; bell = true; space = 38;
        if (b) { bass = "03bd"; }
        break;
    case 27: // UK Garage
        kick = "03a"; bass = "0369b"; hat = "2367abef"; swing = 7; open = "2ae"; soft = true;
        if (b) { swing = 26; }
        break;
    case 28: // Drum & Bass
        root = 31; kick = "0a"; bass = "08"; hat = "0123456789abcdef"; sustain = true; lead = "37a"; drive = 32;
        if (b) { cut = true; }
        break;
    case 29: // Dubstep
        root = 28; kick = "06a"; bass = "06a"; back = "8"; sustain = true; lead = "27be"; hat = "02468ace";
        if (b) { wobble = true; }
        break;
    }
    const string kit = rap || sustain ? "808" : "909";
    std::vector<int> notes{0,0,7,0,3,0,7,-2}, melody{0,7,10,3,7,12,10,7};
    if (walk) notes = {0,3,5,7};
    else if (sustain) notes = {0,0,3};
    else if (fast && !acid) notes = {0,0,0,0,0,0,7,0};
    for (unsigned i = 0; i < notes.size(); ++i) notes[i] += root + (octaves && i % 2 ? 12 : 0);
    for (auto& note : melody) note += root + (bell ? 36 : 24);
    m.tempo(genres[index].bpm);
    m.add("kick", steps(kick), rap ? 61 : 59, 16, "",
          {"sound " + kit, rap ? "decay 51" : "decay 38", "drive " + to_string(drive)});
    m.add(snare ? "snare" : "clap", steps(back), 55, 16, "", {"sound " + kit});
    m.add("closed_hat", steps(hat), soft ? 40 : 53, 16, "", {"sound " + kit, soft ? "decay 26" : "decay 38"});
    m.add("bass", steps(bass), rap ? 84 : 76, bassCycle,
          string(fast ? "sound=303" : "sound=808") + ",notes=(" + list(notes) + ")",
          {rap || sustain ? "decay 86" : "decay 36", "drive " + to_string(drive), acid ? "resonance 73" : "resonance 34",
           "cutoff " + to_string(filter), "slide " + to_string(slide)});
    m.add("lead", steps(lead), leadLevel, leadCycle, "notes=(" + list(melody) + ")",
          {"send 20", soft || piano || bell ? "decay 64" : "decay 31", soft ? "tone 35" : "tone 58"});
    const string trip = "01345789bcdf";
    m.add(fill || ghost ? "snare" : "percussion", steps(fill ? "cdef" : ghost ? "37be" : triplets ? trip : perc),
          ghost ? 25 : conga ? 64 : 47, percCycle, "", {"tune " + to_string(click ? 90 : percTone), click ? "decay 8" : "decay 36"});
    m.add("open_hat", steps(open), soft ? 27 : 39, 16, "", {"sound " + kit, "decay 36"});
    if (pad) m.add("pad", steps(padSteps), 59, 16, "", {"tone 43", "send 28"});
    if (reply) m.add("pad", "5,12,16", 70, 16, "notes=(76,79,83)", {"send 34"});
    m.edits({"bus limit 45", "patch 4 duck " + to_string(duck), rap ? "patch 4 release 19" : "patch 4 release 5",
             "patch 5 osc " + to_string(piano || bell ? 1 : fast && !soft ? 2 : 4), "patch 5 mode 1",
             "lead1 cutoff " + to_string(piano ? filter : soft ? 30 : 58), "patch 5 env 27",
             "patch 5 fm " + to_string(bell ? 68 : piano ? 13 : fm), "patch 3 pan 37", "patch 6 pan 62", "patch 7 pan 66",
             "bus sync 3", "bus verb " + to_string(space), "bus chorus " + to_string(chorus), "bus distort " + to_string(distort)});
    // Timbres stay editable. A sine supports the detuned pluck, while a
    // smooth FM modulator keeps bells and keys free of hard saw resets.
    m.run("patch 5 second 0");
    if (!vocal && !dust && !bell && !piano) {
        m.edits({fast ? "patch 5 blend 34" : "patch 5 blend 44", "patch 5 detune 59",
                 soft ? "lead1 attack 8" : "lead1 attack 2", "patch 5 release 21", "patch 5 sustain 23"});
        if (family == 1) m.edits({"patch 5 osc 2","lead1 cutoff 27","patch 5 env 34",
                                  "lead1 resonance 39","lead1 tone 37","lead1 send 28"});
    }
    if (pad) {
        m.edits({"patch 8 second 0","patch 8 mode 1","pad1 cutoff 41","patch 8 env 19"});
        const string keys[] = {"c","db","d","eb","e","f","gb","g","ab","a","bb","b"};
        m.edits({"chords " + keys[root%12] + "m " + keys[root%12] + "m " + keys[(root+8)%12] + " " + keys[(root+10)%12],
                 piano ? "patch 8 osc 1" : "patch 8 osc 4", "patch 8 blend 24", "patch 8 detune 63",
                 piano ? "patch 8 fm 13" : "patch 8 fm 0"});
        if (shortPad) m.edits({"patch 8 release 6", "patch 8 sustain 64"});
    }
    if (dust) m.edits({"patch 5 osc 5", "lead1 level 18", "lead1 cutoff 26", "patch 5 sustain 72",
                       "patch 5 release 80", "closed_hat1 tone 21", "snare1 tone 26"});
    if (vocal) m.edits({"patch 5 osc 3", "patch 5 mode 3", "lead1 resonance 92", "patch 5 env 0",
                        "patch 5 sustain 65", chop ? "patch 5 release 2" : "patch 5 release 33",
                        "lead1 level 68", "lead1 attack 4", "map 5 cutoff 43 52 38 46", chop ? "map 5 gate 42" : "map 5 gate 100"});
    if (reply) m.edits({"patch 8 osc 1","patch 8 second 0", "patch 8 fm 63", "patch 8 release 17", "patch 8 sustain 60"});
    if (conga) m.run("map 6 tune 60 41");
    if (clave) m.edits({"percussion2 808 techno1", "percussion2 level 66", "percussion2 tune 96",
                        "percussion2 decay 8", "rhythm 8 16 1 4 7 11 13"});
    if (flam) m.edits({"clap2 808 techno1", "clap2 level 49", "clap2 tone 65", "clap2 decay 21",
                       "hit 8 5 shift 24", "hit 8 13 shift 24"});
    if (rise) {
        const auto row = positions(rise == 8 ? padSteps : bass);
        m.run("patch " + to_string(rise) + " mode 1");
        for (unsigned j = 0; j < row.size(); ++j)
            m.run("lock " + to_string(rise) + " " + to_string(row[j]) + " cutoff " +
                  to_string(19 + (64*j + (row.size()-1)/2)/(row.size()-1)));
    }
    if (evolve) m.edits({"patch 5 target 1","patch 5 rate 6","patch 5 depth 76"});
    if (triplets) m.edits({"map 6 shift 0 33 -33","percussion1 send 57","percussion1 drive 51"});
    for (int i : positions(hat)) {
        m.run("hit 3 " + to_string(i) + " velocity " + to_string(i%4 == 3 ? 97 : i%4 == 2 ? 80 : i%4 == 1 ? 69 : 54));
        if (i%2 == 0 && swing) m.run("hit 3 " + to_string(i) + " shift " + to_string(swing));
    }
    m.run("map 4 gate " + to_string(cut ? 44 : gate));
    if (lateBass) m.run("map 4 shift 5 14 5 5 5");
    if (sustain) m.edits({"patch 4 sustain 85", cut ? "patch 4 release 4" : "patch 4 release 95"});
    if (wobble) m.edits({"patch 4 osc 2","patch 4 blend 45","patch 4 mode 1","patch 4 target 1",
                         "patch 4 rate 39","patch 4 depth 73","bass1 cutoff 29"});
    if (glide) m.edits({"hit 4 9 note 45", "lock 4 9 slide 98", "lock 4 16 slide 83", "patch 4 release 43"});
    if (accents) m.edits({"lock 1 9 punch 87", "lock 1 13 drive 94", "hit 1 5 velocity 81"});
    if (lateDrums) m.edits({"hit 2 5 shift 11","hit 2 13 shift 14","hit 1 4 shift 7","hit 1 10 shift 9"});
}

constexpr Pair studies[] = {
    {"Accent map","Equal hits","Shaker dynamics",138,2},
    {"Bass placement","Offbeat","Syncopated",125,2},
    {"Kick space","Four attacks","Rest on beat",140,2},
    {"Nested cycles","One bar","Two and four bars",140,4},
    {"Late bass","Straight","Delayed pair",134,2},
    {"Kick ducking","Dry","Pumping",140,2},
    {"Acid answer","Sparse","Repeated answer",130,4},
    {"Ghost layers","No ghosts","Quiet percussion",145,2},
    {"Detroit bounce","Straight","Syncopated and flam",98,2},
    {"Polymeter","16 steps","12 steps",140,3},
    {"Rolling tom","Four steps","Three steps",150,3},
    {"House shuffle","Straight","Alternating delay",125,2},
    {"Grain cloud","Fixed C3","Moving grains",136,2},
    {"Vowel slices","One start","Moving marker",145,2},
    {"Layered groove","Rhythm section","Melodic layers",123,4},
    {"Call and response","Percussion","Organ response",123,2}
};
void study(Mix& m, unsigned i, bool b) {
    m.tempo(studies[i].bpm);
    m.add("kick", i == 8 && b ? "1,4,7,11,14,16" : "1,5,9,13", 65, 16, "", {"sound 909","decay 41","tone 57"});
    m.run("bus limit 45");
    auto bass = [&](string row, int cycle = 16, string note = "a1", string sound = "808") {
        m.add("bass",row,72,cycle,"sound="+sound+",note="+note,{"decay 35","tone 69","drive 23"});
    };
    auto clap = [&]{ m.add("clap","5,13",51,16,"",{"sound 909"}); };
    auto open = [&]{ m.add("open_hat","3,7,11,15",48,16,"",{"sound 909","decay 32"}); };
    auto hats = [&]{ m.add("closed_hat","1,2,4,5,6,8,9,10,12,13,14,16",43,16,"",{"sound 909"}); };
    switch (i) {
    case 0:
        m.add("shaker","1,2,3,4,5,6,7,8",78,8,"",{"tone 62"});
        clap(); bass("3,7,11,15");
        m.run(b ? "map 2 velocity 87 45 68 13 93 76 35 99" : "map 2 velocity 70");
        break;
    case 1:
        bass(b ? "2,4,7,8,11,14,16" : "3,7,11,15",16,"d2","303"); open(); clap();
        m.edits({"bass1 cutoff 53","bass1 resonance 42","bass1 slide 30","patch 2 mode 1","patch 2 env 32"});
        break;
    case 2:
        bass(b ? "2,3,4" : "1,2,3,4",4,"f1"); open();
        m.edits({"bass1 decay 23","map 2 gate 63","hit 2 1 gate 63","patch 2 release 5"});
        break;
    case 3:
        bass("3",4);
        m.add("shaker","1,4,6,8",51,8); clap();
        m.add("percussion","7,12",49,b ? 32 : 16,"",{"tune 33"});
        m.add("lead","2,6,11,15",42,b ? 64 : 16,"notes=(a3,e4,g3,c4)",{"send 23","decay 42"});
        m.edits({"map 3 velocity 95 42 66 30","patch 5 pan 69","patch 6 pan 38","bus verb 22"});
        break;
    case 4:
        bass("3,4",4,"a1","303"); open();
        m.edits({"bass1 cutoff 58","bass1 resonance 47","bass1 tone 64","bass1 slide 0",
                 "patch 2 release 4","map 2 gate 63",b ? "map 2 shift 6 19" : "map 2 shift 0"});
        break;
    case 5:
        bass("1,2,3,4",4,"g1","303"); clap();
        m.add("snare","5,13",34,16,"",{"tune 43"}); hats(); open();
        m.add("shaker","1,2,3,4",53,4);
        m.edits({"bass1 cutoff 43","bass1 decay 21","bass1 slide 0","map 2 gate 65",
                 "map 7 velocity 98 46 49 41","patch 2 release 4",b ? "patch 2 duck 84" : "patch 2 duck 0"});
        break;
    case 6:
        bass("3,4",4); open();
        m.add("lead",b ? "13,14,16,45,46,48" : "13,16",56,64,"note=e4",
              {"decay 24","drive 50","resonance 56","cutoff 42","send 10"});
        m.edits({"patch 4 osc 2","patch 4 mode 1","patch 4 env 60","bus sync 3","bus verb 20"});
        for (int step : {13,14,16,45,46,48}) m.run("hit 4 "+to_string(step)+" gate 40");
        break;
    case 7:
        bass("2,3,4",4,"e1"); open(); clap();
        m.add("percussion","1,2,3,4",b ? 50 : 0,4,"",{"tune 22","decay 27"});
        m.add("lead","3,8,10,14",43,16,"notes=(g3,e3,b3,a3)",{"send 29","decay 29"});
        m.edits({"map 2 velocity 82 61 42","map 5 velocity 98 22 58 32","bass1 drive 53",
                 "bass1 cutoff 25","patch 2 mode 1","patch 2 duck 55","patch 5 pan 37","bus sync 2","bus verb 14"});
        break;
    case 8:
        clap(); m.add("snare","5,13",b ? 37 : 0,16,"",{"tune 57"});
        m.add("closed_hat","1,3,7,9,12,15",54); bass("1,7,11,15",16,"e1");
        m.add("percussion","8,12",35,16,"",{"tune 74"});
        m.edits({"map 3 shift 15","map 4 velocity 90 42 72 97 39 62","bass1 decay 58","hit 5 15 note b1","patch 6 pan 66"});
        break;
    case 9:
        clap(); open(); m.add("percussion","1",67,b ? 12 : 16,"",{"tune 42","decay 49"});
        bass("1,4,7,11",b ? 12 : 16,"a1","303");
        m.edits({"bass1 cutoff 49","bass1 resonance 47","hit 5 7 note e2","hit 5 11 note g1","patch 5 duck 48","patch 4 pan 57"});
        break;
    case 10:
        bass("2,3,4",4,"e1"); open();
        m.add("percussion","1",74,b ? 3 : 4,"",{"tune 25","decay 46","drive 40"});
        m.add("closed_hat","1,2,3,4",40,4,"",{"sound 909"});
        m.edits({"map 5 velocity 35 55 80 63","bass1 drive 52","bass1 cutoff 27","kick1 drive 64",
                 "bus distort 20","patch 4 pan 67","patch 2 duck 50"});
        break;
    case 11:
        clap(); hats(); open(); bass("3,7,11,15",16,"d2");
        if (b) for (int j=2; j<=16; j+=2) m.run("hit 3 "+to_string(j)+" shift 21");
        m.edits({"map 3 velocity 66 99 76","closed_hat1 level 77","patch 3 pan 62","patch 4 pan 38","bass1 decay 48"});
        break;
    case 12:
    case 13:
        bass("3,7,11,15",16,"c2"); clap(); open();
        m.add("lead","1,4,6,8,10,12,14,16",77,16,i == 12 ? "note=c3" : "notes=(c3,eb3,g3,c3)",
              {"send 34","tone 78","decay 61"});
        m.edits({i == 12 ? "patch 5 osc 6" : "patch 5 osc 7","patch 5 duck 48","patch 5 release 13",
                 "patch 5 sustain 64","bus sync 3","bus verb 19","map 5 gate 86","patch 5 width 16"});
        if (b) m.run("map 5 position 16 26 67 88 37 62 8 96");
        break;
    case 14:
    case 15:
        bass("1,4,7,11,15",16,"f1"); clap(); hats();
        m.add("percussion","2,4,6,12,15",66,16,"",{"tone 67","decay 34"});
        m.add("pad","4,8,11,15",i == 14 || b ? 73 : 0,16,"",{"tone 58","send 23"});
        m.edits({"map 5 tune 35 62 35 74 64","chords fm fm db eb","patch 6 osc 1","patch 6 second 3",
                 "patch 6 blend 30","patch 6 mode 1","pad1 cutoff 49","patch 6 release 17","bus verb 28"});
        if (i == 15) m.edits({"answer 5 6 2","map 6 gate 62"});
        else {
            m.add("lead","9,12,15,19,24,28,33,41,49,53,61",b ? 58 : 0,64,"notes=(f4,g4,ab4,c5,eb5,c5,ab4)",{"send 29"});
            m.add("shaker","1,4,6,8",b ? 39 : 0,8);
            m.edits({"patch 7 osc 1","patch 7 fm 24","map 8 velocity 90 58 48 68"});
        }
        break;
    }
}

constexpr Pair crosses[] = {
    {"House / Latin","Classic swing","Clave",125,2},
    {"UK Garage / Hypnotic","Two-step","12-step percussion",132,3},
    {"Trance / Acid","Uplifting","Acid sweep",138,2},
    {"Trap / Dubstep","Melodic","Wobble",140,2},
    {"Detroit / Boom Bap","Street","Late hats",96,2},
    {"DnB / Boom Bap","Drum and bass","Half time",172,4}
};
void cross(Mix& m, unsigned i, bool b) {
    constexpr unsigned source[] = {13,55,0,50,36,56};
    genre(m,source[i]/2,source[i]%2);
    // Restore the frozen base exactly as when opening a project.
    if (!m.save().load(m.engine)) std::abort();
    if (i == 3) m.tempo(140);
    if (!b) return;
    switch (i) {
    case 0: m.edits({"percussion(steps=(1,4,7,11,13))","percussion1 tune 95","percussion1 decay 8","percussion1 level 74"}); break;
    case 1: m.edits({"percussion(steps=(1),cycle=12)","percussion1 level 79","percussion1 tune 32"}); break;
    case 2: m.edits({"patch 4 mode 1","bass1 drive 57","bass1 resonance 69","map 4 cutoff 18 31 58 76"}); break;
    case 3: m.edits({"patch 4 osc 2","patch 4 blend 51","patch 4 mode 1","patch 4 target 1",
                     "patch 4 rate 39","patch 4 depth 68","bass1 cutoff 30"}); break;
    case 4: for (int j=2; j<=16; j+=2) m.run("hit 3 "+to_string(j)+" shift 18"); break;
    case 5: m.edits({"snare(steps=(9))","kick(steps=(1,7,12,14))","hit 2 9 shift 12","closed_hat(steps=(1,5,9,13))"}); break;
    }
}

template<size_t N>
void emit(std::ostream& file, const Pair (&pairs)[N], void (*build)(Mix&,unsigned,bool)) {
    for (unsigned i=0; i<N; ++i) {
        const auto& p = pairs[i];
        for (bool b : {false,true}) {
            Mix mix;
            build(mix,i,b);
            const auto session = mix.save();
            if (mix.engine.status().bpm != p.bpm) std::abort();
            file << "{\"" << p.name << "\", \"" << (b ? p.b : p.a) << "\", " << p.bpm << ", " << p.bars
                 << ", " << session.size << ", \"";
            char byte[5];
            for (unsigned j=0; j<session.size; ++j) {
                if (j && j%48 == 0) file << "\"\n\"";
                std::snprintf(byte,sizeof(byte),"\\x%02x",session.bytes[j]);
                file << byte;
            }
            file << "\", {";
            const auto mixer = mix.engine.mixerStatus();
            for (const auto& channel : mixer.channels) {
                const auto mask = uint64_t(channel.stepsLow) | (uint64_t(channel.stepsHigh) << 32);
                file << "{" << mask << "ULL," << channel.instrument << "," << channel.cycle << "},";
            }
            file << "}},\n";
        }
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    std::ofstream out(argv[1]);
    emit(out,genres,genre);
    emit(out,studies,study);
    emit(out,crosses,cross);
    out.close();
    return out.fail();
}
