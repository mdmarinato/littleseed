#include "../firmware/src/terminal.h"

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

int main() {
    parser();
    clock();
    automation();
    std::puts("Terminal: parser, fractional beat clock, cutoff sweep, and audio passed.");
}
