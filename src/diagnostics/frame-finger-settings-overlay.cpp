#include <openvr.h>
#include "../correction/live-meters.hpp"
#include "../correction/finger-smoothing.hpp"
#include "panel-texture.hpp"
#include "panel-lifecycle.hpp"
#include "../correction/finger-separation.hpp"
#include "../correction/frame-settings-profile.hpp"
#include "../correction/frame-settings-store.hpp"
#include "../correction/vr-trial-status.hpp"
#ifdef FRAME_UI_ALL_FINGERS_BETA
#include "../correction/frame-beta-status.hpp"
#include "../correction/frame-touch-telemetry.hpp"
#include "../correction/finger-deadzone.hpp"
#ifdef FRAME_COMPAT_OBSERVATION_UI
#include "../correction/frame-observation-status.hpp"
#include "../correction/frame-compat-ui-flow.hpp"
#endif
#endif
#include <cairo.h>
#include <algorithm>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <vector>
#include <string_view>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <ctime>

namespace {
#if defined(FRAME_UI_SUPERVISED_TRIAL) || defined(FRAME_UI_ALL_FINGERS_BETA)
#ifdef FRAME_UI_ALL_FINGERS_BETA
#ifdef FRAME_FINGER_RELEASE
constexpr const char* overlayKey="frame.finger.correction.release";
#else
constexpr const char* overlayKey="frame.finger.settings.beta";
#endif
#else
constexpr const char* overlayKey="frame.finger.settings.supervised";
#endif
constexpr const char* intentName="supervised-intent.txt";
constexpr const char* statusName="supervised-status.txt";
constexpr const char* brokerName="supervised-broker.txt";
constexpr const char* requestTag="FRAME_VR_SUPERVISED_1";
[[maybe_unused]] constexpr const char* trialDescription="LEFT PINKY manual, maximum 20s. Other fingers / learning: pending.";
[[maybe_unused]] constexpr const char* trialButton="START LEFT PINKY - UP TO 20s";
constexpr const char* startMessage="LEFT PINKY only, maximum 20s; heartbeat and PC OFF required.";
#else
constexpr const char* overlayKey="frame.finger.settings.preview";
constexpr const char* intentName="trial-intent.txt";
constexpr const char* statusName="trial-status.txt";
constexpr const char* brokerName="trial-broker.txt";
constexpr const char* requestTag="FRAME_VR_TRIAL_1";
[[maybe_unused]] constexpr const char* trialDescription="Live verification: LEFT PINKY manual (5s trial). Other fingers / learning: pending.";
[[maybe_unused]] constexpr const char* trialButton="TEST LEFT PINKY - 5 SECONDS";
constexpr const char* startMessage="LEFT PINKY only, maximum 5s. PC OFF confirmation required.";
#endif
volatile std::sig_atomic_t running=1;
void stop(int){running=0;}
#ifdef FRAME_UI_ALL_FINGERS_BETA
constexpr int width=1200,height=1170;
#else
constexpr int width=1200,height=850;
#endif
bool chinese=false,japanese=false;
inline const char* cj(const char* zh,const char* ja){return japanese?ja:zh;}
std::string localized(std::string_view label){
    if(!chinese)return std::string(label);
    if(label.empty()||label.front()<'A'||label.front()>'Z')return std::string(label);
    const std::pair<std::string_view,std::string_view> labels[]{
        {"STEAM FRAME - FINGER SETTINGS",cj("Steam Frame 手指追踪补偿","Steam Frame 指トラッキング補正")},
        {"ALL 8 FINGERS / SOFTWARE DEADZONE / No firmware or calibration changes",cj("左右手各四指的死区补偿","左右各 4 本の指／ソフトウェアデッドゾーン／ファームウェアやキャリブレーションは変更しません")},
        {"LEFT",cj("左手","左手")},
        {"RIGHT",cj("右手","右手")},
        {"INDEX",cj("食指","人差し指")},
        {"MIDDLE",cj("中指","中指")},
        {"RING",cj("无名指","薬指")},
        {"PINKY",cj("小拇指","小指")},
        {"SELECTED",cj("已选","選択中")},
        {"SELECT",cj("未选","未選択")},
        {"DYNAMIC",cj("学习模式","自動（学習）")},
        {"MANUAL",cj("手动","手動")},
        {"LEARN",cj("学习","学習")},
        {"LEARNED",cj("已学习","学習済み")},
        {"READY",cj("就绪","準備完了")},
        {"WAITING",cj("等待中","待機中")},
        {"DYNAMIC: extend the selected finger, click LEARN, hold 1.5s. No automatic learning.",cj("伸直选中的手指，点击「学习」，保持 1.5 秒。","対象の指を伸ばし、「学習」を押して 1.5 秒間保持してください。自動では学習されません。")},
        {"CORRECTION: ON (click to turn OFF)",cj("补偿设置：开（点击关闭）","補正：オン（押すとオフ）")},
        {"CORRECTION: OFF (click to turn ON)",cj("补偿设置：关（点击开启）","補正：オフ（押すとオン）")},
        {"SAVE SETTINGS",cj("保存设置","設定を保存")},
        {"CLOSE",cj("关闭","閉じる")},
        {"STEAMVR AUTO-START: ON",cj("随 SteamVR 启动：开","SteamVR と一緒に起動 · オン")},
        {"STEAMVR AUTO-START: OFF",cj("随 SteamVR 启动：关","SteamVR と一緒に起動 · オフ")},
        {"Restart Frame to load the installed driver",cj("请重启头显以加载驱动","インストールしたドライバーを読み込むため、ヘッドセットを再起動してください")},
        {"Correction unavailable: see startup log",cj("补偿不可用，请查看启动日志","補正を利用できません。起動ログを確認してください")},
        {"Native status: DISCONNECTED",cj("补偿状态：未连接","補正 · 未接続")},
        {"Native status: ON",cj("补偿状态：开","補正 · オン")},
        {"Native status: OFF",cj("补偿状态：关","補正 · オフ")},
        {"Settings are applied and saved immediately. Closing this app stops correction.",cj("更改会立即应用并保存。关闭此工具会停止补偿。","設定はすぐに適用・保存されます。このアプリを閉じると補正が停止します。")},
        {"Changes apply immediately. The previous ON/OFF setting is restored at startup.",cj("下次打开工具时会沿用此前的补偿开关设置。","変更はすぐに適用されます。次回起動時は、前回のオン／オフ設定が復元されます。")},
        {"SteamVR auto-start preference saved.",cj("已保存自动启动设置。","SteamVR 自動起動の設定を保存しました。")},
        {"Auto-start setting failed. App registration is required.",cj("无法设置自动启动，请检查 SteamVR 注册状态。","自動起動を設定できませんでした。アプリの登録が必要です。")},
        {"Turn correction ON and select this finger in DYNAMIC mode first.",cj("请先开启补偿，选中该手指并切换到学习值。","まず補正をオンにし、この指を選択してデッドゾーンを学習値にしてください。")},
        {"Learning 1.5s: hold this finger EXTENDED. Then learning freezes.",cj("正在学习，请保持该手指伸直 1.5 秒。","学習中です。この指を伸ばしたまま 1.5 秒間保持してください。その後、学習結果は固定されます。")},
        {"Learning request failed.",cj("无法开始学习。","学習を開始できません。")},
        {"Settings saved. Trial state is shown separately.",cj("设置已保存。","設定を保存しました。試行状態は別に表示されます。")},
        {"Save failed; previous profile retained.",cj("保存失败，已保留原设置。","保存に失敗しました。以前のプロファイルを保持します。")},
        {"Applied and saved. Extend a finger before clicking LEARN.",cj("已应用并保存更改。","適用して保存しました。「学習」を押す前に、指を伸ばしてください。")},
        {"Apply/save failed; check application status.",cj("应用或保存失败。","適用または保存に失敗しました。アプリの状態を確認してください。")},
        {"Language preference saved.",cj("显示语言已保存。","表示言語を保存しました。")},
        {"Could not save language preference.",cj("无法保存显示语言。","表示言語を保存できませんでした。")},
        {"中文 / EN / 日本語","中文 / EN / 日本語"},
        {"Deadzone: ",cj("死区：","デッドゾーン：")},
    };
    for(const auto& [en,translated]:labels)if(label==en)return std::string(translated);
    return std::string(label);
}
bool saveLanguage(const std::string& path,const char* code){
    std::string temp=path+".tmp-XXXXXX";
    int fd=mkstemp(temp.data());if(fd<0)return false;
    bool ok=write(fd,code,2)==2;
    if(close(fd)!=0)ok=false;
    if(ok&&rename(temp.c_str(),path.c_str())==0)return true;
    unlink(temp.c_str());return false;
}
struct Button {double x,y,w,h;int action;std::string label;};
#include "guide.hpp"
vr::EVROverlayError submitIcon(vr::IVROverlay& overlay,vr::VROverlayHandle_t handle){
    constexpr int size=160;
    auto* surface=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,size,size);
    auto* cr=cairo_create(surface);
    cairo_set_source_rgb(cr,.06,.10,.15);
    cairo_arc(cr,80,80,74,0,6.283185);
    cairo_fill(cr);
    cairo_set_line_cap(cr,CAIRO_LINE_CAP_ROUND);
    cairo_set_line_width(cr,20);
    cairo_set_source_rgb(cr,.26,.70,.98);
    cairo_move_to(cr,51,56);cairo_line_to(cr,51,101);cairo_stroke(cr);
    cairo_move_to(cr,80,43);cairo_line_to(cr,80,101);cairo_stroke(cr);
    cairo_set_source_rgb(cr,.37,.91,.66);
    cairo_move_to(cr,109,65);cairo_line_to(cr,109,101);cairo_stroke(cr);
    cairo_set_line_width(cr,5);
    cairo_set_source_rgb(cr,1.,.35,.40);
    cairo_move_to(cr,98,55);cairo_line_to(cr,120,55);cairo_stroke(cr);
    cairo_surface_flush(surface);
    const auto* pixels=cairo_image_surface_get_data(surface);
    std::vector<unsigned char> rgba(size*size*4);
    for(unsigned i=0;i<rgba.size();i+=4){
        rgba[i]=pixels[i+2];rgba[i+1]=pixels[i+1];rgba[i+2]=pixels[i];rgba[i+3]=pixels[i+3];
    }
    const auto result=overlay.SetOverlayRaw(handle,rgba.data(),size,size,4);
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    return result;
}
std::string requestTrial(const std::string& directory,bool start,double threshold){
    auto ticks=std::chrono::steady_clock::now().time_since_epoch().count();
    std::ostringstream nonce;nonce<<std::hex<<std::setw(16)<<std::setfill('0')<<static_cast<uint64_t>(ticks);
    std::string pattern=directory+"/trial-intent.tmp-XXXXXX";
    std::vector<char> name(pattern.begin(),pattern.end());name.push_back(0);
    int fd=mkstemp(name.data());if(fd<0)return {};
    std::ostringstream body;body<<requestTag<<' '<<time(nullptr)<<' '<<nonce.str()<<' '<<(start?"START":"STOP")<<' '<<std::setprecision(17)<<threshold<<'\n';
    auto content=body.str();
    bool ok=write(fd,content.data(),content.size())==static_cast<ssize_t>(content.size());
    if(ok&&fsync(fd)!=0)ok=false;
    if(close(fd)!=0)ok=false;
    if(ok&&rename(name.data(),(directory+"/"+intentName).c_str())!=0)ok=false;
    if(!ok){unlink(name.data());return {};}
    return nonce.str();
}
#ifdef FRAME_UI_ALL_FINGERS_BETA
std::string requestBetaLearn(const std::string& directory,unsigned row,std::chrono::steady_clock::time_point batchStart={},uint64_t session=0,uint64_t revision=0,unsigned mask=255){
    std::ostringstream nonce;nonce<<std::hex<<std::setw(16)<<std::setfill('0')<<static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    std::ostringstream body;
    if(row==8){
        const auto startMs=std::chrono::duration_cast<std::chrono::milliseconds>(batchStart.time_since_epoch()).count();
        body<<"FRAME_BETA_LEARN_3 "<<time(nullptr)<<' '<<nonce.str()<<' '<<row<<' '<<startMs<<' '<<session<<' '<<revision<<' '<<mask<<'\n';
    }else body<<"FRAME_BETA_LEARN_1 "<<time(nullptr)<<' '<<nonce.str()<<' '<<row<<'\n';
    auto content=body.str(),pattern=directory+"/beta-learn.tmp-XXXXXX";std::vector<char> tmp(pattern.begin(),pattern.end());tmp.push_back(0);
    int fd=mkstemp(tmp.data());if(fd<0)return {};
    bool ok=write(fd,content.data(),content.size())==static_cast<ssize_t>(content.size());if(close(fd)!=0)ok=false;
    if(ok&&rename(tmp.data(),(directory+"/beta-learn.txt").c_str())==0)return nonce.str();
    unlink(tmp.data());return {};
}
// Cancel an in-flight learn (batch open-hand or single finger). The
// driver matches the id, stops the capture before its deadline and
// keeps the previous baselines; the id stays consumed so the same
// request cannot restart.
bool requestBetaLearnCancel(const std::string& directory,const std::string& id){
    if(id.empty())return false;
    auto content="FRAME_BETA_LEARN_CANCEL_1 "+std::to_string(time(nullptr))+" "+id+"\n";
    auto pattern=directory+"/beta-learn.tmp-XXXXXX";std::vector<char> tmp(pattern.begin(),pattern.end());tmp.push_back(0);
    int fd=mkstemp(tmp.data());if(fd<0)return false;
    bool ok=write(fd,content.data(),content.size())==static_cast<ssize_t>(content.size());if(close(fd)!=0)ok=false;
    if(ok&&rename(tmp.data(),(directory+"/beta-learn.txt").c_str())==0)return true;
    unlink(tmp.data());return false;
}
#endif
#ifdef FRAME_COMPAT_OBSERVATION_UI
bool writeObservationRequest(const std::string& directory,const char* file,uint64_t session){
    auto pattern=directory+"/observe.tmp-XXXXXX";
    int fd=mkstemp(pattern.data());if(fd<0)return false;
    const auto now=std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    auto body="FRAME_OBSERVE_1 "+std::to_string(session)+" "+std::to_string(now)+"\n";
    bool ok=write(fd,body.data(),body.size())==static_cast<ssize_t>(body.size());
    if(close(fd)!=0)ok=false;
    if(ok&&rename(pattern.c_str(),(directory+"/"+file).c_str())==0)return true;
    unlink(pattern.c_str());return false;
}
#endif
bool writeHeartbeat(const std::string& directory,uint64_t session,uint64_t sequence,uint64_t now,uint64_t revision){
    std::ostringstream body;body<<"FRAME_UI_HEARTBEAT_1 "<<session<<' '<<sequence<<' '<<now<<' '<<revision<<'\n';
    auto content=body.str();std::string pattern=directory+"/ui-heartbeat.tmp-XXXXXX";
    std::vector<char> name(pattern.begin(),pattern.end());name.push_back(0);
    int fd=mkstemp(name.data());if(fd<0)return false;
    bool ok=write(fd,content.data(),content.size())==static_cast<ssize_t>(content.size());
    if(close(fd)!=0)ok=false;
    if(ok&&rename(name.data(),(directory+"/ui-heartbeat.txt").c_str())!=0)ok=false;
    if(!ok)unlink(name.data());
    return ok;
}
}
int main(int argc,char** argv){
    bool startOff=false;
    std::string path,snapshot,previewPage,previewLang;bool show=false;double duration=0,previewScroll=0;
    for(int i=1;i<argc;++i){
        std::string arg=argv[i];
        if(arg=="--start-off"){startOff=true;continue;}
        if(arg=="--help"){std::cout<<"frame-finger-settings-overlay --profile FILE [--show-dashboard] [--seconds N] [--snapshot FILE]\nSettings UI. A trial requires a matching native candidate and explicit START; no firmware commands.\n";return 0;}
        if(arg=="--show-dashboard"){show=true;continue;}
        if(++i>=argc)return 2;
        if(arg=="--profile")path=argv[i];
        else if(arg=="--preview-page")previewPage=argv[i];
        else if(arg=="--preview-lang")previewLang=argv[i];
        else if(arg=="--preview-scroll"){try{previewScroll=std::stod(argv[i]);}catch(...){return 2;}if(!std::isfinite(previewScroll))return 2;}
        else if(arg=="--snapshot")snapshot=argv[i];
        else if(arg=="--seconds"){try{duration=std::stod(argv[i]);}catch(...){return 2;}if(!std::isfinite(duration)||duration<=0)return 2;}
        else return 2;
    }
    if(path.empty()||!std::filesystem::path(path).is_absolute())return 2;
    // Offline preview: render one frame with the exact panel draw
    // code and write it to --snapshot, without SteamVR. Used to
    // check layout in all languages at the real 1200x1170 size.
    const bool preview=!previewPage.empty();
    if(preview&&(snapshot.empty()||(previewLang!="ja"&&previewLang!="en"&&previewLang!="zh")))return 2;
    auto directory=std::filesystem::path(path).parent_path().string();
#ifdef FRAME_CURL
    int curlMode=0,readyCurl=0,actualMode=0;
    const auto modePath=directory+"/curl-mode.txt";
    {std::ifstream mf(modePath);if(!(mf>>curlMode)||curlMode<0||curlMode>30||(curlMode&3)==3)curlMode=0;curlMode&=15;}
    // Per-hand ring/pinky mapping. curl-mode.txt bit 4 remains the OR
    // of both hands for older drivers; ring-pinky-mapping.txt holds
    // the split plus that OR, so an external global toggle (old UI or
    // enable/disable scripts) is detected and both hands follow it.
    const auto pairMappingPath=directory+"/ring-pinky-mapping.txt";
    std::array<bool,2> pairMapping{false,false};
    const auto loadPairMapping=[&]{
        std::ifstream mf(pairMappingPath);std::string tag,extra;int l=-1,r=-1,g=-1;
        const bool ok=(mf>>tag>>l>>r>>g)&&!(mf>>extra)
            &&tag=="FRAME_RING_PINKY_MAPPING_1"
            &&(l==0||l==1)&&(r==0||r==1)&&(g==0||g==1)
            &&((g==1)==(l==1||r==1));
        if(ok&&((curlMode&4)!=0)==(g==1))pairMapping={l==1,r==1};
        else pairMapping={(curlMode&4)!=0,(curlMode&4)!=0};
    };
    loadPairMapping();
    auto nextThumb=std::chrono::steady_clock::now();
#endif
    frame_settings::Profile profile;
#ifdef FRAME_CURL
    if(!std::filesystem::exists(path)&&!startOff&&(curlMode&15)==13){
        profile.requested=true;
        for(auto& f:profile.fingers){f.selected=true;f.dynamic=true;}
        frame_settings::resetIndexCurl(profile);
    }
#endif
    if(std::filesystem::exists(path)){
        if(!frame_settings::loadFile(path,profile)){std::cerr<<"Invalid profile; unchanged\n";return 2;}
        std::cout<<"SettingsUI: saved profile loaded; live correction OFF\n"<<std::flush;
    }
#ifdef FRAME_UI_ALL_FINGERS_BETA
    const auto pairPath=directory+"/finger-separation.txt";
    const bool pairFileExists=std::filesystem::exists(pairPath);
    bool pairFileOk=true;
    auto pairCfg=pairFileExists?separation::read(pairPath,nullptr,&pairFileOk)
                               :separation::presetConfig();
    // 1 migration save failed, 2 corrupt file, 3 fresh save failed.
    // Rendered once the language is loaded; none of these may keep
    // the settings UI from starting.
    int pairStartupNotice=0;
    std::array<bool,2> pairAdoptOnLive{};
    std::array<guide::Time,2> pairAdoptUntil{};
    if(pairFileExists&&!pairFileOk){
        // Corrupt file: safe side is separation off, file left
        // untouched for recovery, and the user is told (below)
        // instead of silently looking like they turned it off.
        pairCfg={};pairStartupNotice=2;
    }
#ifdef FRAME_CURL
    // Preview renders offline and must not rewrite real settings files.
    if(!preview&&!pairFileExists){
        // Fresh install: separation on at the simple-preset 25% leak.
        // No deadzone is written into the profile any more. The
        // window stays at the uncalibrated default until a
        // calibration window exists to adopt.
        if(!separation::save(pairPath,pairCfg))pairStartupNotice=3;
    }else if(!preview&&pairFileOk&&separation::needsMigration(pairCfg)){
        // Convert legacy mode=1 (deadzone preset) to leak rates
        // without doubling the correction for existing users. Only
        // an actual mode=1 hand triggers this rewrite; an old-format
        // file without one is upgraded on the next user save.
        // Profile first: if the pair save then fails, the file still
        // says mode=1 and the next launch re-migrates consistently,
        // instead of leak rates doubling a leftover preset deadzone.
        auto upgraded=profile;
        auto migrated=pairCfg;
        separation::migrateLegacy(upgraded,migrated);
        if(frame_settings::saveFile(directory+"/beta-live-profile.txt",upgraded)&&
           frame_settings::saveFile(path,upgraded)){
            profile=upgraded;pairCfg=migrated;
            for(int side=0;side<2;++side)
                pairAdoptOnLive[side]=migrated[side].mode==2;
            if(!separation::save(pairPath,migrated))pairStartupNotice=1;
        }else pairStartupNotice=1; // keep originals; retry next launch
    }
#endif
    if(startOff)profile.requested=false;
    if(!preview&&!frame_settings::saveFile(directory+"/beta-live-profile.txt",profile))return 2;
    frame_beta::UiStatus betaStatus;
    std::chrono::steady_clock::time_point nextLearnPoll{};
    std::string pendingLearnId;
    int learnRow=-1; // single-finger learn target, -1 for batch/none
    std::optional<frame_settings::Profile> batchBefore; // pre-batch profile for cancel
    std::chrono::steady_clock::time_point learnDeadline{},batchStarted{};
    guide::Time batchDeadline{}; bool batchPrepareUntil=false;
    guide::Time fullDeadline{};bool fullTouchAt=false;
    std::optional<std::chrono::steady_clock::time_point> resetConfirmUntil;
    std::array<std::vector<int>,8> fullTouchSamples;

    unsigned prepareSeconds=0;
    bool batchLearning=false;
    std::optional<unsigned> batchResult;
    unsigned batchPhase=0;
    frame_touch::Fingers touchSamples{};

    auto nextTouchPoll=std::chrono::steady_clock::time_point{};

#endif
    if(!preview){
        vr::EVRInitError init;vr::VR_Init(&init,vr::VRApplication_Overlay);
        if(init!=vr::VRInitError_None){std::cerr<<vr::VR_GetVRInitErrorAsEnglishDescription(init)<<'\n';return 1;}
    }
    PanelTexture texture(width,height);
    struct Handles {
        vr::VROverlayHandle_t main=0,iconHandle=0;
        bool release(vr::IVROverlay& api){
            auto drop=[&](auto& h){
                if(!h)return;
                api.ClearOverlayTexture(h);
                const auto result=api.DestroyOverlay(h);
                if(result==vr::VROverlayError_None||result==vr::VROverlayError_InvalidHandle||
                   result==vr::VROverlayError_UnknownOverlay)h=0;
                else std::cerr<<"DestroyOverlay failed: "<<int(result)<<'\n';
            };
            drop(main);drop(iconHandle);
            return !main&&!iconHandle;
        }
    };
    struct Cleanup : Handles {
        vr::IVROverlay* overlay=nullptr;
        Handles pending;
        cairo_surface_t* surface=nullptr;cairo_t* cr=nullptr;
        std::array<cairo_surface_t*,2> controllers{};
        ~Cleanup(){
            if(overlay){release(*overlay);pending.release(*overlay);}
            for(auto* model:controllers)if(model)cairo_surface_destroy(model);
            if(cr)cairo_destroy(cr);
            if(surface)cairo_surface_destroy(surface);
            if(overlay){
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                vr::VR_Shutdown();
            }
        }
    } cleanup;
    cleanup.overlay=preview?nullptr:vr::VROverlay();auto overlay=cleanup.overlay;if(!preview&&!overlay)return 1;
    // Publish both handles only after the first frame and icon were accepted.
    panel::Wake wake;
    bool waitingVisible=false,removeFailed=false;
    // The supervisor discards stderr. Keep a small local trace without user data.
    auto tracePanel=[&](const char* phase,int code){
        const auto name=directory+"/panel-wake.log";
        int fd=open(name.c_str(),O_WRONLY|O_APPEND|O_CREAT|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC,0600);
        if(fd<0)return;
        struct stat info{};
        if(!fstat(fd,&info)&&S_ISREG(info.st_mode)&&info.st_uid==getuid()&&info.st_nlink==1){
            if(info.st_size>65536&&ftruncate(fd,0)){close(fd);return;}
            dprintf(fd,"panel %s code=%d remaining=%d\n",phase,code,wake.remaining);
        }
        close(fd);
    };
    auto createOverlay=[&](Handles& h)->bool{
        if(!cleanup.release(*overlay)||!h.release(*overlay)){tracePanel("release",-1);return false;}
        auto rc=overlay->CreateDashboardOverlay(overlayKey,cj("Frame 指尖调校","Frame Finger Tuning"),&h.main,&h.iconHandle);
        vr::HmdVector2_t scale{{float(width),float(height)}};
        if(!rc)rc=overlay->SetOverlayWidthInMeters(h.main,1.4f);
        if(!rc)rc=overlay->SetOverlayInputMethod(h.main,vr::VROverlayInputMethod_Mouse);
        if(!rc)rc=overlay->SetOverlayMouseScale(h.main,&scale);
        if(!rc){
            const auto closeFlag=overlay->SetOverlayFlag(h.main,vr::VROverlayFlags_EnableControlBarClose,true);
            if(closeFlag)tracePanel("controlBarClose",int(closeFlag));
            // Vertical scrolling of the card region: discrete wheel
            // notches and smooth trackpad scrolling both arrive as
            // overlay events (mouse input mode is already set).
            const auto discreteFlag=overlay->SetOverlayFlag(h.main,vr::VROverlayFlags_SendVRDiscreteScrollEvents,true);
            if(discreteFlag)tracePanel("discreteScroll",int(discreteFlag));
            const auto smoothFlag=overlay->SetOverlayFlag(h.main,vr::VROverlayFlags_SendVRSmoothScrollEvents,true);
            if(smoothFlag)tracePanel("smoothScroll",int(smoothFlag));
        }
        tracePanel("createOverlay",int(rc));
        return !rc;
    };
    if(!preview&&!texture.initialize()){std::cerr<<"Could not initialize the panel texture\n";return 1;}
    cleanup.surface=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,width,height);cleanup.cr=cairo_create(cleanup.surface);
    if(cairo_surface_status(cleanup.surface)!=CAIRO_STATUS_SUCCESS||cairo_status(cleanup.cr)!=CAIRO_STATUS_SUCCESS)return 1;
