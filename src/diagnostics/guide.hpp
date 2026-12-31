#pragma once
#include <cstdio>
#include <cstdlib>
// Shared by the live dashboard and its offline rendering tests.
namespace guide {
using Clock=std::chrono::steady_clock;
using Time=Clock::time_point;
struct Progress {
 bool busy=false, preparing=false, saving=false;
 int tenth=0;
 double fraction=0;
};
inline Progress progress(Time now,Time at,bool busy,bool prepare,double preparation=2000.){
 if(!busy)return {};
 const double ms=std::chrono::duration<double,std::milli>(now-at).count();
 const double left=prepare?std::max(0.,-ms):std::max(0.,1500.-ms);
 return {true,prepare,!prepare&&ms>=1500.,int(std::ceil(left/100.)),std::clamp(1.-left/(prepare?preparation:1500.),0.,1.)};
}
inline std::string remaining(const Progress& state){return std::to_string(state.tenth/10)+"."+std::to_string(state.tenth%10)+" s";}
inline bool problem(const std::string& s){for(auto k:{"失败","没有","不足","未能","请先","请等待","无法","取消","未成功","重试","重测","请重做","再試行","再測定","キャンセル","できません","失敗","不足","不安定","もう一度","未完了","Retry","failed","Failed","Wait for","cancelled","not ready","not be confirmed","Not enough"})if(s.find(k)!=std::string::npos)return true;return false;}
// Preview-only guard: record drawn text rects so later opaque boxes or
// other text covering them are reported (FFT_WARN_TEXT_OVERFLOW=1).
struct TextRect{double x,y,w,h;std::string s;};
inline std::vector<TextRect>& textRects(){static std::vector<TextRect> v;return v;}
inline bool& textCheck(){static bool on=false;return on;}
inline void setTextCheck(bool on){textCheck()=on;if(on)textRects().clear();}
inline bool warnOverflow();
inline void warnCovered(double x,double y,double w,double h,const char* what){
 if(!textCheck()||!warnOverflow())return;
 for(const auto& t:textRects()){
  const double ox=std::min(x+w,t.x+t.w)-std::max(x,t.x);
  const double oy=std::min(y+h,t.y+t.h)-std::max(y,t.y);
  if(ox>3&&oy>3&&ox*oy>40)
   std::fprintf(stderr,"[text-covered] %s covers %.0fx%.0f of: %s\n",what,ox,oy,t.s.c_str());
 }
}
inline void box(cairo_t* cr,double x,double y,double w,double h,double r,double a,double b,double c){
 warnCovered(x,y,w,h,"box");
 cairo_new_sub_path(cr);cairo_arc(cr,x+w-r,y+r,r,-1.5708,0);cairo_arc(cr,x+w-r,y+h-r,r,0,1.5708);
 cairo_arc(cr,x+r,y+h-r,r,1.5708,3.14159);cairo_arc(cr,x+r,y+r,r,3.14159,4.71239);cairo_close_path(cr);cairo_set_source_rgb(cr,a,b,c);cairo_fill(cr);
}
// Preview builds set FFT_WARN_TEXT_OVERFLOW=1 to catch text that only
// fits by shrinking, or that runs past the 1200px panel edge.
inline bool warnOverflow(){
 static const bool on=std::getenv("FFT_WARN_TEXT_OVERFLOW")!=nullptr;
 return on;
}
inline void fit(cairo_t* cr,double x,double y,double w,double size,const std::string& s,double r=.93,double g=.96,double b=.99,bool center=false){
 size*=1.18; // VR readability: ~18% larger than the previous panel text
 cairo_text_extents_t ext{};cairo_set_font_size(cr,size);cairo_text_extents(cr,s.c_str(),&ext);
 if(warnOverflow()&&(ext.width>w*1.08||x+w>1200.))
  std::fprintf(stderr,"[text-overflow] x=%.0f w=%.0f text=%.0fpx: %s\n",x,w,ext.width,s.c_str());
 if(ext.width>w){size*=w/std::max(1.,ext.width);cairo_set_font_size(cr,size);cairo_text_extents(cr,s.c_str(),&ext);}
 const double tx=x+(center?(w-ext.width)/2:0);
 if(textCheck()&&warnOverflow()){
  for(const auto& t:textRects()){
   const double ox=std::min(tx+ext.width,t.x+t.w)-std::max(tx,t.x);
   const double oy=std::min(y,t.y+t.h)-std::max(y-size,t.y);
   if(ox>3&&oy>3&&ox*oy>40)
    std::fprintf(stderr,"[text-overlap] '%s' overlaps '%s' by %.0fx%.0f\n",s.c_str(),t.s.c_str(),ox,oy);
  }
  textRects().push_back({tx,y-size,ext.width,size,s});
 }
 cairo_set_source_rgb(cr,r,g,b);cairo_move_to(cr,tx-ext.x_bearing,y);cairo_show_text(cr,s.c_str());
}
// Wrap long explanations instead of shrinking them. Breaks at spaces when
// present and between CJK characters otherwise. Returns the line count.
inline int wrap(cairo_t* cr,double x,double y,double w,double size,double lineH,const std::string& s,
                double r=.72,double g=.82,double b=.89,int maxLines=4){
 const double px=size*1.18;
 cairo_set_font_size(cr,px);
 auto width=[&](const std::string& t){cairo_text_extents_t e{};cairo_text_extents(cr,t.c_str(),&e);return e.width;};
 std::vector<std::string> lines;std::string line;
 for(size_t i=0;i<s.size();){
  size_t n=1;const unsigned char c=static_cast<unsigned char>(s[i]);
  if(c>=0xf0)n=4;else if(c>=0xe0)n=3;else if(c>=0xc0)n=2;
  if(i+n>s.size())n=s.size()-i;
  std::string ch=s.substr(i,n);i+=n;
  if(ch=="\n"){lines.push_back(line);line.clear();continue;}
  const bool noBreak=ch=="、"||ch=="。"||ch=="・"||ch=="）"||ch=="」"||ch=="％"||ch=="%";
  if(!line.empty()&&!noBreak&&width(line+ch)>w){
   // Prefer breaking at the last space inside the current line.
   const size_t sp=line.rfind(' ');
   if(sp!=std::string::npos&&sp>line.size()/3){
    lines.push_back(line.substr(0,sp));
    line=line.substr(sp+1);
    if(ch==" ")continue;
   }else{
    lines.push_back(line);line.clear();
    if(ch==" ")continue;
   }
  }
  line+=ch;
 }
 if(!line.empty())lines.push_back(line);
 if(warnOverflow()&&int(lines.size())>maxLines)
  std::fprintf(stderr,"[text-overflow] wrap needs %zu lines, max %d: %s\n",lines.size(),maxLines,s.c_str());
 int shown=0;
 for(const auto& l:lines){
  if(shown>=maxLines)break;
  fit(cr,x,y+shown*lineH,w,size,l,r,g,b);
  ++shown;
 }
 return shown;
}
// Button states: 1 = on/main (green), 2 = done (dark green), 3 = danger
// (red), -1 = disabled (dim), 0 = normal.
inline void action(cairo_t* cr,std::vector<Button>& buttons,int id,double x,double y,double w,double h,const std::string& label,int state=0,double textSize=21){
 buttons.push_back({x,y,w,h,id,label});
 if(state==1)box(cr,x,y,w,h,12,.35,.90,.75);
 else if(state==2)box(cr,x,y,w,h,12,.06,.33,.30);
 else if(state==3)box(cr,x,y,w,h,12,.45,.16,.20);
 else if(state<0)box(cr,x,y,w,h,12,.14,.185,.23);
 else box(cr,x,y,w,h,12,.17,.24,.31);
 if(state==1)fit(cr,x+8,y+h/2+std::max(24.,textSize)*.42,w-16,std::max(24.,textSize),label,.045,.14,.15,true);
 else fit(cr,x+10,y+h/2+textSize*.43,w-20,textSize,label,state<0?.59:.92,state<0?.66:.97,state<0?.70:.98,true);
}
// Button with a smaller explanatory sub-label under the main label.
inline void actionSub(cairo_t* cr,std::vector<Button>& buttons,int id,double x,double y,double w,double h,
                      const std::string& label,const std::string& sub,int state=0){
 buttons.push_back({x,y,w,h,id,label});
 if(state==1)box(cr,x,y,w,h,12,.35,.90,.75);
 else if(state==3)box(cr,x,y,w,h,12,.45,.16,.20);
 else if(state<0)box(cr,x,y,w,h,12,.14,.185,.23);
 else box(cr,x,y,w,h,12,.17,.24,.31);
 const bool on=state==1;
 fit(cr,x+8,y+h/2-2,w-16,21,label,on?.045:.92,on?.14:.97,on?.15:.98,true);
 fit(cr,x+8,y+h/2+24,w-16,15,sub,on?.10:.62,on?.30:.72,on?.30:.80,true);
}
// On/off toggle: green with a knob when on, normal button colour when off.
inline void toggle(cairo_t* cr,std::vector<Button>& buttons,int id,double x,double y,double w,double h,
                   const std::string& label,bool on){
 buttons.push_back({x,y,w,h,id,label});
 if(on)box(cr,x,y,w,h,12,.35,.90,.75);else box(cr,x,y,w,h,12,.17,.24,.31);
 fit(cr,x+16,y+h/2+9,w-84,21,label,on?.045:.92,on?.14:.97,on?.15:.98);
 box(cr,x+w-64,y+h/2-14,48,28,14,on?.10:.20,on?.35:.30,on?.32:.38);
 cairo_arc(cr,x+w-64+(on?34:14),y+h/2,10,0,6.283185);
 cairo_set_source_rgb(cr,on?.85:.75,on?.98:.82,on?.92:.88);cairo_fill(cr);
}
// Horizontal slider on an explicit track (general tab columns).
inline void slider(cairo_t* cr,const finger_smoothing::Track& track,int percent,bool drag,bool dim=false){
 const double x=track.left+(track.right-track.left)*percent/track.limit;
 box(cr,track.left,track.y-5,track.right-track.left,10,5,.19,.28,.36);
 if(percent>0)box(cr,track.left,track.y-5,x-track.left,10,std::min(5.,(x-track.left)/2),
                  dim?.20:.35,dim?.45:.90,dim?.42:.75);
 for(int i=0;i<=4;i++){
  cairo_arc(cr,track.left+(track.right-track.left)*i/4.,track.y,2.4,0,6.283185);
  cairo_set_source_rgba(cr,.88,.97,1.,.75);cairo_fill(cr);
 }
 cairo_arc(cr,x,track.y,drag?18:15,0,6.283185);
 cairo_set_source_rgb(cr,dim?.30:.38,dim?.55:.94,dim?.50:.78);cairo_fill(cr);
 cairo_arc(cr,x,track.y,6,0,6.283185);cairo_set_source_rgb(cr,.06,.19,.20);cairo_fill(cr);
}
inline void banner(cairo_t* cr,const std::string& label,bool warn,double y){
 box(cr,24,y,1152,66,12,warn?.26:.06,warn?.19:.24,warn?.12:.23);
 box(cr,36,y+15,6,36,3,warn?1.:.35,warn?.72:.92,warn?.35:.76);
 wrap(cr,60,y+28,1092,19,26,label,warn?1.:.68,warn?.82:.99,warn?.55:.88,2);
}
// Calibration / measurement modal. target and status name only what is
// actually being recorded (one hand, one finger, the bumper, ...), so a
// one-hand recording never looks like both hands are being measured.
inline void modal(cairo_t* cr,std::vector<Button>& buttons,const Progress& p,bool zh,
                  const std::string& pose,const std::string& target,
                  const std::string& status,
                  const std::string& note,int cancel){
 cairo_set_source_rgba(cr,.01,.035,.06,.81);cairo_paint(cr);buttons.clear();textRects().clear();
 box(cr,108,180,984,700,28,.09,.14,.192);
 fit(cr,168,252,864,20,target,.43,.91,.78,true);
 wrap(cr,268,326,664,30,44,pose,.93,.97,.99,3);
 const int seconds=int(std::ceil(p.tenth/10.));
 fit(cr,168,500,864,p.saving?44:88,p.saving?(zh?cj("请稍候","お待ちください"):"Please wait"):std::to_string(seconds),.97,.99,1.,true);
 fit(cr,168,548,864,19,p.preparing?(zh?cj("请做好准备","準備してください"):"Get ready")
    :(zh?cj("请保持不动（测量中 1.5 秒）","そのまま動かさないでください（測定中 1.5秒）"):"Hold still (measuring, 1.5 s)"),.7,.80,.89,true);
 box(cr,190,578,820,18,9,.18,.25,.32);
 if(p.fraction>.002)box(cr,190,578,820*p.fraction,18,std::min(9.,410*p.fraction),.33,.89,.74);
 box(cr,320,624,560,64,12,.12,.17,.23);
 fit(cr,344,664,512,20,status,.55,.90,.80,true);
 if(cancel>=0)action(cr,buttons,cancel,425,716,350,66,zh?cj("取消","キャンセル"):"Cancel",3);
 else fit(cr,168,758,864,20,zh?cj("请保持面板开启，完成后自动保存。","ダッシュボードを開いたままにしてください。結果は自動で保存されます。"):"Keep the dashboard open. Results save automatically.",.72,.80,.87,true);
 wrap(cr,208,824,784,17,25,note,.62,.72,.80,2);
}
// Quick setup meters: blue = raw input, green = output, number = output.
inline void meters(cairo_t* cr,bool zh,const live_meter::Samples& live,double y0){
 const char* cn[]={cj("拇指","親指"),cj("食指","人差し指"),cj("中指","中指"),cj("无名指","薬指"),cj("小拇指","小指")};const char* en[]={"Thumb","Index","Middle","Ring","Pinky"};
 for(int side=0;side<2;++side){double x=24+588*side;
  box(cr,x,y0,564,392,17,.092,.137,.185);
  fit(cr,x+24,y0+48,180,26,side?(zh?cj("右手","右手"):"Right hand"):(zh?cj("左手","左手"):"Left hand"));
  bool synced=false;
  for(int j=0;j<5;++j)synced|=live[side*16+1+j*3]>=0;
  fit(cr,x+364,y0+44,176,18,synced?(zh?cj("同步中","同期中"):"Synced"):(zh?cj("等待输入","入力待ち"):"Waiting"),
      synced?.43:.95,synced?.92:.81,synced?.74:.49,true);
  for(int j=0;j<5;++j){int k=side*16+1+j*3;int raw=live[k],out=live[k+1];double y=y0+84+62*j;
   fit(cr,x+24,y+22,96,21,zh?cn[j]:en[j],.84,.90,.94);
   for(int row=0;row<2;++row){int value=row?out:raw;double h=row?12:7;double top=y+(row?14:0);
    box(cr,x+132,top,300,h,3,.16,.22,.28);
    if(value>0){double w=300*std::min(1000,value)/1000.;box(cr,x+132,top,w,h,std::min(3.,w/2),row?.32:.27,row?.90:.65,row?.74:.99);}}
   fit(cr,x+448,y+25,92,26,out<0?"—":std::to_string((out+5)/10)+"%",.43,.92,.79,true);
  }
 }
}
// Narrow / neutral / wide hand silhouettes for the finger-spacing card.
inline void handShape(cairo_t* cr,double cx,double cy,double scale,double fan,double r,double g,double b){
 cairo_set_source_rgb(cr,r,g,b);cairo_set_line_cap(cr,CAIRO_LINE_CAP_ROUND);
 cairo_rectangle(cr,cx-22*scale,cy-2*scale,44*scale,42*scale);cairo_fill(cr);
 const double base[4]={-16,-5.5,5.5,16},len[4]={34,42,38,28};
 cairo_set_line_width(cr,10*scale);
 for(int i=0;i<4;++i){
  cairo_move_to(cr,cx+base[i]*scale,cy+4*scale);
  cairo_line_to(cr,cx+(base[i]+(i-1.5)*fan)*scale,cy+(4-len[i])*scale);cairo_stroke(cr);
 }
 cairo_set_line_width(cr,11*scale);
 cairo_move_to(cr,cx-18*scale,cy+26*scale);
 cairo_line_to(cr,cx-(30+fan*1.4)*scale,cy+(8-fan)*scale);cairo_stroke(cr);
}
inline void spreadDiagram(cairo_t* cr,bool zh,double x,double y,double w){
 const double fans[3]={1.,6.,13.};
 const char* labels[3]={zh?cj("窄","狭い"):"Narrow",zh?cj("中立","中立"):"Neutral",zh?cj("宽","広い"):"Wide"};
 const char* subs[3]={zh?cj("扳机值更强","トリガーの値が強い"):"Trigger value stronger",
                      zh?cj("差不多","同じくらい"):"About even",
                      zh?cj("肩键值更强","バンパーの値が強い"):"Bumper value stronger"};
 for(int i=0;i<3;++i){
  double cx=x+w*(i+.5)/3.;
  handShape(cr,cx,y+58,1.15,fans[i],i==2?.35:.75,i==2?.90:.82,i==2?.75:.88);
  fit(cr,cx-80,y+128,160,19,labels[i],.9,.94,.97,true);
  wrap(cr,cx-84,y+156,168,14,20,subs[i],.62,.72,.80,2);
 }
 fit(cr,x+w/3.-18,y+66,36,20,"<->",.55,.65,.72,true);
 fit(cr,x+2*w/3.-18,y+66,36,20,"<->",.55,.65,.72,true);
}
// Layout constants shared by drawing, hit testing and partial uploads.
// One hand at a time: the selected hand uses the full panel width.
// Vertical scrolling: the top bar (and each page's own header above
// viewY) stays fixed; only the card region inside the viewport
// scrolls. The toast strip at y=1096 is fixed too, so every viewport
// ends at 1088. Content coordinates are unscrolled panel coordinates;
// drawing translates by -scrollY inside a clip of the viewport, and
// hit testing adds scrollY back for clicks inside the viewport.
// content is the content height measured from viewY (including the
// bottom padding), so maxScroll = max(0, content - viewH).
struct ScrollView{double viewY,viewH,content;};
constexpr ScrollView scrollViews[4]={
 {176,816,880},   // quick setup: meters + calibration (toggle is a fixed footer)
 {356,732,1120},  // fine tuning: thumb + four finger cards (one hand)
 {332,756,806},   // ring/pinky separation: manual adjustment cards
 {140,948,1040},  // general: spacing / smoothing / close / quit
};
constexpr double maxScroll(int page){
 const auto& v=scrollViews[page];
 return v.content>v.viewH?v.content-v.viewH:0.;
}
// Scrollbar for the card region, drawn in fixed panel coordinates at
// the right edge (content cards end at x=1176). Track/thumb geometry
// is shared with the drag handling in the overlay.
constexpr double scrollBarX=1180,scrollBarW=12;
inline void scrollBar(cairo_t* cr,int page,double scrollY){
 const auto& v=scrollViews[page];
 const double range=maxScroll(page);
 if(range<=0)return;
 const double trackY=v.viewY+8,trackH=v.viewH-16;
 const double thumbH=std::max(64.,trackH*v.viewH/v.content);
 const double thumbY=trackY+(trackH-thumbH)*std::clamp(scrollY/range,0.,1.);
 textRects().clear(); // fixed chrome; content text rects are unscrolled
 box(cr,scrollBarX,trackY,scrollBarW,trackH,6,.16,.22,.28);
 box(cr,scrollBarX,thumbY,scrollBarW,thumbH,6,.35,.90,.75);
}
constexpr double detailBarX=190,detailBarW=700;
constexpr double quickMetersY=184;
constexpr double separationMetersY=676;
}
