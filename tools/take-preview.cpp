// Host-only non-destructive audition, using the real Player's sampler studies.
#include "take-audition.h"
#include "take-transfer.h"
#include "take-edits.h"
#include "preview-stats.h"
#include "../firmware/src/queued_take.h"
#include "../firmware/src/sample_route_view.h"
#include <array>
#include <cstdio>
#include <cstring>

namespace {
using namespace take_audition;
constexpr unsigned editedStart = frames + gap;
constexpr unsigned comparisonFrames = reelFrames<2>;
using Preview = Reel<1>;
using Comparison = Reel<2>;

int usage() {
    std::fputs("Usage: take-preview INPUT.wav NEW.wav grain|slice ['sample crop START END FADE' ...]\n"
               "       take-preview INPUT.wav NEW.wav grain|slice --ab 'sample crop START END FADE' [...]\n"
               "       take-preview INPUT.wav NEW.wav grain|slice --ram-ab 'sample ram crop START END FADE'\n"
               "          (one RAM crop, loop or normalize plan)\n"
               "       take-preview INPUT.wav NEW.wav grain|slice --route-ab STEP WIDTH [STEP WIDTH ...]\n"
               "          (0=base, 1..16=triggered step, width 0..100)\n", stderr);
    return 1;
}
bool applyEdits(seed::Terminal& engine, int first, int argc, char** argv) {
    for (int i = first; i < argc; ++i) {
        if (!take_edits::allowed(argv[i]) || engine.submit(argv[i]) != seed::Reply::Updated) {
            std::fprintf(stderr, "Preview edit %d rejected. Output was not opened.\n", i-first+1);
            return false;
        }
    }
    return true;
}
// Rehearse exactly the native RTOS-compatible immutable RAM workflow with
// its actual typed event/owner/ACK entry, synchronously on the host. The
// original engine and edited engine are independent disposable owners; the
// canonical source is read once into the one caller-owned buffer.
bool prepareRamComparison(const char* path,const char* text,seed::Terminal& original,
                          seed::Terminal& edited,seed::TakeComparison& comparison) {
    using Ui=seed::QueuedTakeUi;
    using Owner=seed::QueuedTakeOwner;
    using K=seed::RamTakeCommand::Kind;
    const auto command=seed::RamTakeCommand::parse(text);
    if (command.kind!=K::Crop && command.kind!=K::Loop && command.kind!=K::Normalize) {
        std::fputs("Specify one immutable sample ram crop/loop/normalize plan. Output was not opened.\n",stderr);
        return false;
    }
    seed::TakeBuffer source{};
    take_transfer::FileStorage storage(path);
    Ui ui(source);
    Owner owner(source);
    seed::NativeQueue<4> fifo;
    auto enqueue=[&](const seed::NativeEvent& event) noexcept {return fifo.push(event);};
    auto complete=[&](seed::Terminal& engine,Ui::Code expected) {
        seed::NativeEvent event{};
        seed::QueuedTakeAck ack{};
        if (!fifo.pop(event) || !fifo.empty() ||
            owner.service(engine,event,[&](seed::QueuedTakeAck result) noexcept {ack=result;return true;})!=Owner::Result::Acked)
            return false;
        return ui.collect(ack)==expected && !ui.active();
    };
    if (ui.loadReadOnly(1,[&](unsigned slot,seed::TakeBuffer& bytes) {
            return slot==1 ? storage.read(bytes) : seed::TakeStorage::Result::Invalid;
        },enqueue)!=Ui::Code::Queued || !complete(original,Ui::Code::Loaded)) {
        std::fputs("Invalid canonical input or RAM import failed. Output was not opened.\n",stderr);
        return false;
    }
    const auto expected=command.kind==K::Crop ? Ui::Code::CropPlanned :
                        command.kind==K::Loop ? Ui::Code::LoopPlanned : Ui::Code::NormalizePlanned;
    if (ui.submit(text,enqueue)!=expected || !fifo.empty() ||
        ui.submit("sample ram compare",enqueue)!=Ui::Code::Compare ||
        ui.compare(comparison)!=Ui::Code::Compare || !fifo.empty() ||
        ui.submit("sample ram load",enqueue)!=Ui::Code::Queued || !complete(edited,Ui::Code::Loaded)) {
        std::fputs("RAM plan rejected. Output was not opened.\n",stderr);
        return false;
    }
    return true;
}
void printRamComparison(const seed::TakeComparison& comparison) {
    const auto& diff=comparison.difference;
    const auto& a=comparison.original;
    const auto& b=comparison.planned;
    std::printf("ram-plan: frames=%u changed=%u peak_delta=%u sum_abs_delta=%u mean_abs_delta=%u peak_a=%u peak_b=%u nonzero_a=%u nonzero_b=%u\n",
                seed::Sampler::size,unsigned(diff.changed),unsigned(diff.peak),unsigned(diff.sumAbs),diff.mean(),
                unsigned(a.peak),unsigned(b.peak),unsigned(a.nonzero),unsigned(b.nonzero));
}
int ramPreview(const char* path,const char* target,const char* mode,const char* scene,const char* plan) {
    seed::Terminal original(rate),edited(rate);
    seed::TakeComparison comparison{};
    if (!prepareRamComparison(path,plan,original,edited,comparison)) return 1;
    Comparison rendered{};
    header(rendered);
    if (!render(original,scene,rendered) || !render(edited,scene,rendered,editedStart) || !publish(target,rendered))
        return 1;
    std::printf("Preview RAM A/B: %s (%s), original=[0,%u) silence=[%u,%u) edited=[%u,%u), rate=%u. Original unchanged.\n",
                mode,scene,frames,frames,editedStart,editedStart,comparisonFrames,rate);
    printRamComparison(comparison);
    preview_stats::print(preview_stats::compare(rendered.data()+44,rendered.data()+44+2*editedStart,frames),frames);
    return 0;
}
// Rehearse position maps against the FIXED sampler studies D1/D3.
// D2/D4 already lock every triggered step, so a new position draft would
// correctly be refused or a base change masked by those immutable locks.
struct RoutePosition { unsigned step=0,width=0; };
bool routeNumber(const char* text,unsigned maximum,unsigned& value) {
    value=0;
    if (!*text) return false;
    for (;*text;++text) {
        if (*text<'0' || *text>'9') return false;
        const unsigned next=value*10+unsigned(*text-'0'); // bounded at each digit
        if (next>maximum) return false;
        value=next;
    }
    return true;
}
int routePreview(const char* path,const char* target,const char* mode,int argc,char** argv) {
    const unsigned count=unsigned(argc-5)/2;
    std::array<RoutePosition,17> positions{};
    if (argc<7 || (argc-5)%2 || count>positions.size()) return usage();
    for (unsigned i=0;i<count;++i) {
        auto& p=positions[i];
        if (!routeNumber(argv[5+2*i],16,p.step) || !routeNumber(argv[6+2*i],100,p.width)) return usage();
        for (unsigned j=0;j<i;++j) if (positions[j].step==p.step) return usage();
    }
    const unsigned osc=!std::strcmp(mode,"grain")?6:7;
    const char* scene=osc==6?"study D1":"study D3";
    seed::Terminal original(rate),edited(rate);
    seed::TakeMailbox::Buffer source{};
    take_transfer::FileStorage storage(path);
    seed::TakeController loader(source,storage);
    if (!take_transfer::execute(original,loader,seed::TakeController::Operation::Import) ||
        edited.importTake(source.data(),source.size())!=seed::Terminal::TakeResult::Ok) {
        std::fputs("Invalid canonical input. Output was not opened.\n",stderr);
        return 1;
    }
    Comparison rendered{};
    header(rendered);
    unsigned channel=0;
    auto configure=[&](seed::Terminal& engine,seed::Player& player) {
        using R=seed::Terminal::SampleRoutes;
        R routes{};
        if (engine.inspectSampleRoutes(routes)!=seed::Terminal::TakeResult::Ok || routes.source!=R::Source::Take) return false;
        // Fail closed if a future study changes its single sample route.
        for (unsigned i=0;i<seed::mixerChannels;++i) {
            const auto& row=routes.rows[i];
            if (row.melodic() && (row.osc==6 || row.osc==7)) {
                if (channel || row.osc!=osc) return false;
                channel=i+1;
            }
        }
        if (!channel) return false;
        for (unsigned i=0;i<count;++i) {
            const auto p=positions[i];
            if (engine.inspectSampleRoutes(routes)!=seed::Terminal::TakeResult::Ok) return false;
            const auto mixer=engine.mixerStatus();
            const auto& ch=mixer.channels[channel-1];
            if (p.step && (p.step>ch.cycle || !seed::gateAt(ch,p.step-1))) return false;
            seed::SampleRouteView view;
            if (!view.open(routes) || !view.select(channel) || !view.beginPosition()) return false;
            while (view.step()<p.step && view.step()<view.row().cycle) view.nudgeStep(true);
            if (view.step()!=p.step) return false;
            while (view.position()!=p.width) view.nudgePosition(view.position()<p.width);
            char line[seed::lineCapacity]{};
            if (!view.draftPosition(mixer,line) || player.submit(engine,line)!=seed::Reply::Updated) return false;
        }
        return true;
    };
    if (!renderConfigured(edited,scene,rendered,editedStart,configure)) {
        std::fputs("Position map rejected (route, step, or existing lock). Output was not opened.\n",stderr);
        return 1;
    }
    if (!render(original,scene,rendered) || !publish(target,rendered)) return 1;
    std::printf("Preview route A/B: %s (%s), original=[0,%u) silence=[%u,%u) edited=[%u,%u), rate=%u. Original unchanged.\n",
                mode,scene,frames,frames,editedStart,editedStart,comparisonFrames,rate);
    for (unsigned i=0;i<count;++i) {
        const auto p=positions[i];
        std::printf("route-position: channel=%u step=%u width=%u anchor=%u\n",channel,p.step,p.width,
                    seed::SampleRouteView::anchor(osc,p.width));
    }
    preview_stats::print(preview_stats::compare(rendered.data()+44,rendered.data()+44+2*editedStart,frames),frames);
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 4) return usage();
    const char* scene = sceneFor(argv[3]);
    if (!scene) return usage();
    if (argc>=5 && !std::strcmp(argv[4],"--route-ab")) return routePreview(argv[1],argv[2],argv[3],argc,argv);
    const bool ramAb=argc>=5 && !std::strcmp(argv[4],"--ram-ab");
    if (ramAb) {
        if (argc!=6) return usage();
        return ramPreview(argv[1],argv[2],argv[3],scene,argv[5]);
    }
    const bool ab = argc >= 5 && !std::strcmp(argv[4], "--ab");
    if (ab && argc < 6) return usage();
    seed::Terminal engine(rate);
    seed::TakeMailbox::Buffer bytes{};
    take_transfer::FileStorage source(argv[1]);
    seed::TakeController loader(bytes, source);
    if (!take_transfer::execute(engine, loader, seed::TakeController::Operation::Import)) {
        std::fputs("Invalid canonical input. Output was not opened.\n", stderr);
        return 1;
    }
    if (ab) {
        // Load one canonical snapshot only. A fresh independent engine
        // starts from identical source bytes, not an already-rendered
        // state or a re-read of a possibly changed file.
        seed::Terminal edited(rate);
        if (edited.importTake(bytes.data(), bytes.size()) != seed::Terminal::TakeResult::Ok ||
            !applyEdits(edited, 5, argc, argv)) return 1;
        Comparison rendered{}; // exact digital silence between the sections
        header(rendered);
        if (!render(engine, scene, rendered) || !render(edited, scene, rendered, editedStart) ||
            !publish(argv[2], rendered)) return 1;
        std::printf("Preview A/B: %s (%s), original=[0,%u) silence=[%u,%u) edited=[%u,%u), rate=%u. Original unchanged.\n",
                    argv[3], scene, frames, frames, editedStart, editedStart, comparisonFrames, rate);
        preview_stats::print(preview_stats::compare(rendered.data()+44, rendered.data()+44+2*editedStart, frames), frames);
        return 0;
    }
    if (!applyEdits(engine, 4, argc, argv)) return 1;
    Preview rendered{};
    header(rendered);
    if (!render(engine, scene, rendered) || !publish(argv[2], rendered)) return 1;
    std::printf("Preview: %s (%s), %u frames at %u Hz. Original unchanged.\n", argv[3], scene, frames, rate);
    return 0;
}
