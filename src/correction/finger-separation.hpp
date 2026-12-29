#pragma once
#include "live-meters.hpp"
#include "frame-settings-profile.hpp"
#include "frame-dynamic-baselines.hpp"
#include "finger-deadzone.hpp"
namespace separation {
using Range=std::array<int,4>;
using Sample=live_meter::Samples;
inline Range ranges(const Sample& s,int side){
    int i=48+side*4;return {s[i],s[i+1],s[i+2],s[i+3]};
}
inline bool wide(const Range& w){
    return w[0]>=0&&w[2]>=0&&w[1]<=1000&&w[3]<=1000&&w[1]-w[0]>=200&&w[3]-w[2]>=200;
}
// Window of a hand that has never been calibrated. The driver only
// applies leak rates while the saved window matches the current
// calibration window (stale guard), so a preset saved with this
// default stays inert until a calibration window is adopted.
inline constexpr Range defaultWindow{0,1000,0,1000};
struct Hand {
    bool saved=false;
    int mode=0; // 0 off, 1 legacy simple preset (old files only), 2 leak rates active
    std::array<int,2> leak{}; // ring into pinky, pinky into ring (per mille)
    Range window{0,1000,0,1000};
    // Last measured values, kept across restarts so "restore measured"
    // works after manual edits and relaunches. -1 = never measured.
    std::array<int,2> measured{{-1,-1}};
    Range measuredWindow{0,1000,0,1000};
    bool valid()const{
        if((mode==2&&!saved)||mode<0||mode>2||!wide(window))return false;
        for(int j=0;j<2;++j)
            if(leak[j]<0||leak[j]>600||measured[j]<-1||measured[j]>600)return false;
        return (measured[0]<0&&measured[1]<0)||wide(measuredWindow);
    }
};
using Config=std::array<Hand,2>;
inline bool enabled(const Config& c){return c[0].mode==2||c[1].mode==2;}
// Adopt the current calibration window so the saved leak rates take
// effect as-is. Callers do this only on an explicit user intent to
// apply the current values (preset, toggle on, restore measured,
// calibration just recorded, legacy migration); a window that drifts
// by other edits stays stale and the driver keeps refusing it, which
// is what surfaces the "retest" state instead of silently applying a
// measurement taken under a different window. Returns true if the
// window changed. An uncalibrated (not wide) current window is never
// adopted, so the previous/default window is kept until recording.
inline bool adoptWindow(Hand& h,const Range& current){
    if(h.mode!=2||!wide(current)||h.window==current)return false;
    h.window=current;return true;
}
// A preset/fresh/reset hand that was never measured and still carries
// the default window may adopt the first real calibration window it
// sees: no measurement is tied to the default, so this cannot
// misapply a stale measurement, and it makes the preset effective
// after recording (or immediately on an already-calibrated install).
inline bool autoAdoptable(const Hand& h){
    return h.mode==2&&h.window==defaultWindow&&h.measured[0]<0&&h.measured[1]<0;
}
// Only a legacy mode=1 hand needs the startup rewrite; an old-format
// file without one is left alone and upgraded on the next user save.
inline bool needsMigration(const Config& c){return c[0].mode==1||c[1].mode==1;}
// Fresh installs and "reset all settings": separation on, both leak
// rates at the simple-preset 25%, window left at the uncalibrated
// default (adopted once a calibration window exists; see
// autoAdoptable). No deadzone is written any more.
inline Config presetConfig(){
    Config c{};
    for(auto& h:c){h.saved=true;h.mode=2;h.leak={250,250};}
    return c;
}
inline bool isPreset(const frame_settings::Profile& p,int side){
    for(int i=2;i<4;++i){
        const auto& f=p.fingers[4*side+i];
        if(!f.selected||f.dynamic||std::abs(f.threshold-.25)>1e-6)return false;
    }
    return true;
}
// Migrate a legacy mode=1 hand (simple preset used to write a 25%
// deadzone into the profile) to leak rates without changing the user's
// effective correction more than necessary:
//  - profile still holds exactly the preset deadzone: clear it and use
//    25% leak instead (same intent, new mechanism).
//  - no deadzone in the way (unset or finger disabled): 25% leak.
//  - user customised the deadzone / uses dynamic learning: keep the
//    profile untouched and start from 0% leak so nothing doubles up.
inline bool migrateLegacy(frame_settings::Profile& p,Config& cfg){
    bool changed=false;
    for(int side=0;side<2;++side){
        auto& h=cfg[side];
        if(h.mode!=1)continue;
        changed=true;
        h.mode=2;h.saved=true;
        if(isPreset(p,side)){
            for(int i=2;i<4;++i){
                auto& f=p.fingers[4*side+i];
                f.selected=true;f.dynamic=false;f.threshold=0.;
            }
            h.leak={250,250};
        }else{
            bool blocked=false;
            for(int i=2;i<4;++i){
                const auto& f=p.fingers[4*side+i];
                blocked|=f.selected&&(f.dynamic||f.threshold>0.);
            }
            h.leak=blocked?std::array<int,2>{0,0}:std::array<int,2>{250,250};
        }
    }
    return changed;
}
// ok (when given) distinguishes a corrupt/unreadable file from a
// valid all-off config, which otherwise look identical; callers must
// not silently treat corruption as "user turned it off".
inline Config read(const std::string& file,bool* legacy=nullptr,bool* ok=nullptr){
    if(ok)*ok=false;
    std::ifstream f(file);std::string tag;Config c{};
    if(!(f>>tag)||(tag!="FRAME_SEPARATION_1"&&tag!="FRAME_SEPARATION_2"&&tag!="FRAME_SEPARATION_3"))return {};
    const bool old=tag!="FRAME_SEPARATION_3";
    for(auto& h:c){
        if(!(f>>h.saved>>h.mode>>h.leak[0]>>h.leak[1]))return {};
        for(int& x:h.window)if(!(f>>x))return {};
        if(!old){
            if(!(f>>h.measured[0]>>h.measured[1]))return {};
            for(int& x:h.measuredWindow)if(!(f>>x))return {};
        }else if(h.mode==2){
            // Old files did not store measured values separately; the
            // saved leak rates are the last measured ones.
            h.measured=h.leak;h.measuredWindow=h.window;
        }
        if(!h.valid())return {};
    }
    if(f>>tag)return {};
    if(legacy)*legacy=old;
    if(ok)*ok=true;
    return c;
}
inline bool save(const std::string& file,const Config& c){
    std::ostringstream body;body<<"FRAME_SEPARATION_3";
    for(auto h:c){
        if(!h.valid())return false;
        body<<' '<<h.saved<<' '<<h.mode<<' '<<h.leak[0]<<' '<<h.leak[1];
        for(int x:h.window)body<<' '<<x;
        body<<' '<<h.measured[0]<<' '<<h.measured[1];
        for(int x:h.measuredWindow)body<<' '<<x;
    }
    std::string tmp=file+".tmp-XXXXXX";int fd=mkstemp(tmp.data());if(fd<0)return false;
    std::string s=body.str()+"\n";bool ok=write(fd,s.data(),s.size())==static_cast<ssize_t>(s.size());
    if(close(fd)!=0)ok=false;
    if(ok&&!std::rename(tmp.c_str(),file.c_str()))return true;
    unlink(tmp.c_str());return false;
}
struct Capture {
    Range window{};
    std::vector<int> bend,adjacent;
    bool changed=false;
    void add(const Sample& s,int side,int direction){
        int a=s[44+2*side+direction],b=s[44+2*side+1-direction];
        if(a<0||b<0)return;
        if(bend.empty())window=ranges(s,side);
        if(ranges(s,side)!=window)changed=true;
        bend.push_back(a);adjacent.push_back(b);
    }
    int learn()const{
        auto n=bend.size();if(n<12||changed||!wide(window))return -1;
        auto a=bend,b=adjacent;
        std::sort(a.begin(),a.end());std::sort(b.begin(),b.end());
        if(a[n/5]<750||a[4*n/5]-a[n/5]>130||b[4*n/5]-b[n/5]>110)return -1;
        int ratio=(1000*b[n/2]+a[n/2]/2)/a[n/2];
        return ratio>600?-1:ratio<30?0:ratio;
    }
};
struct Draft {
    Hand hand{};unsigned steps=0;
    bool accept(const Capture& capture,int direction){
        int value=capture.learn();if(value<0)return false;
        if(hand.window!=capture.window)steps=0;
        hand.window=capture.window;hand.mode=2;hand.saved=true;hand.leak[direction]=value;
        hand.measured[direction]=value;hand.measuredWindow=capture.window;
        steps|=1u<<direction;return true;
    }
};
}
