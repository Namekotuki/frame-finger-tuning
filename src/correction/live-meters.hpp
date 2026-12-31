#pragma once
#include <sys/mman.h>
#include "finger-smoothing.hpp"
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <chrono>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <vector>
namespace live_meter {
using Clock=std::chrono::steady_clock;
inline uint64_t stamp(){return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now().time_since_epoch()).count();}
// low is always the effective deadzone. The bumper additionally keeps
// its manual and learned deadzones apart (manualLow/learnedLow, -1 =
// unset) so switching 手動/学習値 never overwrites the other value;
// FRAME_BUMPER_2 stores both, FRAME_BUMPER_1 (one shared low) is read
// as manual == learned == low. Thumb windows leave both unset.
struct Window{int enabled=1,low=0,high=1000,dynamic=0,manualLow=-1,learnedLow=-1;
 bool valid()const{return (enabled==0||enabled==1)&&(dynamic==0||dynamic==1)&&
  low>=0&&low<=900&&high>=250&&high<=1000&&high>=low+50&&
  manualLow>=-1&&manualLow<=900&&learnedLow>=-1&&learnedLow<=900;}};
inline int effectiveLow(const Window& w){
 const int stored=w.dynamic?w.learnedLow:w.manualLow;
 return stored>=0?stored:w.low;
}
inline void syncLow(Window& w){w.low=effectiveLow(w);}
using Config=std::array<Window,2>;
inline constexpr std::array<int,3> origin{{-16,-2,25}};
struct Zones{int enabled=1;std::array<int,3> centre=origin;};
using ZoneConfig=std::array<Zones,2>;
inline ZoneConfig zones(const std::string& file){
 std::ifstream f(file);std::string tag;ZoneConfig c{};
 if(!(f>>tag)||(tag!="FRAME_THUMB_SPACE_1"&&tag!="FRAME_THUMB_SPACE_2"))return {};
 for(auto& s:c){
  if(!(f>>s.enabled)||s.enabled<0||s.enabled>1)return {};
  for(int& x:s.centre)if(!(f>>x)||x< -25||x>25)return {};
  if(tag=="FRAME_THUMB_SPACE_1"&&s.centre[1]==-10)s.centre[1]=origin[1];
 }
 if(f>>tag)return {};
 return c;
}
inline bool saveZones(const std::string& file,const ZoneConfig& cfg){
 std::string tmp=file+".tmp-XXXXXX";int fd=mkstemp(tmp.data());if(fd<0)return false;
 std::ostringstream s;s<<"FRAME_THUMB_SPACE_2";
 for(auto w:cfg){s<<' '<<w.enabled;for(int x:w.centre)s<<' '<<x;}
 auto v=s.str()+"\n";bool ok=write(fd,v.data(),v.size())==static_cast<ssize_t>(v.size());
 if(close(fd)!=0)ok=false;
 if(ok&&!std::rename(tmp.c_str(),file.c_str()))return true;
 unlink(tmp.c_str());return false;
}
inline Config read(const std::string& path,bool bumper=false){
 std::ifstream f(path);std::string tag;Config c{};
 Config defaults{};
 if(bumper)for(auto& w:defaults){w.low=200;w.manualLow=200;w.learnedLow=200;}
 if(!(f>>tag))return defaults;
 const bool bumperV2=bumper&&tag=="FRAME_BUMPER_2";
 if(tag!=(bumper?"FRAME_BUMPER_1":"FRAME_THUMB_1")&&!bumperV2)return defaults;
 for(auto& w:c){
  if(!(f>>w.enabled))return defaults;
  if(bumper&&(!(f>>w.dynamic)||w.dynamic<0||w.dynamic>1))return defaults;
  if(bumperV2){
   if(!(f>>w.manualLow>>w.learnedLow>>w.high))return defaults;
   syncLow(w);
  }else{
   if(!(f>>w.low>>w.high))return defaults;
   if(bumper)w.manualLow=w.learnedLow=w.low;
  }
  if(!w.valid())return defaults;
 }
 if(f>>tag)return defaults;
 return c;
}
inline bool save(const std::string& path,const Config& c,bool bumper=false){
 for(auto w:c){syncLow(w);if(!w.valid())return false;}
 auto tmp=path+".tmp-XXXXXX";int fd=mkstemp(tmp.data());if(fd<0)return false;
 std::ostringstream s;s<<(bumper?"FRAME_BUMPER_2":"FRAME_THUMB_1");
 for(auto w:c){
  s<<" "<<w.enabled;
  if(bumper)s<<" "<<w.dynamic<<" "<<(w.manualLow>=0?w.manualLow:w.low)
             <<" "<<(w.learnedLow>=0?w.learnedLow:w.low);
  else s<<" "<<w.low;
  s<<" "<<w.high;
 }
 auto body=s.str()+"\n";bool ok=write(fd,body.data(),body.size())==static_cast<ssize_t>(body.size());
 if(close(fd)!=0)ok=false;
 if(ok&&!std::rename(tmp.c_str(),path.c_str()))return true;
 unlink(tmp.c_str());return false;
}
// Recording the open position writes only the learned deadzone (the
// manual value is kept); recording the bent position writes the max.
// Thumb windows have no manual/learned split, so both follow low.
inline bool learn(Window& w,std::vector<int> v,bool full,bool bumper=false){
 if(v.size()<8)return false;
 std::sort(v.begin(),v.end());
 int n=v[v.size()/2];
 if(n<0||n>1000||v[v.size()*4/5]-v[v.size()/5]>150)return false;
 Window fresh=w;fresh.enabled=1;
 if(full)fresh.high=n;
 else{
  fresh.learnedLow=n==0?10:n+20;
  if(!bumper)fresh.manualLow=fresh.learnedLow;
 }
 syncLow(fresh);
 if(!fresh.valid())return false;
 w=fresh;return true;
}
// Shared local data page. The writer never waits for a dashboard reader.
// v6 adds filtered pad levels (74..77) and travel (78..81), in
// left/right pairs. Never reinterpret the controls of a v5 page.
constexpr unsigned sampleCount=82;
struct Page{uint64_t seq,at,visibleUntil,painted,lastAge,draws;int values[sampleCount];uint32_t smoothingPlusOne, spreadPlusOne, spreadDeadzonePlusOne, spreadModePlusOne;};
using Samples=std::array<int,sampleCount>;
// Keep drawing, pointer targets and partial texture uploads aligned.
inline constexpr int rowTop(int finger){return 148+finger*98;}
// Both channels are raw normalized scalars. Never learn a pad from the
// combined index meter or from the native curl estimate.
inline int indexPad(const Samples& values,unsigned side,bool bumper){
 return values[bumper?64+5*side:72+side];
}
inline int indexOutput(const Samples& values,unsigned side,bool bumper){
 return values[74+2*side+unsigned(bumper)];
}
inline int padMaximum(std::vector<int> values,int low){
 if(values.size()<8)return 0;
 std::sort(values.begin(),values.end());
 const int middle=values[values.size()/2];
 if(values[values.size()*4/5]-values[values.size()/5]>150||
    middle<250||middle>1000||middle<low+200)return 0;
 return middle;
}
class Bus{
 Page* p=nullptr;
public:
 Bus(){
  const auto* runtime=std::getenv("XDG_RUNTIME_DIR");
  std::string path=runtime&&*runtime?runtime:("/run/user/"+std::to_string(getuid()));
  path+="/frame-finger-meters-v6";
  int fd=open(path.c_str(),O_CREAT|O_RDWR|O_CLOEXEC|O_NOFOLLOW,0600);
  if(fd<0)return;
  struct stat st{};
  if(fstat(fd,&st)==0&&S_ISREG(st.st_mode)&&st.st_uid==getuid()&&!(st.st_mode&0077)&&
     st.st_nlink==1&&(st.st_size==4096||(!st.st_size&&ftruncate(fd,4096)==0))){
   auto* m=mmap(nullptr,4096,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
   if(m!=MAP_FAILED)p=static_cast<Page*>(m);
  }
  close(fd);
 }
 ~Bus(){if(p)munmap(p,4096);}
 Bus(const Bus&)=delete;
 // Zero means no panel has published a value. The driver also reads the saved
 // setting at startup, so a hidden dashboard does not need to stay visible.
 void setSmoothing(unsigned percent){
  if(p&&percent<=finger_smoothing::maximum)__atomic_store_n(&p->smoothingPlusOne,percent+1,__ATOMIC_RELEASE);
 }
 unsigned smoothing()const{return p?__atomic_load_n(&p->smoothingPlusOne,__ATOMIC_ACQUIRE):0;}
 void setSpread(unsigned percent){
  if(p&&percent<=100)__atomic_store_n(&p->spreadPlusOne,percent+1,__ATOMIC_RELEASE);
 }
 unsigned spread()const{return p?__atomic_load_n(&p->spreadPlusOne,__ATOMIC_ACQUIRE):0;}
 void setSpreadMode(unsigned mode){
  if(p&&mode<=2)__atomic_store_n(&p->spreadModePlusOne,mode+1,__ATOMIC_RELEASE);
 }
 unsigned spreadMode()const{return p?__atomic_load_n(&p->spreadModePlusOne,__ATOMIC_ACQUIRE):0;}
 void setSpreadDeadzone(bool on){
  if(p)__atomic_store_n(&p->spreadDeadzonePlusOne,on?2u:1u,__ATOMIC_RELEASE);
 }
 unsigned spreadDeadzone()const{return p?__atomic_load_n(&p->spreadDeadzonePlusOne,__ATOMIC_ACQUIRE):0;}
 void visible(bool on){if(p)__atomic_store_n(&p->visibleUntil,on?stamp()+400000:0,__ATOMIC_RELEASE);}
 bool requested(uint64_t t){return p&&__atomic_load_n(&p->visibleUntil,__ATOMIC_ACQUIRE)>t;}
 void publish(const Samples& a,uint64_t t){
  if(!p)return;
  uint64_t v=__atomic_load_n(&p->seq,__ATOMIC_RELAXED)&~1ULL;
  __atomic_store_n(&p->seq,v+1,__ATOMIC_SEQ_CST);__atomic_thread_fence(__ATOMIC_SEQ_CST);
  __atomic_store_n(&p->at,t,__ATOMIC_RELAXED);
  for(unsigned i=0;i<a.size();++i)__atomic_store_n(&p->values[i],a[i],__ATOMIC_RELAXED);
  __atomic_store_n(&p->seq,v+2,__ATOMIC_RELEASE);
 }
 bool get(Samples& dest,uint64_t& when){
  if(!p)return false;
  auto v=__atomic_load_n(&p->seq,__ATOMIC_ACQUIRE);if(!v||(v&1))return false;
  auto t=__atomic_load_n(&p->at,__ATOMIC_RELAXED);Samples tmp{};
  for(unsigned i=0;i<tmp.size();++i)tmp[i]=__atomic_load_n(&p->values[i],__ATOMIC_RELAXED);
  __atomic_thread_fence(__ATOMIC_ACQUIRE);
  if(__atomic_load_n(&p->seq,__ATOMIC_ACQUIRE)!=v||stamp()-t>180000)return false;
  for(int x:tmp)if(x< -1||x>1000)return false;
  when=t;dest=tmp;return true;
 }
 void painted(uint64_t t){
  if(!p||!t)return;
  auto now=stamp();
  __atomic_store_n(&p->painted,now,__ATOMIC_RELAXED);
  __atomic_store_n(&p->lastAge,now-t,__ATOMIC_RELAXED);
  __atomic_add_fetch(&p->draws,1,__ATOMIC_RELAXED);
 }
};
}
