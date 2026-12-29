#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <unistd.h>

namespace finger_smoothing {
constexpr int initial=75,maximum=200,initialSpread=50;
inline constexpr int limit(bool spread){return spread?100:maximum;}
// Slider tracks on the General tab (left column = finger spacing,
// right column = smoothing). Drawing, hit testing and value conversion
// all share these so they cannot drift apart.
struct Track{double left,right,y;int limit;};
constexpr Track spreadTrack{120,420,668,100};
constexpr Track smoothingTrack{720,1010,318,200};
inline int nextMode(int n){return n==0?2:n==2?1:0;}
inline int percent(double x,const Track& track){
    return int(std::lround(std::clamp((x-track.left)/(track.right-track.left),0.,1.)*track.limit));
}
inline bool hit(double x,double py,const Track& track){
    return x>=track.left-20&&x<=track.right+20&&py>=track.y-32&&py<=track.y+32;
}
inline int load(const std::string& path,int fallback,int maxValue=100){
    std::ifstream in(path);int value=0;std::string extra;
    return (in>>value)&&value>=0&&value<=maxValue&&!(in>>extra)?value:fallback;
}
inline int load(const std::string& path){return load(path,initial,maximum);}
inline int loadMode(const std::string& path){
    const int n=load(path,0);
    return n<=2?n:0;
}
inline bool save(const std::string& path,int value,int maxValue=100){
    if(value<0||value>maxValue)return false;
    std::string tmp=path+".tmp-XXXXXX";
    int fd=mkstemp(tmp.data());if(fd<0)return false;
    const auto text=std::to_string(value)+"\n";
    bool ok=write(fd,text.data(),text.size())==static_cast<ssize_t>(text.size());
    if(close(fd)!=0)ok=false;
    if(ok&&std::rename(tmp.c_str(),path.c_str())==0)return true;
    unlink(tmp.c_str());return false;
}
}
