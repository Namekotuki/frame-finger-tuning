// General tab, two columns. Left: finger spacing card + auto-start.
// Right: smoothing, close settings, quit app, version.
if(!onlyMeters){
    const auto tr=[&](const char* zh,const char* en){return std::string(chinese?zh:en);};
    drawTopbar(3,tr(cj("手指间距 · 平滑 · 自动启动 · 关闭设置画面与退出应用",
                       "指同士の間隔 ・ スムージング ・ 自動起動 ・ 設定画面とアプリの終了"),
                    "Finger spacing · Smoothing · Auto-start · Close and quit"));
    // ---- Left column: finger spacing ----
    guide::box(cr,24,144,564,688,17,.075,.11,.15);
    guide::fit(cr,48,186,220,24,tr(cj("手指间距","指同士の間隔"),"Finger spacing"));
    guide::toggle(cr,buttons,714,264,156,300,52,
        spreadEnabled?tr(cj("手指间距：开启","指同士の間隔：オン"),"Spacing: on")
                     :tr(cj("手指间距：关闭","指同士の間隔：オフ"),"Spacing: off"),spreadEnabled);
    guide::wrap(cr,48,240,516,17,26,
        tr(cj("根据肩键与扳机哪一侧触碰更强的比率，手指间距会发生变化。",
              "バンパーとトリガー、どちらに強く触れているかの比率で、指同士の間隔が変わります。"),
           "Finger spacing changes with the ratio of bumper to trigger contact strength."),.62,.72,.80,2);
    guide::spreadDiagram(cr,chinese,48,264,516);
    guide::wrap(cr,48,472,516,16,24,
        tr(cj("握得越紧，间距上限越窄（半握约91%，握紧约13%）。",
              "握るほど間隔の上限は狭まります（半分握ると約91%、握り切ると約13%まで）。"),
           "The tighter the grip, the narrower the spacing cap (about 91% at half grip, 13% fully gripped)."),.62,.72,.80,2);
    // Controls below are dimmed and inert while spacing is off; the
    // strength and other values are kept.
    std::vector<Button> dummy;
    std::vector<Button>& body=spreadEnabled?buttons:dummy;
    guide::fit(cr,48,536,516,18,tr(cj("改变哪些手指的间距","どの指の間隔を変えるか"),"Which fingers change spacing"),.85,.90,.95);
    const int scopeMode[3]={0,2,1}; // all, four (no thumb), index only
    const std::string scopeLabel[3]={
        tr(cj("全指","全指"),"All fingers"),
        tr(cj("拇指以外","親指以外"),"No thumb"),
        tr(cj("仅食指","人差し指のみ"),"Index only")};
    const std::string scopeSub[3]={
        tr(cj("包含拇指一起开合","親指も含めて開閉"),"Thumb included"),
        tr(cj("4根手指，拇指独立","4本だけ、親指は独立"),"Four fingers, thumb separate"),
        tr(cj("只有食指动","人差し指だけ動く"),"Only the index moves")};
    for(int i=0;i<3;++i)
        guide::actionSub(cr,body,851+i,48+174*i,548,168,68,scopeLabel[i],scopeSub[i],
                         spreadEnabled?(spreadMode==scopeMode[i]?1:0):-1);
    guide::fit(cr,48,640,516,17,tr(cj("间距变化的强度（越大变化越大 · 初始值50%）","間隔の変化の強さ（大きいほど変化が大きい・初期値50%）"),"Spacing strength (larger = more change · default 50%)"),.85,.90,.95);
    guide::fit(cr,48,676,56,18,"0%",.62,.72,.80,true);
    guide::slider(cr,finger_smoothing::spreadTrack,spreadAmount,dragging==Slider::Spread,!spreadEnabled);
    guide::fit(cr,432,676,64,20,std::to_string(spreadAmount)+"%",.43,.92,.79,true);
    guide::fit(cr,500,676,64,18,"100%",.62,.72,.80,true);
    guide::fit(cr,48,716,516,18,tr(cj("间距的计算方法","間隔の計算方法"),"Spacing calculation"),.85,.90,.95);
    guide::action(cr,body,712,48,728,280,52,
        spreadDz?tr(cj("死区+最大：开启","デッドゾーン+最大：オン"),"Deadzone + Max: on")
                :tr(cj("死区+最大：关闭","デッドゾーン+最大：オフ"),"Deadzone + Max: off"),
        spreadEnabled?(spreadDz?1:0):-1);
    guide::wrap(cr,344,744,220,15,22,
        tr(cj("开启：用校准值计算／关闭：用原始比率计算","オン：キャリブレーション済みの値で計算／オフ：生の比率で計算"),
           "On: calibrated values / Off: raw ratio"),.62,.72,.80,3);
    if(!spreadEnabled){
        cairo_set_source_rgba(cr,.02,.04,.07,.45);
        cairo_rectangle(cr,40,512,532,284);cairo_fill(cr);
        guide::fit(cr,48,820,516,16,
            (chinese?cj("关闭期间间距不变。强度（","オフの間は間隔は変わりません。強さ（")+std::to_string(spreadAmount)+cj("%）等设置会保留。","%）などの設定は保持されます。")
                    :"Spacing does not change while off. Strength ("+std::to_string(spreadAmount)+"%) and other settings are kept."),.85,.90,.95);
    }
    // ---- Left column: auto-start ----
    guide::box(cr,24,848,564,188,17,.075,.11,.15);
    guide::fit(cr,48,890,516,24,tr(cj("随 SteamVR 启动","SteamVRと同時に起動"),"Start with SteamVR"));
    guide::wrap(cr,48,912,516,16,23,
        tr(cj("开启后，启动 SteamVR 时本应用也会自动启动。关闭时请从仪表板手动启动。",
              "オンにしておくと、SteamVRを起動したときにこのアプリも自動で起動します。オフの場合は、ダッシュボードから手動で起動してください。"),
           "When on, this app starts automatically with SteamVR. When off, start it manually from the dashboard."),.62,.72,.80,3);
    guide::toggle(cr,buttons,105,48,968,516,56,
        autoLaunch?tr(cj("随 SteamVR 启动：开启","SteamVRと同時に起動：オン"),"Start with SteamVR: on")
                  :tr(cj("随 SteamVR 启动：关闭","SteamVRと同時に起動：オフ"),"Start with SteamVR: off"),autoLaunch);
    // ---- Right column: smoothing ----
    guide::box(cr,612,144,564,312,17,.075,.11,.15);
    guide::fit(cr,636,186,516,24,tr(cj("平滑","スムージング"),"Smoothing"));
    guide::wrap(cr,636,220,516,17,26,
        tr(cj("越大动作越平滑，但延迟也越大。手指抖动明显时调高，想要更快反应时调低。",
              "大きくするほど動きが滑らかになりますが、その分遅れが増えます。指の震えが気になるときは上げ、反応の速さが欲しいときは下げてください。"),
           "Larger is smoother but adds lag. Raise it if finger jitter bothers you; lower it for a faster response."),.62,.72,.80,3);
    guide::fit(cr,636,326,56,18,"0%",.62,.72,.80,true);
    guide::slider(cr,finger_smoothing::smoothingTrack,smoothing,dragging==Slider::Smoothing);
    guide::fit(cr,1022,326,60,20,std::to_string(smoothing)+"%",.43,.92,.79,true);
    guide::fit(cr,1088,326,64,18,"200%",.62,.72,.80,true);
    guide::action(cr,buttons,210,636,368,516,56,
        resetConfirmUntil?tr(cj("再次按下将初始化所有设置","もう一度押すと、すべての設定を初期化します"),"Press again to reset all settings")
                         :tr(cj("初始化所有设置","すべての設定を初期化"),"Reset all settings"),3);
    // ---- Right column: close / quit / version ----
    guide::box(cr,612,472,564,252,17,.075,.11,.15);
    guide::fit(cr,636,514,516,24,tr(cj("关闭设置画面","設定画面を閉じる"),"Close settings"));
    guide::wrap(cr,636,548,516,17,26,
        tr(cj("只关闭设置画面。补偿继续运行。再次显示时，请从仪表板重新打开。",
              "設定画面だけを閉じます。補正は動作します。設定画面を表示する場合は、ダッシュボードから開き直してください。"),
           "Closes only the settings screen. Correction keeps running. Reopen from the dashboard to show it again."),.62,.72,.80,3);
    guide::actionSub(cr,buttons,820,636,636,516,72,
        tr(cj("关闭设置画面","設定画面を閉じる"),"Close settings"),
        tr(cj("补偿继续运行","補正は動作します"),"Correction keeps running"));
    guide::box(cr,612,740,564,252,17,.10,.08,.10);
    guide::fit(cr,636,782,516,24,tr(cj("退出应用","アプリを終了"),"Quit app"));
    guide::wrap(cr,636,816,516,17,26,
        tr(cj("退出应用。补偿也会停止。下次使用时请从仪表板重新启动。校准值会被记录。",
              "アプリを終了します。補正も止まります。次に使うときは、ダッシュボードから起動し直してください。キャリブレーションの値は記録されます。"),
           "Quits the app. Correction stops too. Relaunch from the dashboard next time. Calibration values are kept."),.62,.72,.80,3);
    guide::actionSub(cr,buttons,823,636,904,516,72,
        tr(cj("退出应用","アプリを終了"),"Quit app"),
        tr(cj("补偿也会停止","補正も止まります"),"Correction stops too"),3);
    // Ring/pinky mapping switch (also offered on the separation tab
    // when off); version moved to the top bar.
    guide::box(cr,612,1008,564,64,17,.075,.11,.15);
    guide::toggle(cr,buttons,402,636,1012,516,56,
        (effectiveMode()&4)?tr(cj("无名指与小指映射：开启","薬指・小指マッピング：オン"),"Ring/pinky mapping: on")
                           :tr(cj("无名指与小指映射：关闭","薬指・小指マッピング：オフ"),"Ring/pinky mapping: off"),
        (effectiveMode()&4)!=0);
}