#ifdef FRAME_UI_ALL_FINGERS_BETA
    const auto languagePath=directory+"/language.txt";
    {std::ifstream language(languagePath);std::string saved;language>>saved;chinese=saved!="en";japanese=saved=="ja";}
    if(preview){chinese=previewLang!="en";japanese=previewLang=="ja";}
#endif
    cairo_select_font_face(cleanup.cr,japanese?"Noto Sans CJK JP":"Noto Sans CJK SC",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_NORMAL);
    const auto models=std::filesystem::path(path).parent_path().parent_path().parent_path()/"visual-assets";
    for(unsigned side=0;side<cleanup.controllers.size();++side){
        const auto image=models/(side?"right.png":"left.png");
        auto* surface=cairo_image_surface_create_from_png(image.c_str());
        if(cairo_surface_status(surface)==CAIRO_STATUS_SUCCESS)cleanup.controllers[side]=surface;
        else cairo_surface_destroy(surface);
    }
    std::vector<Button> buttons;
    bool dirty=true,iconReady=false;std::string message="Preferences do not start correction. Trial requires the guarded broker.";
#ifdef FRAME_UI_ALL_FINGERS_BETA
    message="Changes apply immediately. The previous ON/OFF setting is restored at startup.";
    if(pairStartupNotice==1)
        message=chinese?cj("旧版分指设置的转换保存失败，界面已启动，将在下次启动时重试。","旧形式の分離補正設定の変換を保存できませんでした。次回起動時に再試行します。")
                       :"Could not save the legacy separation conversion. It will retry next launch.";
    else if(pairStartupNotice==2)
        message=chinese?cj("分指设置文件已损坏，分离修正已关闭，原文件未改动。在分离修正页重新开启即可重写。","分離補正の設定ファイルが壊れているため、オフにしました。元のファイルは変更していません。分離補正タブでオンにすると書き直されます。")
                       :"Separation settings file is corrupt; separation is off and the file was left untouched. Turn it on in the separation tab to rewrite it.";
    else if(pairStartupNotice==3)
        message=chinese?cj("分指初始设置保存失败，修改滑杆时将重试。","分離補正の初期設定を保存できませんでした。スライダーを変更したときに再試行します。")
                       :"Could not save initial separation settings. Changing a slider will retry.";
#endif
#ifdef FRAME_UI_ALL_FINGERS_BETA
    bool autoLaunch=!preview&&vr::VRApplications()->GetApplicationAutoLaunch(overlayKey);
#endif
    std::string startupIssue;
    bool waitingReferences=false;
#ifdef FRAME_COMPAT_OBSERVATION_UI
    std::string compatLine, compatVerdict;
    unsigned compatWitnessed=0;
    frame_compat_ui::Flow compatFlow;
    int64_t compatPolled=-1;
#endif
    std::string trialId,trialStatus="No trial requested";
    bool brokerReady=false,trialPending=false;
    std::signal(SIGINT,stop);std::signal(SIGTERM,stop);auto start=std::chrono::steady_clock::now();
    uint64_t heartbeatSession=static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(start.time_since_epoch()).count());
    uint64_t heartbeatSequence=0,profileRevision=1;auto nextHeartbeat=start;
