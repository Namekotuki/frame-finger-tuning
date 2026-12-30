// Fine tuning, one hand at a time. The hand sub-tab gives each finger
// a full-width card so the deadzone mode and the two recordings can be
// named in full instead of abbreviated.
{
const auto tr=[&](const char* zh,const char* en){return std::string(chinese?zh:en);};
const auto pct=[](int v){return v<0?std::string("—"):std::to_string((v+5)/10)+"%";};
const unsigned side=static_cast<unsigned>(detailSide);
const std::string hand=side?tr(cj("右手","右手"),"Right hand"):tr(cj("左手","左手"),"Left hand");
if(!onlyMeters){
    drawTopbar(1,tr(cj("蓝色＝原始输入（电容） · 绿色＝输出（弯曲量）",
                       "青＝生の入力（静電容量） ・ 緑＝出力（曲げ量）"),
                    "Blue = raw input (capacitive) · Green = output (curl)"));
    for(int i=0;i<2;++i)
        guide::action(cr,buttons,804+i,24+588*i,142,564,52,
            i?tr(cj("右手设置","右手の設定"),"Right hand settings")
             :tr(cj("左手设置","左手の設定"),"Left hand settings"),
            detailSide==i?1:0);
    guide::action(cr,buttons,830+(int)side,24,202,564,54,
        batchPrepareUntil?(chinese?cj("准备 ","準備 "):"Get ready ")+std::to_string(prepareSeconds)+(chinese?cj(" 秒 · 点此取消"," 秒 · キャンセル"):" s · Cancel")
        :batchLearning?tr(cj("正在校准…","キャリブレーション中…"),"Calibrating…")
        :tr(cj("1. 记录这只手张开的状态","1. この手の開いた状態を記録"),"1. Record this hand open"),
        batchPrepareUntil||batchLearning?1:0);
    guide::action(cr,buttons,832+(int)side,612,202,564,54,
        fullTouchAt?(heartbeatNow<fullDeadline?tr(cj("现在握紧 · 取消","握ってください · キャンセル"),"Grip now · Cancel")
                                              :tr(cj("保持握紧…","握ったまま…"),"Keep gripping…"))
        :tr(cj("2. 记录这只手握紧的状态","2. この手の握った状態を記録"),"2. Record this hand gripped"),
        fullTouchAt?1:0);
    guide::wrap(cr,24,278,1128,17,23,
        tr(cj("手动＝用数值固定死区；学习值＝以张开状态的记录为基准。「记录触摸状态」是弯到底的位置。标记间隔至少10%，最大下限25%；水色线是分离修正的实效下限（仅显示）。",
              "手動＝デッドゾーンを数値で固定。学習値＝開いた状態の記録を基準にします。「触れた状態を記録」は曲げ切りの位置です。マーカー間隔は最低10％、最大の下限25％。水色線は分離補正の実効下限（表示のみ）。"),
           "Manual fixes the deadzone by number; Learned uses the recorded open position. “Record touch” is the fully-curled point. Markers stay 10% apart, max floor 25%; cyan tick = separation floor (display only)."),
        .62,.72,.80,2);
    guide::box(cr,24,guide::detailCardY,1152,guide::detailCardH,17,.075,.11,.15);
}
// Two-stage gauge. Labels are static (full redraw only); bars and the
// numbers repaint on partial updates inside their own background rect.
auto gauge=[&](double y,double barW,int raw,int out){
    const double bx=guide::detailBarX;
    if(onlyMeters){cairo_set_source_rgb(cr,.092,.137,.185);
        cairo_rectangle(cr,bx-14,y-6,barW+112,54);cairo_fill(cr);}
    if(!onlyMeters){
        guide::fit(cr,60,y+14,124,19,tr(cj("原始输入","生の入力"),"Raw input"),.84,.90,.94);
        guide::fit(cr,60,y+38,124,19,tr(cj("输出","出力"),"Output"),.84,.90,.94);
    }
    guide::box(cr,bx,y,barW,16,5,.16,.22,.28);
    if(raw>0){const double w=barW*std::min(1000,raw)/1000.;
        guide::box(cr,bx,y,w,16,std::min(5.,w/2),.27,.65,.99);}
    guide::fit(cr,bx+barW+12,y+14,84,24,pct(raw),.51,.75,1.,true);
    guide::box(cr,bx,y+24,barW,12,5,.105,.196,.193);
    if(out>0){const double w=barW*std::min(1000,out)/1000.;
        guide::box(cr,bx,y+24,w,12,std::min(5.,w/2),.32,.90,.74);}
    guide::fit(cr,bx+barW+12,y+42,84,24,pct(out),.43,.92,.79,true);
};
// ---- Thumb ----
{
    const double y=324;
    const auto& t=thumbs[side];
    const auto& z=zoneCfg[side];
    if(!onlyMeters){
        guide::box(cr,40,y,1120,184,14,.092,.137,.185);
        guide::fit(cr,64,y+40,110,26,tr(cj("拇指","親指"),"Thumb"));
        guide::action(cr,buttons,606+(int)side*10,180,y+10,300,44,
            z.enabled?tr(cj("位置推定：开启","位置推定：オン"),"Position estimate: on")
                     :tr(cj("位置推定：关闭","位置推定：オフ"),"Position estimate: off"),
            z.enabled?1:0);
        guide::action(cr,buttons,500+(int)side*10,492,y+10,220,44,
            t.enabled?tr(cj("补偿：开启","補正：オン"),"Correction on")
                     :tr(cj("补偿：关闭","補正：オフ"),"Correction off"),
            t.enabled?1:0);
        guide::action(cr,buttons,607+(int)side*10,888,y+10,248,44,
            tr(cj("重置区域中心","位置の中心をリセット"),"Reset zone centres"));
    }
    gauge(y+66,400,live[side*16+1],live[side*16+2]);
    if(onlyMeters){cairo_set_source_rgb(cr,.092,.137,.185);
        cairo_rectangle(cr,60,y+108,640,30);cairo_fill(cr);}
    guide::fit(cr,60,y+132,640,22,
        tr(cj("拇指托 ","レスト "),"Rest ")+pct(live[32+4*side])+
        tr(cj(" · 摇杆 "," ・ スティック ")," · Stick ")+pct(live[33+4*side])+
        tr(cj(" · 按键 "," ・ ボタン ")," · Keys ")+pct(live[34+4*side]),
        .62,.72,.80);
    // Thumb position estimate: sensor areas as a triangle, green dot =
    // estimated position (larger/denser with contact, outline lifted).
    {
        const double bx0=716,by0=y+68,bw=244,bh=106;
        if(!onlyMeters)
            guide::fit(cr,bx0,by0-6,196,18,
                tr(cj("拇指的推定位置","親指の推定位置"),"Estimated position"),
                z.enabled?.84:.55,z.enabled?.90:.62,z.enabled?.94:.70);
        guide::box(cr,bx0,by0,bw,bh,12,.07,.105,.145);
        const double cx=bx0+bw/2+16,cy=by0+bh/2-2;
        const double mirror=side?1.:-1.;
        const auto px=[&](double dx){return cx+mirror*dx*3.7;};
        const auto py=[&](double dy){return cy-dy*3.7;};
        const double pads[3]={-8.,6.,1.};
        const char* zoneNames[3]={cj("拇指托","レスト"),cj("摇杆","スティック"),cj("按键","ボタン")};
        const char* zoneEn[3]={"Rest","Stick","Keys"};
        cairo_set_line_width(cr,2.5);
        for(int j=0;j<3;++j){
            const double vx=px(z.centre[j]),vy=py(pads[j]);
            if(j==0)cairo_move_to(cr,vx,vy);else cairo_line_to(cr,vx,vy);
        }
        cairo_close_path(cr);
        if(z.enabled)cairo_set_source_rgb(cr,.27,.55,.72);
        else cairo_set_source_rgb(cr,.25,.32,.40);
        cairo_stroke(cr);
        for(int j=0;j<3;++j){
            const double vx=px(z.centre[j]),vy=py(pads[j]);
            cairo_arc(cr,vx,vy,5.,0,6.283185);
            if(z.enabled)cairo_set_source_rgb(cr,.47,.82,1.);
            else cairo_set_source_rgb(cr,.45,.55,.65);
            cairo_fill(cr);
            guide::fit(cr,j==0?bx0+bw-68:std::clamp(vx-45,bx0+4,bx0+bw-94),vy+(j==0?24:-16),j==0?64:90,17,
                       chinese?zoneNames[j]:zoneEn[j],.75,.82,.90,true);
        }
        const int lat=live[35+side*4],forward=live[40+side],contact=live[42+side];
        if(lat>=0&&forward>=0&&contact>=0){
            const double dx=(lat-500)*.05,dy=(forward-500)*.05;
            const double gx=std::clamp(px(dx),bx0+10,bx0+bw-10);
            const double gy=std::clamp(py(dy),by0+10,by0+bh-10);
            const double r=7.+std::clamp(contact,0,1000)*.009;
            cairo_arc(cr,gx,gy,r,0,6.283185);
            if(contact>0&&z.enabled){
                cairo_set_source_rgba(cr,.29,.99,.66,.45+std::clamp(contact,0,1000)*.00055);
                cairo_fill(cr);
            }else{
                cairo_set_line_width(cr,2.5);
                if(z.enabled)cairo_set_source_rgb(cr,.29,.99,.66);
                else cairo_set_source_rgb(cr,.45,.55,.65);
                cairo_stroke(cr);
            }
        }else{
            guide::fit(cr,bx0+12,by0+bh/2+7,bw-24,18,
                tr(cj("无位置","位置なし"),"No position"),.8,.85,.91,true);
        }
        // Legend: the green dot is where the thumb is estimated to be.
        cairo_arc(cr,bx0+17,by0+bh-15,7.,0,6.283185);
        if(z.enabled)cairo_set_source_rgb(cr,.29,.99,.66);
        else cairo_set_source_rgb(cr,.45,.55,.65);
        cairo_fill(cr);
        guide::fit(cr,bx0+30,by0+bh-9,bw-38,17,
            tr(cj("＝推定后的位置","＝推定後の位置"),"= estimate"),
            z.enabled?.75:.55,z.enabled?.88:.62,z.enabled?.82:.70);
    }
    if(!onlyMeters){
        const int zid=600+(int)side*10;
        const char* zoneNames[3]={cj("拇指托","レスト"),cj("摇杆","スティック"),cj("按键","ボタン")};
        const char* zoneEn[3]={"Rest","Stick","Keys"};
        for(int j=0;j<3;++j){
            const double zy=y+62+j*40;
            guide::action(cr,buttons,zid+2*j,970,zy,38,38,"−");
            guide::fit(cr,1008,zy+18,96,16,chinese?zoneNames[j]:zoneEn[j],.75,.82,.90,true);
            guide::fit(cr,1008,zy+36,96,16,
                (z.centre[j]-live_meter::origin[j]>=0?"+":"")+
                std::to_string(z.centre[j]-live_meter::origin[j]),
                .75,.82,.90,true);
            guide::action(cr,buttons,zid+2*j+1,1106,zy,38,38,"+");
        }
        const int id=500+(int)side*10;
        guide::action(cr,buttons,id+4,64,y+142,144,38,tr(cj("记录归零","ゼロを記録"),"Record zero"),0,20);
        guide::action(cr,buttons,id+5,212,y+142,144,38,tr(cj("记录最大","最大を記録"),"Record max"),0,20);
        guide::fit(cr,360,y+170,84,23,tr(cj("最大值","最大値"),"Max"),.95,.75,.70,true);
        guide::action(cr,buttons,id+6,448,y+142,40,38,"−");
        guide::fit(cr,492,y+170,72,24,pct(t.high),.95,.75,.70,true);
        guide::action(cr,buttons,id+7,568,y+142,40,38,"+");
        guide::action(cr,buttons,id+1,616,y+142,104,38,tr(cj("初始化","初期化"),"Reset"));
    }
}
// ---- Index..pinky (index card also carries the bumper row) ----
const char* namesCN[]={cj("食指","人差し指"),cj("中指","中指"),cj("无名指","薬指"),cj("小拇指","小指")};
const char* namesEN[]={"Index","Middle","Ring","Pinky"};
double fy=516;
for(unsigned finger=0;finger<4;++finger){
    const unsigned row=side*4+finger;
    const auto& entry=profile.fingers[row];
    const int baseLow=entry.dynamic?touchSamples[row].cutoff
                                   :static_cast<int>(std::lround(entry.threshold*1000));
    const int effective=finger>=2?live[58+2*side+finger-2]:-1;
    // Marker grip and numeric box show/edit the base deadzone (learned
    // cutoff or manual threshold); the separation effective floor is a
    // tick only, never an edit basis.
    const int low=baseLow;
    const int high=static_cast<int>(std::lround(
        frame_correction::fullTouchEndpoint(std::max(0,baseLow)/1000.,entry.fullTouch)*1000));
    const int raw=live[side*16+4+finger*3];
    const int out=live[side*16+5+finger*3];
    const double cardH=finger==0?188:136;
    if(!onlyMeters){
        guide::box(cr,40,fy,1120,cardH,14,.092,.137,.185);
        guide::fit(cr,64,fy+38,150,26,chinese?namesCN[finger]:namesEN[finger]);
        guide::action(cr,buttons,(int)row*4,220,fy+8,180,42,
            entry.selected?tr(cj("补偿：开启","補正：オン"),"Correction on")
                          :tr(cj("补偿：关闭","補正：オフ"),"Correction off"),
            entry.selected?1:0);
        guide::action(cr,buttons,(int)row*4+1,412,fy+8,250,42,
            entry.dynamic?tr(cj("死区：学习值","デッドゾーン：学習値"),"Deadzone: learned")
                         :tr(cj("死区：手动","デッドゾーン：手動"),"Deadzone: manual"),
            entry.dynamic?2:0);
        guide::fit(cr,666,fy+38,148,23,tr(cj("死区","デッドゾーン"),"Deadzone"),.95,.80,.45,true);
        guide::action(cr,buttons,750+(int)row*2,818,fy+8,96,42,
            keyboardTarget==(int)row*2?(keyboardText.empty()?"│":keyboardText+"│"):pct(low),
            keyboardTarget==(int)row*2?1:0,26);
        guide::fit(cr,920,fy+38,82,23,tr(cj("最大","最大"),"Max"),.95,.65,.65,true);
        guide::action(cr,buttons,751+(int)row*2,1006,fy+8,100,42,
            keyboardTarget==(int)row*2+1?(keyboardText.empty()?"│":keyboardText+"│"):pct(high),
            keyboardTarget==(int)row*2+1?1:0,26);
    }else{
        // Repaint numeric boxes without re-registering buttons.
        const bool editLow=keyboardTarget==(int)row*2,editHigh=keyboardTarget==(int)row*2+1;
        guide::box(cr,818,fy+8,96,42,12,editLow?.35:.17,editLow?.90:.24,editLow?.75:.31);
        guide::fit(cr,828,fy+38,76,26,editLow?(keyboardText.empty()?"│":keyboardText+"│"):pct(low),
                   editLow?.045:.92,editLow?.14:.97,editLow?.15:.98,true);
        guide::box(cr,1006,fy+8,100,42,12,editHigh?.35:.17,editHigh?.90:.24,editHigh?.75:.31);
        guide::fit(cr,1018,fy+38,76,26,editHigh?(keyboardText.empty()?"│":keyboardText+"│"):pct(high),
                   editHigh?.045:.92,editHigh?.14:.97,editHigh?.15:.98,true);
    }
    gauge(fy+58,guide::detailBarW,raw,out);
    // Markers with drag grips on the raw bar.
    for(int kind=0;kind<2;++kind){
        const int pos=std::clamp(kind?high:low,0,1000);
        const double gx=guide::detailBarX+guide::detailBarW*pos/1000.;
        cairo_set_source_rgb(cr,.05,.08,.11);
        cairo_rectangle(cr,gx-3,fy+56,6,20);cairo_fill(cr);
        cairo_set_source_rgb(cr,1.,kind?.37:.77,kind?.43:.37);
        cairo_rectangle(cr,gx-2,fy+57,4,18);cairo_fill(cr);
        cairo_arc(cr,gx,fy+66,13,0,6.283185);
        cairo_set_source_rgb(cr,.96,.98,1.);cairo_fill(cr);
        cairo_arc(cr,gx,fy+66,10,0,6.283185);
        cairo_set_source_rgb(cr,1.,kind?.30:.72,kind?.36:.30);cairo_fill(cr);
        cairo_arc(cr,gx,fy+66,3.5,0,6.283185);
        cairo_set_source_rgb(cr,.08,.10,.13);cairo_fill(cr);
        if(!onlyMeters)buttons.push_back({gx-16,fy+48,32,36,780+(int)row*2+kind,""});
    }
    if(effective>=0&&effective<=1000&&effective!=low){
        const double ex=guide::detailBarX+guide::detailBarW*effective/1000.;
        cairo_set_source_rgb(cr,.45,.85,1.);
        cairo_rectangle(cr,ex-1.5,fy+55,3,22);cairo_fill(cr);
    }
    if(!onlyMeters){
        const double by=fy+98;
        guide::action(cr,buttons,200+(int)row,64,by,300,38,
            !entry.dynamic?tr(cj("记录张开状态","開いた状態を記録"),"Record open position")
            :!batchResult?tr(cj("记录张开状态","開いた状態を記録"),"Record open position")
            :((*batchResult&(1u<<row))?tr(cj("张开状态：完成","開いた状態：完了"),"Open position: done")
                                      :tr(cj("重新记录张开状态","開いた状態を再記録"),"Re-record open position")),
            entry.dynamic?0:-1);
        guide::action(cr,buttons,220+(int)row,376,by,300,38,
            tr(cj("记录触摸状态","触れた状態を記録"),"Record touch position"));
        guide::action(cr,buttons,860+(int)row,688,by,212,38,
            tr(cj("初始化此手指","この指を初期化"),"Reset this finger"));
        guide::fit(cr,912,by+27,224,17,
            entry.dynamic?tr(cj("以张开记录为基准","開いた記録が基準です"),"Open record is base")
                         :tr(cj("死区数值固定不变","デッドゾーンは固定です"),"Deadzone fixed"),
            .62,.72,.80,true);
        if(finger==0){
            // Bumper (index pad) row, same vocabulary as the fingers.
            const auto& w=bumpers[side];
            const int bid=730+(int)side*10;
            const double yy=fy+144;
            guide::fit(cr,60,yy+28,92,20,tr(cj("肩键","バンパー"),"Bumper"),.84,.90,.94);
            guide::action(cr,buttons,bid,156,yy,190,40,
                w.enabled?tr(cj("补偿：开启","補正：オン"),"Correction on")
                         :tr(cj("补偿：关闭","補正：オフ"),"Correction off"),w.enabled?1:0);
            guide::action(cr,buttons,bid+1,354,yy,140,40,
                w.dynamic?tr(cj("学习值","学習値"),"Learned")
                         :tr(cj("手动","手動"),"Manual"),
                w.dynamic?2:0);
            guide::action(cr,buttons,bid+2,502,yy,40,40,"−");
            guide::fit(cr,542,yy+29,72,24,pct(w.low),.95,.80,.45,true);
            guide::action(cr,buttons,bid+3,614,yy,40,40,"+");
            guide::action(cr,buttons,bid+4,664,yy,232,40,
                tr(cj("记录张开状态","開いた状態を記録"),"Record open"),
                w.dynamic?0:-1);
            guide::action(cr,buttons,bid+5,904,yy,232,40,
                tr(cj("记录触摸状态","触れた状態を記録"),"Record touch"));
        }
    }
    fy+=cardH+8;
}
}
