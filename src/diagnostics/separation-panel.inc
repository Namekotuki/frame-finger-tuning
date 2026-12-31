// Ring/pinky separation: global separation on/off, one shared procedure
// band, then per-hand cards. Each card starts with that hand's
// ring/pinky mapping toggle; the separation controls below it are
// inert while the mapping (or separation itself) is off.
{
const auto tr=[&](const char* zh,const char* en){return std::string(chinese?zh:en);};
const bool sepOn=separation::enabled(pairCfg);
if(!onlyMeters){
    drawTopbar(2,tr(cj("两根手指一起动时进行测量","2本が一緒に動いてしまう場合に測定します"),"Measure when the two fingers move together"));
    // Top toggle card: separation itself. Turning it off keeps both
    // hands' mapping choices and slider values.
    guide::box(cr,24,144,1152,76,17,.075,.11,.15);
    guide::fit(cr,48,192,640,26,tr(cj("无名指与小指分离修正","薬指と小指の分離補正"),"Ring and pinky separation"));
    guide::toggle(cr,buttons,846,756,156,420,52,
        sepOn?tr(cj("分离修正：开启","分離補正：オン"),"Separation: on"):tr(cj("分离修正：关闭","分離補正：オフ"),"Separation: off"),sepOn);
    // Procedure band.
    guide::box(cr,24,232,1152,92,17,.075,.11,.15);
    guide::fit(cr,48,266,80,20,tr(cj("步骤","手順"),"Steps"));
    guide::fit(cr,132,266,980,18,
        tr(cj("1 无名指稍靠上、小指稍靠下放置  →  2 小指不动，只弯无名指  →  3 无名指不动，只弯小指",
              "1 薬指を少し上、小指を少し下に置く  →  2 小指は動かさず薬指だけ曲げる  →  3 薬指は動かさず小指だけ曲げる"),
           "1 Ring a little higher, pinky a little lower  →  2 Bend ring only  →  3 Bend pinky only"),.85,.90,.95);
    guide::wrap(cr,48,296,1104,17,25,
        tr(cj("请按要测量那只手的「开始测量」。结果会自动设置到那只手的滑杆上。映射关闭的那只手不能测量。",
              "測定したい手の「測定を始める」を押してください。結果がその手のスライダーに自動で設定されます。"),
           "Press \"Start measurement\" for a hand; the result sets its sliders automatically."),.62,.72,.80,1);
    if(!sepOn){
        cairo_set_source_rgba(cr,.02,.04,.07,.55);
        cairo_rectangle(cr,24,232,1152,92);cairo_fill(cr);
    }
}
// Manual adjustment cards scroll below the fixed header; the card
// background is the fixed viewport, the controls inside scroll.
if(!onlyMeters)guide::box(cr,24,332,1152,756,17,.075,.11,.15);
beginScroll(2);
if(!onlyMeters){
    const auto tr=[&](const char* zh,const char* en){return std::string(chinese?zh:en);};
    guide::fit(cr,48,372,400,24,tr(cj("手动调整","手動調整"),"Manual adjustment"));
    guide::wrap(cr,48,400,1104,17,26,
        tr(cj("只弯一根手指时，另一根也跟着弯的部分，就是要抵消的比例。调大后另一根更难弯；太大时这根手指本身也会变难弯，请注意。滑杆的当前值直接用于修正，修改立即生效。「恢复到上次测量值」在重启后也可使用。",
              "片方だけ曲げたのに、もう片方まで曲がる分を打ち消す割合です。大きくするともう片方は曲がりにくく、大きすぎるとその指自体も曲がりにくくなります。変更はその場で反映されます。"),
           "The share of the other finger's unwanted bend to cancel. Larger makes it harder to bend; too large makes this finger hard to bend too. Changes apply immediately."),.62,.72,.80,2);
    for(int side=0;side<2;++side){
        const double x=24+588*side;
        const bool mappingOn=pairMapping[side];
        const bool handOn=sepOn&&mappingOn;
        // Inert body while separation or this hand's mapping is off;
        // the mapping toggle itself stays live either way.
        std::vector<Button> dummy;
        std::vector<Button>& body=handOn?buttons:dummy;
        const int dim=handOn?0:-1;
        guide::box(cr,x,452,564,600,14,.092,.137,.185);
        guide::fit(cr,x+24,486,200,24,side?tr(cj("右手","右手"),"Right hand"):tr(cj("左手","左手"),"Left hand"));
        const int mode=live[56+side];
        const bool measured=pairCfg[side].measured[0]>=0&&pairCfg[side].measured[1]>=0;
        const auto state=!mappingOn?tr(cj("映射关闭 · 标准输入","マッピングオフ・標準入力"),"Mapping off · standard")
            :!sepOn?tr(cj("分离修正关闭中","分離補正オフ"),"Separation off")
            :mode<0?tr(cj("等待输入","入力待ち"),"Waiting")
            :mode==3?tr(cj("基础校准 · 请重新测量","基本キャリブレーション · 再測定が必要"),"Basic · Retest")
            :measured?tr(cj("已测量","測定済み"),"Measured")
            :tr(cj("未测量","未測定"),"Not measured");
        guide::fit(cr,x+244,482,296,18,state,mode==3&&handOn?1.:.47,mode==3&&handOn?.81:.89,mode==3&&handOn?.49:.78,true);
        guide::toggle(cr,buttons,806+side,x+24,500,516,56,
            mappingOn?tr(cj("无名指与小指映射：开启","薬指・小指マッピング：オン"),"Ring/pinky mapping: on")
                     :tr(cj("无名指与小指映射：关闭","薬指・小指マッピング：オフ"),"Ring/pinky mapping: off"),
            mappingOn);
        guide::fit(cr,x+24,576,516,14,
            tr(cj("开启：电容分别驱动；关闭：标准输入。分离修正需要开启。",
                  "オンで静電容量、オフで標準入力。分離補正にはオンが必要。"),
               "On: capacitive, individually. Off: standard. Separation needs on."),
            .62,.72,.80);
        guide::action(cr,body,849+side,x+24,590,258,68,
            tr(cj("开始测量","測定を始める"),"Start measurement"),handOn?1:-1);
        guide::actionSub(cr,body,847+side,x+292,590,248,68,
            tr(cj("简易预设 25%","簡易プリセット 25%"),"Simple preset: 25%"),
            tr(cj("两边干涉率都设为25%","両方の干渉率を25%にする"),"Set both leak sliders to 25%"),dim);
        // Leak sliders (draggable) with numeric entry. Meters are
        // drawn below, between the buttons and the sliders.
        for(int j=0;j<2;++j){
            const double y=796+68*j;
            guide::fit(cr,x+24,y+24,240,18,j?tr(cj("干涉率 小指→无名指","干渉率 小指→薬指"),"Leak pinky→ring")
                                             :tr(cj("干涉率 无名指→小指","干渉率 薬指→小指"),"Leak ring→pinky"),.84,.90,.94);
            const double tx=x+24,tw=400,ty=y+42;
            guide::box(cr,tx,ty-5,tw,10,5,.19,.28,.36);
            const double w=tw*pairCfg[side].leak[j]/600.;
            if(w>0)guide::box(cr,tx,ty-5,w,10,std::min(5.,w/2),handOn?.35:.25,handOn?.90:.50,handOn?.75:.48);
            cairo_arc(cr,tx+w,ty,dragLeak==side*2+j?17:15,0,6.283185);
            cairo_set_source_rgb(cr,.96,.98,1.);cairo_fill(cr);
            cairo_arc(cr,tx+w,ty,dragLeak==side*2+j?14:12,0,6.283185);
            cairo_set_source_rgb(cr,handOn?.38:.35,handOn?.94:.58,handOn?.78:.55);cairo_fill(cr);
            cairo_arc(cr,tx+w,ty,6,0,6.283185);cairo_set_source_rgb(cr,.06,.19,.20);cairo_fill(cr);
            if(handOn)buttons.push_back({tx,ty-18,tw,36,840+side*2+j,""});
            guide::action(cr,body,770+side*2+j,x+440,y+14,100,44,
                keyboardTarget==100+side*2+j?(keyboardText.empty()?"│":keyboardText+"│")
                                             :std::to_string(pairCfg[side].leak[j]/10)+"%",
                keyboardTarget==100+side*2+j?1:dim,26);
        }
        guide::action(cr,body,844+side,x+24,964,516,56,
            tr(cj("恢复到上次测量值","最後の測定値に戻す"),"Restore last measured"),dim);
    }
    guide::wrap(cr,24,1084,1128,17,26,
        tr(cj("应用简易预设、关闭分离修正或关闭映射后，滑杆值和测量结果都会保留。重新记录张开/握紧后，当前滑杆值会自动用于新的校准范围；若出现重新测量提示，请再做一遍步骤或重新开启分离修正。",
              "プリセットやオフでもスライダーの値と測定結果は残ります。再記録すると現在の値が新しい範囲に自動で使われます。再測定の案内が出たら、手順をもう一度行ってください。"),
           "Preset, turning separation off, or turning mapping off keeps slider values and measurements. After re-recording, current values apply to the new range automatically; if a retest notice appears, redo the steps or toggle separation."),.62,.72,.80,2);
}
// Ring/pinky meters (repainted on partial updates).
for(int side=0;side<2;++side){
    const double x=24+588*side;
    auto pct=[](int n){return n<0?std::string("—"):std::to_string((n+5)/10)+"%";};
    if(onlyMeters){cairo_set_source_rgb(cr,.092,.137,.185);cairo_rectangle(cr,x+16,668,532,104);cairo_fill(cr);}
    for(int j=0;j<2;++j){
        const double y=guide::separationMetersY+48*j;
        guide::fit(cr,x+24,y+24,96,20,j?tr(cj("小指","小指"),"Pinky"):tr(cj("无名指","薬指"),"Ring"),.84,.90,.94);
        for(int row=0;row<2;++row){
            const int v=row?live[16*side+11+3*j]:live[16*side+10+3*j];
            const double top=y+(row?16:2),h=row?12:7;
            guide::box(cr,x+132,top,300,h,3,.16,.22,.28);
            if(v>0){const double w=300*std::min(1000,v)/1000.;guide::box(cr,x+132,top,w,h,std::min(3.,w/2),row?.32:.27,row?.90:.65,row?.74:.99);}
        }
        guide::fit(cr,x+448,y+27,92,26,pct(live[16*side+11+3*j]),.43,.92,.79,true);
    }
    if(!sepOn||!pairMapping[side]){
        // Dim this hand's separation controls (below the mapping
        // toggle) on both full and partial repaints.
        cairo_set_source_rgba(cr,.02,.04,.07,.55);
        if(onlyMeters)cairo_rectangle(cr,x+16,668,532,104);
        else cairo_rectangle(cr,x+8,584,548,468);
        cairo_fill(cr);
    }
}
if(!onlyMeters&&!sepOn){
    // Dim the manual-adjustment heading/explanation (content coords);
    // the procedure band above was dimmed in the fixed header.
    cairo_set_source_rgba(cr,.02,.04,.07,.55);
    cairo_rectangle(cr,24,332,1152,120);cairo_fill(cr);
}
endScroll(2);
}