#ifdef FRAME_UI_ALL_FINGERS_BETA
    live_meter::Bus meterBus;
    const auto smoothingPath=directory+"/smoothing.txt";
    int smoothing=finger_smoothing::load(smoothingPath),savedSmoothing=smoothing;
    const auto spreadPath=directory+"/spread.txt";
    int spreadAmount=finger_smoothing::load(spreadPath,finger_smoothing::initialSpread),savedSpread=spreadAmount;
    const auto spreadEnabledPath=directory+"/spread-enabled.txt";
    bool spreadEnabled=finger_smoothing::load(spreadEnabledPath,1)!=0;
    meterBus.setSpread(spreadEnabled?spreadAmount:0);
    const auto spreadModePath=directory+"/spread-mode.txt";
    int spreadMode=finger_smoothing::loadMode(spreadModePath);
    meterBus.setSpreadMode(spreadMode);
    const auto spreadDzPath=directory+"/spread-deadzone.txt";
    bool spreadDz=finger_smoothing::load(spreadDzPath,0)==1;
    meterBus.setSpreadDeadzone(spreadDz);
    enum class Slider {None,Smoothing,Spread};
    auto dragging=Slider::None;
    auto sliderDevice=vr::k_unTrackedDeviceIndexInvalid;
    meterBus.setSmoothing(smoothing);
    live_meter::Samples live{};live.fill(-1);
    uint64_t liveStamp=0;
    const auto zonePath=directory+"/thumb-space.txt";
    bool pairPage=false;int pairStep=-1,pairSide=-1;
    guide::Time pairAt{};
    std::array<separation::Capture,2> pairCapture{};
    std::array<separation::Draft,2> pairDraft{};
    auto zoneCfg=live_meter::zones(zonePath);
    const auto thumbPath=directory+"/thumb-calibration.txt";
    auto thumbs=live_meter::read(thumbPath);
    bool quickPage=true,otherPage=false,wasBusy=false;
    int detailSide=0; // fine-tuning hand sub-tab: 0 left, 1 right
    // Card-region scroll offset (content px). Reset on every tab /
    // hand switch; confirm dialogs, the calibration modal and the
    // toast are fixed and never scroll.
    double scrollY=0;
    bool scrollDragging=false;
    double scrollDragGrab=0; // pointer offset inside the scrollbar thumb
    const auto currentPage=[&]{return otherPage?3:pairPage?2:quickPage?0:1;};
    const auto clampScroll=[&]{
        scrollY=std::clamp(scrollY,0.,guide::maxScroll(currentPage()));
    };
    int confirmDialog=0; // 1 close settings, 2 quit app
    std::array<std::array<bool,2>,2> calibDone{};
    const auto calibStatePath=directory+"/calibration-state.txt";
    {   // Recorded state survives restarts (bitmask: side*2 + step).
        const int mask=finger_smoothing::load(calibStatePath,0,15);
        for(int side=0;side<2;++side)for(int step=0;step<2;++step)
            calibDone[side][step]=(mask&(1<<(side*2+step)))!=0;
    }
    const auto saveCalibDone=[&]{
        int mask=0;
        for(int side=0;side<2;++side)for(int step=0;step<2;++step)
            if(calibDone[side][step])mask|=1<<(side*2+step);
        return finger_smoothing::save(calibStatePath,mask,15);
    };
    const auto calibDoneSaveFailed=[&]{
        return std::string(chinese?cj("（记录状态保存失败，重启后可能恢复旧状态）","（記録状態の保存に失敗しました。再起動後に古い状態に戻る場合があります）")
                                   :" (recorded-state save failed; it may revert after restart)");
    };
    int learnSide=-1,fullSide=-1;
    int dragMarker=-1; // row*2 + (0 deadzone, 1 max)
    int dragLeak=-1;   // side*2 + direction
    separation::Config pairBefore{}; // rollback snapshot for leak drags
    frame_settings::Profile dragBefore; // rollback snapshot for grip drags
    int keyboardTarget=-1; // marker row*2+kind, or 100+side*2+j leak
    std::string keyboardText;
    panel::Confirmation exitMenu;
    const auto showReqPath=directory+"/show-panel.req";
    int thumbCapture=0,thumbDone=0;
    int maxRow=-1;
    bool learnBumper=false,zeroBumper=false;
    const auto bumperPath=directory+"/bumper-calibration.txt";
    auto bumpers=live_meter::read(bumperPath,true);
    auto saveBumpers=[&](const live_meter::Config& next){
        if(!live_meter::save(bumperPath,next,true))return false;
        bumpers=next;return true;
    };
    int zeroCount=-1,fullCount=-1;
    unsigned zeroDone=0,zeroPrior=0;
    std::string zeroMiss,fullMiss;
    auto missName=[&](unsigned j){const char* cn[]={cj("拇指","親指"),cj("食指","人差し指"),cj("中指","中指"),cj("无名指","薬指"),cj("小拇指","小指")};const char* en[]={"thumb","index","middle","ring","pinky"};
        return std::string(chinese?(j<5?cj("左","左"):cj("右","右")):(j<5?"L ":"R "))+(chinese?cn[j%5]:en[j%5]);};
    auto missing=[&](unsigned bits,bool){std::string out;int count=0;for(unsigned j=0;j<10;++j){
        if(!(bits&(1u<<j))){if(count<3)out+=(count?" / ":"")+missName(j);++count;}}
        if(count>3)out+=" …";
        return out;};
    auto noticeUntil=guide::Time{};auto nextProgress=noticeUntil;auto singleStart=noticeUntil;
    std::string previousMessage=message;
    const auto toast=[&](std::string info){message=std::move(info);previousMessage=message;noticeUntil=live_meter::Clock::now()+std::chrono::seconds(5);dirty=true;};
    // Separation window adoption. The driver refuses leak rates whose
    // saved window no longer matches the calibration window (stale
    // guard). Adoption therefore happens only where the user intent
    // is "apply the current values now": preset, toggle on, restore
    // measured, slider/numeric edits, legacy migration, and just
    // after a calibration recording (which is what changes the
    // window). Pending adoption stays armed for a few seconds after
    // such an event because the driver publishes the new window
    // slightly after the recording finishes; a window that drifts
    // outside those moments stays stale and shows "retest".
    bool pairAdoptSaveFailed=false;
    const auto tryAdoptPairWindows=[&](const std::array<bool,2>& force){
        auto next=pairCfg;bool changed=false;
        for(int side=0;side<2;++side)
            if(force[side])changed|=separation::adoptWindow(next[side],separation::ranges(live,side));
        if(!changed)return;
        if(separation::save(pairPath,next)){
            pairCfg=next;dirty=true;
            for(int side=0;side<2;++side)
                if(force[side]&&separation::wide(separation::ranges(live,side)))
                    pairAdoptOnLive[side]=false;
        }else{
            // Latch off so the live loop does not retry/toast every
            // frame; the next explicit action re-arms adoption.
            pairAdoptSaveFailed=true;pairAdoptOnLive={};pairAdoptUntil={};
            toast(chinese?cj("分指设置保存失败，保留原值。","分離補正の設定を保存できませんでした。以前の値を保持します。"):"Separation save failed. Previous values kept.");
        }
    };
    const auto markPairAdopt=[&](int side){
        pairAdoptSaveFailed=false;
        const auto until=live_meter::Clock::now()+std::chrono::seconds(15);
        if(side<0)pairAdoptUntil={until,until};
        else pairAdoptUntil[side]=until;
        tryAdoptPairWindows({side<=0,side!=0});
    };
    const auto setSlider=[&](double x){
        if(!std::isfinite(x))return;
        const int value=finger_smoothing::percent(x,dragging==Slider::Spread
            ?finger_smoothing::spreadTrack:finger_smoothing::smoothingTrack);
        if(dragging==Slider::Spread){
            if(value!=spreadAmount){spreadAmount=value;meterBus.setSpread(spreadEnabled?value:0);dirty=true;}
        }else if(value!=smoothing){smoothing=value;meterBus.setSmoothing(value);dirty=true;}
    };
    const auto finishSlider=[&]{
        bool fan=dragging==Slider::Spread;
        dragging=Slider::None;dirty=true;
        int& value=fan?spreadAmount:smoothing;
        int& saved=fan?savedSpread:savedSmoothing;
        if(saved==value)return;
        if(finger_smoothing::save(fan?spreadPath:smoothingPath,value,finger_smoothing::limit(fan)))saved=value;
        else{
            value=saved;
            if(fan)meterBus.setSpread(spreadEnabled?saved:0);else meterBus.setSmoothing(saved);
            toast(chinese?cj("设置保存失败，已恢复原值。","保存に失敗したため、元の値に戻しました。"):"Could not save setting. Previous value restored.");
        }
    };
    bool thumbFull=false,partialDirty=false,wasVisible=false;
    auto thumbAt=live_meter::Clock::time_point{};
    auto nextDisplay=thumbAt,nextHousekeeping=thumbAt;
    std::array<std::vector<int>,2> thumbValues;
    const auto saveThumbs=[&](const live_meter::Config& config){
        if(!live_meter::save(thumbPath,config))return false;
        thumbs=config;
        return true;
    };
    auto startThumb=[&](int mask,bool full,live_meter::Clock::time_point at){
        thumbCapture=mask;thumbDone=0;thumbFull=full;thumbAt=at;
        for(auto& v:thumbValues)v.clear();
    };
    auto batchApplied=std::optional<unsigned>{};
    const auto finishThumb=[&]{
        auto cfg=thumbs;thumbDone=0;
        for(int i=0;i<2;++i)
            if(thumbCapture&(1<<i)){
                auto next=cfg[i];
                if(live_meter::learn(next,thumbValues[i],thumbFull)&&(thumbFull||(next.low<=620&&next.high-next.low>=200))){
                    cfg[i]=next;thumbDone|=1<<i;
                }
            }
        if(thumbDone&&!saveThumbs(cfg))thumbDone=0;
        if(thumbCapture!=3&&!batchLearning&&!batchApplied){
            message=thumbDone?(chinese?cj("拇指校准已保存。","親指のキャリブレーションを保存しました。"):"Thumb calibration saved."):
                (chinese?cj("拇指读数不足、波动太大或行程太短，保留原值。","親指の入力範囲が不足しているか、不安定です。以前の値を保持します。"):"Insufficient or unstable thumb range. Previous values kept.");
        }
        thumbCapture=0;dirty=true;
    };
    auto lastActionTime=live_meter::Clock::time_point{};
    const auto pairReady=[&](int side){return profile.requested&&betaStatus.valid&&betaStatus.on
        &&side>=0&&side<2&&pairMapping[side]&&(actualMode&4)&&readyCurl;};
    const auto savePairMapping=[&](std::array<bool,2> next){
        const auto writeFile=[](const std::string& path,const std::string& body){
            const auto tmp=path+".tmp";std::ofstream mf(tmp);mf<<body;mf.close();
            return mf&&std::rename(tmp.c_str(),path.c_str())==0;
        };
        const int global=(next[0]||next[1])?1:0;
        const std::string body="FRAME_RING_PINKY_MAPPING_1 "
            +std::to_string(next[0]?1:0)+" "+std::to_string(next[1]?1:0)
            +" "+std::to_string(global)+"\n";
        if(!writeFile(pairMappingPath,body))return false;
        const int wanted=global?(curlMode|4):(curlMode&~4);
        if(!writeFile(modePath,std::to_string(wanted)+"\n")){
            // Roll the split file back to the previous state.
            const int oldGlobal=(pairMapping[0]||pairMapping[1])?1:0;
            writeFile(pairMappingPath,"FRAME_RING_PINKY_MAPPING_1 "
                +std::to_string(pairMapping[0]?1:0)+" "
                +std::to_string(pairMapping[1]?1:0)+" "
                +std::to_string(oldGlobal)+"\n");
            return false;
        }
        pairMapping=next;curlMode=wanted;return true;
    };
    const auto batchReady=[&]{
        return profile.requested&&betaStatus.valid&&betaStatus.on&&betaStatus.witnessed!=0;
    };
    const auto fullTouchReady=[&]{
        constexpr unsigned gripFingers=0xff;
        return profile.requested&&betaStatus.valid&&betaStatus.on&&(betaStatus.witnessed&gripFingers);
    };
    const auto finishFullTouch=[&]{
        if(learnBumper&&maxRow>=0){
            const int side=maxRow/4;
            auto updated=bumpers;
            auto& pad=updated[side];
            const auto& samples=fullTouchSamples[maxRow];
            const bool ok=zeroBumper?live_meter::learn(pad,samples,false,true):
                live_meter::padMaximum(samples,pad.low)>0&&live_meter::learn(pad,samples,true,true);
            if(!ok)toast(chinese?cj("肩键读数不稳或行程不足，保留原值。","バンパーの入力が不安定か、範囲が不足しています。以前の値を保持します。"):"Bumper unstable or too little range. Previous value kept.");
            else if(!saveBumpers(updated))toast(chinese?cj("肩键设置保存失败。","バンパー設定の保存に失敗しました。"):"Bumper save failed.");
            else toast(missName(side*5+1)+(zeroBumper?
                (chinese?cj(" · 肩键死区 "," · バンパーのデッドゾーン "):" · Bumper deadzone "):
                (chinese?cj(" · 肩键满触 "," · バンパーの最大値 "):" · Bumper max "))+
                std::to_string(((zeroBumper?pad.low:pad.high)+5)/10)+"%"+
                (spreadDz?"":chinese?cj(" · 间距需使用「修正后的值」"," · 指同士の間隔に使うには「補正後の値」にしてください"):" · Use corrected values for spacing"));
            fullSide=-1;
            return;
        }
        auto next=profile;
        unsigned count=0,mask=(thumbDone&1?1u:0u)|(thumbDone&2?32u:0u);
        for(unsigned row=0;row<8;++row){
            if(maxRow>=0&&int(row)!=maxRow)continue;
            if(fullSide>=0&&int(row/4)!=fullSide)continue;
            auto& samples=fullTouchSamples[row];
            const auto& finger=profile.fingers[row];
            const double lower=finger.dynamic&&touchSamples[row].cutoff>=0?
                touchSamples[row].cutoff/1000.:finger.threshold;
            const double measured=live_meter::padMaximum(samples,int(std::lround(lower*1000)))/1000.;
            if(measured==0)continue;
            next.fingers[row].selected=true;next.fingers[row].fullTouch=measured;mask|=1u<<(row/4*5+1+row%4);
            ++count;
        }
        const auto live=directory+"/beta-live-profile.txt";
        if(count&&(!frame_settings::saveFile(live,next)||!frame_settings::saveFile(path,next))){
            frame_settings::saveFile(live,profile);
            fullSide=-1;
            message=chinese?cj("满触阈值保存失败。","最大入力値の保存に失敗しました。"):"Could not save full-touch thresholds.";
            return;
        }
        profile=next;++profileRevision;
        const unsigned fingerCount=count;
        count+=__builtin_popcount(static_cast<unsigned>(thumbDone));
        if(maxRow>=0){
            // Ring/pinky max recording moves that hand's window.
            if(fingerCount&&maxRow%4>=2)markPairAdopt(maxRow/4);
            message=missName(maxRow/4*5+1+maxRow%4)+(maxRow%4==0?(chinese?cj(" · 扳机"," · トリガー"):" · Trigger"):"")+(count?(chinese?cj(" · 满触已保存"," · 最大値を保存しました"):" · Max saved"):(chinese?cj(" · 读数不稳或行程不足，请重试"," · 入力が不安定か範囲が不足しています。もう一度お試しください"):" · Retry, unstable or short range"));
            if(count&&maxRow%4==0&&!spreadDz)message+=chinese?cj(" · 间距需使用「修正后的值」"," · 指同士の間隔に使うには「補正後の値」にしてください"):" · Use corrected values for spacing";
            toast(message);
            fullSide=-1;
            return;
        }
        const int gripSide=fullSide;
        if(fullSide>=0){calibDone[fullSide][1]|=count>=5;fullSide=-1;}
        else for(int side=0;side<2;++side)
            calibDone[side][1]|=__builtin_popcount(mask&(side?0b1111100000u:0b11111u))>=5;
        const bool calibSaved=saveCalibDone();
        // Grip recording moves the window top; adopt it so current
        // leak rates stay effective without a re-measurement.
        if(fingerCount)markPairAdopt(gripSide);
        fullCount=int(count);fullMiss=missing(mask,true);
        const int gripTotal=gripSide>=0?5:10;
        message=int(count)>=gripTotal
            ?(gripSide>=0?(chinese?(gripSide?cj("右手握紧校准完成。","右手の握りキャリブレーションが完了しました。"):cj("左手握紧校准完成。","左手の握りキャリブレーションが完了しました。")):(gripSide?"Right grip calibration complete.":"Left grip calibration complete."))
                         :(chinese?cj("全指握紧校准完成。","全指の握りキャリブレーションが完了しました。"):"Grip calibration complete."))
            :(chinese?cj("满触校准成功 ","最大入力値を保存 "):"Full-touch calibrated ")+std::to_string(count)+
            (chinese?cj(" / "," / "):" / ")+std::to_string(gripTotal)+
            (chinese?cj(" 指，其余保留原值"," 本。その他の指は以前の値を保持します"):" fingers. Other values retained.");
        if(!calibSaved)message+=calibDoneSaveFailed();
    };
    const auto beginBatch=[&]{
        auto before=profile;
        bool changed=false;
        for(unsigned row=0;row<8;++row){
            if(learnSide>=0&&int(row/4)!=learnSide)continue; // keep the other hand's manual settings
            auto& finger=profile.fingers[row];
            changed|=!finger.selected||!finger.dynamic;
            finger.selected=true;finger.dynamic=true;
        }
        const auto live=directory+"/beta-live-profile.txt";
        if(changed||!std::filesystem::exists(path)){
            if(!frame_settings::saveFile(live,profile)||!frame_settings::saveFile(path,profile)){
                profile=before;
                frame_settings::saveFile(live,before);
                learnSide=-1;
                message="Apply/save failed; check application status.";
                return;
            }
            ++profileRevision;
        }
        batchStarted=std::chrono::steady_clock::now();
        zeroPrior=quickPage&&zeroCount>0&&zeroCount<10?zeroDone:0;
        if(learnSide>=0){ // one hand only: keep the other hand's recording
            zeroPrior|=learnSide==0?0b1111100000u:0b11111u;
            zeroPrior&=learnSide==0?~0b11111u:~0b1111100000u;
        }
        unsigned need=0;
        for(unsigned j=0;j<8;++j)if(!(zeroPrior&(1u<<(j/4*5+1+j%4))))need|=1u<<j;
        pendingLearnId=requestBetaLearn(directory,8,batchStarted,heartbeatSession,profileRevision,need);
        if(pendingLearnId.empty()&&changed){
            profile=before;
            frame_settings::saveFile(live,before);
            frame_settings::saveFile(path,before);
            ++profileRevision;
        }
        batchLearning=!pendingLearnId.empty();
        if(batchLearning){
            batchBefore=before;learnRow=-1;
            batchPhase=0;batchResult.reset();startThumb(((zeroPrior&1)?0:1)|((zeroPrior&32)?0:2),false,batchStarted);
            learnDeadline=batchStarted+std::chrono::seconds(7);
            message=learnSide>=0?(chinese?(learnSide?cj("采样中，请保持右手张开。","測定中です。右手を開いたままにしてください。"):cj("采样中，请保持左手张开。","測定中です。左手を開いたままにしてください。")):(learnSide?"Sampling. Keep your right hand open.":"Sampling. Keep your left hand open."))
                                :(chinese?cj("采样中，请保持双手伸直。","測定中です。両手を開いたままにしてください。"):"Sampling. Keep both hands open.");
        }else{learnSide=-1;message="Learning request failed.";}
    };
