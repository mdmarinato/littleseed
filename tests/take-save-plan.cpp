#include "../firmware/src/take_save_plan.h"
#include "../firmware/src/queued_take.h"
#include <cassert>
#include <cstring>
#include <cstdio>
using namespace seed;
using R=TakeStorage::Result;
using P=TakePathState;
struct Mock:TakeSaveBackend {
    P dir=P::Directory,stage=P::Missing,final=P::Missing;
    TakeBuffer staged{},published{};
    bool createFail=false,createRace=false,stageReadFail=false,renameFail=false,
        renameAmbiguous=false,race=false,finalReadFail=false,keepStage=false;
    unsigned stats=0,creates=0,verifies=0,renames=0;
    P stat(const char* path) override {
        ++stats;
        if (!std::strcmp(path,AdvTakeSd::directory)) return dir;
        if (!std::strcmp(path,AdvTakeSd::stagingPath(2))) return stage;
        assert(!std::strcmp(path,AdvTakeSd::path(2)));
        return final;
    }
    Create createExclusive(const char* path,const TakeBuffer& bytes) override {
        assert(!std::strcmp(path,AdvTakeSd::stagingPath(2))); ++creates;
        if (createRace) stage=P::Regular;
        if (stage!=P::Missing) return Create::Exists;
        stage=P::Regular; staged=bytes;
        if (createFail) { staged.back()^=1; return Create::Uncertain; }
        return Create::Created;
    }
    bool verifyExact(const char* path,const TakeBuffer& bytes) override {
        ++verifies;
        if (!std::strcmp(path,AdvTakeSd::stagingPath(2)))
            return !stageReadFail && stage==P::Regular && staged==bytes;
        assert(!std::strcmp(path,AdvTakeSd::path(2)));
        return !finalReadFail && final==P::Regular && published==bytes;
    }
    bool renameNoReplace(const char* from,const char* to) override {
        assert(!std::strcmp(from,AdvTakeSd::stagingPath(2)) && !std::strcmp(to,AdvTakeSd::path(2)));
        ++renames;
        if (race) { final=P::Regular; published.fill(0x42); }
        if (renameFail || final!=P::Missing) return false;
        final=P::Regular; published=staged;
        if (!keepStage) stage=P::Missing;
        return !renameAmbiguous;
    }
};
int main() {
    TakeBuffer bytes{};
    Sampler sampler;
    sampler.record();
    for (unsigned i=0;i<Sampler::size;++i) sampler.capture(i%3 ? -0.45f : 0.7f);
    assert(sampler.writeTakeWav(bytes.data(),bytes.size()));
    const auto original=bytes;
    for (unsigned slot=1;slot<=4;++slot) {
        char command[32],stage[32];
        snprintf(command,sizeof command,"sample sdplan %u",slot);
        snprintf(stage,sizeof stage,"/littleseed/take%u.tmp",slot);
        auto parsed=SdProbeRequest::parse(command);
        assert(parsed.kind==SdProbeRequest::Kind::Plan && parsed.slot==slot);
        assert(!std::strcmp(AdvTakeSd::stagingPath(slot),stage));
    }
    for (auto* command:{"sample sdplan","sample sdplan 5","sample sdplan 1/..","sample sdplan 01","sample sdplan 2 extra"})
        assert(SdProbeRequest::parse(command).kind==SdProbeRequest::Kind::Usage);
    assert(!AdvTakeSd::stagingPath(0) && !AdvTakeSd::stagingPath(5));
    for (P dir:{P::Missing,P::Regular,P::Unknown}) {
        Mock m;m.dir=dir;
        assert(saveTakeTransaction(m,2,bytes)==R::Unavailable && !m.creates && m.stats==1);
    }
    for (P final:{P::Regular,P::Directory,P::Unknown}) {
        Mock m;m.final=final;
        assert(saveTakeTransaction(m,2,bytes)==(final==P::Unknown?R::Unavailable:R::Conflict));
        assert(!m.creates && !m.renames);
    }
    for (P stage:{P::Regular,P::Directory,P::Unknown}) {
        Mock m;m.stage=stage;
        assert(saveTakeTransaction(m,2,bytes)==(stage==P::Unknown?R::Unavailable:R::Pending));
        assert(!m.creates && !m.renames);
    }
    Mock invalid; auto bad=bytes;bad[0]^=1;
    assert(saveTakeTransaction(invalid,2,bad)==R::Invalid && !invalid.stats);
    assert(saveTakeTransaction(invalid,0,bytes)==R::Invalid && !invalid.stats);
    Mock success;
    assert(saveTakeTransaction(success,2,bytes)==R::Ok && success.published==bytes && success.stage==P::Missing);
    assert(success.creates==1 && success.verifies==2 && success.renames==1);
    assert(saveTakeTransaction(success,2,bytes)==R::Conflict && success.creates==1);
    for (unsigned i=0;i<8;++i) {
        Mock m;
        switch(i) {
            case 0:m.createFail=true;break;
            case 1:m.createRace=true;break;
            case 2:m.stageReadFail=true;break;
            case 3:m.renameFail=true;break;
            case 4:m.race=true;break;
            case 5:m.renameAmbiguous=true;break;
            case 6:m.finalReadFail=true;break;
            case 7:m.keepStage=true;break;
        }
        assert(saveTakeTransaction(m,2,bytes)==(i>=6?R::PublishedPending:R::Pending));
        assert(m.creates==1 && m.renames==(i>=3?1u:0u));
        if (i==4) for(auto b:m.published) assert(b==0x42);
        if (i>=5) assert(m.published==bytes);
        assert(saveTakeTransaction(m,2,bytes)!=R::Ok && m.creates==1);
    }
    assert(bytes==original);
    puts("take save plan: grammar, no overwrite, exclusive staging, exact readback, 8 failure states; no physical writer");
}
