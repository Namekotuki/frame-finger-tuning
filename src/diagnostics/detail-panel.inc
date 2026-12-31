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
        fullTouchAt?(heartbeatNow<fullDeadline?tr(cj("请用力握紧 · 取消","しっかり握ってください · キャンセル"),"Grip firmly · Cancel")
                                              :tr(cj("保持握紧…","握ったまま…"),"Keep gripping…"))
        :tr(cj("2. 记录这只手握紧的状态","2. この手の握った状態を記録"),"2. Record this hand gripped"),
        fullTouchAt?1:0);
    guide::wrap(cr,24,284,1152,19,28,
        tr(cj("手动＝用数值固定死区；学习值＝以张开状态的记录为基准。\n「记录弯曲状态」是握紧时的位置。最大值至少25%，死区与最大值的最小间隔为10%。\n白线是由无名指・小指的分离修正决定的下限（仅显示）。",
              "手動＝デッドゾーンを数値で固定。学習値＝開いた状態の記録を基準にします。\n「曲げた状態を記録」は握った時の位置です。最大値は最低25％以上、デッドゾーンと最大値の最低幅は10％です。\n白線は薬指・小指の分離補正で決まる下限です（表示のみ）。"),
           "Manual fixes the deadzone by number; Learned uses the open record.\n“Record bent position” is the gripped position. Max is at least 25%; the deadzone-to-max gap at least 10%.\nThe white line is the floor set by ring/pinky separation correction (display only)."),
        .72,.80,.88,3);
    // Fixed viewport background for the scrolling card region.
    guide::box(cr,24,356,1152,732,17,.075,.11,.15);
}
beginScroll(1);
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
    const double y=372;
    const auto& t=thumbs[side];
    const auto& z=zoneCfg[side];
    if(!onlyMeters){
        guide::box(cr,40,y,1120,282,14,.092,.137,.185);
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
    gauge(y+78,400,live[side*16+1],live[side*16+2]);
    if(onlyMeters){cairo_set_source_rgb(cr,.092,.137,.185);
        cairo_rectangle(cr,60,y+126,640,30);cairo_fill(cr);}
    guide::fit(cr,60,y+156,640,22,
        tr(cj("拇指托 ","レスト "),"Rest ")+pct(live[32+4*side])+
        tr(cj(" · 摇杆 "," ・ スティック ")," · Stick ")+pct(live[33+4*side])+
        tr(cj(" · 按键 "," ・ ボタン ")," · Keys ")+pct(live[34+4*side]),
        .62,.72,.80);
    // Thumb position estimate, laid out like the real controller top:
    // stick inner-lower, buttons outer-upper, rest pad lower-outer.
    // Left hand mirrors the right. Green dot = estimated position.
    {
        const double bx0=692,by0=y+80,bw=268,bh=140;
        guide::box(cr,bx0,by0,bw,bh,14,.07,.105,.145);
        if(!onlyMeters)
            guide::fit(cr,bx0+4,by0-8,210,17,
                tr(cj("拇指的推定位置","親指の推定位置"),"Estimated position"),
                z.enabled?.84:.55,z.enabled?.90:.62,z.enabled?.94:.70);
        // Controller top outline.
        cairo_set_line_width(cr,2.5);
        if(z.enabled)cairo_set_source_rgb(cr,.30,.42,.52);
        else cairo_set_source_rgb(cr,.25,.32,.40);
        cairo_save(cr);
        cairo_translate(cr,bx0+bw/2,by0+bh/2);
        cairo_scale(cr,1.,.60);
        cairo_arc(cr,0,0,96,0,6.283185);
        cairo_restore(cr);
        cairo_stroke(cr);
        // Vertex positions (fraction of box): rest, stick, buttons.
        const double vx[3]={side?.70:.30, side?.30:.70, side?.74:.26};
        const double vy[3]={.72,.60,.32};
        double px_[3],py_[3];
        for(int j=0;j<3;++j){px_[j]=bx0+bw*vx[j];py_[j]=by0+bh*vy[j];}
        // Triangle.
        cairo_set_line_width(cr,2.5);
        if(z.enabled)cairo_set_source_rgb(cr,.27,.55,.72);
        else cairo_set_source_rgb(cr,.25,.32,.40);
        for(int j=0;j<3;++j){
            if(j==0)cairo_move_to(cr,px_[j],py_[j]);else cairo_line_to(cr,px_[j],py_[j]);
        }
        cairo_close_path(cr);
        cairo_stroke(cr);
        // Rest pad: rounded pad under the thumb's resting spot.
        guide::box(cr,px_[0]-26,py_[0]-11,52,22,11,.20,.30,.40);
        // Stick: larger circle with cap.
        cairo_arc(cr,px_[1],py_[1],21,0,6.283185);
        cairo_set_source_rgb(cr,.16,.22,.30);cairo_fill(cr);
        cairo_arc(cr,px_[1],py_[1],21,0,6.283185);
        cairo_set_source_rgb(cr,.47,.82,1.);cairo_set_line_width(cr,2.5);cairo_stroke(cr);
        cairo_arc(cr,px_[1],py_[1],12,0,6.283185);
        cairo_set_source_rgb(cr,.30,.40,.52);cairo_fill(cr);
        // Buttons: four small circles (ABXY / D-pad cluster).
        const double bo[4][2]={{0,-15},{15,0},{0,15},{-15,0}};
        for(auto& o:bo){
            cairo_arc(cr,px_[2]+o[0],py_[2]+o[1],9,0,6.283185);
            cairo_set_source_rgb(cr,.20,.30,.40);cairo_fill(cr);
            cairo_arc(cr,px_[2]+o[0],py_[2]+o[1],9,0,6.283185);
            cairo_set_source_rgb(cr,.47,.82,1.);cairo_set_line_width(cr,2.);cairo_stroke(cr);
        }
        // Vertex labels, placed clear of the shapes.
        const char* zoneNames[3]={cj("拇指托","レスト"),cj("摇杆","スティック"),cj("按键","ボタン")};
        const char* zoneEn[3]={"Rest","Stick","Keys"};
        const double lx[3]={px_[0]-34,px_[1]-52,px_[2]-34};
        const double ly[3]={py_[0]+32,py_[1]+42,py_[2]+40};
        for(int j=0;j<3;++j)
            guide::fit(cr,lx[j],ly[j],j==2?68:104,18,chinese?zoneNames[j]:zoneEn[j],
                       .78,.85,.92,true);
        // Estimated position (green dot): the sensor-weighted
        // barycentre of the rest/stick/buttons triangle, so the dot
        // moves toward whichever area the thumb is actually on.
        // Larger/denser with contact, outline when lifted.
        const int contact=live[42+side];
        double weight=0,gx=0,gy=0;
        for(int j=0;j<3;++j){
            const double w=std::max(0,live[32+4*side+j]);
            weight+=w;gx+=w*px_[j];gy+=w*py_[j];
        }
        if(weight>0&&contact>=0){
            gx/=weight;gy/=weight;
            const double r=8.+std::clamp(contact,0,1000)*.008;
            cairo_arc(cr,gx,gy,r,0,6.283185);
            if(contact>0&&z.enabled){
                cairo_set_source_rgba(cr,.29,.99,.66,.50+std::clamp(contact,0,1000)*.0005);
                cairo_fill(cr);
            }else{
                cairo_set_line_width(cr,2.5);
                cairo_set_source_rgb(cr,z.enabled?.29:.45,z.enabled?.99:.55,z.enabled?.66:.65);
                cairo_stroke(cr);
            }
        }else if(!onlyMeters){
            guide::fit(cr,bx0+12,by0+bh/2+7,bw-24,18,
                tr(cj("无位置","位置なし"),"No position"),.8,.85,.91,true);
        }
        // Legend.
        cairo_arc(cr,side?bx0+18:bx0+bw-132,by0+20,7.,0,6.283185);
        cairo_set_source_rgb(cr,.29,.99,.66);
        cairo_fill(cr);
        guide::fit(cr,side?bx0+32:bx0+bw-130,by0+26,124,15,
            tr(cj("＝推定后的位置","＝推定後の位置"),"= estimate"),
            z.enabled?.75:.55,z.enabled?.88:.62,z.enabled?.82:.70);
    }
    if(!onlyMeters){
        const int zid=600+(int)side*10;
        const char* zoneNames[3]={cj("拇指托","レスト"),cj("摇杆","スティック"),cj("按键","ボタン")};
        const char* zoneEn[3]={"Rest","Stick","Keys"};
        for(int j=0;j<3;++j){
            const double zy=y+66+j*48;
            guide::action(cr,buttons,zid+2*j,978,zy,42,42,"−");
            guide::fit(cr,1018,zy+20,88,16,chinese?zoneNames[j]:zoneEn[j],.75,.82,.90,true);
            guide::fit(cr,1018,zy+40,88,16,
                (z.centre[j]-live_meter::origin[j]>=0?"+":"")+
                std::to_string(z.centre[j]-live_meter::origin[j]),
                .75,.82,.90,true);
            guide::action(cr,buttons,zid+2*j+1,1108,zy,42,42,"+");
        }
        const int id=500+(int)side*10;
        guide::action(cr,buttons,id+4,64,y+226,160,44,tr(cj("记录归零","ゼロを記録"),"Record zero"),0,20);
        guide::action(cr,buttons,id+5,238,y+226,160,44,tr(cj("记录最大","最大を記録"),"Record max"),0,20);
        guide::fit(cr,412,y+258,84,23,tr(cj("最大值","最大値"),"Max"),.95,.75,.70,true);
        guide::action(cr,buttons,id+6,500,y+226,44,44,"−");
        guide::fit(cr,548,y+258,72,24,pct(t.high),.95,.75,.70,true);
        guide::action(cr,buttons,id+7,624,y+226,44,44,"+");
        guide::action(cr,buttons,id+1,682,y+226,120,44,tr(cj("初始化","初期化"),"Reset"));
    }
}
// ---- Index..pinky (index card also carries the bumper row) ----
const char* namesCN[]={cj("食指","人差し指"),cj("中指","中指"),cj("无名指","薬指"),cj("小拇指","小指")};
const char* namesEN[]={"Index","Middle","Ring","Pinky"};
double fy=670;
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
    const double cardH=finger==0?220:176;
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
        cairo_set_source_rgb(cr,.05,.08,.11);
        cairo_rectangle(cr,ex-4,fy+52,8,28);cairo_fill(cr);
        cairo_set_source_rgb(cr,1.,1.,1.);
        cairo_rectangle(cr,ex-3,fy+52,6,28);cairo_fill(cr);
    }
    if(!onlyMeters){
        const double by=fy+112;
        guide::action(cr,buttons,200+(int)row,64,by,300,44,
            !entry.dynamic?tr(cj("记录张开状态","開いた状態を記録"),"Record open position")
            :!batchResult?tr(cj("记录张开状态","開いた状態を記録"),"Record open position")
            :((*batchResult&(1u<<row))?tr(cj("张开状态：完成","開いた状態：完了"),"Open position: done")
                                      :tr(cj("重新记录张开状态","開いた状態を再記録"),"Re-record open position")),
            entry.dynamic?0:-1);
        guide::action(cr,buttons,220+(int)row,376,by,300,44,
            tr(cj("记录弯曲状态","曲げた状態を記録"),"Record bent position"));
        guide::action(cr,buttons,860+(int)row,688,by,212,44,
            tr(cj("初始化此手指","この指を初期化"),"Reset this finger"));
        guide::fit(cr,912,by+27,224,17,
            entry.dynamic?tr(cj("以张开记录为基准","開いた記録が基準です"),"Open record is base")
                         :tr(cj("死区数值固定不变","デッドゾーンは固定です"),"Deadzone fixed"),
            .62,.72,.80,true);
        if(finger==0){
            // Bumper (index pad) row, same vocabulary as the fingers.
            const auto& w=bumpers[side];
            const int bid=730+(int)side*10;
            const double yy=fy+164;
            guide::fit(cr,60,yy+28,92,20,tr(cj("肩键","バンパー"),"Bumper"),.84,.90,.94);
            guide::action(cr,buttons,bid,156,yy,190,44,
                w.enabled?tr(cj("补偿：开启","補正：オン"),"Correction on")
                         :tr(cj("补偿：关闭","補正：オフ"),"Correction off"),w.enabled?1:0);
            guide::action(cr,buttons,bid+1,354,yy,140,44,
                w.dynamic?tr(cj("学习值","学習値"),"Learned")
                         :tr(cj("手动","手動"),"Manual"),
                w.dynamic?2:0);
            guide::action(cr,buttons,bid+2,502,yy,44,44,"−");
            guide::fit(cr,546,yy+31,68,24,pct(w.low),.95,.80,.45,true);
            guide::action(cr,buttons,bid+3,614,yy,44,44,"+");
            guide::action(cr,buttons,bid+4,664,yy,232,44,
                tr(cj("记录张开状态","開いた状態を記録"),"Record open"),
                w.dynamic?0:-1);
            guide::action(cr,buttons,bid+5,904,yy,232,44,
                tr(cj("记录弯曲状态","曲げた状態を記録"),"Record bent"));
        }
    }
    fy+=cardH+14;
}
endScroll(1);
}