#endif
    // Deadzone/max markers keep a >=10% gap; both stop at the 0/100
    // ends and max has a 25% floor. The displayed deadzone is the
    // dynamic cutoff while learning, else the manual threshold (the
    // separation effective floor is drawn as a separate tick and is
    // never an edit basis). Edits are judged against that displayed
    // low, a max edit never flips dynamic to manual, and editing an
    // off finger never switches it on. Returns the applied percent.
    const auto displayLowPct=[&](const frame_settings::Profile& target,int row){
        const auto& f=target.fingers[row];
#ifdef FRAME_UI_ALL_FINGERS_BETA
        if(f.dynamic&&touchSamples[row].cutoff>=0)
            return int(std::lround(touchSamples[row].cutoff/10.));
#endif
        return int(std::lround(f.threshold*100));
    };
    const auto applyMarker=[&](frame_settings::Profile& target,int row,int kind,int value){
        return frame_settings::applyMarkerEdit(target.fingers[row],kind,value,
                                               displayLowPct(target,row));
    };
    auto hidePanel=[&](const char* reason){
        if(wake.hidden)return;
        exitMenu.cancel();
        confirmDialog=0;fullSide=-1;if(!batchLearning)learnSide=-1;
        scrollDragging=false;
        if(dragMarker>=0){profile=dragBefore;dragMarker=-1;}
        if(dragLeak>=0){pairCfg=pairBefore;dragLeak=-1;}
        if(keyboardTarget>=0){keyboardTarget=-1;keyboardText.clear();if(overlay)overlay->HideKeyboard();}
        wake.hide();
        cleanup.release(*overlay);
        iconReady=false;show=false;waitingVisible=false;buttons.clear();
        tracePanel(reason,0);
    };
    if(preview){
        // Deterministic state so every screen can be checked offline.
        profile.requested=true;
        for(auto& f:profile.fingers){f.selected=true;f.dynamic=false;f.threshold=.18;f.fullTouch=.82;}
        profile.fingers[0].dynamic=true;profile.fingers[5].dynamic=true;
        for(auto& sample:touchSamples)sample.cutoff=180;
        bumpers[0].dynamic=true;bumpers[1].dynamic=false;
        for(auto& w:bumpers){w.enabled=1;w.manualLow=240;w.learnedLow=170;w.high=860;live_meter::syncLow(w);}
        curlMode=13;actualMode=13;readyCurl=1;pairMapping={true,true};
        if(previewPage=="separation-left-off")pairMapping={false,true};
        betaStatus.valid=true;betaStatus.on=true;betaStatus.present=true;
        betaStatus.witnessed=0x3ff;betaStatus.learned=0x3ff;
        smoothing=75;spreadAmount=50;spreadEnabled=true;spreadMode=2;spreadDz=true;
        autoLaunch=true;
        for(int side=0;side<2;++side){
            pairCfg[side].mode=2;pairCfg[side].saved=true;
            pairCfg[side].leak={250,180};
            pairCfg[side].measured={250,180};
            calibDone[side]={true,true};
            zoneCfg[side].enabled=true;
            thumbs[side].enabled=true;thumbs[side].low=180;thumbs[side].high=820;
        }
        const int raw[5]={420,610,540,380,260};
        const int out[5]={450,640,570,330,210};
        for(int side=0;side<2;++side)for(int j=0;j<5;++j){
            live[side*16+1+j*3]=raw[j];live[side*16+2+j*3]=out[j];
        }
        for(int side=0;side<2;++side){
            live[32+4*side]=300;live[33+4*side]=520;live[34+4*side]=180;
            live[35+side*4]=side?560:440;live[40+side]=540;live[42+side]=650;
            live[44+side*2]=330;live[45+side*2]=210;
            live[48+side*4]=250;live[49+side*4]=620;live[50+side*4]=480;live[51+side*4]=300;
            live[56+side]=50;live[58+2*side]=220;live[59+2*side]=260;
            live[64+5*side]=420;live[74+2*side]=450;live[75+2*side]=390;
        }
        quickPage=previewPage=="quick"||previewPage.rfind("calibrating",0)==0
            ||previewPage=="close"||previewPage=="quit";
        pairPage=previewPage=="separation"||previewPage=="separation-input"
            ||previewPage=="separation-left-off"||previewPage=="calibrating-separation";
        if(previewPage=="calibrating-separation")quickPage=false;
        otherPage=previewPage=="general";
        scrollY=previewScroll;clampScroll();
        if(previewPage=="close")confirmDialog=1;
        if(previewPage=="quit")confirmDialog=2;
        if(previewPage=="detail-right"||previewPage=="detail-right-input")detailSide=1;
        if(previewPage=="detail-input"){keyboardTarget=0;keyboardText="25";}
        if(previewPage=="detail-right-input"){keyboardTarget=4;keyboardText="25";}
        if(previewPage=="separation-input"){keyboardTarget=100;keyboardText="";}
        if(previewPage=="calibrating"||previewPage=="calibrating-right"){
            learnSide=previewPage=="calibrating-right"?1:0;
            batchLearning=true;batchPrepareUntil=true;
            batchDeadline=live_meter::Clock::now()+std::chrono::seconds(2);
            batchStarted=std::chrono::steady_clock::now();
        }
        // Measurement-modal previews: each names only its own target.
        if(previewPage=="calibrating-grip"){
            fullSide=0;fullTouchAt=true;
            fullDeadline=live_meter::Clock::now()+std::chrono::seconds(1);
        }
        if(previewPage=="calibrating-finger"||previewPage=="calibrating-bumper"
           ||previewPage=="calibrating-bumper-open"){
            maxRow=previewPage=="calibrating-finger"?6:0;
            learnBumper=previewPage!="calibrating-finger";
            zeroBumper=previewPage=="calibrating-bumper-open";
            fullTouchAt=true;
            fullDeadline=live_meter::Clock::now()+std::chrono::seconds(1);
        }
        if(previewPage=="calibrating-thumb"||previewPage=="calibrating-thumb-max"){
            thumbCapture=1;thumbFull=previewPage=="calibrating-thumb-max";
            thumbAt=live_meter::Clock::now()+std::chrono::seconds(1);
        }
        if(previewPage=="calibrating-separation"){
            pairSide=1;pairStep=0;
            pairAt=live_meter::Clock::now()+std::chrono::seconds(1);
        }
        if(previewPage=="calibrating-learn"){
            learnRow=2;pendingLearnId="preview";
            singleStart=live_meter::Clock::now();
        }
#ifdef FRAME_COMPAT_OBSERVATION_UI
        compatVerdict="active";
#endif
        message=chinese?cj("更改立即生效。启动时恢复上次的开/关设置。","変更はその場で反映されます。起動時は前回のオン／オフが復元されます。")
                       :"Changes apply immediately. The previous ON/OFF setting is restored at startup.";
        previousMessage=message;
        dirty=true;
    }
    while(running&&(duration==0||std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<duration)){
        auto heartbeatNow=std::chrono::steady_clock::now();
#ifdef FRAME_UI_ALL_FINGERS_BETA
        if(auto* system=preview?nullptr:vr::VRSystem()){
            vr::VREvent_t global{};
            while(system->PollNextEvent(&global,sizeof(global))){
                if(global.eventType==vr::VREvent_Quit)running=0;
                else if(global.eventType==vr::VREvent_OverlayClosed&&!wake.hidden&&
                        ((cleanup.main&&global.data.overlay.overlayHandle==cleanup.main)||
                         (cleanup.iconHandle&&global.data.overlay.overlayHandle==cleanup.iconHandle))){
                    hidePanel("controlBarClose");
                }
            }
        }
        if(!running)break;
        const bool meterVisible=preview||(!wake.hidden&&cleanup.main&&overlay->IsOverlayVisible(cleanup.main));
        if(waitingVisible&&meterVisible){tracePanel("visible",0);waitingVisible=false;}
        if(!meterVisible&&dragging!=Slider::None)finishSlider();
        if(!meterVisible&&dragMarker>=0){profile=dragBefore;dragMarker=-1;dirty=true;}
        if(!meterVisible&&dragLeak>=0){pairCfg=pairBefore;dragLeak=-1;dirty=true;}
        if(!meterVisible)scrollDragging=false;
        if(meterVisible!=wasVisible){wasVisible=meterVisible;dirty=true;if(!preview)meterBus.visible(meterVisible);}
        if(meterVisible&&heartbeatNow>=nextDisplay){
            nextDisplay=heartbeatNow+std::chrono::milliseconds(15);
            live_meter::Samples nowSample{};uint64_t sampleAt=0;
            bool good=preview||meterBus.get(nowSample,sampleAt);
            if(preview)nowSample=live;
            if(!good){nowSample.fill(-1);}

            for(unsigned v=0;v<live.size();++v)
                if((v>=56&&v<58&&nowSample[v]!=live[v])||(nowSample[v]<0)!=(live[v]<0)||(nowSample[v]+5)/10!=(live[v]+5)/10)partialDirty=true;
            // The separation state label (waiting/retest/measured) sits
            // outside the partial-upload meter area, so a mode change
            // needs a full redraw or the label goes stale.
            if(pairPage&&(nowSample[56]!=live[56]||nowSample[57]!=live[57]))dirty=true;
            // Source changes also affect the static text in Quick setup.
            if(quickPage)for(int side=0;side<2;side++)for(int i=1;i<=4;i++){
                const int n=side*16+1+i*3;
                if((live[n]<0&&live[n+1]>=0)!=(nowSample[n]<0&&nowSample[n+1]>=0))dirty=true;
            }
            live=nowSample;
            if(good&&!pairAdoptSaveFailed){
                std::array<bool,2> force{};
                for(int side=0;side<2;++side)
                    force[side]=separation::autoAdoptable(pairCfg[side])||
                        pairAdoptOnLive[side]||heartbeatNow<pairAdoptUntil[side];
                if(force[0]||force[1])tryAdoptPairWindows(force);
            }
            if(good&&sampleAt!=liveStamp){
                if(pairStep>=0&&pairSide>=0&&heartbeatNow>=pairAt&&heartbeatNow<pairAt+std::chrono::milliseconds(1500)){
                    const unsigned mask=12u<<(pairSide*4);
                    if((betaStatus.witnessed&mask)==mask)pairCapture[pairSide].add(live,pairSide,pairStep);
                }
                if(thumbCapture&&heartbeatNow>=thumbAt&&heartbeatNow<thumbAt+std::chrono::milliseconds(1500)){
                    for(unsigned side=0;side<2;++side){
                        const auto v=live[16*side+1];
                        if((thumbCapture&(1<<side))&&v>=0)thumbValues[side].push_back(v);
                    }
                }
                if(fullTouchAt&&heartbeatNow>=fullDeadline&&heartbeatNow<fullDeadline+std::chrono::milliseconds(1500)){
                    for(unsigned row=0;row<8;++row){
                        if(maxRow>=0&&int(row)!=maxRow)continue;
                        if(fullSide>=0&&int(row/4)!=fullSide)continue;
                        auto v=row%4==0?live_meter::indexPad(live,row/4,learnBumper):live[(row/4)*16+6+(row%4)*3];
                        if((betaStatus.witnessed&(1u<<row))&&v>=0)fullTouchSamples[row].push_back(v);
                    }
                }
            }
            liveStamp=sampleAt;
        }
        if(pairStep>=0){
            if(!meterVisible||!pairReady(pairSide)){
                pairStep=-1;pairSide=-1;toast(chinese?cj("分指采样已取消，保留原值。","指の分離補正の測定をキャンセルしました。以前の設定を保持します。"):"Capture cancelled. Previous settings kept.");
            }else if(heartbeatNow>=pairAt+std::chrono::milliseconds(1500)){
                const int side=pairSide;
                auto& d=pairDraft[side];auto& cap=pairCapture[side];
                const bool ok=side>=0&&live[44+2*side]>=0&&live[45+2*side]>=0&&
                    cap.window==separation::ranges(live,side)&&
                    (pairStep==0||d.hand.window==cap.window)&&d.accept(cap,pairStep);
                if(!ok){
                    toast(cap.bend.empty()?(chinese?cj("等待输入","入力待ち"):"No data")
                        :!separation::wide(cap.window)?(chinese?cj("请重做基础校准","基本キャリブレーションをやり直してください"):"Redo basic setup")
                        :pairStep==0?(chinese?cj("重试：无名指稍靠上，小指抬起","もう一度：薬指を少し上に置き、小指を離してください"):"Retry with ring higher, pinky lifted")
                        :(chinese?cj("重试：小指稍靠下，无名指抬起","もう一度：小指を少し下に置き、薬指を離してください"):"Retry with pinky lower, ring lifted"));
                    pairDraft[side]={};pairStep=-1;pairSide=-1;
                }else if(pairStep==0){
                    // Advance to step 2 for the same hand automatically.
                    pairStep=1;pairCapture[side]={};
                    pairAt=heartbeatNow+std::chrono::seconds(2);
                    dirty=true;
                }else{
                    auto next=pairCfg;
                    next[side]=d.hand;
                    if(separation::save(pairPath,next)){
                        pairCfg=next;
                        toast(chinese?(side?cj("右手测量完成，已设置到滑杆。","右手の測定が完了しました。スライダーに反映しました。")
                                           :cj("左手测量完成，已设置到滑杆。","左手の測定が完了しました。スライダーに反映しました。"))
                                     :(side?"Right hand measured. Sliders updated.":"Left hand measured. Sliders updated."));
                    }else toast(chinese?cj("保存失败，保留原值，请重试。","保存に失敗しました。もう一度お試しください。"):"Save failed. Retry.");
                    pairDraft[side]={};pairStep=-1;pairSide=-1;
                }
            }
        }
        if(thumbCapture){
            if(!meterVisible||!batchReady()){
                thumbCapture=0;thumbDone=0;dirty=true;
                message=chinese?cj("拇指校准已取消。","親指のキャリブレーションをキャンセルしました。"):"Thumb calibration cancelled.";
            }else if(heartbeatNow>=thumbAt+std::chrono::milliseconds(1500))finishThumb();
            else if(heartbeatNow>=lastActionTime){
                lastActionTime=heartbeatNow+std::chrono::milliseconds(200);dirty=true;
            }
        }
        if(batchApplied&&!thumbCapture){

            unsigned mask=(thumbDone&1?1u:0u)|(thumbDone&2?32u:0u);
            for(unsigned j=0;j<8;++j)if(*batchApplied&(1u<<j))mask|=1u<<(j/4*5+1+j%4);
            mask|=zeroPrior;zeroDone=mask;const int n=__builtin_popcount(mask);zeroCount=n;
            const int openSide=learnSide;
            if(learnSide>=0){calibDone[learnSide][0]|=(mask&(learnSide?0b1111100000u:0b11111u))==(learnSide?0b1111100000u:0b11111u);learnSide=-1;}
            else for(int side=0;side<2;++side)
                calibDone[side][0]|=(mask&(side?0b1111100000u:0b11111u))==(side?0b1111100000u:0b11111u);
            const bool calibSaved=saveCalibDone();
            batchBefore.reset();
            // Open-hand recording moves the window bottom; adopt it
            // so current leak rates stay effective as-is.
            markPairAdopt(openSide);
            zeroMiss=missing(mask,false);
            const int openCount=openSide>=0?__builtin_popcount(mask&(openSide?0b1111100000u:0b11111u)):n;
            const int openTotal=openSide>=0?5:10;
            message=openCount>=openTotal
                ?(openSide>=0?(chinese?(openSide?cj("右手张开校准完成。","右手の開いた状態のキャリブレーションが完了しました。"):cj("左手张开校准完成。","左手の開いた状態のキャリブレーションが完了しました。")):(openSide?"Right open-hand calibration complete.":"Left open-hand calibration complete."))
                             :(chinese?cj("全指张开校准完成。","全指の開いた状態のキャリブレーションが完了しました。"):"Open-hand calibration complete."))
                :(chinese?cj("本次校准成功 ","キャリブレーション成功 "):"Calibrated ")+std::to_string(openCount)+
                 (chinese?cj(" / "," / "):" / ")+std::to_string(openTotal)+
                 (chinese?cj(" 指，未成功的手指保留原值。"," 本。その他の指は以前の値を保持します。"):" fingers. Other values kept.");
            if(!calibSaved)message+=calibDoneSaveFailed();
            batchApplied.reset();dirty=true;
        }
        if(!preview&&heartbeatNow>=nextTouchPoll){
            nextTouchPoll=heartbeatNow+std::chrono::milliseconds(meterVisible?150:450);
            std::ifstream status(directory+"/touch-status.txt");
            char body[193]{};status.read(body,sizeof(body));
            const auto sample=frame_touch::parse(std::string(body,static_cast<size_t>(status.gcount())),time(nullptr));
            for(unsigned j=0;j<8;++j)if(touchSamples[j].cutoff!=sample[j].cutoff)dirty=true;
            touchSamples=sample;
        }
        if(resetConfirmUntil&&(!meterVisible||heartbeatNow>=*resetConfirmUntil)){
            resetConfirmUntil.reset();dirty=true;
        }
        if(exitMenu.refresh(heartbeatNow,meterVisible,buttons))dirty=true;
        if(fullTouchAt){
            if(!meterVisible||!fullTouchReady()){
                fullTouchAt=false;thumbCapture=0;thumbDone=0;fullSide=-1;
                message=chinese?cj("满触校准已取消。","最大入力値のキャリブレーションをキャンセルしました。"):"Full-touch calibration cancelled.";
            }else if(heartbeatNow>=fullDeadline+std::chrono::milliseconds(1500)){
                finishFullTouch();
                fullTouchAt=false;
            }
            if(!fullTouchAt)dirty=true;
        }
#endif
        if(!preview&&heartbeatNow>=nextHeartbeat){
            meterBus.visible(meterVisible);
            nextHeartbeat=heartbeatNow+std::chrono::milliseconds(100);
            writeHeartbeat(directory,heartbeatSession,++heartbeatSequence,
                static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(heartbeatNow.time_since_epoch()).count()),profileRevision);
        }
#ifdef FRAME_UI_ALL_FINGERS_BETA
        if(!preview&&heartbeatNow>=nextHousekeeping){
            nextHousekeeping=heartbeatNow+std::chrono::milliseconds(meterVisible?60:250);
            {
                std::error_code ec;
                if(wake.hidden){
                    cleanup.release(*overlay);
                    cleanup.pending.release(*overlay);
                }
                const auto st=std::filesystem::symlink_status(showReqPath,ec);
                if(!ec&&std::filesystem::is_regular_file(st)){
                    if(std::filesystem::remove(showReqPath,ec)){
                        removeFailed=false;
                        if(wake.hidden)wake.request(heartbeatNow);
                        else show=true;
                        tracePanel("consumed",0);
                    }else if(!removeFailed){
                        tracePanel("remove",ec.value());removeFailed=true;
                    }
                }
            }
            std::ifstream issueFile(directory+"/startup-issue.txt");std::string issue;
            std::getline(issueFile,issue);
            if(issue!="RESTART_REQUIRED"&&issue!="START_FAILED")issue.clear();
            if(issue!=startupIssue){startupIssue=issue;dirty=true;}
#ifdef FRAME_COMPAT_OBSERVATION_UI
            const auto wall=time(nullptr);
            if(wall!=compatPolled){
                std::error_code refError;
                bool pending=std::filesystem::is_regular_file(directory+"/reference-pending",refError);
                if(waitingReferences!=pending){waitingReferences=pending;dirty=true;}
                compatPolled=wall;
                std::ifstream status(directory+"/compat-status.txt");
                char body[161]{};
                status.read(body,sizeof(body));
                auto diagnostic=frame_observation::parseDiagnosticStatus(std::string(body,static_cast<size_t>(status.gcount())),wall);
                std::string line;
                if(diagnostic.verdict=="structurally_compatible")
                    line="Structural candidate; correction unavailable";
                else if(diagnostic.verdict=="restore_failed")line="restart_required";
                else if(diagnostic.verdict=="rejected")
                    line=diagnostic.reason;
                if(line!=compatLine||diagnostic.verdict!=compatVerdict||diagnostic.witnessed!=compatWitnessed){
                    compatLine=std::move(line);compatVerdict=diagnostic.verdict;
                    compatWitnessed=diagnostic.witnessed;dirty=true;
                }
                const auto command=compatFlow.next(compatVerdict,profile.requested
#ifdef FRAME_CURL
                   ||curlMode!=0
#endif
                );
                if(command!=frame_compat_ui::Command::None){
                    const char* file=command==frame_compat_ui::Command::Observe?"observe-request.txt":"observe-activate.txt";
                    if(!frame_settings::saveFile(directory+"/beta-live-profile.txt",profile)||
                       !writeObservationRequest(directory,file,heartbeatSession)){
                        compatFlow.failed();profile.requested=false;++profileRevision;
                        frame_settings::saveFile(directory+"/beta-live-profile.txt",profile);
                        frame_settings::saveFile(path,profile);
                        message=chinese?cj("无法保存补偿请求。","補正のオン／オフ要求を保存できませんでした。"):"Could not save correction request.";
                    }
                    dirty=true;
                }
            }
#endif
            std::ifstream input(directory+"/beta-status.txt");std::string content((std::istreambuf_iterator<char>(input)),{});
            auto latest=frame_beta::parseUiStatus(content,time(nullptr));
            const auto learnWall=time(nullptr);
            if(!pendingLearnId.empty()&&heartbeatNow>=nextLearnPoll){
                nextLearnPoll=heartbeatNow+std::chrono::milliseconds(50);
                std::ifstream result(directory+"/learn-result.txt");
                char buffer[129]{};result.read(buffer,sizeof(buffer));
                std::string body(buffer,static_cast<size_t>(result.gcount()));
                if(batchLearning){
                    if(auto applied=frame_beta::parseBatchLearnResult(body,pendingLearnId,learnWall)){
                        batchResult=*applied;
                        batchApplied=*applied;
                        pendingLearnId.clear();batchLearning=false;dirty=true;
                    }
                }
                auto outcome=frame_beta::parseLearnResult(body,pendingLearnId,learnWall);
                if(outcome!=frame_beta::LearnOutcome::Invalid){
                    // A learned ring/pinky baseline moves that hand's
                    // window; adopt it for the current leak rates.
                    if(outcome!=frame_beta::LearnOutcome::Insufficient&&learnRow%4>=2)
                        markPairAdopt(learnRow/4);
                    pendingLearnId.clear();batchLearning=false;learnSide=-1;learnRow=-1;batchBefore.reset();
                    message=outcome==frame_beta::LearnOutcome::SaveFailed?
                        (chinese?cj("仅本次生效，写入失败。请检查空间后重新归零。","今回のセッションのみ適用されています。空き容量を確認し、もう一度キャリブレーションしてください。"):"Applied for this session only. Check free space and retry."):
                        outcome==frame_beta::LearnOutcome::Applied?(chinese?cj("已应用学习结果。","学習結果を適用しました。"):"Learning applied."):
                        (chinese?cj("输入样本不足，已保留原补偿值。","入力サンプルが不足しています。以前の基準値を保持します。"):"Not enough input samples; previous baseline kept.");
                    dirty=true;
                }else if(!pendingLearnId.empty()&&std::chrono::steady_clock::now()>=learnDeadline){
                    pendingLearnId.clear();batchLearning=false;learnSide=-1;learnRow=-1;batchBefore.reset();
                    message=chinese?cj("无法确认学习结果。","学習結果を確認できません。"):"Learning result could not be confirmed.";
                    dirty=true;
                }
            }
            if(batchLearning){
                auto elapsed=std::chrono::steady_clock::now()-batchStarted;
                unsigned phase=elapsed<std::chrono::milliseconds(1500)?0:1;
                if(phase!=batchPhase){batchPhase=phase;dirty=true;}
            }
            if(latest.valid!=betaStatus.valid||latest.on!=betaStatus.on||latest.present!=betaStatus.present||latest.witnessed!=betaStatus.witnessed||latest.learned!=betaStatus.learned){betaStatus=latest;dirty=true;}
            if(batchPrepareUntil){
                if(!batchReady()||!meterVisible){
                    batchPrepareUntil=false;learnSide=-1;dirty=true;
                    message=chinese?cj("全部校准已取消。","一括キャリブレーションをキャンセルしました。"):"Batch calibration cancelled.";
                }else if(heartbeatNow>=batchDeadline){
                    batchPrepareUntil=false;beginBatch();dirty=true;
                }else{
                    const auto left=std::chrono::ceil<std::chrono::seconds>(batchDeadline-heartbeatNow).count();
                    if(prepareSeconds!=static_cast<unsigned>(left)){prepareSeconds=static_cast<unsigned>(left);dirty=true;}
                }
            }
        }
