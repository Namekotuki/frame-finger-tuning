// Fine tuning: ten two-stage gauges with deadzone/max markers and
// numeric entry. No lower legacy UI; spacing and smoothing live on the
// General tab.
{
const auto tr=[&](const char* zh,const char* en){return std::string(chinese?zh:en);};
const auto pct=[](int v){return v<0?std::string("—"):std::to_string((v+5)/10)+"%";};
if(!onlyMeters){
    drawTopbar(1,tr(cj("蓝色＝原始输入（电容） · 绿色＝输出（弯曲量） · 数值只在需要时调整",
                       "青＝生の入力（静電容量） ・ 緑＝出力（曲げ量） ・ 数値は必要なときだけ触ります"),
                    "Blue = raw input (capacitive) · Green = output (curl) · Touch numbers only when needed"));
    guide::action(cr,buttons,208,24,144,564,56,
        batchPrepareUntil?(chinese?cj("准备 ","準備 "):"Get ready ")+std::to_string(prepareSeconds)+(chinese?cj(" 秒 · 点此取消"," 秒 · キャンセル"):" s · Cancel")
        :batchLearning?tr(cj("正在校准…","キャリブレーション中…"),"Calibrating…")
        :tr(cj("1. 记录全指张开状态","1. 全指の開いた状態を記録"),"1. Record all fingers open"),
        batchPrepareUntil||batchLearning?1:0);
    guide::action(cr,buttons,209,612,144,564,56,
        fullTouchAt?(heartbeatNow<fullDeadline?tr(cj("现在握紧 · 取消","握ってください · キャンセル"),"Grip now · Cancel")
                                              :tr(cj("保持握紧…","握ったまま…"),"Keep gripping…"))
        :tr(cj("2. 记录全指握紧状态","2. 全指の握った状態を記録"),"2. Record all fingers gripped"),
        fullTouchAt?1:0);
    guide::wrap(cr,24,232,1152,15,23,
        tr(cj("上段＝原始输入，下段＝输出。标记是死区与最大，间隔至少10%；手动时靠太近会推着另一个走，自动时最大停在死区+10%（不会变成手动）。水色细线＝分离修正的实效下限（随邻指移动，仅显示）。关闭的手指改数值也不会开启。超出范围自动收进范围内，最大下限25%。",
              "上段＝生の入力、下段＝出力です。マーカーはデッドゾーンと最大で間隔は最低10%。手動では近づけるともう一方を押しますが、自動では最大がデッドゾーン+10%で止まります（手動にはなりません）。水色の細線＝分離補正の実効フロア（隣の指で移動、表示のみ）。オフの指は数値を変えてもオンになりません。範囲外は自動で収まり、最大の下限は25%です。"),
           "Upper bar = raw input, lower = output. Markers are deadzone and max, at least 10% apart; in Manual one pushes the other, in Auto max stops at deadzone+10% (never switches to Manual). Cyan tick = separation effective floor (moves with the neighbour, display only). Editing an off finger does not turn it on. Out-of-range values clamp; max floor is 25%."),.62,.72,.80,3);
}
for(unsigned side=0;side<2;++side){
    const double x=24+588*side,bx=guide::detailBarX((int)side);
    if(!onlyMeters){
        guide::box(cr,x,guide::detailCardY,564,guide::detailCardH,17,.075,.11,.15);
        guide::fit(cr,x+24,guide::detailCardY+40,300,24,side?tr(cj("右手","右手"),"Right hand"):tr(cj("左手","左手"),"Left hand"));
    }
    auto gauge=[&](double y,const std::string& label,int raw,int out,bool estimated){
        if(onlyMeters){cairo_set_source_rgb(cr,.075,.11,.15);cairo_rectangle(cr,bx-18,y-4,guide::detailBarW+126,42);cairo_fill(cr);}
        // Static label sits outside the partial-upload region; never
        // repaint it in onlyMeters or text overdraws on the surface.
        if(!onlyMeters)guide::fit(cr,x+24,y+16,118,16,label,.84,.90,.94);
        guide::box(cr,bx,y,guide::detailBarW,13,4,.16,.22,.28);
        if(raw>0){const double w=guide::detailBarW*std::min(1000,raw)/1000.;
            guide::box(cr,bx,y,w,13,std::min(4.,w/2),.27,.65,.99);}
        guide::fit(cr,bx+312,y+13,78,15,pct(raw),.51,.75,1.,true);
        guide::box(cr,bx,y+20,guide::detailBarW,9,4,.105,.196,.193);
        if(out>0){const double w=guide::detailBarW*std::min(1000,out)/1000.;
            guide::box(cr,bx,y+20,w,9,std::min(4.,w/2),.32,.90,.74);}
        guide::fit(cr,bx+312,y+29,78,15,pct(out),.43,.92,.79,true);
        if(estimated&&!onlyMeters)guide::fit(cr,x+24,y+34,118,13,tr(cj("推定输出","推定出力"),"Estimated"),.55,.65,.72);
    };
    // ---- Thumb: gauges, zone line, compact zone/thumb controls ----
    {
        const double y=guide::detailCardY+48;
        const auto& t=thumbs[side];
        const auto& z=zoneCfg[side];
        if(!onlyMeters){
            guide::fit(cr,x+24,y+24,96,20,tr(cj("拇指","親指"),"Thumb"));
            guide::action(cr,buttons,606+(int)side*10,x+360,y,180,40,
                z.enabled?tr(cj("位置推定：开启","位置推定：オン"),"Position estimate: on")
                         :tr(cj("位置推定：关闭","位置推定：オフ"),"Position estimate: off"),
                z.enabled?1:0);
        }
        gauge(y+44,tr(cj("原始输入","生の入力"),"Raw input"),live[side*16+1],live[side*16+2],true);
        if(onlyMeters){cairo_set_source_rgb(cr,.075,.11,.15);cairo_rectangle(cr,x+24,y+92,516,28);cairo_fill(cr);}
        guide::fit(cr,x+24,y+112,516,16,
            tr(cj("拇指托 ","レスト "),"Rest ")+pct(live[32+4*side])+
            tr(cj(" · 摇杆 "," ・ スティック ")," · Stick ")+pct(live[33+4*side])+
            tr(cj(" · 按键 "," ・ ボタン ")," · Keys ")+pct(live[34+4*side])+
            " ・ "+(z.enabled?tr(cj("位置推定开启","位置推定オン"),"estimate on"):tr(cj("位置推定关闭","位置推定オフ"),"estimate off")),
            .62,.72,.80);
        if(!onlyMeters){
            const int zid=600+(int)side*10;
            const char* zoneNames[3]={cj("拇指托","レスト"),cj("摇杆","スティック"),cj("按键","ボタン")};
            const char* zoneEn[3]={"Rest","Stick","Keys"};
            for(int j=0;j<3;++j){
                const double zx=x+24+j*148;
                guide::action(cr,buttons,zid+2*j,zx,y+124,40,36,"−");
                guide::fit(cr,zx+42,y+140,64,13,chinese?zoneNames[j]:zoneEn[j],.75,.82,.90,true);
                guide::fit(cr,zx+42,y+156,64,13,
                    std::string(z.centre[j]-live_meter::origin[j]>0?"+":"")+
                    std::to_string(z.centre[j]-live_meter::origin[j]),.62,.72,.80,true);
                guide::action(cr,buttons,zid+2*j+1,zx+108,y+124,40,36,"+");
            }
            guide::action(cr,buttons,zid+7,x+468,y+124,72,36,tr(cj("复位","リセット"),"Reset"));
            const int id=500+(int)side*10;
            guide::action(cr,buttons,id,x+24,y+168,84,36,
                t.enabled?tr(cj("补偿开启","補正オン"),"On"):tr(cj("补偿关闭","補正オフ"),"Off"),t.enabled?1:0);
            guide::action(cr,buttons,id+6,x+116,y+168,44,36,"−");
            guide::fit(cr,x+164,y+192,84,16,tr(cj("最大 ","最大 "),"Max ")+pct(t.high),.95,.75,.70,true);
            guide::action(cr,buttons,id+7,x+252,y+168,44,36,"+");
            guide::action(cr,buttons,id+4,x+304,y+168,72,36,tr(cj("归零","ゼロ"),"Zero"));
            guide::action(cr,buttons,id+5,x+384,y+168,72,36,tr(cj("最大记录","最大記録"),"Max rec"));
            guide::action(cr,buttons,id+1,x+464,y+168,76,36,tr(cj("重置","リセット"),"Reset"));
        }
    }
    // ---- Index..pinky ----
    const char* namesCN[]={cj("食指","人差し指"),cj("中指","中指"),cj("无名指","薬指"),cj("小拇指","小指")};
    const char* namesEN[]={"Index","Middle","Ring","Pinky"};
    double fy=guide::detailCardY+48+216;
    for(unsigned finger=0;finger<4;++finger){
        const unsigned row=side*4+finger;
        const auto& entry=profile.fingers[row];
        const int baseLow=entry.dynamic?touchSamples[row].cutoff
                                       :static_cast<int>(std::lround(entry.threshold*1000));
        const int effective=finger>=2?live[58+2*side+finger-2]:-1;
        // Marker grip and numeric box show/edit the base deadzone
        // (dynamic cutoff or manual threshold) so display and saved
        // values agree. The separation effective floor moves with
        // the neighbouring finger, so it is drawn as a tick only.
        const int low=baseLow;
        const int high=static_cast<int>(std::lround(
            frame_correction::fullTouchEndpoint(std::max(0,baseLow)/1000.,entry.fullTouch)*1000));
        const int raw=live[side*16+4+finger*3];
        const int out=live[side*16+5+finger*3];
        if(!onlyMeters){
            guide::fit(cr,x+24,fy+24,96,20,chinese?namesCN[finger]:namesEN[finger]);
            guide::action(cr,buttons,(int)row*4,x+124,fy,70,36,
                entry.selected?tr(cj("开启","オン"),"On"):tr(cj("关闭","オフ"),"Off"),entry.selected?1:0);
            guide::fit(cr,x+206,fy+24,104,16,tr(cj("死区","デッドゾーン"),"Deadzone"),.95,.80,.45,true);
            guide::action(cr,buttons,750+(int)row*2,x+314,fy,76,36,pct(low));
            guide::fit(cr,x+396,fy+24,52,16,tr(cj("最大","最大"),"Max"),.95,.65,.65,true);
            guide::action(cr,buttons,751+(int)row*2,x+452,fy,76,36,pct(high));
        }else{
            // Repaint numeric boxes without re-registering buttons.
            guide::box(cr,x+314,fy,76,36,12,.17,.24,.31);
            guide::fit(cr,x+324,fy+27,56,21,pct(low),.92,.97,.98,true);
            guide::box(cr,x+452,fy,76,36,12,.17,.24,.31);
            guide::fit(cr,x+462,fy+27,56,21,pct(high),.92,.97,.98,true);
        }
        gauge(fy+36,tr(cj("原始输入","生の入力"),"Raw input"),raw,out,false);
        // Markers with drag grips on the raw bar.
        for(int kind=0;kind<2;++kind){
            const int pos=kind?high:low;
            if(pos<0||pos>1000)continue;
            const double gx=bx+guide::detailBarW*pos/1000.;
            cairo_set_source_rgb(cr,1.,kind?.37:.77,kind?.43:.37);
            cairo_rectangle(cr,gx-1.5,fy+36,3,13);cairo_fill(cr);
            cairo_arc(cr,gx,fy+42,9,0,6.283185);cairo_fill(cr);
            if(!onlyMeters)buttons.push_back({gx-13,fy+28,26,28,780+(int)row*2+kind,""});
        }
        if(effective>=0&&effective<=1000&&effective!=low){
            const double ex=bx+guide::detailBarW*effective/1000.;
            cairo_set_source_rgb(cr,.45,.85,1.);
            cairo_rectangle(cr,ex-1,fy+33,2,19);cairo_fill(cr);
        }
        if(!onlyMeters){
            const double by=fy+76;
            guide::action(cr,buttons,(int)row*4+1,x+24,by,120,40,
                entry.dynamic?tr(cj("自动","自動"),"Auto"):tr(cj("手动","手動"),"Manual"),entry.dynamic?2:0);
            guide::action(cr,buttons,200+(int)row,x+152,by,120,40,
                !entry.dynamic||!batchResult?tr(cj("学习","学習"),"Learn")
                :((*batchResult&(1u<<row))?tr(cj("完成","完了"),"Done"):tr(cj("重试","再試行"),"Retry")));
            guide::action(cr,buttons,220+(int)row,x+280,by,120,40,tr(cj("最大","最大"),"Max"));
            guide::action(cr,buttons,860+(int)row,x+408,by,120,40,tr(cj("初始化","初期化"),"Reset"));
            if(finger==0){
                // Bumper (index pad) compact row.
                const auto& w=bumpers[side];
                const int bid=730+(int)side*10;
                const double yy=by+46;
                guide::fit(cr,x+24,yy+28,88,17,tr(cj("肩键","バンパー"),"Bumper"),.84,.90,.94);
                guide::action(cr,buttons,bid,x+116,yy,72,40,
                    w.enabled?tr(cj("开启","オン"),"On"):tr(cj("关闭","オフ"),"Off"),w.enabled?1:0);
                guide::action(cr,buttons,bid+1,x+194,yy,72,40,
                    w.dynamic?tr(cj("自动","自動"),"Auto"):tr(cj("手动","手動"),"Manual"),w.dynamic?2:0);
                guide::action(cr,buttons,bid+2,x+272,yy,36,40,"−");
                guide::fit(cr,x+310,yy+28,48,16,pct(w.low),.95,.80,.45,true);
                guide::action(cr,buttons,bid+3,x+360,yy,36,40,"+");
                guide::action(cr,buttons,bid+4,x+402,yy,64,40,tr(cj("学习","学習"),"Learn"));
                guide::action(cr,buttons,bid+5,x+472,yy,64,40,tr(cj("最大","最大"),"Max"));
            }
        }
        fy+=finger==0?176:120;
    }
}
}
