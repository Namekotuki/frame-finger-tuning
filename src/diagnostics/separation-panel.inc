// Ring/pinky separation: global on/off, one shared procedure band, then
// per-hand cards (measure, simple preset, meters, leak sliders, restore).
{
const auto tr=[&](const char* zh,const char* en){return std::string(chinese?zh:en);};
const bool sepOn=separation::enabled(pairCfg);
if(!onlyMeters){
    drawTopbar(2,tr(cj("两根手指一起动时进行测量","2本が一緒に動いてしまう場合に測定します"),"Measure when the two fingers move together"));
    // Top toggle card.
    guide::box(cr,24,144,1152,76,17,.075,.11,.15);
    guide::fit(cr,48,192,640,26,tr(cj("无名指与小指分离修正","薬指と小指の分離補正"),"Ring and pinky separation"));
    guide::toggle(cr,buttons,846,756,156,420,52,
        sepOn?tr(cj("分离修正：开启","分離補正：オン"),"Separation: on"):tr(cj("分离修正：关闭","分離補正：オフ"),"Separation: off"),sepOn);
    // When off, the body below is dimmed and its buttons are not
    // registered (drawn into a throwaway list); values are kept.
    std::vector<Button> dummy;
    std::vector<Button>& body=sepOn?buttons:dummy;
    const int dim=sepOn?0:-1;
    // Procedure band.
    guide::box(cr,24,232,1152,104,17,.075,.11,.15);
    guide::fit(cr,48,272,80,20,tr(cj("步骤","手順"),"Steps"));
    const bool mappingOn=(effectiveMode()&4)!=0;
    guide::fit(cr,132,272,mappingOn?980:600,18,
        tr(cj("1 无名指稍靠上、小指稍靠下放置  →  2 小指不动，只弯无名指  →  3 无名指不动，只弯小指",
              "1 薬指を少し上、小指を少し下に置く  →  2 小指は動かさず薬指だけ曲げる  →  3 薬指は動かさず小指だけ曲げる"),
           "1 Ring a little higher, pinky a little lower  →  2 Bend ring only  →  3 Bend pinky only"),.85,.90,.95);
    if(!mappingOn)
        guide::toggle(cr,buttons,402,756,248,420,52,
            tr(cj("无名指与小指映射：关闭","薬指・小指マッピング：オフ"),"Ring/pinky mapping: off"),false);
    guide::wrap(cr,48,306,1104,17,25,
        tr(cj("请按要测量那只手的「开始测量」。结果会自动设置到那只手的滑杆上。",
              "測定したい手の「測定を始める」を押してください。結果に応じてその手のスライダーが自動で設定されます。"),
           "Press \"Start measurement\" for the hand you want to measure. The result sets that hand's sliders automatically."),.62,.72,.80,1);
    // Manual adjustment card.
    guide::box(cr,24,348,1152,584,17,.075,.11,.15);
    guide::fit(cr,48,390,400,24,tr(cj("手动调整","手動調整"),"Manual adjustment"));
    guide::wrap(cr,48,424,1104,17,26,
        tr(cj("只弯一根手指时，另一根也跟着弯的部分，就是要抵消的比例。调大后另一根更难弯；太大时这根手指本身也会变难弯，请注意。滑杆的当前值直接用于修正，修改立即生效。「恢复到上次测量值」在重启后也可使用。",
              "片方の指だけ曲げたのに、もう片方まで曲がってしまう分を打ち消す割合です。大きくすると、もう片方は曲がりにくくなります。大きすぎると、その指自体も曲がりにくくなるので注意してください。スライダーの現在値がそのまま補正に使われ、変更はその場で反映されます。「最後の測定値に戻す」は再起動後も使えます。"),
           "The share of the other finger's unwanted bend to cancel. Larger makes the other finger harder to bend; too large makes this finger hard to bend too. The current slider value is used as-is and changes apply immediately. \"Restore last measured\" also works after a restart."),.62,.72,.80,3);
    for(int side=0;side<2;++side){
        const double x=24+588*side;
        guide::box(cr,x,484,564,420,14,.092,.137,.185);
        guide::fit(cr,x+24,526,200,24,side?tr(cj("右手","右手"),"Right hand"):tr(cj("左手","左手"),"Left hand"));
        const int mode=live[56+side];
        const bool measured=pairCfg[side].measured[0]>=0&&pairCfg[side].measured[1]>=0;
        const auto state=!sepOn?tr(cj("关闭中","オフ"),"Off")
            :mode<0?tr(cj("等待输入","入力待ち"),"Waiting")
            :mode==3?tr(cj("基础校准 · 请重新测量","基本キャリブレーション · 再測定が必要"),"Basic · Retest")
            :measured?tr(cj("已测量","測定済み"),"Measured")
            :tr(cj("未测量","未測定"),"Not measured");
        guide::fit(cr,x+264,522,276,18,state,mode==3?1.:.47,mode==3?.81:.89,mode==3?.49:.78,true);
        guide::action(cr,body,849+side,x+24,540,258,64,
            tr(cj("开始测量","測定を始める"),"Start measurement"),sepOn?1:-1);
        guide::actionSub(cr,body,847+side,x+292,540,248,64,
            tr(cj("简易预设：干涉率25%","簡易プリセット：干渉率25%"),"Simple preset: 25%"),
            tr(cj("将这只手的干涉率滑杆都设为25%","この手の干渉率スライダーを両方25%にする"),"Set both sliders of this hand to 25%"),dim);
        // Leak sliders (draggable) with numeric entry.
        for(int j=0;j<2;++j){
            const double y=714+64*j;
            guide::fit(cr,x+24,y+24,240,18,j?tr(cj("干涉率 小指→无名指","干渉率 小指→薬指"),"Leak pinky→ring")
                                             :tr(cj("干涉率 无名指→小指","干渉率 薬指→小指"),"Leak ring→pinky"),.84,.90,.94);
            const double tx=x+24,tw=400,ty=y+44;
            guide::box(cr,tx,ty-5,tw,10,5,.19,.28,.36);
            const double w=tw*pairCfg[side].leak[j]/600.;
            if(w>0)guide::box(cr,tx,ty-5,w,10,std::min(5.,w/2),sepOn?.35:.25,sepOn?.90:.50,sepOn?.75:.48);
            cairo_arc(cr,tx+w,ty,dragLeak==side*2+j?17:14,0,6.283185);
            cairo_set_source_rgb(cr,sepOn?.38:.35,sepOn?.94:.58,sepOn?.78:.55);cairo_fill(cr);
            cairo_arc(cr,tx+w,ty,6,0,6.283185);cairo_set_source_rgb(cr,.06,.19,.20);cairo_fill(cr);
            if(sepOn)buttons.push_back({tx,ty-18,tw,36,840+side*2+j,""});
            guide::action(cr,body,770+side*2+j,x+440,y+22,100,44,
                std::to_string(pairCfg[side].leak[j]/10)+"%",dim);
        }
        guide::action(cr,body,844+side,x+24,848,516,52,
            tr(cj("恢复到上次测量值","最後の測定値に戻す"),"Restore last measured"),dim);
    }
    guide::wrap(cr,24,962,1152,17,26,
        tr(cj("应用简易预设或关闭后，滑杆值和测量结果都会保留。重新记录张开/握紧后，当前滑杆值会自动用于新的校准范围；若出现重新测量提示，请再做一遍步骤或重新开启分离修正。",
              "簡易プリセットを適用しても、オフにしてもスライダーの値と測定結果は残ります。開いた状態・握った状態を記録し直すと、現在のスライダー値が新しいキャリブレーション範囲に自動で使われます。再測定の案内が出たら、手順をもう一度行うか、分離補正を入れ直してください。"),
           "Applying the simple preset or turning off keeps the slider values and measurements. After re-recording open hand and grip, the current slider values are used with the new calibration range automatically; if a retest notice appears, run the procedure again or toggle separation off and on."),.62,.72,.80,2);
}
// Ring/pinky meters (repainted on partial updates).
for(int side=0;side<2;++side){
    const double x=24+588*side;
    auto pct=[](int n){return n<0?std::string("—"):std::to_string((n+5)/10)+"%";};
    if(onlyMeters){cairo_set_source_rgb(cr,.092,.137,.185);cairo_rectangle(cr,x+16,610,532,104);cairo_fill(cr);}
    for(int j=0;j<2;++j){
        const double y=guide::separationMetersY+48*j;
        guide::fit(cr,x+24,y+24,96,20,j?tr(cj("小指","小指"),"Pinky"):tr(cj("无名指","薬指"),"Ring"),.84,.90,.94);
        for(int row=0;row<2;++row){
            const int v=row?live[16*side+11+3*j]:live[16*side+10+3*j];
            const double top=y+(row?16:2),h=row?12:7;
            guide::box(cr,x+132,top,300,h,3,.16,.22,.28);
            if(v>0){const double w=300*std::min(1000,v)/1000.;guide::box(cr,x+132,top,w,h,std::min(3.,w/2),row?.32:.27,row?.90:.65,row?.74:.99);}
        }
        guide::fit(cr,x+448,y+24,92,20,pct(live[16*side+11+3*j]),.43,.92,.79,true);
    }
}
if(!onlyMeters&&!sepOn){
    cairo_set_source_rgba(cr,.02,.04,.07,.55);
    cairo_rectangle(cr,24,232,1152,700);cairo_fill(cr);
}
}
