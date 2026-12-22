#pragma once
#include "library.h"
#include <cmath>
#include <cstdio>

namespace seed {

struct VisualState {
    unsigned current = noScene, solos = 0;
    float fraction = 0;
    uint8_t pulses[mixerChannels]{};
    bool capture = false, take = false;
    void update(const Terminal& t, const Player& player, const MixerStatus& mix) {
        current = player.current;
        fraction = t.fraction();
        capture = t.sampler().recording();
        take = t.sampler().usingTake();
        solos = mix.solos;
        for (unsigned i = 0; i < mixerChannels; ++i) pulses[i] = t.pulse(i);
    }
};

// Only the UI task draws and interprets navigation. Audio state crosses the
// queue by value, so a skipped frame never consumes a sequencer event.
class Visuals {
public:
    enum Page { Console, Library, Orbit, Timeline };
    Page page = Console;

    void browse(unsigned current, int requested = -1) {
        page = Library;
        for (unsigned i = 0; i < 3; ++i) {
            const auto& bank = collections[i];
            if (requested >= 0 && i != unsigned(requested)) continue;
            if (current >= bank.offset && current < bank.offset + bank.count) {
                bank_ = i;
                pair_ = (current - bank.offset) & ~1u;
                return;
            }
        }
        if (requested >= 0) { bank_ = unsigned(requested); pair_ = 0; }
    }

    bool open(const char* text, unsigned current = noScene) {
        if (!std::strcmp(text,"orbit")) page = Orbit;
        else if (!std::strcmp(text,"timeline")) page = Timeline;
        else if (!std::strcmp(text,"back")) page = Console;
        else if (!std::strcmp(text,"bank")) browse(current);
        else {
            const int id = collection(text);
            if (id < 0 || *text) return false;
            browse(current, id);
        }
        return true;
    }

    // Returns a command for the audio queue, or nullptr for UI-only actions.
    const char* key(char k, const Status& status, const MixerStatus& mix, unsigned current = noScene) {
        if (k == 'q' || (page == Library && k == '\n')) page = Console;
        else if (k == 'o') page = Orbit;
        else if (k == 't') page = Timeline;
        else if (k == 'l') browse(current);
        else if (k == ' ') return status.running ? "pause" : "play";
        else if (page == Library) {
            if (k >= '1' && k <= '3') browse(current, k - '1');
            const auto& bank = collections[bank_];
            if (k == 'w') pair_ = (pair_ + bank.count - 2) % bank.count;
            if (k == 's') pair_ = (pair_ + 2) % bank.count;
            if (k == 'a' || k == 'b') {
                const unsigned pos = pair_ + (k == 'b');
                std::snprintf(command_,sizeof command_,"%s %c%u",bank.command,'A'+pos/8,1+pos%8);
                return command_;
            }
        } else if (k == 'f' && page == Orbit) fold_ = !fold_;
        else if (k == 'p') motion_ = !motion_;
        else if (k >= '1' && k <= '8') {
            const unsigned ch = k - '1';
            focus_ = focus_ == ch || !mix.channels[ch].instrument ? mixerChannels : ch;
        } else if (k == 'm' && focus_ < mixerChannels) {
            const auto& t = mix.channels[focus_];
            if (!t.instrument) return nullptr;
            const char* action = t.performanceTarget ? "mute" : "unmute";
            std::snprintf(command_,sizeof command_,"%s%u %s",instrumentName(t.instrument),t.trackId ? t.trackId : 1,action);
            return command_;
        }
        return nullptr;
    }