#endif
        vr::VREvent_t event{};
        if(!preview){
            std::ifstream broker(directory+"/"+brokerName);
            std::string content((std::istreambuf_iterator<char>(broker)),{});
            bool ready=content.size()<=128&&frame_settings::brokerReady(content,time(nullptr));
            if(ready!=brokerReady){brokerReady=ready;dirty=true;}
        }
        if(!trialId.empty()){
            std::ifstream status(directory+"/"+statusName);
            std::string content((std::istreambuf_iterator<char>(status)),{});
            std::string latest=content.size()<=256?frame_settings::trialStatus(content,trialId,time(nullptr)):"Status unconfirmed";
            if(latest=="STOPPED"||latest=="ERROR")trialPending=false;
            if(latest!=trialStatus){trialStatus=latest;dirty=true;}
        }
        while(running&&!wake.hidden&&cleanup.iconHandle&&overlay->PollNextOverlayEvent(cleanup.iconHandle,&event,sizeof(event))){
            if(event.eventType==vr::VREvent_Quit){running=0;break;}
            if(event.eventType==vr::VREvent_OverlayClosed){hidePanel("controlBarClose");break;}
        }
        while(running&&!wake.hidden&&cleanup.main&&overlay->PollNextOverlayEvent(cleanup.main,&event,sizeof(event))){
            if(event.eventType==vr::VREvent_Quit){running=0;continue;}
            if(event.eventType==vr::VREvent_OverlayClosed){hidePanel("controlBarClose");break;}
            if(event.eventType==vr::VREvent_KeyboardCharInput){
                if(keyboardTarget>=0){
                    const std::string added=event.data.keyboard.cNewInput;
                    if(added=="\b"||added=="\x7f"){if(!keyboardText.empty())keyboardText.pop_back();}
                    else keyboardText+=added;
                    dirty=true;
                }
                continue;
            }
            if(event.eventType==vr::VREvent_KeyboardDone&&keyboardTarget>=0){
                char fullText[64]{};
                if(overlay->GetKeyboardText(fullText,sizeof(fullText))&&fullText[0])keyboardText=fullText;
                int value=0;
                if(!frame_settings::parsePercentInput(keyboardText,value)){
                    // Trailing junk / empty: say so instead of silently
                    // ignoring the entry. Out-of-range numbers parse
                    // (saturating) and clamp below, with the applied
                    // value shown in the toast.
                    toast(chinese?cj("请输入数字（例如 25）。原值未更改。","数字だけ入力してください（例：25）。以前の値は変更していません。")
                                 :"Enter a number only (e.g. 25). Previous value unchanged.");
                }else if(keyboardTarget<100){
                    const int row=keyboardTarget/2,kind=keyboardTarget%2;
                    auto edited=profile;
                    const int applied=applyMarker(edited,row,kind,value);
                    const auto livePath=directory+"/beta-live-profile.txt";
                    if(frame_settings::saveFile(livePath,edited)&&frame_settings::saveFile(path,edited)){
                        profile=edited;++profileRevision;
                        toast((chinese?cj("已保存 ","保存しました "):"Saved ")+std::to_string(applied)+"%"+
                              (edited.fingers[row].selected?"":chinese?cj("（该手指仍为关闭）","（この指はオフのままです）"):" (finger stays off)"));
                    }else toast(chinese?cj("保存失败，保留原值。","保存に失敗しました。以前の値を保持します。"):"Save failed. Previous value kept.");
                }else{
                    const int side=(keyboardTarget-100)/2,j=(keyboardTarget-100)%2;
                    auto next=pairCfg;
                    const int applied=std::clamp(value,0,60);
                    next[side].leak[j]=applied*10;
                    next[side].mode=2;next[side].saved=true;
                    separation::adoptWindow(next[side],separation::ranges(live,side));
                    if(separation::save(pairPath,next)){
                        pairCfg=next;markPairAdopt(side);
                        toast((chinese?cj("干涉率已保存 ","干渉率を保存しました "):"Leak rate saved ")+std::to_string(applied)+"%");
                    }else toast(chinese?cj("保存失败，保留原值。","保存に失敗しました。以前の値を保持します。"):"Save failed. Previous value kept.");
                }
                keyboardTarget=-1;keyboardText.clear();dirty=true;continue;
            }
            if(event.eventType==vr::VREvent_KeyboardClosed){keyboardTarget=-1;keyboardText.clear();dirty=true;continue;}
            if(!meterVisible)continue;
            // Card-region scrolling. Blocked while a dialog/modal is
            // up or numeric entry is open, so fixed chrome and the
            // keyboard target never move under the pointer.
            const bool scrollBlocked=confirmDialog||pairStep>=0||thumbCapture
                ||batchPrepareUntil||fullTouchAt||!pendingLearnId.empty()
                ||keyboardTarget>=0||dragMarker>=0||dragLeak>=0
                ||dragging!=Slider::None;
            if(event.eventType==vr::VREvent_ScrollDiscrete
               ||event.eventType==vr::VREvent_ScrollSmooth){
                if(!scrollBlocked&&std::isfinite(event.data.scroll.ydelta)){
                    // Positive ydelta is wheel-up; content moves down.
                    const double step=event.eventType==vr::VREvent_ScrollDiscrete?90.:160.;
                    const double before=scrollY;
                    scrollY-=event.data.scroll.ydelta*step;
                    clampScroll();
                    if(scrollY!=before)dirty=true;
                }
                continue;
            }
            // Clicks inside the viewport address unscrolled content
            // coordinates; header/dialog/modal clicks stay in panel
            // coordinates (their buttons are registered fixed).
            const auto& scrollView=guide::scrollViews[currentPage()];
            const bool modalFixed=confirmDialog||pairStep>=0||thumbCapture
                ||batchPrepareUntil||fullTouchAt||!pendingLearnId.empty();
            const auto contentY=[&](double y){
                if(modalFixed||y<scrollView.viewY||y>=scrollView.viewY+scrollView.viewH)
                    return y;
                return y+scrollY;
            };
            if(event.eventType==vr::VREvent_MouseMove){
                if(scrollDragging){
                    const double range=guide::maxScroll(currentPage());
                    const double trackY=scrollView.viewY+8,trackH=scrollView.viewH-16;
                    const double thumbH=std::max(64.,trackH*scrollView.viewH/scrollView.content);
                    const double y=height-event.data.mouse.y;
                    if(range>0&&trackH>thumbH)
                        scrollY=range*std::clamp((y-scrollDragGrab-trackY)/(trackH-thumbH),0.,1.);
                    clampScroll();dirty=true;
                    continue;
                }
                if(dragging!=Slider::None&&event.trackedDeviceIndex==sliderDevice)setSlider(event.data.mouse.x);
                if(dragMarker>=0){
                    const int row=dragMarker/2,kind=dragMarker%2;
                    const double bx=guide::detailBarX;
                    const int v=int(std::lround((event.data.mouse.x-bx)*100./guide::detailBarW));
                    applyMarker(profile,row,kind,v);
                    dirty=true;
                }
                if(dragLeak>=0){
                    const int side=dragLeak/2,j=dragLeak%2;
                    const double tx=24+588*side+24;
                    const int v=int(std::lround((event.data.mouse.x-tx)*60./400.))*10;
                    pairCfg[side].leak[j]=std::clamp(v,0,600);
                    pairCfg[side].mode=2;pairCfg[side].saved=true;
                    separation::adoptWindow(pairCfg[side],separation::ranges(live,side));
                    dirty=true;
                }
                continue;
            }
            if((event.eventType!=vr::VREvent_MouseButtonUp&&event.eventType!=vr::VREvent_MouseButtonDown)
                ||event.data.mouse.button!=vr::VRMouseButton_Left)continue;
            if(dragging!=Slider::None&&event.trackedDeviceIndex!=sliderDevice)continue;
            // Sliders live on the General tab only; the spacing slider is
            // inert while spacing is off.
            const bool canSlide=meterVisible&&otherPage&&!confirmDialog&&pairStep<0&&!thumbCapture&&!batchPrepareUntil&&!fullTouchAt&&pendingLearnId.empty();
            const double slideX=event.data.mouse.x,slideY=contentY(height-event.data.mouse.y);
            const auto over=!canSlide?Slider::None
                :finger_smoothing::hit(slideX,slideY,finger_smoothing::smoothingTrack)?Slider::Smoothing
                :spreadEnabled&&finger_smoothing::hit(slideX,slideY,finger_smoothing::spreadTrack)?Slider::Spread
                :Slider::None;
            if(event.eventType==vr::VREvent_MouseButtonDown){
                // Scrollbar: press on the thumb drags it; press on the
                // track jumps the thumb centre there and drags.
                if(!scrollBlocked&&guide::maxScroll(currentPage())>0
                   &&slideX>=guide::scrollBarX-6
                   &&height-event.data.mouse.y>=scrollView.viewY
                   &&height-event.data.mouse.y<scrollView.viewY+scrollView.viewH){
                    const double range=guide::maxScroll(currentPage());
                    const double trackY=scrollView.viewY+8,trackH=scrollView.viewH-16;
                    const double thumbH=std::max(64.,trackH*scrollView.viewH/scrollView.content);
                    const double thumbY=trackY+(trackH-thumbH)*std::clamp(scrollY/range,0.,1.);
                    const double y=height-event.data.mouse.y;
                    scrollDragging=true;
                    scrollDragGrab=(y>=thumbY&&y<thumbY+thumbH)?y-thumbY:thumbH/2;
                    if(trackH>thumbH)
                        scrollY=range*std::clamp((y-scrollDragGrab-trackY)/(trackH-thumbH),0.,1.);
                    clampScroll();dirty=true;continue;
                }
                if(over!=Slider::None){sliderDevice=event.trackedDeviceIndex;dragging=over;dirty=true;setSlider(slideX);continue;}
                // Drag grips win over the numeric-entry buttons they
                // overlap: scan grips first, regardless of the order
                // buttons were registered in.
                if(!confirmDialog)
                for(int pass=0;pass<2;++pass)
                for(const auto& button:buttons){
                    if(!(slideX>=button.x&&slideX<button.x+button.w&&slideY>=button.y&&slideY<button.y+button.h))continue;
                    if(pass==0&&!quickPage&&!pairPage&&!otherPage&&button.action>=780&&button.action<=795){
                        dragMarker=button.action-780;dragBefore=profile;dirty=true;pass=2;break;
                    }
                    if(pass==1&&pairPage&&button.action>=840&&button.action<=843){
                        dragLeak=button.action-840;pairBefore=pairCfg;
                        const int side=dragLeak/2,j=dragLeak%2;
                        const double tx=24+588*side+24;
                        pairCfg[side].leak[j]=std::clamp(int(std::lround((slideX-tx)*60./400.))*10,0,600);
                        pairCfg[side].mode=2;pairCfg[side].saved=true;
                        separation::adoptWindow(pairCfg[side],separation::ranges(live,side));
                        dirty=true;pass=2;break;
                    }
                }
                continue;
            }
            if(scrollDragging){scrollDragging=false;dirty=true;continue;}
            if(dragLeak>=0){
                const int side=dragLeak/2;
                dragLeak=-1;
                if(separation::save(pairPath,pairCfg)){
                    markPairAdopt(side);
                    toast(chinese?cj("干涉率已保存","干渉率を保存しました"):"Leak rate saved");
                }
                else{
                    pairCfg=pairBefore;
                    toast(chinese?cj("保存失败，保留原值。","保存に失敗しました。以前の値を保持します。"):"Save failed. Previous value kept.");
                }
                dirty=true;continue;
            }
            if(dragMarker>=0){
                const int row=dragMarker/2;
                dragMarker=-1;
                const auto livePath=directory+"/beta-live-profile.txt";
                if(frame_settings::saveFile(livePath,profile)&&frame_settings::saveFile(path,profile)){
                    ++profileRevision;
                    toast(std::string(chinese?cj("已保存","保存しました"):"Saved")+
                          (profile.fingers[row].selected?"":chinese?cj("（该手指仍为关闭）","（この指はオフのままです）"):" (finger stays off)"));
                }else{
                    profile=dragBefore;
                    frame_settings::saveFile(livePath,profile);frame_settings::saveFile(path,profile);
                    toast(chinese?cj("保存失败，保留原值。","保存に失敗しました。以前の値を保持します。"):"Save failed. Previous value kept.");
                }
                dirty=true;continue;
            }
            if(dragging!=Slider::None||over!=Slider::None){
                if(dragging==Slider::None)dragging=over;
                setSlider(slideX);finishSlider();continue;
            }
            double x=event.data.mouse.x,y=contentY(height-event.data.mouse.y);
            // A release on a marker grip (even if the press was
            // missed) must not fall through to the numeric-entry
            // button underneath it.
            if(!quickPage&&!pairPage&&!otherPage){
                bool onGrip=false;
                for(const auto& button:buttons)
                    if(button.action>=780&&button.action<=795&&
                       x>=button.x&&x<button.x+button.w&&y>=button.y&&y<button.y+button.h)onGrip=true;
                if(onGrip)continue;
            }
            // The toast banner covers the detail pinky button row;
            // clicks on it must not fall through to those buttons.
            if(!confirmDialog&&heartbeatNow<noticeUntil&&x>=24&&x<1176
               &&height-event.data.mouse.y>=1096&&height-event.data.mouse.y<1162)continue;
            for(const auto& button:buttons)if(x>=button.x&&x<button.x+button.w&&y>=button.y&&y<button.y+button.h){
                int action=button.action;
                if(confirmDialog&&action!=821&&action!=822&&action!=824){break;}
                if((pairStep>=0||thumbCapture||batchPrepareUntil||fullTouchAt||!pendingLearnId.empty())&&action!=701){break;}
                const bool armed=exitMenu.until.has_value();
                const auto choice=exitMenu.click(action,std::chrono::steady_clock::now());
                if(armed||choice!=panel::Choice::Other)dirty=true;
                const double buttonX=button.x,buttonWidth=button.w;
                if(armed)buttons.clear();
                if(choice==panel::Choice::Exit){running=0;break;}
                if(choice==panel::Choice::Hide){
                    hidePanel("hide");
                    break;
                }
                if(choice!=panel::Choice::Other){buttons.clear();break;}

                if(action>=800&&action<=803){
                    quickPage=action==800;pairPage=action==802;otherPage=action==803;
                    scrollY=0;scrollDragging=false;
                    confirmDialog=0;noticeUntil={};dirty=true;buttons.clear();break;
                }
                if(action==804||action==805){
                    detailSide=action-804;scrollY=0;scrollDragging=false;
                    confirmDialog=0;noticeUntil={};dirty=true;buttons.clear();break;
                }
                if(action>=810&&action<=812){
                    const char* next=action==810?"en":action==811?"zh":"ja";
                    if(saveLanguage(languagePath,next)){
                        japanese=std::string_view(next)=="ja";chinese=std::string_view(next)!="en";
                        cairo_select_font_face(cleanup.cr,japanese?"Noto Sans CJK JP":"Noto Sans CJK SC",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_NORMAL);
                        toast(localized("Language preference saved."));
                    }else message="Could not save language preference.";
                    dirty=true;break;
                }
                if(action==820){confirmDialog=1;dirty=true;break;}
                if(action==823){confirmDialog=2;dirty=true;break;}
                if(action==822){confirmDialog=0;dirty=true;break;}
                if(action==821){confirmDialog=0;hidePanel("hide");break;}
                if(action==824){confirmDialog=0;running=0;break;}
                if(action==714){
                    if(finger_smoothing::save(spreadEnabledPath,spreadEnabled?0:1)){
                        spreadEnabled=!spreadEnabled;
                        meterBus.setSpread(spreadEnabled?spreadAmount:0);
                        toast(spreadEnabled?(chinese?cj("手指间距已开启","指同士の間隔をオンにしました"):"Finger spacing on"):(chinese?cj("手指间距已关闭，强度保留","指同士の間隔をオフにしました。強さは保持されます"):"Finger spacing off. Strength kept."));
                    }else toast(chinese?cj("保存失败，保留原值。","保存に失敗しました。以前の値を保持します。"):"Save failed. Previous value kept.");
                    dirty=true;break;
                }
                if(action==806||action==807){
                    const int side=action-806;
                    auto next=pairMapping;next[side]=!next[side];
                    if(savePairMapping(next)){
                        if(!next[side]){
                            if(pairSide==side){pairStep=-1;pairSide=-1;}
                            if(keyboardTarget>=100+side*2&&keyboardTarget<=101+side*2){
                                keyboardTarget=-1;keyboardText.clear();
                                if(overlay)overlay->HideKeyboard();
                            }
                        }
                        toast(std::string(side?(chinese?cj("右手","右手"):"Right hand")
                                              :(chinese?cj("左手","左手"):"Left hand"))
                            +(next[side]
                                ?(chinese?cj("无名指与小指映射：开启","の薬指・小指マッピング：オン"):" ring/pinky mapping: on")
                                :(chinese?cj("无名指与小指映射：关闭（标准输入）","の薬指・小指マッピング：オフ（標準入力）"):" ring/pinky mapping: off (standard input)")));
                    }else toast(chinese?cj("保存失败，保留原值。","保存に失敗しました。以前の値を保持します。"):"Save failed. Previous value kept.");
                    dirty=true;break;
                }
                if(action==844||action==845){
                    const int side=action-844;
                    if(!pairMapping[side]){
                        toast(chinese?cj("这只手的无名指与小指映射已关闭。","この手の薬指・小指マッピングがオフです。"):"Ring/pinky mapping is off for this hand.");
                        dirty=true;break;
                    }
                    auto next=pairCfg;
                    if(next[side].measured[0]<0&&next[side].measured[1]<0){
                        toast(chinese?cj("没有可恢复的测量值，请先采集。","戻せる測定値がありません。先に測定してください。"):"No measured value to restore. Measure first.");
                        dirty=true;break;
                    }
                    for(int j=0;j<2;++j)if(next[side].measured[j]>=0)next[side].leak[j]=next[side].measured[j];
                    next[side].mode=2;next[side].saved=true;
                    // Restoring is an explicit "use these values now":
                    // adopt the current calibration window so they are
                    // effective immediately; measuredWindow stays as
                    // the historical record. Uncalibrated: fall back
                    // to the measured window until recording adopts.
                    if(!separation::adoptWindow(next[side],separation::ranges(live,side))&&
                       !separation::wide(separation::ranges(live,side)))
                        next[side].window=next[side].measuredWindow;
                    if(separation::save(pairPath,next)){
                        pairCfg=next;markPairAdopt(side);
                        toast(chinese?cj("已恢复到上次测量值","最後の測定値に戻しました"):"Restored last measured values");
                    }else toast(chinese?cj("保存失败，保留原值。","保存に失敗しました。以前の値を保持します。"):"Save failed. Previous value kept.");
                    dirty=true;break;
                }
                if(action==846){
                    auto next=pairCfg;
                    const bool turnOn=!separation::enabled(next);
                    for(int side=0;side<2;++side){
                        auto& h=next[side];
                        h.mode=turnOn?2:0;
                        if(turnOn){
                            h.saved=true;
                            if(!separation::wide(h.window))h.window=separation::defaultWindow;
                            // Turning on applies the kept values to the
                            // current calibration window.
                            separation::adoptWindow(h,separation::ranges(live,side));
                        }
                    }
                    if(separation::save(pairPath,next)){
                        pairCfg=next;
                        if(turnOn)markPairAdopt(-1);
                        toast(turnOn?(chinese?cj("分离修正已开启","分離補正をオンにしました"):"Separation on")
                                    :(chinese?cj("分离修正已关闭，滑杆值和测量结果已保留。","分離補正をオフにしました。スライダーの値と測定結果は保持されます。"):"Separation off. Slider values and measurements are kept."));
                    }else toast(chinese?cj("保存失败，保留原值。","保存に失敗しました。以前の値を保持します。"):"Save failed. Previous value kept.");
                    dirty=true;break;
                }
                if(action==847||action==848){
                    const int side=action-847;
                    if(!pairMapping[side]){
                        toast(chinese?cj("这只手的无名指与小指映射已关闭。","この手の薬指・小指マッピングがオフです。"):"Ring/pinky mapping is off for this hand.");
                        dirty=true;break;
                    }
                    auto next=pairCfg;
                    next[side].leak={250,250};
                    next[side].mode=2;next[side].saved=true;
                    separation::adoptWindow(next[side],separation::ranges(live,side));
                    if(separation::save(pairPath,next)){
                        pairCfg=next;markPairAdopt(side);
                        toast(chinese?(side?cj("右手干涉率已设为25%。","右手の干渉率を両方25%にしました。")
                                           :cj("左手干涉率已设为25%。","左手の干渉率を両方25%にしました。"))
                                     :(side?"Right leak rates set to 25%.":"Left leak rates set to 25%."));
                    }else toast(chinese?cj("保存失败，保留原值。","保存に失敗しました。以前の値を保持します。"):"Save failed. Previous value kept.");
                    dirty=true;break;
                }
                if(action==849||action==850){
                    const int side=action-849;
                    if(!pairMapping[side])toast(chinese?cj("这只手的无名指与小指映射已关闭。请用这只手卡片上方的按钮开启。","この手の薬指・小指マッピングがオフです。この手のカード上部のボタンでオンにしてください。"):"Ring/pinky mapping is off for this hand. Turn it on at the top of this hand's card.");
                    else if(!pairReady(side))toast(chinese?cj("请先开启补偿，等待手柄输入。","補正をオンにし、コントローラーの入力を待ってください。"):"Enable correction and wait for controllers.");
                    else if(!separation::wide(separation::ranges(live,side)))
                        toast(chinese?(side?cj("请先完成右手张开和握紧校准。","右手の開いた状態と握った状態の記録を先に完了してください。")
                                           :cj("请先完成左手张开和握紧校准。","左手の開いた状態と握った状態の記録を先に完了してください。"))
                                     :(side?"Record right open hand and grip first.":"Record left open hand and grip first."));
                    else{
                        pairCapture[side]={};pairDraft[side]={};
                        pairSide=side;pairStep=0;pairAt=heartbeatNow+std::chrono::seconds(2);dirty=true;
                    }
                    break;
                }
                if(action>=851&&action<=853){
                    const int next=action==851?0:action==852?2:1;
                    if(next!=spreadMode){
                        if(finger_smoothing::save(spreadModePath,next)){
                            spreadMode=next;meterBus.setSpreadMode(next);
                            toast(next==1?(chinese?cj("开合只移动食指","指同士の間隔は人差し指のみに適用されます"):"Only the index finger spreads"):
                                  next==2?(chinese?cj("四指开合，拇指独立","親指を除く 4 本の指が開閉します。親指は独立しています"):"Four fingers spread. Thumb stays independent."):
                                  (chinese?cj("全指开合，包含拇指","親指を含む、対象のすべての指が開閉します"):"All mapped fingers spread, including the thumb"));
                        }else toast(chinese?cj("保存失败，保留原值。","保存に失敗しました。以前の値を保持します。"):"Save failed. Previous value kept.");
                    }
                    dirty=true;break;
                }
                if(action>=860&&action<=867){
                    const int row=action-860;
                    auto edited=profile;
                    auto& f=edited.fingers[row];
                    f.selected=true;f.dynamic=false;
                    f.threshold=row%4==0?frame_settings::indexDeadzone:0.;
                    f.fullTouch=1.;
                    const auto livePath=directory+"/beta-live-profile.txt";
                    if(frame_settings::saveFile(livePath,edited)&&frame_settings::saveFile(path,edited)){
                        profile=edited;++profileRevision;
                        toast(missName(row/4*5+1+row%4)+(chinese?cj(" 已初始化"," を初期化しました"):" reset"));
                    }else toast(chinese?cj("保存失败，保留原值。","保存に失敗しました。以前の値を保持します。"):"Save failed. Previous value kept.");
                    dirty=true;break;
                }
                if(action>=750&&action<=765){
                    keyboardTarget=action-750;keyboardText.clear();
                    const int kind=keyboardTarget%2;
                    if(overlay->ShowKeyboardForOverlay(cleanup.main,vr::k_EGamepadTextInputModeNormal,
                        vr::k_EGamepadTextInputLineModeSingleLine,vr::KeyboardFlag_Modal,
                        kind?"Max % (25-100)":"Deadzone % (0-90)",3,"",0)!=vr::VROverlayError_None)
                        keyboardTarget=-1;
                    dirty=true;break;
                }
                if(action>=770&&action<=773){
                    keyboardTarget=100+(action-770);keyboardText.clear();
                    if(overlay->ShowKeyboardForOverlay(cleanup.main,vr::k_EGamepadTextInputModeNormal,
                        vr::k_EGamepadTextInputLineModeSingleLine,vr::KeyboardFlag_Modal,"Leak % (0-60)",3,"",0)!=vr::VROverlayError_None)
                        keyboardTarget=-1;
                    dirty=true;break;
                }
                if(action==830||action==831){
                    if(!batchReady()||compatVerdict!="active"){
                        toast(chinese?cj("请连接两只手柄并开启补偿，等待输入验证。","両方のコントローラーを接続し、補正をオンにして、入力の検証を待ってください。"):"Connect both controllers, enable correction and wait.");
                    }else{
                        learnSide=action-830;fullSide=-1;prepareSeconds=3;
                        batchDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(prepareSeconds);
                        batchPrepareUntil=true;
                    }
                    dirty=true;break;
                }
                if(action==832||action==833){
                    if(fullTouchReady()&&batchReady()&&compatVerdict=="active"&&!batchPrepareUntil&&pendingLearnId.empty()){
                        learnBumper=zeroBumper=false;maxRow=-1;learnSide=-1;fullSide=action-832;
                        for(auto& samples:fullTouchSamples)samples.clear();
                        fullTouchAt=true;fullDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
                        startThumb(1<<fullSide,true,fullDeadline);
                    }else toast(chinese?cj("请等待补偿就绪，或等当前校准结束。","補正の準備が整うか、キャリブレーションが終わるまでお待ちください。"):"Wait for correction or calibration to become ready.");
                    dirty=true;break;
                }
                if(action==712){
                    if(!canSlide)break;
                    if(!finger_smoothing::save(spreadDzPath,!spreadDz)){
                        toast(chinese?cj("保存失败，保留原值。","保存に失敗しました。以前の値を保持します。"):"Save failed. Previous value kept.");
                        break;
                    }
                    spreadDz=!spreadDz;
                    meterBus.setSpreadDeadzone(spreadDz);
                    toast(spreadDz?(chinese?cj("间距计算改用修正后的值。请开启补偿。","間隔の計算に補正後の値を使います。補正をオンにしてください。"):"Spacing now uses corrected values. Enable correction."):
                        (chinese?cj("间距计算改用原始值。","間隔の計算に生の値を使います。"):"Spacing now uses raw values."));
                    dirty=true;break;
                }
                if(action==701){
                    // Cancel any calibration in progress, including
                    // batch open-hand sampling and single-finger
                    // learn: tell the driver to stop before its
                    // deadline (previous baselines stay), discard the
                    // thumb capture, and restore the pre-batch profile
                    // so selected/dynamic changes are undone too.
                    bool restoreFailed=false;
                    if(!pendingLearnId.empty()){
                        requestBetaLearnCancel(directory,pendingLearnId);
                        pendingLearnId.clear();batchLearning=false;learnRow=-1;
                        if(batchBefore){
                            profile=*batchBefore;++profileRevision;
                            const auto livePath=directory+"/beta-live-profile.txt";
                            restoreFailed=!frame_settings::saveFile(livePath,profile)||
                                          !frame_settings::saveFile(path,profile);
                            batchBefore.reset();
                        }
                    }
                    pairStep=-1;pairSide=-1;fullSide=-1;learnSide=-1;maxRow=-1;
                    learnBumper=zeroBumper=false;
                    batchPrepareUntil=false;fullTouchAt=false;
                    thumbCapture=0;thumbDone=0;
                    toast(restoreFailed
                        ?(chinese?cj("已取消，但恢复原设置保存失败。","キャンセルしましたが、以前の設定への復元を保存できませんでした。"):"Cancelled, but restoring previous settings could not be saved.")
                        :(chinese?cj("本次校准已取消，保留原值。","キャリブレーションをキャンセルしました。以前の設定を保持します。"):"Calibration cancelled. Previous settings kept."));
                    dirty=true;break;
                }
                std::cout<<"SettingsUI: click action="<<action<<'\n'<<std::flush;
#ifdef FRAME_UI_ALL_FINGERS_BETA
#ifdef FRAME_COMPAT_OBSERVATION_UI

#endif
                #ifdef FRAME_CURL
                if(action>=600&&action<620){
                    const int side=(action-600)/10,op=action%10;
                    auto next=zoneCfg;auto& z=next[side];
                    if(op==6)z.enabled=!z.enabled;
                    else if(op==7)z.centre=live_meter::origin;
                    else if(op<6){int& d=z.centre[op/2];d=std::clamp(d+(op%2?1:-1),-25,25);}
                    if(live_meter::saveZones(zonePath,next)){
                        zoneCfg=next;
                        message=chinese?cj("已保存偏移。0 mm 对应拇指托 −16、摇杆 −2、按键区 +25 mm。","オフセットを保存しました。0 mm は、親指レスト −16、スティック −2、ボタンエリア +25 mm に対応します。"):"Offset saved. Zero = rest −16, stick −2, keys +25 mm.";
                    if(op==6)toast(z.enabled?(chinese?cj("拇指空间估算已开启","親指の位置推定をオンにしました"):"Thumb space enabled"):(chinese?cj("拇指空间估算已关闭，仅保留屈伸","親指の位置推定をオフにしました。曲げ伸ばしのみになります"):"Thumb space off. Curl only."));
                    }else message=chinese?cj("接触区位置保存失败。","センサーエリアの中心位置を保存できませんでした。"):"Could not save zone centres.";
                    dirty=true;break;
                }
                if(action>=500&&action<520){
                    const int side=(action-500)/10,op=action%10;
                    if(thumbCapture||batchPrepareUntil||fullTouchAt||!pendingLearnId.empty()){
                        if(thumbCapture==(1<<side)&&op>=4&&op<=5){thumbCapture=0;message=chinese?cj("采样已取消。","キャンセルしました。"):"Cancelled.";}
                        else message=chinese?cj("请等待当前校准结束。","キャリブレーションが終わるまでお待ちください。"):"Wait for calibration to finish.";
                    }else if(op==4||op==5){
                        if(!batchReady()||live[side*16+1]<0)message=chinese?cj("请开启补偿并等待拇指输入。","補正をオンにし、親指の入力を待ってください。"):"Enable correction and wait for thumb input.";
                        else{
                            startThumb(1<<side,op==5,heartbeatNow+std::chrono::seconds(2));
                            message=chinese?cj("2 秒后开始采样，保持 1.5 秒。","2 秒後に測定を開始します。1.5 秒間保持してください。"):"Sampling starts in 2 s. Hold for 1.5 s.";
                        }
                    }else{
                        auto cfg=thumbs;auto& w=cfg[side];
                        if(op==0)w.enabled=!w.enabled;
                        else if(op==1)w={};
                        else{
                            if(op==2||op==3)w.low=std::clamp(w.low+(op==2?-10:10),0,std::min(900,w.high-50));
                            if(op==2||op==3||op==8)w.manualLow=w.learnedLow=w.low;
                            if(op==6||op==7)w.high=std::clamp(w.high+(op==6?-10:10),std::max(250,w.low+50),1000);
                            if(op==8)w.low=std::clamp(int(std::lround((x-buttonX)*100./buttonWidth))*10,0,std::min(900,w.high-50));
                            w.enabled=1;
                        }
                        if(!saveThumbs(cfg))toast(chinese?cj("拇指设置保存失败。","親指の設定を保存できませんでした。"):"Thumb save failed.");
                        else if(op==6||op==7)toast(missName(5*side)+(chinese?cj("满触阈值 ","の最大入力値 "):" max ")+std::to_string((w.high+5)/10)+(chinese?cj("% · 调低更容易满弯，调高需要更深接触。","% · 下げると軽い接触で曲げ切りやすくなり、上げるとより深い接触が必要になります。"):"% · Lower for an easier full curl. Raise for deeper contact."));
                        else if(op==0)toast(missName(5*side)+(w.enabled?(chinese?cj("补偿已开启","の補正オン"):" correction on"):(chinese?cj("补偿已关闭","の補正オフ"):" correction off")));
                        else toast(chinese?cj("已更新拇指设置。","親指の設定を保存しました。"):"Thumb settings saved.");
                    }
                    dirty=true;break;
                }
                if(thumbCapture&&thumbCapture!=3&&action!=102&&action!=106){
                    message=chinese?cj("请先完成或取消拇指采样。","先に親指の測定を完了するか、キャンセルしてください。"):"Finish or cancel thumb capture first.";
                    dirty=true;break;
                }
                if(action==401||action==403||action==404||action==708){
                    int wanted=action==708?13:curlMode;
                    if(action==401)wanted=(curlMode&~3)|((1+(curlMode&3))%3);
                    if(action==403)wanted^=8;
                    if(action==404)wanted=0;
                    const auto tmp=modePath+".tmp";
                    std::ofstream mf(tmp);mf<<wanted<<'\n';mf.close();
                    if(mf&&std::rename(tmp.c_str(),modePath.c_str())==0){
                      curlMode=wanted;loadPairMapping();
                      std::string label;
                      if(action==401)label=std::string(chinese?cj("食指和中指  ·  ","人差し指と中指 · "):"Index and middle  ·  ")+((wanted&3)==1?(chinese?cj("自动","自動"):"Auto"):(wanted&3)==2?(chinese?cj("混合","混合"):"Hybrid"):(chinese?cj("原生","標準"):"Native"));
                      if(action==403)label=(wanted&8)?(chinese?cj("已开启拇指电容估算","親指の推定をオンにしました"):"Thumb estimation on"):(chinese?cj("拇指已恢复原生","親指の推定をオフにしました"):"Thumb estimation off");
                      if(action==708)label=chinese?cj("已开启五指映射，优先使用电容输入。","マッピングをオンにしました。静電容量入力を優先します。"):"Mapping on. Capacitive input takes priority.";
                      if(action==404)label=chinese?cj("手骨已恢复原生，保留校准设置","標準の骨格入力に戻しました。キャリブレーション値は保持されます"):"Native skeleton selected. Calibration retained.";
                      toast(label);
                    }else message=chinese?cj("手骨模式保存失败。","手の骨格モードを保存できませんでした。"):"Unable to save skeleton mode.";
                    dirty=true;break;
                }
#endif
                if(action==106){
                    const char* next=japanese?"zh":chinese?"en":"ja";
                    if(saveLanguage(languagePath,next)){
                        japanese=std::string_view(next)=="ja";chinese=std::string_view(next)!="en";
                        cairo_select_font_face(cleanup.cr,japanese?"Noto Sans CJK JP":"Noto Sans CJK SC",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_NORMAL);
                        zeroMiss.clear();fullMiss.clear();zeroCount=fullCount=-1;
                        toast(localized("Language preference saved."));
                    }
                    else message="Could not save language preference.";
                    dirty=true;break;
                }
                if(action==105){
                    auto apps=vr::VRApplications();bool desired=!apps->GetApplicationAutoLaunch(overlayKey);
                    auto result=apps->SetApplicationAutoLaunch(overlayKey,desired);
                    autoLaunch=apps->GetApplicationAutoLaunch(overlayKey);
                    message=result==vr::VRApplicationError_None&&autoLaunch==desired?"SteamVR auto-start preference saved.":"Auto-start setting failed. App registration is required.";
                    if(result==vr::VRApplicationError_None&&autoLaunch==desired)toast(autoLaunch?(chinese?cj("随 SteamVR 启动已开启","自動起動をオンにしました"):"Auto-start enabled"):(chinese?cj("随 SteamVR 启动已关闭","自動起動をオフにしました"):"Auto-start disabled"));
                    dirty=true;break;
                }
                if(!pendingLearnId.empty()&&(action<32||action==100||(action>=200&&action<=208)||(action>=300&&action<308))){
                    message=chinese?cj("校准正在进行，请保持手指伸直。","キャリブレーション中です。指を伸ばしたままにしてください。"):"Calibration in progress. Keep your fingers straight.";
                    dirty=true;break;
                }
                if(action==210){
                    if(!pendingLearnId.empty()||batchPrepareUntil||fullTouchAt){
                        message=chinese?cj("请等待当前校准结束。","キャリブレーションが終わるまでお待ちください。"):"Wait until calibration finishes.";
                    }else if(resetConfirmUntil){
                        resetConfirmUntil.reset();
                        // Reset scope: all finger calibration, separation,
                        // thumb/bumper, thumb zones, smoothing and finger
                        // spacing. Auto-start, language, mapping mode and
                        // correction on/off are kept (stated in the
                        // confirm message). Every part is attempted even
                        // if another fails, in-memory state follows what
                        // actually saved, and failures are named instead
                        // of silently leaving a partial reset.
                        std::string failed;
                        const auto noteFailure=[&](const char* zh,const char* ja,const char* en){
                            if(!failed.empty())failed+=chinese?cj("、","、"):", ";
                            failed+=chinese?cj(zh,ja):en;
                        };
                        auto cleared=profile;
                        const auto reset=static_cast<uint64_t>(std::chrono::system_clock::now().time_since_epoch().count());
                        cleared.baselineReset=reset==profile.baselineReset?reset+1:reset;
                        for(auto& finger:cleared.fingers){
                            finger.selected=true;finger.dynamic=false;finger.threshold=0.;finger.fullTouch=1.;
                        }
                        frame_settings::resetIndexCurl(cleared);
                        const auto live=directory+"/beta-live-profile.txt";
                        if(frame_settings::saveFile(live,cleared)&&frame_settings::saveFile(path,cleared)){
                            profile=cleared;++profileRevision;batchResult.reset();thumbDone=0;zeroCount=fullCount=-1;zeroMiss.clear();fullMiss.clear();
                        }else{
                            frame_settings::saveFile(live,profile);
                            noteFailure("八指校准","指のキャリブレーション","finger calibration");
                        }
                        if(separation::save(pairPath,separation::presetConfig())){
                            pairCfg=separation::presetConfig();pairDraft={};
                            // Preset window is the uncalibrated default;
                            // adoption arms so it takes effect with the
                            // current window and after re-recording.
                            markPairAdopt(-1);
                        }else noteFailure("分指设置","分離補正","separation");
                        calibDone={};
                        if(!saveCalibDone())noteFailure("记录状态","記録状態","recorded state");
                        live_meter::Config bumperDefaults{};
                        for(auto& w:bumperDefaults){w.low=200;w.manualLow=200;w.learnedLow=200;}
                        if(!saveBumpers(bumperDefaults))noteFailure("肩键","バンパー","bumper");
                        if(!saveThumbs({}))noteFailure("拇指","親指","thumb");
                        if(live_meter::saveZones(zonePath,{}))zoneCfg={};
                        else noteFailure("拇指位置","親指の位置","thumb zones");
                        if(finger_smoothing::save(smoothingPath,finger_smoothing::initial,finger_smoothing::maximum)){
                            smoothing=savedSmoothing=finger_smoothing::initial;meterBus.setSmoothing(smoothing);
                        }else noteFailure("平滑","スムージング","smoothing");
                        bool spreadOk=true;
                        if(finger_smoothing::save(spreadPath,finger_smoothing::initialSpread))
                            spreadAmount=savedSpread=finger_smoothing::initialSpread;
                        else spreadOk=false;
                        if(finger_smoothing::save(spreadEnabledPath,1))spreadEnabled=true;
                        else spreadOk=false;
                        if(finger_smoothing::save(spreadModePath,0))spreadMode=0;
                        else spreadOk=false;
                        if(finger_smoothing::save(spreadDzPath,0))spreadDz=false;
                        else spreadOk=false;
                        meterBus.setSpread(spreadEnabled?spreadAmount:0);
                        meterBus.setSpreadMode(spreadMode);meterBus.setSpreadDeadzone(spreadDz);
                        if(!spreadOk)noteFailure("手指间距","指同士の間隔","finger spacing");
                        message=failed.empty()
                            ?(chinese?cj("已重置。食指死区 20%，分离修正干涉率 25%，平滑 75%，间距 50%。自动启动、语言、映射和补偿开关保持不变。",
                                         "リセット完了。人差し指のデッドゾーン20%、分離補正の干渉率25%、スムージング75%、間隔50%。自動起動・言語・マッピング・補正オン／オフは変わりません。")
                                     :"Reset. Index deadzone 20%, separation leak 25%, smoothing 75%, spacing 50%. Auto-start, language, mapping and correction on/off are kept.")
                            :(chinese?cj("重置未完全成功，失败部分：","リセットが一部失敗しました："):"Reset partly failed: ")+failed+
                             (chinese?cj("。其余已重置，请重试。","。他はリセット済みです。もう一度お試しください。"):". The rest was reset; please retry.");
                    }else{
                        resetConfirmUntil=heartbeatNow+std::chrono::seconds(5);
                        message=chinese?cj("再次点击将初始化：十指校准、分指结果、拇指与肩键、平滑和手指间距。自动启动、语言、映射和补偿开关不变。",
                                           "もう一度押すと初期化します：全指キャリブレーション、分離補正の測定値、親指・バンパー、スムージング、指同士の間隔。自動起動・言語・マッピング・補正オン／オフは変わりません。")
                                       :"Click again to reset: all calibration, separation measurements, thumb/bumper, smoothing and spacing. Auto-start, language, mapping and correction on/off are kept.";
                    }
                    dirty=true;break;
                }
                if(action>=730&&action<=746&&action%10<=6){
                    const int side=(action-730)/10,op=action%10;
                    auto updated=bumpers;
                    auto& w=updated[side];
                    if(op==4||op==5){
                        if(!profile.requested||!betaStatus.on||compatVerdict!="active"||!(betaStatus.witnessed&(1u<<(side*4)))){
                            toast(chinese?cj("请先开启补偿，等待手柄输入。","補正をオンにし、コントローラーの入力を待ってください。"):"Enable correction and wait for controllers.");
                            break;
                        }
                        if(op==4&&(!w.enabled||!w.dynamic)){
                            toast(chinese?cj("请先启用肩键并选择学习值。","バンパーの補正を有効にし、まずデッドゾーンを学習値にしてください。"):"Enable bumper correction and select the learned deadzone first.");
                            break;
                        }
                        learnBumper=true;zeroBumper=op==4;
                        maxRow=side*4;fullSide=-1;thumbDone=0;fullTouchSamples[maxRow].clear();
                        fullTouchAt=true;fullDeadline=heartbeatNow+std::chrono::seconds(2);dirty=true;
                        break;
                    }
                    if(op==0)w.enabled=!w.enabled;
                    else if(op==1){
                        // Manual and learned deadzones are stored
                        // apart; toggling only selects which one is
                        // effective, it never overwrites the other.
                        if(w.manualLow<0)w.manualLow=w.low;
                        if(w.learnedLow<0)w.learnedLow=w.low;
                        w.dynamic=!w.dynamic;
                        live_meter::syncLow(w);
                    }else {
                        // +/- edits the manual value (starting from
                        // the displayed one) and selects manual; the
                        // learned value is kept for switching back.
                        const int value=op==6?int(std::lround((x-buttonX)*100./buttonWidth))*10:w.low+(op==2?-10:10);
                        w.manualLow=std::clamp(value,0,std::min(900,w.high-50));
                        if(w.learnedLow<0)w.learnedLow=w.low;
                        w.enabled=1;w.dynamic=0;
                        live_meter::syncLow(w);
                    }
                    if(!saveBumpers(updated))toast(chinese?cj("肩键设置保存失败。","バンパー設定の保存に失敗しました。"):"Bumper save failed.");
                    else if(op==1)toast(std::string(side?(chinese?cj("右手","右手"):"Right hand"):(chinese?cj("左手","左手"):"Left hand"))+(chinese?cj(" · 肩键死区："," · バンパーのデッドゾーン："):" · Bumper deadzone: ")
                        +(w.dynamic?(chinese?cj("学习值 ","学習値 "):"learned "):(chinese?cj("手动 ","手動 "):"manual "))
                        +std::to_string((w.low+5)/10)+"%");
                    else toast(chinese?cj("肩键设置已保存。","バンパーの設定を保存しました。"):"Bumper settings saved.");
                    dirty=true;break;
                }
                if(action>=220&&action<228){
                    learnBumper=zeroBumper=false;
                    int row=action-220;
                    if(!profile.requested||!betaStatus.on||!(betaStatus.witnessed&(1u<<row))||compatVerdict!="active"){
                        toast(chinese?cj("请先开启补偿，等待手柄输入。","補正をオンにし、コントローラーの入力を待ってください。"):"Enable correction and wait for controllers.");
                    }else{
                        maxRow=row;fullSide=-1;thumbDone=0;fullTouchSamples[row].clear();
                        fullTouchAt=true;fullDeadline=heartbeatNow+std::chrono::seconds(2);dirty=true;
                    }
                    break;
                }
                if(action==209){
                    if(fullTouchAt){
                        fullTouchAt=false;thumbCapture=0;thumbDone=0;fullSide=-1;
                        message=chinese?cj("满触校准已取消。","最大入力値のキャリブレーションをキャンセルしました。"):"Full-touch calibration cancelled.";
                    }else if(fullTouchReady()&&batchReady()&&compatVerdict=="active"&&!batchPrepareUntil&&pendingLearnId.empty()){
                        learnBumper=zeroBumper=false;maxRow=-1;fullSide=-1;for(auto& samples:fullTouchSamples)samples.clear();
                        fullTouchAt=true;fullDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);startThumb(3,true,fullDeadline);
                    }else message=chinese?cj("请等待补偿就绪，或等当前校准结束。","補正の準備が整うか、キャリブレーションが終わるまでお待ちください。"):"Wait for correction or calibration to become ready.";
                    dirty=true;break;
                }
                if(fullTouchAt&&(action<32||action==100||(action>=200&&action<=208)||(action>=300&&action<308))){
                    message=chinese?cj("满触校准进行中。","最大入力値のキャリブレーション中です。"):"Full-touch calibration in progress.";
                    dirty=true;break;
                }
                if(action==208){
                    if(batchPrepareUntil){
                        batchPrepareUntil=false;learnSide=-1;
                        message=chinese?cj("全部校准已取消。","一括キャリブレーションをキャンセルしました。"):"Batch calibration cancelled.";
                        dirty=true;break;
                    }
                    if(!batchReady()||compatVerdict!="active"){
                        message=chinese?cj("请连接两只手柄并开启补偿，等待输入验证。","両方のコントローラーを接続し、補正をオンにして、入力の検証を待ってください。"):
                            "Connect both controllers, enable correction and wait for all eight fingers.";
                        dirty=true;break;
                    }
                    prepareSeconds=3;learnSide=-1;
                    batchDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(prepareSeconds);batchPrepareUntil=true;
                    dirty=true;break;
                }
                if(batchPrepareUntil&&(action<32||action==100||(action>=200&&action<208)||(action>=300&&action<308))){
                    batchPrepareUntil=false;learnSide=-1;dirty=true;
                }
                if(action>=200&&action<208){
                    const auto row=static_cast<unsigned>(action-200);const auto& finger=profile.fingers[row];
                    if(!profile.requested||!finger.selected||!finger.dynamic)message="Turn correction ON and select this finger in DYNAMIC mode first.";
                    else{
                        batchResult.reset();
                        singleStart=heartbeatNow;
                        pendingLearnId=requestBetaLearn(directory,row);
                        learnRow=pendingLearnId.empty()?-1:int(row);
                        learnDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(6);
                        message=pendingLearnId.empty()?"Learning request failed.":"Learning 1.5s: hold this finger EXTENDED. Then learning freezes.";
                    }
                    dirty=true;break;
                }
#endif
                if(action==103||action==104){
                    if(action==103&&(!brokerReady||trialPending)){
                        message=trialPending?"Trial pending. Use STOP; do not retry.":"Trial broker is offline. START is disabled.";dirty=true;break;
                    }
                    auto& entry=profile.fingers[3];
                    if(action==103&&(!entry.selected||entry.dynamic)){message="Select LEFT PINKY in MANUAL mode first.";dirty=true;break;}
                    auto id=requestTrial(directory,action==103,entry.threshold);
                    if(action==103&&!id.empty()){trialId=id;trialStatus="Requested; waiting for guarded broker";trialPending=true;}
                    message=id.empty()?"Request failed.":action==103?startMessage:"Stop requested; awaiting restoration acknowledgement.";
                    dirty=true;break;
                }
#ifdef FRAME_UI_ALL_FINGERS_BETA
                const auto priorProfile=profile;
                if(action>=300&&action<308){
                    auto& entry=profile.fingers[static_cast<unsigned>(action-300)];
                    entry.threshold=frame_correction::manualThreshold(std::round((x-buttonX)/buttonWidth*100.)/100.,entry.fullTouch);
                    entry.dynamic=false;
                    entry.selected=true;
                }else
#endif
                if(action==100)profile.requested=!profile.requested;
                else if(action==101){bool saved=frame_settings::saveFile(path,profile);message=saved?"Settings saved. Trial state is shown separately.":"Save failed; previous profile retained.";std::cout<<"SettingsUI: save="<<saved<<'\n'<<std::flush;dirty=true;break;}
                else if(panel::finger(action)){
                    auto& entry=profile.fingers[action/4];
                    switch(action%4){
                    case 0:entry.selected=!entry.selected;break;
                    case 1:
                        entry.dynamic=!entry.dynamic;
                        if(!entry.dynamic)entry.threshold=frame_correction::manualThreshold(entry.threshold,entry.fullTouch);
                        break;
                    case 2:case 3:{
                        double low=entry.threshold;
#ifdef FRAME_UI_ALL_FINGERS_BETA
                        if(entry.dynamic && touchSamples[action/4].cutoff>=0)low=touchSamples[action/4].cutoff/1000.;
#endif
                        entry.threshold=frame_correction::manualThreshold(low+(action%4==2?-.01:.01),entry.fullTouch);
                        entry.dynamic=false;entry.selected=true;
                        break;
                    }}
                }
                else break;
                ++profileRevision;
#ifdef FRAME_UI_ALL_FINGERS_BETA
                batchResult.reset();
                bool applied=frame_settings::saveFile(directory+"/beta-live-profile.txt",profile);
                bool saved=frame_settings::saveFile(path,profile);
                if(!applied||!saved){profile=priorProfile;frame_settings::saveFile(directory+"/beta-live-profile.txt",profile);frame_settings::saveFile(path,profile);++profileRevision;toast(chinese?cj("设置保存失败，请重试。","保存に失敗しました。もう一度お試しください。"):"Save failed. Try again.");}
                else if(action==100)toast(profile.requested?(chinese?cj("已开启补偿设置，等待手柄就绪。","補正をオンにしました。入力を待っています。"):"Correction enabled. Waiting for input."):(chinese?cj("补偿已关闭，电容不再校准。","補正をオフにしました。静電容量のキャリブレーションは無効です。"):"Correction off. Capacitive calibration disabled."));
                else if(action<32){unsigned j=unsigned(action)/4;const auto& f=profile.fingers[j];
                    std::string v=action%4==0?(f.selected?(chinese?cj("补偿已启用","補正オン"):"enabled"):(chinese?cj("补偿已停用","補正オフ"):"disabled")):action%4==1?(f.dynamic?(chinese?cj("死区：学习值","デッドゾーン：学習値"):"deadzone: learned"):(chinese?cj("死区：手动（固定）","デッドゾーン：手動（固定）"):"deadzone: manual (fixed)")):(chinese?cj("已保存手动死区","手動デッドゾーンを保存"):"manual deadzone saved");
                    toast(missName(j/4*5+1+j%4)+"  ·  "+v);}
                else {toast(chinese?cj("死区已保存。","デッドゾーンを保存しました。"):"Deadzone saved.");}
                dirty=true;break;
#endif
                message="Unsaved settings. Trial state is shown separately.";dirty=true;break;
            }
        }
        #ifdef FRAME_CURL
        if(!preview&&std::chrono::steady_clock::now()>=nextThumb){
            nextThumb=std::chrono::steady_clock::now()+std::chrono::milliseconds(180);
            int ok=0,l=-1,r=-1,v=0,requestedMode=0;
            std::ifstream requestFile(modePath);
            if((requestFile>>requestedMode)&&requestedMode>=0&&requestedMode<=30&&(requestedMode&3)!=3&&(requestedMode&15)!=curlMode){
                curlMode=requestedMode&15;loadPairMapping();dirty=true;
            }
            std::ifstream tf(directory+"/thumb.txt");std::error_code ec;
            auto stamp=std::filesystem::last_write_time(directory+"/thumb.txt",ec);
            if(ec||decltype(stamp)::clock::now()-stamp>std::chrono::seconds(2)||!(tf>>ok>>l>>r>>v)){ok=0;l=r=-1;}
            if(ok!=readyCurl||actualMode!=v)dirty=true;
            readyCurl=ok;actualMode=v;
        }
