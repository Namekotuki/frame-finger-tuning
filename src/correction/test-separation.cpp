#include "finger-separation.hpp"
#include <cassert>
int main(){
    using namespace separation;
    Sample s{};s[48]=10;s[49]=900;s[50]=50;s[51]=850;
    s[44]=1000;s[45]=300;s[14]=0; // ignore already corrected output
    Capture a,b,bad;Draft draft;
    for(int i=0;i<60;++i)a.add(s,0,0);
    assert(draft.accept(a,0)&&draft.steps==1&&draft.hand.leak[0]==300);
    s[45]=1000;
    for(int i=0;i<60;++i)bad.add(s,0,1);
    assert(!draft.accept(bad,1)&&draft.steps==1);
    s[44]=180;
    for(int i=0;i<60;++i)b.add(s,0,1);
    assert(draft.accept(b,1)&&draft.steps==3&&draft.hand.leak[1]==180&&draft.hand.measured[0]==300&&draft.hand.measured[1]==180);
    Config cfg{};cfg[0]=draft.hand;
    char file[]="/tmp/frame-pair-test-XXXXXX";int fd=mkstemp(file);assert(fd>=0);close(fd);
    assert(save(file,cfg));auto reload=read(file);assert(reload[0].leak==cfg[0].leak&&reload[1].mode==0);
    bool legacy=true;
    read(file,&legacy);assert(!legacy);
    {std::ofstream old(file);old<<"FRAME_SEPARATION_1 0 1 0 0 0 1000 0 1000 0 1 0 0 0 1000 0 1000";}
    auto old=read(file,&legacy);assert(legacy);
    // Legacy mode=1 migration: preset deadzone becomes 25% leak,
    // customised/dynamic deadzones are kept with 0% leak (no doubling).
    frame_settings::Profile profile;
    for(auto& finger:profile.fingers)finger={true,false,0.,1.};
    profile.fingers[2].threshold=.25;profile.fingers[3].threshold=.25;
    profile.fingers[6].dynamic=true;profile.fingers[7].threshold=.12;
    assert(isPreset(profile,0)&&!isPreset(profile,1));
    auto migrated=old;
    assert(migrateLegacy(profile,migrated));
    assert(migrated[0].mode==2&&migrated[0].leak[0]==250&&migrated[0].leak[1]==250);
    assert(profile.fingers[2].threshold==0.&&profile.fingers[3].threshold==0.);
    assert(migrated[1].mode==2&&migrated[1].leak[0]==0&&migrated[1].leak[1]==0);
    assert(profile.fingers[6].dynamic&&profile.fingers[7].threshold==.12);
    assert(!migrateLegacy(profile,migrated));
    // No deadzone in the way: 25% leak.
    frame_settings::Profile plain;
    for(auto& finger:plain.fingers)finger={true,false,0.,1.};
    auto fresh=old;
    assert(migrateLegacy(plain,fresh)&&fresh[0].leak[0]==250&&fresh[1].leak[1]==250);
    assert(enabled(presetConfig())&&presetConfig()[0].leak[0]==250);
    // Window adoption: preset keeps the default until a calibration
    // window exists, then adopts it; measured/stale hands do not
    // auto-adopt, explicit adoption requires a wide current window.
    {
        auto preset=presetConfig();
        assert(autoAdoptable(preset[0])&&!needsMigration(preset));
        assert(!adoptWindow(preset[0],Range{-1,-1,-1,-1}));
        assert(preset[0].window==defaultWindow);
        assert(adoptWindow(preset[0],Range{10,900,50,850}));
        assert(!autoAdoptable(preset[0]));
        assert(!adoptWindow(preset[0],Range{10,900,50,850})); // already current
        Hand measuredHand;measuredHand.saved=true;measuredHand.mode=2;
        measuredHand.measured={300,180};measuredHand.measuredWindow={10,900,50,850};
        assert(!autoAdoptable(measuredHand)); // default window but measured
        Hand off;off.mode=0;
        assert(!adoptWindow(off,Range{10,900,50,850})&&off.window==defaultWindow);
        Config legacyCfg{};legacyCfg[1].mode=1;
        assert(needsMigration(legacyCfg));
        Config oldMeasured{};oldMeasured[0].mode=2;oldMeasured[0].saved=true;
        assert(!needsMigration(oldMeasured)); // old format alone: no rewrite
    }
    // Corrupt files are distinguishable from a valid all-off config.
    {
        bool ok=true;
        {std::ofstream bad(file);bad<<"FRAME_SEPARATION_3 junk";}
        read(file,&legacy,&ok);assert(!ok);
        {std::ofstream offFile(file);offFile<<"FRAME_SEPARATION_3 0 0 0 0 0 1000 0 1000 -1 -1 0 1000 0 1000 0 0 0 0 0 1000 0 1000 -1 -1 0 1000 0 1000";}
        auto offCfg=read(file,&legacy,&ok);
        assert(ok&&!legacy&&!enabled(offCfg));
    }
    // Measured values persist in _3 and restore after manual edits.
    auto measuredCfg=cfg;
    measuredCfg[0].measured={300,180};measuredCfg[0].measuredWindow=cfg[0].window;
    measuredCfg[0].leak={100,100};
    assert(save(file,measuredCfg));
    auto reloaded=read(file,&legacy);
    assert(!legacy&&reloaded[0].leak[0]==100&&reloaded[0].measured[0]==300&&reloaded[0].measured[1]==180);
    // Old _2 files: saved leak counts as the last measured value.
    {std::ofstream old2(file);old2<<"FRAME_SEPARATION_2 1 2 300 180 20 900 50 850 0 0 0 0 0 1000 0 1000";}
    auto fromV2=read(file,&legacy);
    assert(legacy&&fromV2[0].measured[0]==300&&fromV2[0].measured[1]==180);
    assert(save(file,cfg));
    cfg[0].leak[1]=601;assert(!save(file,cfg)&&read(file)[0].leak[1]==180);unlink(file);
    {std::ofstream old(file);old<<"FRAME_THUMB_SPACE_1 1 -16 -10 25 0 -10 5 18";}
    auto centres=live_meter::zones(file);assert(centres[0].centre[1]==-2&&centres[1].centre[1]==5);
    centres[0].centre[1]=-10;assert(live_meter::saveZones(file,centres)&&live_meter::zones(file)[0].centre[1]==-10);unlink(file);
    s[48]=20;b.add(s,0,1);assert(b.learn()==-1);
    Capture weak,unstable,narrow;for(int i=0;i<60;++i){s[44]=650;s[45]=100;weak.add(s,0,0);
        s[44]=1000;s[45]=i%2?300:80;unstable.add(s,0,0);}
    s[48]=800;s[45]=100;for(int i=0;i<60;++i)narrow.add(s,0,0);
    assert(weak.learn()<0&&unstable.learn()<0&&narrow.learn()<0);
}
