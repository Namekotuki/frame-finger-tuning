const auto tr=[&](const char* zh,const char* en){return std::string(chinese?zh:en);};
if(!onlyMeters){
    drawTopbar(2);
    guide::fit(cr,24,132,1152,19,tr(cj("先完成张开和握紧校准。仍有跟动时，再做以下两步。无名指稍靠上，小指稍靠下，轻贴即可。","まず開いた状態と握った状態を記録してください。指がまだ一緒に動く場合は、次の2手順を行ってください。薬指は少し上、小指は少し下に置き、軽く触れてください。"),"Record open hand and grip first. If fingers still move together, do these two steps. Ring higher, pinky lower, touch lightly."),.72,.82,.89);
    for(int i=0;i<2;++i){int x=24+588*i;
        guide::box(cr,x,150,564,170,18,.092,.137,.185);
        guide::fit(cr,x+24,198,510,26,i?tr(cj("02   只弯小指","02   小指だけ曲げる"),"02   Pinky only"):tr(cj("01   只弯无名指","01   薬指だけ曲げる"),"01   Ring only"));
        guide::fit(cr,x+24,232,514,18,i?tr(cj("小指靠下贴住握把，无名指离开。","小指を少し下の位置に当て、薬指は離してください。"),"Touch lower with pinky. Keep ring clear."):tr(cj("无名指靠上贴住握把，小指离开。","薬指を少し上の位置に当て、小指は離してください。"),"Touch higher with ring. Keep pinky clear."),.81,.89,.95);
        bool second=pairDraft[0].steps||pairDraft[1].steps;
        guide::action(cr,buttons,703+i,x+24,248,516,56,i?tr(cj("采集小指（准备2秒，保持1.5秒）","小指を測定（準備2秒・保持1.5秒）"),"Measure pinky (2s + 1.5s)"):tr(cj("采集无名指（准备2秒，保持1.5秒）","薬指を測定（準備2秒・保持1.5秒）"),"Measure ring (2s + 1.5s)"),second==bool(i)?1:0);
    }
    // Mode selection with plain-language explanations (2x2).
    guide::action(cr,buttons,705,24,336,564,64,tr(cj("简易：无名指和小指死区固定25%","簡易：薬指と小指のデッドゾーンを25%に固定"),"Simple: ring/pinky deadzone fixed at 25%"),pairCfg[0].mode==1&&pairCfg[1].mode==1?1:0);
    guide::action(cr,buttons,706,612,336,564,64,tr(cj("测量值：使用测量结果","測定値：測定結果を使う"),"Measured: use measurement"),pairCfg[0].mode==2||pairCfg[1].mode==2?1:0);
    guide::action(cr,buttons,707,24,412,564,64,tr(cj("关：不使用分指修正","オフ：分離補正を使わない"),"Off: no separation correction"),!pairCfg[0].mode&&!pairCfg[1].mode?1:0);
    guide::action(cr,buttons,708,612,412,564,64,curlMode==13?tr(cj("五指映射 · 已开","全指マッピング · オン"),"All fingers · On"):tr(cj("开启五指映射","全指マッピングをオンにする"),"Map all fingers"),curlMode==13?1:0);
    // Manual leak adjustment per hand.
    for(int side=0;side<2;++side){int x=24+588*side;
        guide::box(cr,x,492,564,300,18,.092,.137,.185);
        guide::fit(cr,x+24,540,300,24,side?tr(cj("右手手动调整","右手の手動調整"),"Right hand manual"):tr(cj("左手手动调整","左手の手動調整"),"Left hand manual"));
        guide::action(cr,buttons,844+side,x+340,508,200,48,tr(cj("恢复测量值","測定値に戻す"),"Restore measured"));
        for(int j=0;j<2;++j){int y=576+j*92;
            guide::fit(cr,x+24,y+22,220,19,j?tr(cj("小指→无名指","小指→薬指"),"Pinky to ring"):tr(cj("无名指→小指","薬指→小指"),"Ring to pinky"));
            guide::box(cr,x+24,y+36,400,14,6,.16,.22,.28);
            double w=400*pairCfg[side].leak[j]/600.;
            if(w>0)guide::box(cr,x+24,y+36,w,14,6,.33,.88,.64);
            buttons.push_back({double(x+24),double(y+28),400,30,840+side*2+j,""});
            guide::action(cr,buttons,770+side*2+j,x+440,y+24,100,40,std::to_string(pairCfg[side].leak[j]/10)+"%");
        }
    }
    guide::fit(cr,24,836,1152,18,tr(cj("只弯一根手指时，另一根也跟着弯的部分，就是要抵消的比例。调大后另一根更难弯；太大时这根手指本身也会变难弯，请注意。修改立即生效，重新测量前保持。","片方の指だけ曲げたのに、もう片方まで曲がってしまう分を打ち消す割合です。大きくすると、もう片方は曲がりにくくなります。大きすぎると、その指自体も曲がりにくくなるので注意してください。変更はその場で反映され、再測定するまで保持されます。"),"The share of the other finger's unwanted bend to cancel. Larger makes the other finger harder to bend; too large makes this finger hard to bend too. Applies immediately and is kept until re-measured."),.72,.82,.89);
    if(notifying)guide::banner(cr,localized(message),guide::problem(localized(message)),880);
    else guide::banner(cr,tr(cj("蓝条是电容，绿条是实际输出。分指修正只在使用电容时生效。","青は生の入力、緑は出力を示します。指の分離補正は静電容量入力にのみ適用されます。"),"Blue is raw input, green is output. Separation applies to capacitive input only."),false,880);
}
for(int side=0;side<2;++side){
    const int x=24+588*side,mode=live[56+side];const auto& h=pairCfg[side];
    auto pct=[](int n){return n<0?std::string("—"):std::to_string((n+5)/10)+"%";};
    guide::box(cr,x,960,564,210,17,.092,.137,.185);
    guide::fit(cr,x+24,1004,165,24,side?tr(cj("右手","右手"),"Right hand"):tr(cj("左手","左手"),"Left hand"));
    auto state=mode<0?tr(cj("等待输入","入力待ち"),"Waiting"):mode==3?tr(cj("基础校准 · 请重测","基本キャリブレーション · 再測定が必要"),"Basic · Retest"):mode==2?tr(cj("实测修正中","測定値を使用中"),"Measured"):mode==1?tr(cj("使用精调死区","詳細設定のデッドゾーン"),"Fine tuning deadzones"):tr(cj("未应用分指修正","補正は無効"),"Correction inactive");
    guide::fit(cr,x+240,1002,300,20,state,.47,.89,.78);
    for(int j=0;j<2;++j){const int y=1024+j*64;
        guide::fit(cr,x+24,y+22,94,20,j?tr(cj("小指","小指"),"Pinky"):tr(cj("无名指","薬指"),"Ring"));
        for(int row=0;row<2;++row){int v=row?live[16*side+11+3*j]:live[16*side+10+3*j];double top=y+row*24;
            guide::box(cr,x+130,top,300,12,5,.16,.22,.28);
            if(v>0){double w=300*v/1000.;guide::box(cr,x+130,top,w,12,std::min(5.,w/2),row?.32:.27,row?.9:.65,row?.74:.99);}
            guide::fit(cr,x+448,top+12,92,19,pct(v),row?.45:.51,row?.96:.75,row?.76:1.);
        }
    }
    (void)h;
}