#endif
        if(previousMessage!=message){previousMessage=message;noticeUntil=heartbeatNow+std::chrono::seconds(5);dirty=true;}
        if(noticeUntil!=guide::Time{}&&heartbeatNow>=noticeUntil){noticeUntil={};dirty=true;}
        const bool notifying=heartbeatNow<noticeUntil;
        const bool calibrationBusy=pairStep>=0||thumbCapture||fullTouchAt||batchPrepareUntil||!pendingLearnId.empty();
        const bool prep=(fullTouchAt&&heartbeatNow<fullDeadline)||(pairStep>=0&&heartbeatNow<pairAt)||bool(batchPrepareUntil)||(thumbCapture&&heartbeatNow<thumbAt);
        const auto captureAt=fullTouchAt?fullDeadline:pairStep>=0?pairAt:batchPrepareUntil?batchDeadline:thumbCapture?thumbAt:batchLearning?batchStarted:singleStart;
        const auto phase=guide::progress(heartbeatNow,captureAt,calibrationBusy,prep,batchPrepareUntil?3000.:2000.);
        if(calibrationBusy!=wasBusy){dirty=true;wasBusy=calibrationBusy;}
        if(calibrationBusy){partialDirty=false;if(heartbeatNow>=nextProgress){dirty=true;nextProgress=heartbeatNow+std::chrono::milliseconds(90);}}
        if(!running)break;
        const bool restoring=wake.hidden&&wake.poll(heartbeatNow);
        if(restoring){dirty=true;iconReady=false;}
        if((!wake.hidden||restoring)&&(dirty||partialDirty)&&(meterVisible||!iconReady)){
            // A confirm dialog covers the meter area; partial repaints
            // would paint gauges over it, so redraw fully while it is up.
            const bool onlyMeters=partialDirty&&!dirty&&iconReady&&!confirmDialog;
            auto cr=cleanup.cr;cairo_save(cr);
            guide::setTextCheck(!onlyMeters);
            if(!onlyMeters){cairo_set_source_rgb(cr,.047,.075,.106);cairo_paint(cr);buttons.clear();}

            const auto drawTopbar=[&](int page,const std::string& sub){
                if(onlyMeters)return;
                const auto tr=[&](const char* zh,const char* en){return std::string(chinese?zh:en);};
                guide::fit(cr,24,40,700,30,"Frame Finger Tuning");
                guide::fit(cr,24,68,840,16,sub,.62,.72,.80);
                guide::fit(cr,1000,68,176,16,"v1.1.3-fork1",.62,.72,.80,true);
                const char* langs[3]={"English","中文","日本語"};
                const bool active[3]={!chinese,japanese==false&&chinese,japanese};
                for(int i=0;i<3;++i)
                    guide::action(cr,buttons,810+i,i==0?856:(i==1?966:1072),8,i==1?100:104,44,langs[i],active[i]?1:0);
                const std::string tabs[4]={
                    tr(cj("简单设置","簡単設定"),"Quick setup"),
                    tr(cj("详细设置","詳細設定"),"Fine tuning"),
                    tr(cj("无名指与小指分离修正","薬指と小指の分離補正"),"Ring & pinky separation"),
                    tr(cj("通用","全般"),"General")};
                const double tabX[4]={24,276,528,924},tabW[4]={240,240,384,252};
                for(int i=0;i<4;++i)
                    guide::action(cr,buttons,800+i,tabX[i],84,tabW[i],48,tabs[i],page==i?1:0);
            };
            const auto drawConfirm=[&]{
                if(onlyMeters||!confirmDialog)return;
                const auto tr=[&](const char* zh,const char* en){return std::string(chinese?zh:en);};
                cairo_set_source_rgba(cr,.01,.035,.06,.81);cairo_paint(cr);buttons.clear();guide::textRects().clear();
                guide::box(cr,240,380,720,400,20,.07,.11,.16);
                guide::fit(cr,288,452,624,28,confirmDialog==1
                    ?tr(cj("关闭设置画面吗？","設定画面を閉じますか？"),"Close settings?")
                    :tr(cj("退出应用吗？","アプリを終了しますか？"),"Quit the app?"));
                if(confirmDialog==1){
                    guide::wrap(cr,288,500,624,19,28,
                        tr(cj("补偿继续运行。再次显示设置画面时，请从仪表板重新打开。",
                              "補正は動作します。設定画面を表示する場合は、ダッシュボードから開き直してください。"),
                           "Correction keeps running. Reopen from the dashboard to show settings again."),.8,.87,.94,3);
                    guide::action(cr,buttons,821,288,640,300,64,"OK",1);
                    guide::action(cr,buttons,822,612,640,300,64,tr(cj("取消","キャンセル"),"Cancel"));
                }else{
                    guide::action(cr,buttons,824,288,492,624,64,
                        tr(cj("退出","終了する"),"Quit"),3);
                    guide::wrap(cr,288,592,624,19,28,
                        tr(cj("补偿也会停止。下次使用时请从仪表板重新启动。校准值会被记录。",
                              "補正も止まります。次に使うときは、ダッシュボードから起動し直してください。キャリブレーションの値は記録されます。"),
                           "Correction stops too. Relaunch from the dashboard next time. Calibration values are kept."),.8,.87,.94,3);
                    guide::action(cr,buttons,822,288,680,624,56,tr(cj("取消","キャンセル"),"Cancel"));
                }
            };
            // Card-region scrolling: clip to the page viewport and
            // translate content by -scrollY. Headers above the
            // viewport, the confirm dialog, the calibration modal and
            // the toast are drawn outside this transform (fixed).
            // Buttons register unscrolled content coordinates; hit
            // testing adds scrollY back inside the viewport.
            clampScroll();
            const auto beginScroll=[&](int page){
                const auto& v=guide::scrollViews[page];
                cairo_save(cr);
                cairo_rectangle(cr,0,v.viewY,1200,v.viewH);
                cairo_clip(cr);
                cairo_translate(cr,0,-scrollY);
            };
            const auto endScroll=[&](int page){
                cairo_restore(cr);
                if(!onlyMeters)guide::scrollBar(cr,page,scrollY);
            };
            if(otherPage){
#include "general-panel.inc"
            }else if(pairPage){
#include "separation-panel.inc"
            }else if(quickPage){
#include "quick-panel.inc"
            }else{
#include "detail-panel.inc"
            }
            if(!onlyMeters)drawConfirm();
            // Redrawn on partial frames too: the detail gauges repaint
            // into the banner strip and would otherwise cut into it.
            if(notifying&&!phase.busy&&!confirmDialog)
                guide::textRects().clear(),guide::banner(cr,localized(message),guide::problem(localized(message)),1096);
            if(phase.busy){
                const auto tr=[&](const char* zh,const char* en){return std::string(chinese?zh:en);};
                const auto handName=[&](int side){
                    return side?tr(cj("右手","右手"),"Right hand"):tr(cj("左手","左手"),"Left hand");};
                // Target/status name only what is actually recorded:
                // one hand, one finger, the bumper or the thumb. The
                // recording itself is likewise scoped (batch mask,
                // fullSide/maxRow sample filter, thumb mask, pairSide).
                std::string target,pose,status,note;
                const std::string measuring=tr(cj("测量中…","測定中…"),"Measuring…");
                const auto statusFor=[&](const std::string& who){
                    return who+" ・ "+measuring;};
                if(pairStep>=0&&pairSide>=0){
                    target=handName(pairSide)+" "+(pairStep
                        ?tr(cj("只弯小指","小指だけ曲げる"),"Bend pinky only")
                        :tr(cj("只弯无名指","薬指だけ曲げる"),"Bend ring only"))
                        +" ・ "+tr(cj("仅这只手 · 步骤 ","この手のみ ・ 手順 "),"This hand only · Step ")
                        +std::to_string(pairStep+1)+" / 2";
                    pose=pairStep
                        ?tr(cj("小指稍靠下用力弯曲，无名指离开。","小指を少し下の位置でしっかり曲げ、薬指は離してください。"),"Bend the pinky firmly, a little lower. Keep ring clear.")
                        :tr(cj("无名指稍靠上用力弯曲，小指离开。","薬指を少し上の位置でしっかり曲げ、小指は離してください。"),"Bend the ring firmly, a little higher. Keep pinky clear.");
                    status=statusFor(handName(pairSide));
                    note=tr(cj("取消后以前的分离修正设置会保留。","キャンセルしても以前の分離補正の設定は残ります。"),"Cancelling keeps the previous separation settings.");
                }else if(learnSide>=0||batchPrepareUntil||batchLearning){
                    const int side=learnSide;
                    target=(side>=0?handName(side)+" ":"")
                        +tr(cj("1. 记录张开状态","1. 開いた状態を記録"),"1. Record open hand")
                        +(side>=0?tr(cj(" ・ 仅这只手 · 步骤 1 / 2"," ・ この手のみ ・ ステップ 1 / 2")," · This hand only · Step 1 / 2")
                                 :tr(cj(" ・ 全指 · 步骤 1 / 2"," ・ 全指 ・ ステップ 1 / 2")," · All fingers · Step 1 / 2"));
                    pose=tr(cj("松开扳机，伸直手指，拇指离开触摸区。","トリガーを離し、指を伸ばして、親指を浮かせてください。"),"Release the trigger, straighten your fingers and lift your thumb clear.");
                    status=statusFor(side>=0?handName(side)
                        :tr(cj("双手","両手"),"Both hands"));
                    note=tr(cj("没测到的手指可以在同一画面重新测量。取消后以前的校准值会保留。",
                               "測定できなかった指だけ、同じ画面で再測定できます。キャンセルしても以前のキャリブレーション値は残ります。"),
                            "Fingers that could not be measured can be retried on the same screen. Cancelling keeps previous calibration values.");
                }else if(fullTouchAt&&maxRow>=0){
                    // One finger (or the bumper): name that target only.
                    const int side=maxRow/4;
                    const std::string who=learnBumper
                        ?handName(side)+" "+tr(cj("肩键","バンパー"),"bumper")
                        :missName(maxRow/4*5+1+maxRow%4)
                            +(maxRow%4==0?tr(cj("（扳机）","（トリガー）")," (trigger)"):"");
                    target=who+" ・ "+(zeroBumper
                        ?tr(cj("记录张开状态","開いた状態を記録"),"Record open position")
                        :tr(cj("记录弯曲状态","曲げた状態を記録"),"Record bent position"));
                    pose=learnBumper
                        ?(zeroBumper?tr(cj("手指离开肩键。","バンパーから指を離してください。"),"Lift your finger off the bumper.")
                                     :tr(cj("请用力握住肩键。","バンパーをしっかり握ってください。"),"Grip the bumper firmly."))
                        :(maxRow%4==0?tr(cj("请用力握住扳机。","トリガーをしっかり握ってください。"),"Grip the trigger firmly.")
                                      :tr(cj("请用目标手指用力握紧。","対象の指でしっかり握ってください。"),"Grip firmly with the target finger."));
                    status=statusFor(who);
                    note=tr(cj("取消后以前的校准值会保留。","キャンセルしても以前のキャリブレーション値は残ります。"),"Cancelling keeps previous calibration values.");
                }else if(fullTouchAt){
                    const int side=fullSide;
                    target=(side>=0?handName(side)+" ":"")
                        +tr(cj("2. 记录握紧状态","2. 握った状態を記録"),"2. Record grip")
                        +(side>=0?tr(cj(" ・ 仅这只手 · 步骤 2 / 2"," ・ この手のみ ・ ステップ 2 / 2")," · This hand only · Step 2 / 2")
                                 :tr(cj(" ・ 全指 · 步骤 2 / 2"," ・ 全指 ・ ステップ 2 / 2")," · All fingers · Step 2 / 2"));
                    pose=tr(cj("请按平时的方式用力握住。无名指稍靠上，小指稍靠下。",
                               "普段どおりにしっかり握ってください。薬指は少し上、小指は少し下に。"),
                            "Grip firmly, as usual. Ring a little higher, pinky a little lower.");
                    status=statusFor(side>=0?handName(side)
                        :tr(cj("双手","両手"),"Both hands"));
                    note=tr(cj("没测到的手指可以在同一画面重新测量。取消后以前的校准值会保留。",
                               "測定できなかった指だけ、同じ画面で再測定できます。キャンセルしても以前のキャリブレーション値は残ります。"),
                            "Fingers that could not be measured can be retried on the same screen. Cancelling keeps previous calibration values.");
                }else if(thumbCapture){
                    // Thumb-only recording (zero/max on the thumb card).
                    const int side=thumbCapture==2?1:0;
                    const std::string who=thumbCapture==3
                        ?tr(cj("双手拇指","両手の親指"),"Both thumbs")
                        :handName(side)+" "+tr(cj("拇指","親指"),"thumb");
                    target=who+" ・ "+(thumbFull
                        ?tr(cj("记录最大值","最大を記録"),"Record max")
                        :tr(cj("记录归零","ゼロを記録"),"Record zero"));
                    pose=thumbFull
                        ?tr(cj("请用拇指用力按住。","親指をしっかり押し当ててください。"),"Press firmly with your thumb.")
                        :tr(cj("拇指离开触摸区。","親指を浮かせてください。"),"Lift your thumb clear.");
                    status=statusFor(who);
                    note=tr(cj("取消后以前的校准值会保留。","キャンセルしても以前のキャリブレーション値は残ります。"),"Cancelling keeps previous calibration values.");
                }else if(learnRow>=0){
                    const std::string who=missName(learnRow/4*5+1+learnRow%4);
                    target=who+" ・ "+
                        tr(cj("学习张开状态","開いた状態を学習"),"Learn open position");
                    pose=tr(cj("伸直这根手指，保持不动。","この指を伸ばして、そのまま動かさないでください。"),"Extend this finger and hold still.");
                    status=statusFor(who);
                    note=tr(cj("取消后以前的校准值会保留。","キャンセルしても以前のキャリブレーション値は残ります。"),"Cancelling keeps previous calibration values.");
                }else{
                    target=tr(cj("校准中","キャリブレーション中"),"Calibrating");
                    pose=tr(cj("请保持姿势。","そのままの姿勢を保ってください。"),"Hold the pose.");
                    status=measuring;
                    note=tr(cj("取消后以前的校准值会保留。","キャンセルしても以前のキャリブレーション値は残ります。"),"Cancelling keeps previous calibration values.");
                }
                // Cancel is offered in every calibration state,
                // including batch open-hand sampling and single-finger
                // learn; previous values are kept (see action 701).
                guide::modal(cr,buttons,phase,chinese,pose,target,status,note,701);
            }
            cairo_restore(cr);
            if(preview){
                cairo_surface_flush(cleanup.surface);
                return cairo_surface_write_to_png(cleanup.surface,snapshot.c_str())==CAIRO_STATUS_SUCCESS?0:1;
            }
            const bool creating=!iconReady;
            auto& h=creating?cleanup.pending:static_cast<Handles&>(cleanup);
            bool ok=texture.update(cleanup.surface,onlyMeters,currentPage(),scrollY);
            if(!ok)tracePanel("texture-update",-1);
            if(ok&&creating)ok=createOverlay(h);
            if(ok){
                const auto rc=texture.submit(*overlay,h.main);
                if(creating||rc)tracePanel("submit",int(rc));
                ok=!rc;
            }
            if(ok&&creating){
                const auto icon=models/"hands-icon.png";
                std::error_code ec;
                auto rc=std::filesystem::is_regular_file(icon,ec)
                    ?overlay->SetOverlayFromFile(h.iconHandle,icon.c_str()):vr::VROverlayError_UnknownOverlay;
                if(rc)rc=submitIcon(*overlay,h.iconHandle);
                tracePanel("icon",int(rc));
                ok=!rc;
            }
            if(!ok){
                tracePanel("frame-failed",-1);
                h.release(*overlay);
                if(creating&&!restoring){std::cerr<<"Panel startup failed\n";return 1;}
                if(!wake.hidden)wake.hide();
                iconReady=false;show=false;buttons.clear();exitMenu.cancel();
                std::cerr<<"Panel submission failed; tracking remains active\n";
            }else{
                if(creating){
                    static_cast<Handles&>(cleanup)=h;h={};iconReady=true;
                    if(restoring){wake.restored();show=true;}
                }
                meterBus.painted(liveStamp);dirty=false;partialDirty=false;
            }
        }
        if(show&&iconReady&&!wake.hidden&&cleanup.main){overlay->ShowDashboard(overlayKey);waitingVisible=true;show=false;}
        std::this_thread::sleep_until(heartbeatNow+std::chrono::milliseconds(meterVisible?16:75));
    }
    if(dragging!=Slider::None)finishSlider();
    meterBus.visible(false);
    if(!trialId.empty())requestTrial(directory,false,profile.fingers[3].threshold);
    writeHeartbeat(directory,0,0,0,0);
    if(!snapshot.empty()&&cairo_surface_write_to_png(cleanup.surface,snapshot.c_str())!=CAIRO_STATUS_SUCCESS)return 1;
}