    template<typename Canvas>
    void draw(Canvas& c, const VisualState& data, const Status& status, const MixerStatus& mix, unsigned now) {
        auto text = [&](int x, int y, uint16_t color) { c.setCursor(x,y); c.setTextColor(color); };
        constexpr uint16_t white = 0xffff, mint = 0x77d8, grey = 0x94b2, dim = 0x42ac;
        if (page == Library) {
            const auto& bank = collections[bank_];
            const unsigned first = bank.offset + pair_;
            const auto& a = scenes[first];
            text(6,6,mint); c.printf("%s   %02u/%02u",bank.title,pair_/2+1,bank.count/2);
            text(183,6,white); c.printf("%3u BPM",a.bpm);
            c.drawFastHLine(6,19,228,dim);
            text(6,26,white); c.print(a.title);
            text(183,26,grey); c.printf("%3u %s",a.bars,a.bars == 1 ? "bar" : "bars");
            for (unsigned i = 0; i < 2; ++i) {
                const int y = 42 + i*20;
                const bool selected = data.current == first + i;
                if (selected) c.fillRoundRect(4,y-4,232,17,3,0x134b);
                text(9,y,selected ? mint : grey);
                c.printf("%c %c  %c%u  %s", selected ? '>' : ' ', 'A'+i,'A'+pair_/8,pair_%8+1+i,scenes[first+i].variation);
            }
            text(6,82,grey); c.print("1 Genres   2 Studies   3 Cross");
            text(6,96,white); c.print("W/S Browse  A/B Play  Enter Back");
            text(6,109,mint); c.printf("O Orbit   T Timeline   Space %s",status.running ? "Pause" : "Play");
            text(6,123,grey);
            if (status.running || status.paused) c.printf("%s  %u BPM   Bar %u.%u",status.paused?"PAUSE":"PLAY",status.bpm,status.bar,status.beat);
            else c.print("Save your mix before replacing it");
            return;
        }
        constexpr uint16_t colors[] = {0xfc07,0xfbd7,0x67de,0xff08,0xae1e,0x8cdF,0x67eb,0xfadd};
        constexpr const char* labels[] = {"","Kick","Clap","Snare","C.Hat","O.Hat","Shake","Perc","Bass","Lead","Pad"};
        unsigned count = 0, kick = mixerChannels;
        uint64_t period = 16;
        for (unsigned i = 0; i < mixerChannels; ++i) {
            const auto& t = mix.channels[i];
            if (!t.instrument) continue;
            ++count;
            if (kick == mixerChannels && t.instrument == 1) kick = i;
            auto& cache = rings_[i];
            if (cache.cycle != t.cycle || cache.low != t.stepsLow || cache.high != t.stepsHigh) {
                cache.cycle = t.cycle;
                cache.low = t.stepsLow;
                cache.high = t.stepsHigh;
                cache.folded = rhythmLength(t);
            }
            if (!t.transport) period = extendPeriod(period,fold_ ? cache.folded : t.cycle);
        }
        if (focus_ < mixerChannels && !mix.channels[focus_].instrument) focus_ = mixerChannels;
        const bool rings = page == Orbit;
        const int cx = 61, cy = 60;
        text(rings ? 126 : 5,4,mint);
        const char* position = status.paused ? "Paused" : status.running ? "" : "Stopped";
        c.print(rings ? "ORBIT " : "TIMELINE ");
        if (*position) c.print(position);
        else c.printf("%u.%u",status.bar,status.beat);
        if (!rings) { text(166,4,grey); c.printf("%u BPM",status.bpm); }
        unsigned row = 0, outer = 0;
        if (!count) { text(8,52,white); c.print("Press L to select a mix"); }
        if (rings && count && kick == mixerChannels) { text(cx-8,cy-3,white); c.print("4/4"); }
        for (unsigned i = 0; i < mixerChannels; ++i) {
            const auto& t = mix.channels[i];
            if (!t.instrument) continue;
            const bool quiet = !t.level || !t.monitor || !t.performanceGain || t.transport ||
                               (data.solos && !(data.solos & (1u << i)));
            const bool faded = quiet || (focus_ < mixerChannels && focus_ != i);
            const uint16_t color = faded ? dim : colors[i];
            auto& cache = rings_[i];
            const unsigned n = fold_ ? cache.folded : t.cycle;
            const int y = 18 + 11*row++;
            if (last_[i] != data.pulses[i]) { last_[i] = data.pulses[i]; fired_[i] = now; }
            const bool pulse = status.running && motion_ && !faded && fired_[i] && now-fired_[i] < 140;
            text(rings ? 126 : 3,y,focus_ == i ? white : color);
            c.printf("%c%u %-5s",focus_ == i ? '>' : ' ',i+1,labels[t.instrument]);
            if (!rings) {
                const float part = motion_ && !t.transport ? data.fraction : 0;
                for (unsigned j = 0; j < 18; ++j) {
                    const unsigned pos = (t.step-1+t.cycle*4+j-4)%t.cycle;
                    const int x = 59 + int(j)*10 - int(part*10);
                    if (x < 56 || x >= 232) continue;
                    if (gateAt(t,pos)) c.fillRoundRect(x,y,8,7,2,color);
                    else c.drawPixel(x,y+3,dim);
                }
                c.drawFastVLine(99,y-2,11,pulse ? mint : white);
                continue;
            }
            text(185,y,quiet ? grey : color);
            if (t.transport) c.print(t.transport == 1 ? "Paused" : "Stopped");
            else if (quiet) c.print(!t.monitor ? "Trigger" : "Muted");
            else if (data.solos & (1u << i)) c.print("Solo");
            else c.printf("%2u %s",n,n == 1 ? "step" : "steps");
            const int r = i == kick ? 14 : 15 + 42*(++outer)/(count - (kick < mixerChannels));
            c.drawCircle(cx,cy,r,uint16_t(focus_ == i ? color : 0x2228));
            // Only the playback head moves. Cache step geometry across frames.
            auto point = [&](float step) {
                const float angle = 6.2831853f*step/n;
                return Point{uint8_t(cx + int(std::sin(angle)*r)), uint8_t(cy - int(std::cos(angle)*r))};
            };
            if (cache.radius != r || cache.length != n) {
                cache.radius = r;
                cache.length = n;
                for (unsigned j=0; j<n; ++j) cache.dots[j] = point(j);
            }
            for (unsigned j=0; j<n; ++j) if (gateAt(t,j)) c.fillCircle(cache.dots[j].x,cache.dots[j].y,1,color);
            if (motion_) {
                const auto pos = point((t.step-1)%n + (t.transport ? 0 : data.fraction));
                c.fillCircle(pos.x,pos.y,pulse ? 4 : 2,color);
                if (!faded) c.fillCircle(pos.x,pos.y,1,white);
            }
            if (i == kick) {
                c.fillCircle(cx,cy,pulse ? 11 : 9,color);
                text(cx-5,cy-3,0x0861); c.print("KD");
            }
        }
        const char* motion = motion_ ? "Still" : "Move";
        if (rings) {
            text(5,110,mint);
            c.printf("P %s  L Bank",motion);
        }
        if (rings && count) {
            text(126,108,grey);
            if (period/16 > 9999999) c.print(">9999999 bars");
            else c.printf("%s %u %s",fold_ ? "Fold" : "Full",unsigned(period/16),period == 16 ? "bar" : "bars");
        }
        const char* mute = focus_ < mixerChannels && !mix.channels[focus_].performanceTarget ? "Unmute" : "Mute";
        if (!rings) {
            text(6,110,mint);
            c.printf("O Orbit 1-8 Focus M %s P %s",mute,motion);
        }
        text(5,124,white);
        if (rings) c.printf("1-8 Focus M %s F %s T Line Q Exit",mute,fold_ ? "Full" : "Fold");
        else c.printf("L Library   Space %s   Q Exit",status.running ? "Pause" : "Play");
    }
private:
    struct Point { uint8_t x, y; };
    struct Ring {
        unsigned cycle, low, high, folded, length;
        int radius;
        Point dots[64];
    } rings_[mixerChannels]{};
    unsigned bank_ = 0, pair_ = 0, focus_ = mixerChannels;
    bool fold_ = true, motion_ = true;
    uint8_t last_[mixerChannels]{};
    unsigned fired_[mixerChannels]{};
    char command_[32]{};
};
} // namespace seed
