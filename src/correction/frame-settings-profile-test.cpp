#include "frame-settings-profile.hpp"
#include <cassert>
#include <cstdio>
int main(){
    frame_settings::Profile profile;
    profile.requested=true;profile.fingers[7]={true,true,.35};
    auto text=frame_settings::serialize(profile);
    frame_settings::Profile restored;assert(frame_settings::parse(text,restored));
    assert(restored.requested&&restored.fingers[7].selected&&restored.fingers[7].dynamic&&restored.fingers[7].threshold==.35);
    assert(!restored.fingers[0].selected);
    assert(!frame_settings::parse(text+"extra",restored));
    assert(!frame_settings::parse("FRAME_FINGER_PROFILE_1 1\n0 0 1 manual nan",restored));
    assert(restored.fingers[7].threshold==.35); // Invalid input never replaces state.
    profile.fingers[7].fullTouch=.78;
    assert(frame_settings::parse(frame_settings::serialize(profile),restored));
    assert(restored.fingers[7].fullTouch==.78&&restored.fingers[3].fullTouch==1.);
    assert(frame_settings::parse(text,restored)&&restored.fingers[7].fullTouch==1.);
    profile.baselineReset=42;
    assert(frame_settings::parse(frame_settings::serialize(profile),restored)&&restored.baselineReset==42);
    for(auto reset:{0u,42u}){
        profile.baselineReset=reset;profile.fingers[0].fullTouch=.82;profile.fingers[5].fullTouch=.73;
        auto v4=frame_settings::serialize(profile);assert(frame_settings::parse(v4,restored));
        assert(restored.baselineReset==reset&&restored.fingers[0].fullTouch==.82&&restored.fingers[5].fullTouch==.73);
        assert(restored.fingers[1].fullTouch==1.&&restored.fingers[7].fullTouch==.78);
        assert(!frame_settings::parse(v4+"extra",restored));
    }
    profile.fingers[0].threshold=1;assert(frame_settings::serialize(profile).empty());
    // Numeric entry: negatives and huge values parse (then clamp at
    // apply time); trailing junk and empty input are rejected.
    int parsed=0;
    assert(frame_settings::parsePercentInput(" 42 ",parsed)&&parsed==42);
    assert(frame_settings::parsePercentInput("-5",parsed)&&parsed==-5);
    assert(frame_settings::parsePercentInput("999999999999999999",parsed)&&parsed==100000);
    assert(frame_settings::parsePercentInput("-999999999999999999",parsed)&&parsed==-100000);
    assert(!frame_settings::parsePercentInput("12abc",parsed));
    assert(!frame_settings::parsePercentInput("12%",parsed));
    assert(!frame_settings::parsePercentInput("",parsed));
    assert(!frame_settings::parsePercentInput("-",parsed));
    // Marker edits use the displayed low, never enable an off finger,
    // and max edits never flip dynamic to manual.
    frame_settings::Finger dyn{false,true,0.,1.}; // off, dynamic, cutoff shown 30%
    assert(frame_settings::applyMarkerEdit(dyn,1,35,30)==40); // clamps at low+10
    assert(dyn.dynamic&&!dyn.selected&&dyn.fullTouch==.40&&dyn.threshold==0.);
    assert(frame_settings::applyMarkerEdit(dyn,1,-5,30)==40);
    frame_settings::Finger man{false,false,.20,.50};
    assert(frame_settings::applyMarkerEdit(man,1,15,20)==25); // max floor, pushes dz
    assert(!man.selected&&man.threshold==.15&&man.fullTouch==.25);
    frame_settings::Finger dzEdit{false,true,.05,.60};
    assert(frame_settings::applyMarkerEdit(dzEdit,0,55,30)==55); // explicit: manual, pushes max
    assert(!dzEdit.dynamic&&!dzEdit.selected&&dzEdit.threshold==.55&&dzEdit.fullTouch==.65);
    assert(frame_settings::applyMarkerEdit(dzEdit,0,-3,55)==0&&dzEdit.threshold==0.);
    std::puts("PASS native VR preferences roundtrip, side isolation and invalid profile refusal");
}
