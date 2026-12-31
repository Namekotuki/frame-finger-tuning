// Quick setup: correction toggle, live meters, per-hand calibration.
// No smoothing here; that lives on the General tab. The legend row is
// fixed; meters/calibration/toggle scroll inside the card region.
if(!onlyMeters){
    const bool ready=!waitingReferences&&batchReady()&&compatVerdict=="active";
    const bool rejected=compatVerdict=="rejected"||compatVerdict=="restore_failed";
    const bool needRestart=startupIssue=="RESTART_REQUIRED"||compatLine=="restart_required";
    const auto tr=[&](const char* zh,const char* en){return std::string(chinese?zh:en);};
    drawTopbar(0,profile.requested
        ?tr(cj("补偿开启 · 优先电容输入","補正オン ・ 静電容量入力を優先"),"Correction on · capacitive input first")
        :tr(cj("补偿关闭","補正オフ"),"Correction off"));
    // Legend: blue = raw input, green = output (right number is output).
    guide::box(cr,24,148,26,12,3,.27,.65,.99);
    guide::fit(cr,58,160,220,17,tr(cj("蓝色是原始输入","青は生の入力"),"Blue is raw input"),.72,.82,.89);
    guide::box(cr,286,148,26,12,3,.32,.90,.74);
    guide::fit(cr,320,160,420,17,tr(cj("绿色是输出（右侧数字为输出）","緑は出力（右の数値は出力）"),"Green is output (right number is output)"),.72,.82,.89);
    const auto liveState=waitingReferences?tr(cj("等待参考姿态","基準姿勢を待っています"),"Waiting for poses"):needRestart?tr(cj("需要重启","再起動が必要"),"Restart needed"):rejected?tr(cj("使用原生输入","標準入力"),"Native input"):ready?tr(cj("输入就绪","入力の準備完了"),"Input ready"):!profile.requested?tr(cj("补偿已关","補正オフ"),"Correction off"):tr(cj("等待输入","入力待ち"),"Waiting for input");
    guide::fit(cr,760,160,416,17,liveState,ready?.41:1.,ready?.92:.81,ready?.74:.49,true);
}
beginScroll(0);
guide::meters(cr,chinese,live,guide::quickMetersY);
if(!onlyMeters){
    const auto tr=[&](const char* zh,const char* en){return std::string(chinese?zh:en);};
    // Calibration card: one hand at a time, step 1 then step 2.
    guide::box(cr,24,592,1152,448,17,.075,.11,.15);
    guide::fit(cr,48,640,1104,24,tr(cj("校准（每只手依次记录 1 → 2）","キャリブレーション（片手ずつ、1 → 2 の順に記録）"),"Calibration (one hand at a time, record 1 then 2)"));
    for(unsigned side=0;side<2;++side){
        double x=48+564*side;
        guide::box(cr,x,656,540,216,14,.092,.137,.185);
        guide::fit(cr,x+24,700,200,24,side?tr(cj("右手","右手"),"Right hand"):tr(cj("左手","左手"),"Left hand"));
        const bool done1=calibDone[side][0],done2=calibDone[side][1];
        guide::fit(cr,x+244,696,272,18,done1&&done2?tr(cj("已记录（可重做）","記録済み（やり直し可）"),"Recorded (redo anytime)")
            :done1?tr(cj("1 ✓ 已记录 → 下一步 2","1 ✓ 記録済み → 次は 2"),"1 ✓ Recorded → next is 2")
            :tr(cj("从 1 开始","1 から"),"Start at 1"),.43,.92,.79,true);
        // Next step is highlighted; recorded steps stay marked.
        guide::action(cr,buttons,830+(int)side,x+16,716,254,96,
            tr(cj("1. 记录张开状态","1. 開いた状態を記録"),"1. Record open"),
            learnSide==(int)side?1:(!done1?1:(done2?0:2)));
        guide::action(cr,buttons,832+(int)side,x+274,716,254,96,
            tr(cj("2. 记录握紧状态","2. 握った状態を記録"),"2. Record grip"),
            fullSide==(int)side?1:(done1&&!done2?1:(done2?2:0)));
        if(done1)guide::fit(cr,x+20,840,246,16,"✓ "+tr(cj("已记录","記録済み"),"Recorded"),.43,.92,.79,true);
        if(done2)guide::fit(cr,x+274,840,246,16,"✓ "+tr(cj("已记录","記録済み"),"Recorded"),.43,.92,.79,true);
    }
    guide::wrap(cr,48,912,1104,17,26,
        tr(cj("可只重做一只手，另一只手的记录保持不变。已记录状态在重启应用后也会保留。张开状态准备 3 秒后保持 1.5 秒；握紧状态请按平时的方式握住记录。",
              "片手だけやり直せます。もう片方の記録はそのまま残ります。記録済み状態はアプリを再起動しても保持されます。開いた状態は3秒で準備し、1.5秒間そのまま保持します。握った状態は、普段どおりにしっかり握って記録します。"),
           "Redo one hand only; the other hand keeps its recording. Recorded state is kept across app restarts. Open hand: 3 s to prepare, then hold 1.5 s. Grip: grip firmly, as usual."),.62,.72,.80,3);
}
endScroll(0);
if(!onlyMeters){
    const auto tr=[&](const char* zh,const char* en){return std::string(chinese?zh:en);};
    // Correction toggle: fixed footer below the scroll region, above
    // the toast strip, so it is always reachable.
    guide::toggle(cr,buttons,100,24,1004,1152,84,
        profile.requested?tr(cj("补偿：开启","補正：オン"),"Correction: on"):tr(cj("补偿：关闭","補正：オフ"),"Correction: off"),
        profile.requested);
}
