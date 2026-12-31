#include "finger-smoothing.hpp"
#include "live-meters.hpp"
#include <cassert>
#include <filesystem>
#include <iostream>
int main(){
    using namespace finger_smoothing;
    live_meter::Samples values{};
    values[64]=810;values[69]=910;values[72]=600;values[73]=700;
    assert(live_meter::indexPad(values,0,false)==600&&live_meter::indexPad(values,1,false)==700);
    assert(live_meter::indexPad(values,0,true)==810&&live_meter::indexPad(values,1,true)==910);
    assert(live_meter::padMaximum({590,595,600,600,600,600,605,610},300)==600);
    assert(!live_meter::padMaximum({590,600},300));
    assert(!live_meter::padMaximum({100,100,100,600,600,600,605,610},300));
    assert(!live_meter::padMaximum({600,600,600,600,600,600,600,600},450));
    assert(initial==75&&maximum==200&&limit(true)==100);
    assert(percent(smoothingTrack.left-100,smoothingTrack)==0&&percent(smoothingTrack.right+100,smoothingTrack)==200);
    for(int i=0;i<=200;i++)assert(percent(smoothingTrack.left+(smoothingTrack.right-smoothingTrack.left)*i/200.,smoothingTrack)==i);
    assert(hit(smoothingTrack.left,smoothingTrack.y,smoothingTrack)&&hit(smoothingTrack.right,smoothingTrack.y,smoothingTrack)
        &&!hit(smoothingTrack.left,smoothingTrack.y-44,smoothingTrack)&&!hit(smoothingTrack.right+21,smoothingTrack.y,smoothingTrack));
    char tmp[]="/tmp/fft-slider-XXXXXX";
    assert(mkdtemp(tmp));
    std::string path=std::string(tmp)+"/smoothing.txt";
    assert(load(path)==initial&&load(path,initialSpread)==50);
    assert(!hit(spreadTrack.left,smoothingTrack.y,spreadTrack)&&!hit(spreadTrack.right,smoothingTrack.y,spreadTrack)
        &&hit(spreadTrack.right,spreadTrack.y,spreadTrack)&&!hit(spreadTrack.right+21,spreadTrack.y,spreadTrack));
    for(int i=0;i<=100;i++)assert(percent(spreadTrack.left+(spreadTrack.right-spreadTrack.left)*i/100.,spreadTrack)==i);
    assert(nextMode(0)==2&&nextMode(2)==1&&nextMode(1)==0);
    assert(loadMode(path)==0);
    for(int i:{0,1,2,3})assert(save(path,i)&&loadMode(path)==(i==3?0:i));
    assert(setenv("XDG_RUNTIME_DIR",tmp,1)==0);
    {
        live_meter::Bus panel,driver;
        values[74]=300;values[75]=700;values[76]=250;values[77]=650;values[81]=198;
        driver.publish(values,live_meter::stamp());
        uint64_t when=0;live_meter::Samples received{};
        assert(panel.get(received,when)&&received==values);
        assert(live_meter::indexOutput(received,0,false)==300&&live_meter::indexOutput(received,0,true)==700);
        assert(live_meter::indexOutput(received,1,false)==250&&live_meter::indexOutput(received,1,true)==650);
        assert(driver.smoothing()==0&&driver.spreadDeadzone()==0);
        assert(driver.spreadMode()==0);
        for(unsigned i:{0u,2u,1u}){panel.setSpreadMode(i);assert(driver.spreadMode()==i+1);}
        panel.setSpreadDeadzone(true);
        assert(driver.spreadDeadzone()==2);
        panel.setSpreadDeadzone(false);
        assert(driver.spreadDeadzone()==1);
        for(int i=0;i<=100;i++){
            panel.setSmoothing(i);
            panel.setSpread(100-i);
            assert(driver.spread()==unsigned(101-i));
            assert(driver.smoothing()==unsigned(i+1));
            assert(save(path,i)&&load(path)==i);
        }
        assert(!save(path,-1)&&!save(path,101)&&load(path)==100);
        for(int i=101;i<=200;++i){
            panel.setSmoothing(i);
            assert(driver.smoothing()==unsigned(i+1));
            assert(save(path,i,maximum)&&load(path)==i);
            assert(load(path,initialSpread)==initialSpread);
        }
        panel.setSmoothing(201);
        assert(driver.smoothing()==201&&!save(path,201,maximum));
        for(auto invalid:{"","-1","201","0.5","42 bad"}){
            std::ofstream(path)<<invalid;
            assert(load(path)==initial);
        }
    }
    auto pads=live_meter::read(path,true);
    assert(pads[0].low==200&&pads[1].high==1000);
    pads[0]={1,120,610,1};pads[1]={0,360,815,0};
    assert(live_meter::save(path,pads,true));
    auto restored=live_meter::read(path,true);
    assert(restored[0].dynamic==1&&restored[0].low==120&&restored[0].high==610);
    assert(!restored[1].enabled&&restored[1].high==815);
    assert(live_meter::read(path)[0].low==0);
    assert(live_meter::learn(restored[0],{50,50,51,52,52,52,52,53},false));
    assert(restored[0].low==72&&restored[0].high==610&&restored[1].low==360);
    // Bumper manual/learned deadzones are stored apart (FRAME_BUMPER_2):
    // toggling selects the effective value, editing/recording one side
    // never overwrites the other. V1 files read as manual == learned.
    {std::ofstream(path)<<"FRAME_BUMPER_1 1 1 230 810 0 0 200 980\n";}
    auto legacy=live_meter::read(path,true);
    assert(legacy[0].manualLow==230&&legacy[0].learnedLow==230&&legacy[0].low==230);
    legacy[0].manualLow=300;legacy[0].dynamic=0;live_meter::syncLow(legacy[0]);
    assert(legacy[0].low==300&&legacy[0].learnedLow==230);
    assert(live_meter::save(path,legacy,true));
    {std::ifstream in(path);std::string tag;in>>tag;assert(tag=="FRAME_BUMPER_2");}
    auto split=live_meter::read(path,true);
    assert(split[0].manualLow==300&&split[0].learnedLow==230&&split[0].low==300);
    split[0].dynamic=1;live_meter::syncLow(split[0]);
    assert(split[0].low==230&&split[0].manualLow==300); // back to learned, not 0/manual
    // Recording the open position writes only the learned value.
    assert(live_meter::learn(split[0],{150,150,151,152,152,152,152,153},false,true));
    assert(split[0].learnedLow==172&&split[0].low==172&&split[0].manualLow==300);
    split[0].dynamic=0;live_meter::syncLow(split[0]);
    assert(split[0].low==300&&split[0].learnedLow==172);
    // Corrupt v2 falls back to defaults instead of half-applying.
    {std::ofstream(path)<<"FRAME_BUMPER_2 1 1 300 901 810 0 0 200 200 980\n";}
    assert(live_meter::read(path,true)[0].low==200);
    assert(unlink(path.c_str())==0);
    assert(unlink((std::string(tmp)+"/frame-finger-meters-v6").c_str())==0);
    assert(rmdir(tmp)==0);
    std::cout<<"PASS slider geometry, live values, persistence and default\n";
}
