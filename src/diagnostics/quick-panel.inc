// Quick setup: live meters, per-hand calibration, correction toggle.
if(!onlyMeters){
    const bool ready=!waitingReferences&&batchReady()&&compatVerdict=="active";
    const bool rejected=compatVerdict=="rejected"||compatVerdict=="restore_failed";
    const bool needRestart=startupIssue=="RESTART_REQUIRED"||compatLine=="restart_required";
    const auto tr=[&](const char* zh,const char* en){return std::string(chinese?zh:en);};
    drawTopbar(0);
    const auto liveState=waitingReferences?tr(cj("等待参考姿态","基準姿勢を待っています"),"Waiting for poses"):needRestart?tr(cj("需要重启","再起動が必要"),"Restart needed"):rejected?tr(cj("使用原生输入","標準入力"),"Native input"):ready?tr(cj("输入就绪","入力の準備完了"),"Input ready"):!profile.requested?tr(cj("补偿已关","補正オフ"),"Correction off"):tr(cj("等待输入","入力待ち"),"Waiting for input");
    guide::fit(cr,24,124,700,20,liveState,ready?.41:1.,ready?.92:.81,ready?.74:.49);
    for(unsigned side=0;side<2;++side){
        double x=24+588*side;
        guide::box(cr,x,478,564,300,17,.075,.11,.15);
        guide::fit(cr,x+24,526,320,27,side?tr(cj("右手校准","右手キャリブレーション"),"Right hand calibration"):tr(cj("左手校准","左手キャリブレーション"),"Left hand calibration"));
        guide::fit(cr,x+340,522,200,18,calibDone[side][0]&&calibDone[side][1]?tr(cj("已记录","記録済み"),"Recorded"):calibDone[side][0]?tr(cj("下一步：2","次は 2"),"Next: 2"):tr(cj("从 1 开始","1 から"),"Start at 1"),.43,.92,.79,true);
        guide::action(cr,buttons,830+(int)side,x+24,548,516,72,(calibDone[side][0]?"✓ ":"")+tr(cj("1. 记录张开状态","1. 開いた状態を記録"),"1. Record open hand"),learnSide==(int)side?1:(calibDone[side][0]?2:0));
        guide::action(cr,buttons,832+(int)side,x+24,636,516,72,(calibDone[side][1]?"✓ ":"")+tr(cj("2. 记录握紧状态","2. 握った状態を記録"),"2. Record grip"),fullSide==(int)side?1:(calibDone[side][1]?2:0));
        guide::fit(cr,x+24,752,516,16,tr(cj("可只重做一只手，另一只手的记录保持不变。","片手だけやり直せます。もう片方の記録はそのまま残ります。"),"Redo one hand only; the other hand keeps its recording."),.55,.65,.72);
    }
    if(learnSide>=0||fullSide>=0)guide::banner(cr,learnSide>=0?tr(cj("请张开手指，等待记录完成…","指を開いたまま、記録が終わるまで待ってください…"),"Hold your hand open while recording…"):tr(cj("请握紧，等待记录完成…","握ったまま、記録が終わるまで待ってください…"),"Hold your grip while recording…"),false,798);
    else if(notifying)guide::banner(cr,localized(message),guide::problem(localized(message)),798);
    guide::action(cr,buttons,100,24,876,564,68,profile.requested?tr(cj("补偿：开启","補正：オン"),"Correction: on"):tr(cj("补偿：关闭","補正：オフ"),"Correction: off"),profile.requested?1:0);
    guide::fit(cr,612,902,564,17,tr(cj("记录后可在这里确认每根手指的输出。","記録後は、ここで各指の出力（緑）を確認できます。"),"After recording, check each finger's output (green) here."),.55,.65,.72);
    guide::fit(cr,612,936,564,17,tr(cj("其他操作在「其他」页。","その他の操作は「その他」タブにあります。"),"Other actions are on the Other tab."),.55,.65,.72);
}
guide::meters(cr,chinese,live,140);
