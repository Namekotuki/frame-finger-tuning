// General tab, two columns. Left: finger spacing card + auto-start.
// Right: smoothing, close settings, quit app, version. The whole card
// area below the fixed top bar scrolls.
if(!onlyMeters){
    const auto tr=[&](const char* zh,const char* en){return std::string(chinese?zh:en);};
    drawTopbar(3,tr(cj("手指间距 · 平滑 · 自动启动 · 关闭设置画面与退出应用",
                       "指同士の間隔 ・ スムージング ・ 自動起動 ・ 設定画面とアプリの終了"),
                    "Finger spacing · Smoothing · Auto-start · Close and quit"));
}
beginScroll(3);
if(!onlyMeters){
    const auto tr=[&](const char* zh,const char* en){return std::string(chinese?zh:en);};
    // ---- Left column: finger spacing ----
    guide::box(cr,24,156,564,760,17,.075,.11,.15);
    guide::fit(cr,48,200,220,24,tr(cj("手指间距","指同士の間隔"),"Finger spacing"));
    guide::toggle(cr,buttons,714,264,166,300,56,
        spreadEnabled?tr(cj("手指间距：开启","指同士の間隔：オン"),"Spacing: on")
                     :tr(cj("手指间距：关闭","指同士の間隔：オフ"),"Spacing: off"),spreadEnabled);
    guide::wrap(cr,48,254,516,17,26,
        tr(cj("根据扳机与肩键哪一侧的值更强，手指间距会发生变化。",
              "トリガーとバンパーのどちらの値が強いかで、指同士の間隔が変わります。"),
           "Finger spacing changes with whether the trigger or bumper value is stronger."),.62,.72,.80,2);
    guide::spreadDiagram(cr,chinese,48,282,516);
    guide::wrap(cr,48,478,516,16,24,
        tr(cj("握得越紧，间距上限越窄（半握约91%，握紧约13%）。",
              "握るほど間隔の上限は狭まります（半分握ると約91%、握り切ると約13%まで）。"),
           "The tighter the grip, the narrower the spacing cap (about 91% at half grip, 13% fully gripped)."),.62,.72,.80,2);
    // Controls below are dimmed and inert while spacing is off; the
    // strength and other values are kept.
    std::vector<Button> dummy;
    std::vector<Button>& body=spreadEnabled?buttons:dummy;
    guide::fit(cr,48,540,516,18,tr(cj("改变哪些手指的间距","どの指の間隔を変えるか"),"Which fingers change spacing"),.85,.90,.95);
    const int scopeMode[3]={0,2,1}; // all, four (no thumb), index only
    const std::string scopeLabel[3]={
        tr(cj("全指","全指"),"All fingers"),
        tr(cj("拇指以外","親指以外"),"No thumb"),
        tr(cj("仅食指","人差し指のみ"),"Index only")};
    const std::string scopeSub[3]={
        tr(cj("包含拇指一起开合","親指も含めて開閉"),"Thumb included"),
        tr(cj("4根，拇指独立","4本・親指は独立"),"Four fingers"),
        tr(cj("只有食指动","人差し指だけ動く"),"Index only")};
    for(int i=0;i<3;++i)
        guide::actionSub(cr,body,851+i,48+174*i,554,168,76,scopeLabel[i],scopeSub[i],
                         spreadEnabled?(spreadMode==scopeMode[i]?1:0):-1);
    guide::fit(cr,48,666,516,17,tr(cj("间距变化的强度（越大变化越大 · 初始值50%）","間隔の変化の強さ（大きいほど変化が大きい・初期値50%）"),"Spacing strength (larger = more change · default 50%)"),.85,.90,.95);
    guide::fit(cr,44,700,64,22,"0%",.62,.72,.80,true);
    guide::slider(cr,finger_smoothing::spreadTrack,spreadAmount,dragging==Slider::Spread,!spreadEnabled);
    guide::fit(cr,424,700,72,26,std::to_string(spreadAmount)+"%",.43,.92,.79,true);
    guide::fit(cr,498,700,70,22,"100%",.62,.72,.80,true);
    guide::fit(cr,48,744,516,18,tr(cj("间距计算所用的值","間隔の計算に使う値"),"Values used for spacing"),.85,.90,.95);
    guide::action(cr,body,712,48,758,280,60,
        spreadDz?tr(cj("修正后的值","補正後の値"),"Corrected values")
                :tr(cj("原始值","生の値"),"Raw values"),
        spreadEnabled?(spreadDz?1:0):-1);
    guide::wrap(cr,344,776,220,15,22,
        tr(cj("扳机与肩键哪一侧更强的判定基准会改变。","トリガーとバンパーのどちらの値が強いかを判定する基準が変わります。"),
           "Changes the basis for comparing trigger and bumper values."),.62,.72,.80,3);
    if(!spreadEnabled){
        cairo_set_source_rgba(cr,.02,.04,.07,.45);
        cairo_rectangle(cr,40,516,532,384);cairo_fill(cr);
        guide::fit(cr,48,856,516,16,
            (chinese?cj("关闭期间间距回到中立。强度（","オフの間は間隔が中立に戻ります。強さ（")+std::to_string(spreadAmount)+cj("%）等设置会保留。","%）などの設定は保持されます。")
                    :"Spacing returns to neutral while off. Strength ("+std::to_string(spreadAmount)+"%) and other settings are kept."),.85,.90,.95);
    }
    // ---- Left column: auto-start ----
    guide::box(cr,24,932,564,232,17,.075,.11,.15);
    guide::fit(cr,48,978,516,24,tr(cj("随 SteamVR 启动","SteamVRと同時に起動"),"Start with SteamVR"));
    guide::wrap(cr,48,1004,516,16,24,
        tr(cj("开启后，启动 SteamVR 时本应用也会自动启动。关闭时请从仪表板手动启动。",
              "オンにしておくと、SteamVRを起動したときにこのアプリも自動で起動します。オフの場合は、ダッシュボードから手動で起動してください。"),
           "When on, this app starts automatically with SteamVR. When off, start it manually from the dashboard."),.62,.72,.80,3);
    guide::toggle(cr,buttons,105,48,1084,516,60,
        autoLaunch?tr(cj("随 SteamVR 启动：开启","SteamVRと同時に起動：オン"),"Start with SteamVR: on")
                  :tr(cj("随 SteamVR 启动：关闭","SteamVRと同時に起動：オフ"),"Start with SteamVR: off"),autoLaunch);
    // ---- Right column: smoothing ----
    guide::box(cr,612,156,564,368,17,.075,.11,.15);
    guide::fit(cr,636,200,516,24,tr(cj("平滑","スムージング"),"Smoothing"));
    guide::wrap(cr,636,236,516,17,26,
        tr(cj("越大动作越平滑，但延迟也越大。手指抖动明显时调高，想要更快反应时调低。",
              "大きくするほど動きが滑らかになりますが、その分遅れが増えます。指の震えが気になるときは上げ、反応の速さが欲しいときは下げてください。"),
           "Larger is smoother but adds lag. Raise it if finger jitter bothers you; lower it for a faster response."),.62,.72,.80,3);
    guide::fit(cr,632,368,64,22,"0%",.62,.72,.80,true);
    guide::slider(cr,finger_smoothing::smoothingTrack,smoothing,dragging==Slider::Smoothing);
    guide::fit(cr,1014,368,72,26,std::to_string(smoothing)+"%",.43,.92,.79,true);
    guide::fit(cr,1086,368,70,22,"200%",.62,.72,.80,true);
    guide::action(cr,buttons,210,636,400,516,64,
        resetConfirmUntil?tr(cj("再次按下将初始化所有设置","もう一度押すと、すべての設定を初期化します"),"Press again to reset all settings")
                         :tr(cj("初始化所有设置","すべての設定を初期化"),"Reset all settings"),3);
    // ---- Right column: close / quit / version ----
    guide::box(cr,612,540,564,344,17,.075,.11,.15);
    guide::fit(cr,636,586,516,24,tr(cj("关闭设置画面","設定画面を閉じる"),"Close settings"));
    guide::wrap(cr,636,622,516,17,26,
        tr(cj("只关闭设置画面。补偿继续运行。再次显示时，请从仪表板重新打开。",
              "設定画面だけを閉じます。補正は動作します。設定画面を表示する場合は、ダッシュボードから開き直してください。"),
           "Closes only the settings screen. Correction keeps running. Reopen from the dashboard to show it again."),.62,.72,.80,3);
    guide::actionSub(cr,buttons,820,636,716,516,84,
        tr(cj("关闭设置画面","設定画面を閉じる"),"Close settings"),
        tr(cj("补偿继续运行","補正は動作します"),"Correction keeps running"));
    guide::box(cr,612,900,564,264,17,.10,.08,.10);
    guide::fit(cr,636,946,516,24,tr(cj("退出应用","アプリを終了"),"Quit app"));
    guide::wrap(cr,636,982,516,17,26,
        tr(cj("退出应用。补偿也会停止。下次使用时请从仪表板重新启动。校准值会被记录。",
              "アプリを終了します。補正も止まります。次に使うときは、ダッシュボードから起動し直してください。キャリブレーションの値は記録されます。"),
           "Quits the app. Correction stops too. Relaunch from the dashboard next time. Calibration values are kept."),.62,.72,.80,3);
    guide::actionSub(cr,buttons,823,636,1064,516,84,
        tr(cj("退出应用","アプリを終了"),"Quit app"),
        tr(cj("补偿也会停止","補正も止まります"),"Correction stops too"),3);

}
endScroll(3);
