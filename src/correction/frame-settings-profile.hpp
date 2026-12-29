#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>
namespace frame_settings {
struct Finger {bool selected=false,dynamic=false;double threshold=.2,fullTouch=1.;};
struct Profile {bool requested=false;std::array<Finger,8> fingers{};uint64_t baselineReset=0;};
inline constexpr double indexDeadzone=.20;
inline void resetIndexCurl(Profile& profile){
    for(unsigned row:{0u,4u}){
        auto& f=profile.fingers[row];
        f.selected=true;f.dynamic=false;f.threshold=indexDeadzone;
    }
}
inline bool hasFullTouch(unsigned row){return row<8;}
// Numeric-entry parsing for the detail/separation keyboards. Accepts
// optional surrounding spaces and a sign; saturates instead of
// overflowing so a huge entry clamps to the range end like any other
// out-of-range value. Trailing junk is rejected (returns false) so
// the caller can say so instead of silently ignoring the entry.
inline bool parsePercentInput(const std::string& text,int& value){
    size_t i=0;
    while(i<text.size()&&(text[i]==' '||text[i]=='\t'))++i;
    bool negative=false;
    if(i<text.size()&&(text[i]=='-'||text[i]=='+'))negative=text[i++]=='-';
    if(i>=text.size()||text[i]<'0'||text[i]>'9')return false;
    long long parsed=0;
    while(i<text.size()&&text[i]>='0'&&text[i]<='9'){
        parsed=std::min(100000LL,parsed*10+(text[i++]-'0'));
    }
    while(i<text.size()&&(text[i]==' '||text[i]=='\t'))++i;
    if(i!=text.size())return false;
    value=int(negative?-parsed:parsed);
    return true;
}
// Detail-panel marker/numeric edit in display percent. displayLow is
// the deadzone the panel shows (dynamic cutoff while learning, else
// the manual threshold); pushing is judged against it, not a stale
// stored threshold, so display and saved values agree.
//  - Deadzone edit is explicit: it becomes the manual threshold and
//    pushes max up to keep the 10% gap.
//  - Max edit never flips dynamic to manual: while dynamic it clamps
//    at displayLow+10 instead of pushing the deadzone down. While
//    manual it pushes the threshold down as before.
//  - selected is never touched: editing an off finger's values does
//    not switch it on.
// Returns the percent actually applied (after clamping).
inline int applyMarkerEdit(Finger& finger,int kind,int value,int displayLow){
    int dz=int(std::lround(finger.threshold*100));
    int mx=int(std::lround(finger.fullTouch*100));
    if(kind==0){
        dz=std::clamp(value,0,90);
        if(dz>mx-10)mx=dz+10;
        finger.threshold=dz/100.;finger.dynamic=false;finger.fullTouch=mx/100.;
        return dz;
    }
    mx=std::clamp(value,25,100);
    if(finger.dynamic){
        const int low=displayLow>=0?displayLow:dz;
        mx=std::min(100,std::max(mx,low+10));
    }else if(mx<dz+10){
        dz=mx-10;finger.threshold=dz/100.;
    }
    finger.fullTouch=mx/100.;
    return mx;
}
inline bool parse(const std::string& text,Profile& result){
    if(text.size()>4096)return false;
    std::istringstream input(text);std::string tag,extra;int requested=-1;
    Profile next;
    if(!(input>>tag>>requested)||(tag!="FRAME_FINGER_PROFILE_1"&&tag!="FRAME_FINGER_PROFILE_2"&&tag!="FRAME_FINGER_PROFILE_3"&&tag!="FRAME_FINGER_PROFILE_4")||
       (requested!=0&&requested!=1))return false;
    const bool extended=tag!="FRAME_FINGER_PROFILE_1";
    if(tag=="FRAME_FINGER_PROFILE_3"&&(!(input>>next.baselineReset)||!next.baselineReset))return false;
    const bool all=tag=="FRAME_FINGER_PROFILE_4";
    if(all&&!(input>>next.baselineReset))return false;
    next.requested=requested==1;
    for(unsigned row=0;row<8;++row){
        int side=-1,finger=-1,selected=-1;std::string mode;double threshold=0;
        if(!(input>>side>>finger>>selected>>mode>>threshold)||side!=int(row/4)||finger!=int(row%4)||
           (selected!=0&&selected!=1)||(mode!="manual"&&mode!="dynamic")||
           !std::isfinite(threshold)||threshold<0||threshold>.9)return false;
        next.fingers[row]={selected==1,mode=="dynamic",threshold};
        if(extended&&(all||row%4>=2)){
            auto& full=next.fingers[row].fullTouch;
            if(!(input>>full)||!std::isfinite(full)||full<.25||full>1.)return false;
        }
    }
    if(input>>extra)return false;
    result=next;return true;
}
inline std::string serialize(const Profile& profile){
    bool extended=profile.baselineReset!=0,all=false;
    for(unsigned row=0;row<8;++row){
        const double full=profile.fingers[row].fullTouch;
        if(!std::isfinite(full)||full<.25||full>1.||(!hasFullTouch(row)&&full!=1.))return {};
        extended|=full!=1.;all|=row%4<2&&full!=1.;
    }
    std::ostringstream output;
    output<<(all?"FRAME_FINGER_PROFILE_4 ":profile.baselineReset?"FRAME_FINGER_PROFILE_3 ":extended?"FRAME_FINGER_PROFILE_2 ":"FRAME_FINGER_PROFILE_1 ")
        <<profile.requested;
    if(all||profile.baselineReset)output<<' '<<profile.baselineReset;
    output<<'\n'<<std::setprecision(17);
    for(unsigned row=0;row<8;++row){
        const auto& entry=profile.fingers[row];
        if(!std::isfinite(entry.threshold)||entry.threshold<0||entry.threshold>.9)return {};
        output<<row/4<<' '<<row%4<<' '<<entry.selected<<' '<<(entry.dynamic?"dynamic":"manual")<<' '<<entry.threshold;
        if(extended&&(all||row%4>=2))output<<' '<<entry.fullTouch;
        output<<'\n';
    }
    return output.str();
}
}
