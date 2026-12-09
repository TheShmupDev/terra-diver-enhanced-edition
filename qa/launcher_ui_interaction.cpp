// Build terra_check_launcher_ui and run: <exe> 1 840 660 <empty scratch directory>.
#include "../setup/wizard.h"
#include "../setup/system_curl.h"
#include "../src/replay.h"
#include <atomic>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#include "../src/desktop/window_size_sdl.h"
#include "../src/desktop/launcher_menu.h"
#include "../src/desktop/edition_font.h"
#include "inter_regular.h"
#include "launcher_jp.h"
#include "../setup/oubu_glyph.h"
#include "release_version.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include "imgui_internal.h"
#include <iostream>
#include <fstream>
#include <map>
#include <stdexcept>
#include <functional>
#include <chrono>
#include <thread>
std::map<ImGuiID,ImRect> boxes;
std::map<std::string,std::vector<ImGuiID>> byname;
std::map<ImGuiID, ImGuiItemFlags> item_flags;
void ImGuiTestEngineHook_ItemAdd(ImGuiContext*, ImGuiID id, const ImRect& bb, const ImGuiLastItemData* data) {
    if(id) { boxes[id]=bb; if(data) item_flags[id]=data->ItemFlags; }
}
void ImGuiTestEngineHook_ItemInfo(ImGuiContext*,ImGuiID id,const char* label,ImGuiItemStatusFlags){ if(id && label) byname[label].push_back(id); }
void ImGuiTestEngineHook_Log(ImGuiContext*,const char*,...){}
const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*,ImGuiID){return nullptr;}
// This target replaces the curl process entirely: offscreen UI/auth tests never
// contact a service or use an account. Requests are classified, then fail offline.
static std::atomic<unsigned> transport_calls{}, upload_calls{}, authenticated_uploads{}, native_creates{};
static std::atomic<bool> permit_fake_native{false}, permit_fake_boards{false};
static std::atomic<unsigned> board_queries[2][2]{};
static const char* fixture_program=nullptr;
namespace setup {
SDL_Process *start_curl(const char *const *args, bool) {
    bool upload=false, account=false, header=false, owner=false, has_name=false;
    std::string endpoint;
    for (; *args; ++args) {
        const std::string_view arg=*args;
        upload |= arg=="--data-binary";
        account |= arg=="X-Terra-Account: 1";
        header |= !arg.empty() && arg.front()=='@' && arg.find("authorization")!=arg.npos;
        owner |= arg.rfind("X-Terra-Owner: ",0)==0;
        has_name |= arg=="{\"name\":\"Native Fixture\"}";
        if (arg.rfind("https://",0)==0) endpoint=arg;
    }
    if (upload) {
        ++upload_calls;
        if (account && header && owner) ++authenticated_uploads;
    }
    ++transport_calls;
    if (permit_fake_boards && endpoint.find("/leaderboard?format=single-credit&levels=1&pending=1&stages=1&edition=")!=std::string::npos) {
        for (int edition = 0; edition<2; ++edition) for (int fixed = 0; fixed<2; ++fixed) {
            const std::string filter=std::string{"&edition="}+(edition?"saturn":"arcade")+
                "&settings=all&scoring_fixes="+(fixed?"on":"off")+"&difficulty=all&page=1";
            if (endpoint.find(filter)==std::string::npos) continue;
            ++board_queries[edition][fixed];
            const std::string name=std::string{edition?"Saturn ":"Arcade "}+(fixed?"Fixed":"Original")+" QA";
            const std::string response="TDS7\t0\n1\t2\t0\t4\t0123456789abcdef0123456789abcdef\t"+
                name+"\t1,234\tArcade · Scoring fixes on\n200";
            const char* params[]={fixture_program,"--mock-native-http",response.c_str(),nullptr};
            return SDL_CreateProcess(params,true);
        }
    }
    if (permit_fake_native && endpoint.find("/api/pilot/device/")!=std::string::npos) {
        std::string response;
        if (endpoint.find("/start")!=std::string::npos) response="ABCD2356\n"+std::string(64,'b')+"200";
        else if (endpoint.find("/create")!=std::string::npos && has_name && header) {
            ++native_creates;
            response=std::string(32,'b')+"\nNative Fixture200";
        }
        if (!response.empty()) {
            const char* args[]={fixture_program,"--mock-native-http",response.c_str(),nullptr};
            return SDL_CreateProcess(args,true);
        }
    }
    return nullptr;
}
int curl_exit_code(SDL_Process *, int status) { return status; }
}
int main(int argc,char** argv) {
    if (argc==3 && std::string_view(argv[1])=="--mock-native-http") {
#ifdef _WIN32
        _setmode(_fileno(stdout),_O_BINARY);
#endif
        std::cout<<argv[2];return 0;
    }
    fixture_program=argv[0];
    if(argc!=5 && argc!=9 && argc!=10) return 2;
    const float scale=std::stof(argv[1]);
    const int ww=std::stoi(argv[2]), hh=std::stoi(argv[3]);
    // NEVER exercise the player's real profile or use a visible video driver.
    setup::fs::path path=argv[4];
    if (setup::fs::exists(path) && !setup::fs::is_empty(path)) return 2;
    setup::fs::create_directories(path);
    SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER,"dummy",SDL_HINT_OVERRIDE);
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(),"RECOMPLAUNCHER","1",true);
    if(!SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMEPAD)) return 3;
    auto* window=SDL_CreateWindow("layout fixture",ww,hh,SDL_WINDOW_HIDDEN);
    auto* renderer=SDL_CreateRenderer(window,"software");
    if(!renderer) return 4;
    SDL_SetRenderScale(renderer,scale,scale);
    SDL_Event e{};
    e.type=SDL_EVENT_MOUSE_MOTION;
    e.motion.windowID=SDL_GetWindowID(window);
    e.motion.x=110*scale; e.motion.y=60*scale;
    if (!SDL_ConvertEventToRenderCoordinates(renderer,&e) || e.motion.x!=110 || e.motion.y!=60)
        return 5;
    ImGui::CreateContext();
    auto& io=ImGui::GetIO(); io.IniFilename=nullptr;
    ImFontConfig font; font.FontDataOwnedByAtlas=false;
    io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(inter_regular),sizeof inter_regular,19,&font);
    font.MergeMode=true;
    io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(terra_launcher_accent),sizeof terra_launcher_accent,19,&font);
    io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(terra_launcher_jp),sizeof terra_launcher_jp,19,&font);
    auto* edition = terra_edition_font();
    auto& style = ImGui::GetStyle();
    style.FontSizeBase=19;style.WindowPadding={28,24};style.FramePadding={14,8};
    style.CellPadding={6,4};style.ItemSpacing={12,8};
    terra_menu::style();
    ImGui_ImplSDL3_InitForSDLRenderer(window,renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);
    auto logo=terra_launcher::load_logo(renderer);
    setup::Wizard wizard(window,{path,path/"engine",path/"no-font"});
    wizard.enhanced_font=edition;
    setup::Wizard* shown=&wizard;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard|ImGuiConfigFlags_NavEnableGamepad;
    GImGui->TestEngineHookItems=true;
    wizard.update.state=setup::LauncherUpdate::State::Current;wizard.update.installed_notes={"Test release"};
    bool log_controls=false;
    std::string drawn_text;
    auto frame=[&](std::function<void()> before=[]{}){
        ImGui_ImplSDLRenderer3_NewFrame(); ImGui_ImplSDL3_NewFrame();
        io.DisplaySize.x/=scale;io.DisplaySize.y/=scale;
        io.DisplayFramebufferScale.x*=scale;io.DisplayFramebufferScale.y*=scale;
        if (log_controls) io.DeltaTime=.1f;
        before();ImGui::NewFrame();boxes.clear();byname.clear();item_flags.clear();
        if (log_controls) ImGui::LogToBuffer();
        shown->draw(logo.get());
        if (log_controls) {
            drawn_text=GImGui->LogBuffer.c_str();
            ImGui::LogFinish();
        }
        ImGui::Render();
        SDL_SetRenderDrawColor(renderer,20,27,32,255);SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(),renderer);
    };
    auto req=[&](bool ok,const char* why){if(!ok) throw std::runtime_error(why);};
    auto wait=[&]{for(int i=0;i<3;++i)frame();};
    auto target=[&](std::string s,int index){
        if(!byname.count(s) && (s=="##quick-edition" || s=="##launcher-language")) {
            auto* main=ImGui::FindWindowByName("###setup");
            auto id=ImHashStr(s.c_str(),0,main->ID);
            if(boxes.count(id)) byname[s].push_back(id);
        }
        if(!byname.count(s) && (s=="##output-resolution" || s=="##game-window-size"))
            for(auto* w:GImGui->Windows) if(w->Active && std::string_view(w->Name).find("/content")!=std::string_view::npos) {
                auto id=ImHashStr(s.c_str(),0,w->ID); if(boxes.count(id)) byname[s].push_back(id);
            }
        if(!byname.count(s) || byname.at(s).size()<=index) {std::cerr<<"Missing ["<<s<<"] ("<<index<<"); visible:"; for(const auto& item:byname) std::cerr<<" "<<item.first; std::cerr<<"\n"; throw std::runtime_error("Control not found");}
        return boxes.at(byname.at(s)[index]).GetCenter();
    };
    auto click=[&](std::string s,int index=0){
        ImVec2 p=target(s,index);
        auto move=[&]{io.AddMousePosEvent(p.x,p.y);};
        frame(move); frame([&]{move();io.AddMouseButtonEvent(0,true);});
        frame([&]{move();io.AddMouseButtonEvent(0,false);}); wait();
    };
    auto press=[&](ImGuiKey key) {
        frame([&]{io.BackendFlags|=ImGuiBackendFlags_HasGamepad;io.AddKeyEvent(key,true);});
        frame([&]{io.BackendFlags|=ImGuiBackendFlags_HasGamepad;io.AddKeyEvent(key,false);});wait();
    };
    auto screenshot=[&](const char* stem) {
        SDL_Surface* pixels = SDL_RenderReadPixels(renderer, nullptr);
        req(pixels != nullptr, "Read launcher screenshot");
        req(SDL_SaveBMP(pixels, (path/(std::string(stem)+".bmp")).string().c_str()), "Save launcher screenshot");
        SDL_DestroySurface(pixels);
    };
    auto has_tick=[&](const char* label) {
        const auto rect=boxes.at(byname.at(label).front());
        const float x=rect.Max.x-45.f, y=(rect.Min.y+rect.Max.y)*.5f;
        for (auto* list : ImGui::GetDrawData()->CmdLists)
            for(const auto& v : list->VtxBuffer)
                if (v.col==IM_COL32(106,221,167,255) &&
                    std::abs(v.pos.x-x)<10.f && std::abs(v.pos.y-y)<9.f)
                    return true;
        return false;
    };
    auto disabled=[&](const char* label,int idx=0) {
        target(label,idx);
        return (item_flags.at(byname.at(label)[idx]) & ImGuiItemFlags_Disabled)!=0;
    };
    auto notes_label=[&](bool jp,const std::string& version=terra_version) {
        return std::string(jp ? "更新内容" : "What's new")+" · "+version;
    };
    auto check_quick_position=[&](bool jp,const std::string& version=terra_version) {
        const auto button=target(jp ? "プレイ###quick-play" : "Play###quick-play",0);
        const auto edition=target("##quick-edition",0);
        const auto lang=target("##launcher-language",0);
        const auto notes=target(notes_label(jp,version),0);
        const auto& note_rect=boxes.at(byname.at(notes_label(jp,version)).front());
        const auto* main=ImGui::FindWindowByName("###setup");
        req(edition.x < button.x && button.y == edition.y && lang.y == notes.y &&
            lang.x < notes.x && button.y < lang.y && note_rect.Max.x < main->InnerRect.Max.x,
            "Edition and Play above adjacent Language and What's new, all in bounds");
        req(!byname.count("Exit")&&!byname.count("終了"),"No visible launcher Exit button");
    };
    const auto no_banner=[&] {
        req(!byname.count("Set up your pilot · Optional") && !byname.count("パイロットを設定（任意）") &&
            !byname.count("Optional: Join the leaderboard"),"No persistent Pilot prompt outside first run");
    };
    auto simple_files=[&](bool jp) {
        no_banner();
        log_controls=true;frame();log_controls=false;
        req(!byname.count(jp ? "その他のファイル操作" : "More file options") &&
            !byname.count(jp ? "セーブとログを開く" : "Open saves & logs") && !byname.count("##path") &&
            drawn_text.find(jp ? "ファイルやフォルダーのパスを貼り付け" : "Paste a file or folder path")==std::string::npos &&
            byname.count(jp ? "PlayStation版のディスクを選ぶ" : "Choose PlayStation disc"),
            "No extra file options or path entry; optional ship stays visible");
    };
    auto focus_in=[&](const char* label, ImGuiWindow* window) {
        target(label,0);
        const auto id=byname.at(label).front();
        req(window!=nullptr,"Control has a navigation scope");
        ImGui::FocusWindow(window);
        auto rect=boxes.at(id);rect.Translate({-window->Pos.x,-window->Pos.y});
        ImGui::SetNavID(id,ImGuiNavLayer_Main,window->NavRootFocusScopeId,rect);
        ImGui::SetNavCursorVisible(true);
        return id;
    };
    auto content_window=[]() -> ImGuiWindow* {
        for(auto* w:GImGui->Windows) if(w->Active && std::string_view(w->Name).find("/content")!=std::string_view::npos) return w;
        return nullptr;
    };
    auto fake_approved=[&](setup::Wizard& profile,const char* name) {
        const std::string code="ABCD2345";
        const auto folder=profile.files.home/"pilot-devices"/code;
        setup::fs::create_directories(folder);
        setup::write_settings_file(folder/"authorization", "Authorization: Bearer " + std::string(64,'a') + "\n");
        profile.pairing_code=code;
        std::promise<setup::PilotLink> approved;
        approved.set_value({code,std::string(32,'a'),name});
        profile.pilot_link=approved.get_future();
        profile.opening_pilot=false;
        profile.next_pilot_check=0;
        profile.poll_scores();
        req(profile.pilot_linked() && profile.pairing_code.empty() && profile.preferences.leaderboard_name()==name,
            "Approved test identity is adopted only after the mocked verification completes");
    };
    auto setup_fixture=[&](setup::Wizard& fixture,bool jp) {
        shown=&fixture;
        fixture.enhanced_font=edition;
        fixture.launcher_japanese=jp;
        fixture.update.state=setup::LauncherUpdate::State::Current;
        fixture.update.installed_notes={"Test release"};
        wait();
    };
    auto make_profile=[&](const char* name) {
        const auto home=path/name;
        setup::fs::create_directories(home);
        return setup::Paths{home,home/"engine",home/"no-font"};
    };
    const auto logged_text=[&] {
        log_controls=true;frame();log_controls=false;return drawn_text;
    };
    const auto scroll_to=[&](const char* label) {
        for (int i=0; !byname.count(label) && i<8; ++i) {
            const auto centre=content_window()->InnerRect.GetCenter();
            frame([&]{io.AddMousePosEvent(centre.x,centre.y);io.AddMouseWheelEvent(0,-1);});
            wait();
        }
        req(byname.count(label), "Compact Pilot controls remain reachably scrollable");
    };
    const auto type_pilot=[&](const char* value) {
        auto* content=content_window();
        req(content!=nullptr,"Pilot form has a content window");
        const auto draft=boxes.at(ImHashStr("##pilot-name",0,content->ID)).GetCenter();
        auto point=[&]{io.AddMousePosEvent(draft.x,draft.y);};
        frame([&]{point();io.AddMouseButtonEvent(0,true);});
        frame([&]{point();io.AddMouseButtonEvent(0,false);});
        frame([&]{io.AddInputCharactersUTF8(value);});wait();
    };
    auto verify_first_run=[&] {
        using setup::Page;
        bool jp=false;
        setup_fixture(wizard,false);
        const auto base_requests=transport_calls.load();
        req(wizard.page==Page::OnlineSetup && wizard.onboarding_share && wizard.preferences.get("online","launcher_setup","")=="pending" &&
            wizard.preferences.score_queue().empty() && !wizard.preferences.online_enabled("replay_uploads") &&
            !wizard.preferences.online_enabled("score_uploads") && !wizard.pilot_link.valid(),
            "Pristine first run offers setup without permission, a queue or network work");
        { setup::Wizard reopened(window,wizard.files);
          req(reopened.page==Page::OnlineSetup,"Closing without a choice does not mark setup complete"); }
        for (bool localized : {false,true}) {
            wizard.launcher_japanese=localized;wait();
            check_quick_position(localized);
            req(disabled(localized ? "プレイ###quick-play" : "Play###quick-play") &&
                !disabled(localized ? "ファイル設定へ進む" : "Continue to Files") &&
                byname.count(localized ? "今はスキップ" : "Skip for now") &&
                !byname.count(localized ? "ランキング" : "Leaderboards"),
                "Fresh setup has a prominent Skip and a Continue that validates the draft");
            const auto open=logged_text();
            req(open.find(localized ? "未連携" : "Not linked")!=open.npos &&
                open.find(localized ? "新しいパイロット名" : "Name for a new pilot")!=open.npos &&
                open.find(localized ? "新しいパイロット名（任意）" : "Name for a new pilot (optional)")==open.npos,
                "A preselected draft is visibly unlinked and its name is not labeled optional");
            screenshot(localized ? "setup-online-ja" : "setup-online-en");
            wizard.update.package=setup::ReleasePackage{"99.0.0","fixture",std::string(64,'0'),1};
            wizard.update.notes={"Update fixture, never downloaded"};
            wizard.update.state=setup::LauncherUpdate::State::Available;
            wait();
            check_quick_position(localized,"99.0.0");
            req(target(notes_label(localized,"99.0.0"),0).y < target("Download and install",0).y,
                "Offered notes stay in header, update still has a separate download action");
            wizard.update.state=setup::LauncherUpdate::State::Current;
            wizard.update.package.reset();wizard.update.notes.clear();wait();
        }
        jp=ww/scale<700.f;
        wizard.launcher_japanese=jp;wait();
        focus_in(jp ? "ファイル設定へ進む" : "Continue to Files",content_window());
        press(jp ? ImGuiKey_GamepadFaceDown : ImGuiKey_Enter);
        const auto name_id=ImHashStr("##pilot-name",0,content_window()->ID);
        const auto required=logged_text();
        req(wizard.page==Page::OnlineSetup && wizard.onboarding_name_required &&
            (GImGui->ActiveId==name_id || GImGui->NavId==name_id) &&
            required.find(jp ? "共有するにはパイロット名を入力してください。" : "Enter a pilot name to turn on sharing.")!=required.npos &&
            wizard.preferences.score_queue().empty() && transport_calls==base_requests,
            "Continue with no name stays local, shows the requirement, and focuses the name");
        press(ImGuiKey_Escape);
        focus_in(jp ? "今はスキップ" : "Skip for now",content_window());
        press(jp ? ImGuiKey_GamepadFaceDown : ImGuiKey_Enter);
        req(wizard.page==Page::Files && wizard.preferences.get("online","launcher_setup","")=="complete" &&
            wizard.preferences.score_queue().empty() && !wizard.pilot_link.valid() && transport_calls==base_requests,
            "Keyboard/controller Skip reaches Files immediately without uploads, browse or verification");
        simple_files(jp);
        { setup::Wizard reopened(window,wizard.files);
          req(reopened.page==Page::Files && reopened.preferences.score_queue().empty(),"Explicit Skip is permanent for this profile"); }

        auto off_files=make_profile("unchecked-sharing-profile");
        setup::Wizard unchecked(window,off_files);
        setup_fixture(unchecked,true);
        click("スコアとリプレイを公開する");
        const auto opt_out=logged_text();
        req(!unchecked.onboarding_share && !byname.count("パイロットを作成") && !byname.count("既存のパイロットを連携") &&
            opt_out.find("新しいパイロット名")==opt_out.npos &&
            opt_out.find("後で連携できます")!=opt_out.npos && transport_calls==base_requests,
            "Unticking the draft hides both name and link and explains later access");
        click("ファイル設定へ進む");
        req(unchecked.page==Page::Files && unchecked.preferences.score_queue().empty() &&
            unchecked.preferences.get("online","launcher_setup","")=="complete" && transport_calls==base_requests,
            "Continue with unchecked sharing completes setup without a name, linking or permission");

        auto link_files=make_profile("link-only-profile");
        setup::Wizard link_only(window,link_files);
        setup_fixture(link_only,false);
        auto* content=content_window();
        req(content && byname.count("Link an existing pilot") && disabled("Create pilot"),"Linking is independent of sharing");
        type_pilot("Fresh draft");
        req(logged_text().find("Not linked")!=std::string::npos &&
            logged_text().find("Create here without a browser")!=std::string::npos,
            "A valid name stays visibly unlinked and identifies the separate browser step");
        req(std::string_view(link_only.pilot_name_draft)=="Fresh draft" && link_only.preferences.leaderboard_name().empty() &&
            !link_only.pilot_link.valid() && transport_calls==base_requests && !setup::fs::exists(link_files.home/"pilot.ini"),
            "Typing a name neither registers nor consents nor performs a request");
        click("Link an existing pilot");
        req(link_only.pilot_link.valid(),"Explicit link starts the isolated online action");
        link_only.pilot_link.wait();link_only.poll_scores();wait();
        req(link_only.page==Page::OnlineSetup && !link_only.score_settings_error.empty() &&
            transport_calls==base_requests+1 && upload_calls==0 && link_only.preferences.score_queue().empty(),
            "Offline link failure never uploads or disables Skip");
        fake_approved(link_only,"Linked Pilot");wait();
        req(!link_only.preferences.online_enabled("replay_uploads") && !link_only.preferences.online_enabled("score_uploads") &&
            link_only.preferences.score_queue().empty() && upload_calls==0 && byname.count("Manage pilot and devices") &&
            logged_text().find("Linked as Linked Pilot")!=std::string::npos,
            "Verified link alone configures the pilot but does not turn on sharing");
        click("Skip for now");
        req(link_only.page==Page::Files && link_only.pilot_linked(),"Files remains usable with linked account and sharing off");

        auto consent_files=make_profile("consent-profile");
        setup::Wizard consent(window,consent_files);
        setup_fixture(consent,true);
        consent.pairing_code="ABCD2345"; // Deliberate prior link is waiting on the browser fixture.
        consent.next_pilot_check=SDL_GetTicks()+60000;
        wait();
        req(consent.onboarding_share && consent.preferences.score_queue().empty() &&
            !consent.preferences.online_enabled("replay_uploads") &&
            logged_text().find("ブラウザーの承認待ち")!=std::string::npos,
            "Pending browser approval remains visible while the sharing checkbox is only a draft");
        click("ファイル設定へ進む");
        req(consent.page==Page::OnlineSetup && consent.preferences.score_queue().empty(),
            "A pending link without a name still requires one for explicit sharing");
        type_pilot("Pending Player");
        click("ファイル設定へ進む");
        const auto queue=consent.preferences.score_queue();
        req(consent.page==Page::Files && !queue.empty() && consent.pairing_code=="ABCD2345" && !consent.pilot_linked() &&
            consent.preferences.get("online","launcher_setup","")=="complete" &&
            consent.preferences.leaderboard_name()=="Pending Player" && consent.feedback.find("この端末に保存")!=std::string::npos,
            "Continue saves consent and the typed name, explains local storage, and does not wait for a link");
        const auto pending=queue/"test-run"/"run.tdr";
        setup::fs::create_directories(pending.parent_path());
        terra_replay::Tape tape;tape.fields=60;terra_replay::write(pending,tape);
        consent.poll_scores();
        req(setup::fs::exists(pending) && !consent.score_upload.valid() && upload_calls==0 && consent.local_pilot_runs==1,
            "An opted-in unlinked profile retains and counts its local run, but never uploads anonymously");
        consent.show_page(Page::Pilot);wait();
        req(logged_text().find("1件の対象リプレイ")!=std::string::npos,"Pilot shows the actual waiting-file count");
        click("戻る");
        { setup::Wizard reopened(window,consent_files);
          req(reopened.page==Page::Files && reopened.preferences.score_queue()==queue && setup::fs::exists(pending),
              "Reopening keeps existing consent and the exact local queue without the prompt"); }
        consent.next_score_check=0;
        fake_approved(consent,"Approved Pilot");
        req(consent.score_upload.valid(),"Approved link can now submit the opted-in local queue");
        consent.score_upload.wait();consent.poll_scores();
        req(upload_calls==1 && authenticated_uploads==1 && setup::fs::exists(pending) && consent.preferences.score_queue()==queue,
            "Only authenticated flag-enabled transfer reached the offline stub; failure keeps the queued run");

        auto old_files=make_profile("old-disabled-profile");
        setup::Preferences old(old_files.home/"settings.ini");old.initialize_leaderboard_defaults();
        const auto last=setup::fs::last_write_time(old_files.home/"settings.ini");
        { setup::Wizard older(window,old_files);
          req(older.page==Page::Files && older.preferences.score_queue().empty() &&
              setup::fs::last_write_time(old_files.home/"settings.ini")==last,
              "Old initialized, disabled and unlinked profile gets no prompt or rewrite"); }
        auto old_queue_files=make_profile("old-enabled-profile");
        setup::Preferences old_online(old_queue_files.home/"settings.ini");old_online.save_leaderboard_profile(true,"Existing Pilot");
        const auto keep=old_online.score_queue()/"kept";
        setup::fs::create_directories(keep);terra_replay::write(keep/"run.tdr",tape);
        { setup::Wizard older(window,old_queue_files);
          older.poll_scores();
          req(older.page==Page::Files && older.preferences.score_queue()==old_online.score_queue() &&
              setup::fs::exists(keep/"run.tdr") && !older.score_upload.valid()&&upload_calls==1,
              "Old opted-in unlinked queue is neither lost nor uploaded without authentication");
          setup_fixture(older,false);older.show_page(Page::Pilot);wait();type_pilot("Invalid@");
          scroll_to("Create pilot");
          req(disabled("Create pilot") && logged_text().find("1 eligible run saved")!=std::string::npos,
              "Invalid name cannot start a link or hide an existing queued run");
          scroll_to("Back");click("Back");older.show_page(Page::Pilot);std::fill_n(older.pilot_name_draft,sizeof older.pilot_name_draft,'\0');wait();
          scroll_to("Link an existing pilot");click("Link an existing pilot");older.pilot_link.wait();older.poll_scores();
          req(older.preferences.score_queue()==old_online.score_queue()&&setup::fs::exists(keep/"run.tdr")&&upload_calls==1,
              "Cancel, retry offline and failure preserve an existing queue without anonymous transfer"); }

        auto native_files=make_profile("native-created-profile");
        setup::Wizard native(window,native_files);
        setup_fixture(native,false);
        type_pilot("Native Fixture");
        permit_fake_native=true;
        scroll_to("Create pilot");click("Create pilot");
        req(native.pilot_link.valid(),"Explicit in-launcher Create starts only the native request");
        native.pilot_link.wait();native.poll_scores();wait();
        permit_fake_native=false;
        req(native_creates==1 && native.pilot_linked() && !native.opening_pilot && !native.creating_pilot &&
            native.preferences.leaderboard_name()=="Native Fixture" && native.preferences.score_queue().empty() &&
            !native.preferences.online_enabled("score_uploads")&&!native.preferences.online_enabled("replay_uploads")&&upload_calls==1&&
            logged_text().find("Linked as Native Fixture")!=std::string::npos,
            "Native account verifies and shows Linked without initiating a browser flow or enabling any upload");
        click("Continue to Files");
        req(native.page==Page::Files && !native.preferences.score_queue().empty() &&
            native.preferences.leaderboard_name()=="Native Fixture" && upload_calls==1,
            "Only explicit Continue with sharing on starts a queue for the verified native pilot");

        setup_fixture(wizard,false);
        const auto no_network_account=upload_calls.load();
        click("Leaderboards");click("Pilot");
        req(wizard.page==Page::Pilot && wizard.return_page==Page::Leaderboards &&
            !wizard.pilot_link.valid() && upload_calls==no_network_account,
            "After Skip, Leaderboards → Pilot is available even without media and never links automatically");
        press(ImGuiKey_GamepadFaceRight);
        req(wizard.page==Page::Leaderboards,"Gamepad Back returns Pilot to Leaderboards");
        click("Files");simple_files(false);
        std::cout<<"PASS first-run Skip/Continue, EN/JA header, offline failure, verified link without consent, authenticated queue only, profile migration.\n";
    };
    verify_first_run();
    if (argc>=9) {
        const bool saturn_first=std::string_view(argv[8])=="saturn-first";
        using setup::Game;
        wait();
        check_quick_position(false);
        req(disabled("Play###quick-play") && disabled("##quick-edition"),"Fresh quick play is visibly unavailable");
        req(!byname.count("Play") && byname.count("Leaderboards"),"Only Files/Leaderboards are offered before a game import");
        simple_files(false);
        auto import=[&](const char* media, Game edition, arcade::ZipKind kind) {
            wizard.start_import(media,edition,kind);
            req(wizard.import_job.valid(),"Fixture import started");
            const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(45);
            while(wizard.import_job.valid() && std::chrono::steady_clock::now()<until) {
                wizard.poll_import();
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            req(!wizard.import_job.valid() && wizard.error_message.empty(),"Import must complete successfully");
            wait();
            req(wizard.page==setup::Page::Files && !wizard.game_process && !wizard.pilot_link.valid() &&
                !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup),"Import stays on Files with no launch or prompt");
            req(byname.count("Play") && byname.count("Leaderboards") && byname.count("Choose PlayStation disc"),
                "Successful import reveals tabs and keeps optional ship visible");
            req(!byname.count("Optional: Join the leaderboard") && !byname.count("Create pilot") && !byname.count("Link an existing pilot"),
                "Files has no sharing or account prompt");
            req(disabled("Play###quick-play")==false,"Verify quick Play enabled by an imported edition");
            simple_files(false);
        };
        auto arcade_import=[&]{ import(saturn_first ? argv[6] : argv[5], Game::Arcade,
                                      saturn_first ? arcade::ZipKind::Bios : arcade::ZipKind::Game);
            req(wizard.arcade_verified && has_tick("Choose BIOS ZIP") && has_tick("Choose Arcade Game ZIP"),
                "Real verified pair produces both green ticks"); };
        auto saturn_import=[&]{ import(argv[7], Game::Saturn, arcade::ZipKind::Auto);
            req(wizard.has_saturn && wizard.feedback=="Sega Saturn is ready to play.","Saturn ready status"); };
        if (saturn_first) {
            saturn_import();
            req(wizard.play_edition==Game::Saturn,"Saturn is the only possible first selection");
            click("##quick-edition");
            req(disabled("Arcade (ST-V)")&&!disabled("Sega Saturn"),"Unavailable Arcade cannot be selected through quick play");
            press(ImGuiKey_Escape);
            arcade_import();
        } else {
            arcade_import();
            req(wizard.play_edition==Game::Arcade,"Arcade is the only possible first selection");
            saturn_import();
        }
        req(wizard.play_edition==Game::Arcade && !wizard.play_edition_chosen,
            "When both are installed Arcade is the first-use default");
        if (argc==10) {
            import(argv[9],Game::PlayStation,arcade::ZipKind::Auto);
            req(wizard.has_oubu && has_tick("Choose PlayStation disc"),
                "Optional ship verifies in-place without interrupting Play");
        }
        click("##quick-edition");
        press(ImGuiKey_GamepadDpadDown);press(ImGuiKey_GamepadFaceDown);
        req(wizard.play_edition==Game::Saturn && wizard.page==setup::Page::Files && !wizard.game_process,
            "Controller changes the header edition without launching or leaving Files");
        press(ImGuiKey_GamepadR1);
        req(wizard.page==setup::Page::Ready && byname.count("Launch Terra Diver (Saturn)"),
            "Play tab reflects the header selection");
        click("Arcade (ST-V)");
        req(wizard.play_edition==Game::Arcade && byname.count("Launch Terra Diver (Arcade)"),
            "Play tab can change the shared selection");
        click("Files");
        req(has_tick("Choose BIOS ZIP")&&has_tick("Choose Arcade Game ZIP"),"Re-entering Files retains verified tick state");
        req(!wizard.game_process,"Neither import nor edition selection launched gameplay");

        simple_files(false);
        req(!byname.count("Share scores and replays") && !byname.count("Create pilot") && !byname.count("Link an existing pilot"),
            "No leaderboard disclosure reappears on Files");
        screenshot("import-complete");
        click("Play###quick-play");
        req(!wizard.game_process && wizard.error_message=="Game program missing. Reinstall Terra Diver Enhanced Edition.",
            "Only an explicit Play press tries to start the selected edition (no fixture executable)");
        std::cout<<"PASS real Arcade and Saturn imports, verified checkmarks, stay on Files, unified quick Play, offline Pilot consent.\n";
        return 0;
    }
    auto eight_levels=[&] {
        const auto y=target("1",0).y;
        for(int i=2;i<=8;++i)
            req(target(std::to_string(i),0).y==y,"Eight visible difficulty segments");
    };
    auto verify_hud_layout=[&](bool compact) {
        for (bool jp : {false,true}) {
            wizard.launcher_japanese=jp;
            wizard.show_page(setup::Page::Hud);
            wait();
            const char* left=jp ? "左下" : "Bottom left";
            const char* right=jp ? "右下" : "Bottom right";
            const char* top=jp ? "上中央" : "Top centre";
            const char* visible=jp ? "オン" : "On";
            if (!compact)
                req(target(left,0).y < target(left,1).y && target(top,0).y < target(top,1).y,
                    "Rank and Next Extend are separate groups");
            req(!byname.count("Boss Health") && !byname.count("ボスの体力"),"No placeholder boss health control");
            if (compact) {
                ImGuiWindow* content=nullptr;
                for (auto* w : GImGui->Windows)
                    if (w->Active && std::string_view(w->Name).find("/content")!=std::string_view::npos)
                        content=w;
                req(content && content->ScrollMax.y>0,"Compact HUD only scrolls its content");
                auto pt=content->InnerRect.GetCenter();
                auto scroll=[&]{frame([&]{io.AddMousePosEvent(pt.x,pt.y);io.AddMouseWheelEvent(0,-1);});};
                scroll();scroll();wait();
                req(byname.count(top)&&byname.count(left),"Compact scroll reaches positioning controls");
                for(int i=0;i<5;++i) scroll();
                wait();
                req(target(visible,0).y < content->InnerRect.Max.y,"Compact scroll reaches Hitboxes");
            } else {
                req(target(visible,0).y > target(right,1).y, "Hitboxes is a separate third group");
            }
            screenshot(jp ? "grouped-hud-ja" : "grouped-hud-en");
            if (!compact) {
                const auto hits=jp ? "攻撃やダメージの当たり判定を表示します。" : "Show attack and damage areas.";
                auto hover_tip=[&](const char* label,int index,const char* expected) {
                    const auto pos=target(label,index);
                    log_controls=true;
                    for(int i=0;i<8;++i) frame([&]{io.AddMousePosEvent(pos.x,pos.y);});
                    log_controls=false;
                    req(drawn_text.find(expected)!=std::string::npos,"Hovered HUD control owns the expected tooltip");
                    if(std::string_view(expected)!=hits)
                        req(drawn_text.find(hits)==std::string::npos,"An earlier focused Hitboxes row cannot override this tooltip");
                };
                hover_tip(visible,0,hits);
                hover_tip(jp ? "数値" : "Number",0,jp ? "ランクを数値、グラフ、または両方" : "Shows Rank as a number");
                hover_tip(jp ? "実数" : "Absolute",0,jp ? "実数は0〜255、割合は0〜100" : "Absolute shows 0–255");
                hover_tip(left,0,jp ? "ゲーム画面の中でランクの位置" : "Place Rank inside the game picture");
                hover_tip(top,1,jp ? "次のエクステンドに必要な得点" : "Shows the score needed for the next extra life");
                hover_tip(jp ? "塗りつぶし" : "Filled",0,jp ? "細い線、太い線、半透明" : "Choose thin lines, thick outlines");
                const auto id=byname.at(jp ? "数値" : "Number").front();
                ImGuiWindow* content=nullptr;
                for (auto* w : GImGui->Windows)
                    if(w->Active && std::string_view(w->Name).find("/content")!=std::string_view::npos) content=w;
                req(content!=nullptr,"Focus HUD choice in the real controls child");
                ImGui::FocusWindow(content);
                auto rect=boxes.at(id);rect.Translate({-content->Pos.x,-content->Pos.y});
                ImGui::SetNavID(id,ImGuiNavLayer_Main,content->NavRootFocusScopeId,rect);
                ImGui::SetNavCursorVisible(true);
                GImGui->NavHighlightItemUnderNav=true;
                log_controls=true;
                for(int i=0;i<8;++i) frame();
                log_controls=false;
                req(drawn_text.find(jp ? "ランクを数値、グラフ、または両方" : "Shows Rank as a number")!=std::string::npos
                    && drawn_text.find(hits)==std::string::npos,"Focused Rank shows its own tooltip, not the hovered hitbox");
            }
        }
        wizard.launcher_japanese=false;
        wizard.show_page(setup::Page::Ready);
        wait();
    };
    auto verify_window_size=[&] {
        using namespace terra_window_size;
        int before_w=0,before_h=0,after_w=0,after_h=0;
        SDL_GetWindowSize(window,&before_w,&before_h);
        const auto available=usable_client(window);
        req(fits({320,240},available) && !fits({3200,2400},available),"Dummy display gives both fitting and too-large presets");
        const auto settings=path/"settings.ini";
        for (bool jp : {false,true}) {
            wizard.launcher_japanese=jp;
            wizard.show_page(setup::Page::Graphics);wait();
            click("Windowed");
            const auto* content=content_window();
            req(content && !boxes.count(ImHashStr("##output-resolution",0,content->ID)) &&
                target("Windowed",0).y < target("##game-window-size",0).y,
                "Windowed shows only Window size directly below the mode selector");
            click("##game-window-size");
            req(!disabled("1x (320x240)"),"1x fits active work area");
            click("1x (320x240)");
            req(setup::Preferences(settings).get("display",key,"")=="1x","Save a windowed-only preset");
            focus_in("Windowed",content_window());
            press(jp ? ImGuiKey_RightArrow : ImGuiKey_GamepadDpadRight);
            press(jp ? ImGuiKey_Enter : ImGuiKey_GamepadFaceDown);
            req(wizard.window_mode==terra_window::Borderless,"Keyboard/controller switches to Borderless");
            req(target("##output-resolution",0).y>target("Borderless",0).y,"Borderless offers fullscreen resolution");
            click("Full screen");
            bool showed_size = false;
            for (auto* w : GImGui->Windows)
                if (w->Active && std::string_view(w->Name).find("/content")!=std::string_view::npos)
                    showed_size = showed_size || boxes.count(ImHashStr("##game-window-size",0,w->ID));
            req(!showed_size && target("##output-resolution",0).y>target("Full screen",0).y,
                "Full screen swaps to the resolution selector directly below the mode row");
            log_controls=true;frame();log_controls=false;
            req(drawn_text.find(jp ? "全画面の解像度" : "Fullscreen resolution")!=std::string::npos,
                "Fullscreen resolution has the localized label");
            click(jp ? "プレイ" : "Play");
            req(setup::Preferences(settings).get("display",key,"")=="1x","Full-screen choices did not rewrite window size");
            wizard.show_page(setup::Page::Graphics);wait();
            click("Windowed");
            click("##game-window-size");
            auto* popup=GImGui->OpenPopupStack.back().Window;
            const auto pt=popup->InnerRect.GetCenter();
            for(int i=0;i<8;++i) frame([&]{io.AddMousePosEvent(pt.x,pt.y);io.AddMouseWheelEvent(0,-1);});
            wait();
            req(disabled("10x (3200x2400)"),"Oversize preset is greyed out on this display");
            screenshot(jp ? "window-size-ja" : "window-size-en");
            press(ImGuiKey_Escape);
            click("##game-window-size");
            click(jp ? "カスタム" : "Custom");
            req(setup::Preferences(settings).get("display",key,"")=="custom","Custom remains reachable");
            click(jp ? "プレイ" : "Play");
        }
        wizard.launcher_japanese=false;
        wizard.show_page(setup::Page::Ready);wait();
        SDL_GetWindowSize(window,&after_w,&after_h);
        req(before_w==after_w && before_h==after_h,"Launcher window isn't resized by the game setting");
    };
    auto verify_output_modes=[&] {
        using namespace setup::output_resolution;
        setup::Preferences ini(path/"launcher.ini");
        ini.set("display","output_resolution","1080p");
        ini.save();
        wizard.load_choices();
        req(wizard.output_size==Mode{1920,1080},"Legacy 1080p opens as 1920x1080");
        wizard.output_modes.id=SDL_GetDisplayForWindow(window);
        wizard.output_modes.desktop={3840,2160};
        wizard.output_modes_refresh=Uint64(-1);
        std::vector<Mode> reported={{1920,1080},{1920,1080},{3840,2160},{320,240},{640,480},{0,0}};
        for (int i=0;i<24;++i) reported.push_back({1000+i*23,700+i*7});
        wizard.output_modes.modes=terra_output::distinct_modes(reported);
        for (bool japanese : {false,true}) {
            wizard.launcher_japanese=japanese;
            wizard.show_page(setup::Page::Graphics);wait();
            click(japanese ? "Full screen" : "Borderless");
            click("##output-resolution");
            req(ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup),"Output list opened");
            auto* popup=GImGui->OpenPopupStack.back().Window;
            req(popup && popup->ScrollMax.y>100 && popup->Size.y<340,"Output list has bounded height and scrolls");
            req(!byname.count("854x480"),"Unreported sizes are not offered");
            if (byname.count("1920x1080"))
                req(byname.at("1920x1080").size()==1,"Refresh variants must collapse to one resolution");
            const auto pt=ImVec2((popup->InnerRect.Min.x+popup->InnerRect.Max.x)*.5f,(popup->InnerRect.Min.y+popup->InnerRect.Max.y)*.5f);
            for (int tick=0;tick<16;++tick)
                frame([&] { io.AddMousePosEvent(pt.x,pt.y);io.AddMouseWheelEvent(0,-1); });
            wait();
            req(popup->Scroll.y>100 && byname.count("320x240"),"Scrolling reaches the reported 240p CRT mode");
            screenshot(japanese ? "output-modes-ja" : "output-modes-en");
            click("320x240");
            req(wizard.output_size==Mode{320,240} && load_mode(path)==Mode{320,240},"Selecting low resolution persists dimensions");
            wizard.output_modes.modes={{3840,2160},{1920,1080}};
            wait();
            req(wizard.output_size==Mode{320,240} && load_mode(path)==Mode{320,240},"Display fallback must not erase preference");
            screenshot(japanese ? "output-fallback-ja" : "output-fallback-en");
            click("##output-resolution");
            req(!byname.count("320x240"),"Saved unavailable preset must not appear as a known choice");
            click(japanese ? "ネイティブ" : "Native");
            req(load_mode(path)==native_mode,"Choosing Native clears the requested size");
            wizard.output_modes.modes=terra_output::distinct_modes(reported);
            wait();click("##output-resolution");
            if (japanese) {
                press(ImGuiKey_DownArrow);press(ImGuiKey_Enter);
            } else {
                press(ImGuiKey_GamepadDpadDown);press(ImGuiKey_GamepadFaceDown);
            }
            req(load_mode(path)==Mode{3840,2160},
                "Keyboard and controller navigate from the focused Native row and choose the next size");
            click("Windowed");
            req(!boxes.count(ImHashStr("##output-resolution",0,content_window()->ID)) &&
                load_mode(path)==Mode{3840,2160},"Windowed hides but does not rewrite fullscreen preference");
            click("Borderless");
            req(wizard.output_size==Mode{3840,2160} && target("##output-resolution",0).y>target("Borderless",0).y,
                "Restoring fullscreen makes the remembered preference available again");
        }
        auto* env=SDL_CreateEnvironment(false);
        req(configure_child_mode(env,{320,240}) && std::string_view(SDL_GetEnvironmentVariable(env,env_key))=="320x240",
            "Child receives requested dimensions");
        req(configure_child_mode(env,native_mode) && !SDL_GetEnvironmentVariable(env,env_key),"Native removes inherited cap");
        SDL_DestroyEnvironment(env);
        wizard.launcher_japanese=false;
        wizard.show_page(setup::Page::Ready);wait();
    };
    auto verify_board_categories=[&] {
        using namespace setup;
        for (bool jp : {false,true}) {
            const char* fixed=jp?"修正版":"Fixed";
            const char* original=jp?"オリジナル":"Original";
            const char* label=jp?"ボムの得点バグ":"Bomb scoring bugs";
            const char* help=jp?"ルールの説明":"About the rules";
            Wizard profile(window,make_profile(jp?"board-ja":"board-en"));
            const auto profile_settings=profile.files.home/"settings.ini";
            const std::string original_setting="[game]\nscoring_fixes = false\n";
            write_settings_file(profile_settings,original_setting);
            profile.has_arcade=true;profile.has_saturn=true;
            profile.show_page(Page::Ready);
            setup_fixture(profile,jp);
            permit_fake_boards=true;
            auto wait_row=[&](const char* want) {
                const auto past=std::chrono::steady_clock::now()+std::chrono::seconds(3);
                while (logged_text().find(want)==std::string::npos) {
                    if (std::chrono::steady_clock::now()>=past) {
                        std::cerr<<"Expected "<<want<<": "<<drawn_text<<"\n";
                        throw std::runtime_error("Expected route-specific mocked score row");
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(4));
                }
            };
            auto reveal=[&](const char* control) {
                for (int i=0;i<12;++i) {
                    auto* cw=content_window();
                    if (byname.count(control) && cw->InnerRect.Contains(target(control,0))) return;
                    const auto centre=cw->InnerRect.GetCenter();
                    frame([&]{io.AddMousePosEvent(centre.x,centre.y);io.AddMouseWheelEvent(0,-1);});
                    wait();
                }
                throw std::runtime_error(std::string{"Score control clipped: "}+control);
            };
            auto score_action=[&](const char* control) { reveal(control); click(control); };
            auto assert_controls=[&] {
                const auto report=logged_text();
                req(report.find(label)!=std::string::npos,"Exact localized bomb-bug filter heading");
                for (const char* name : {original,fixed,help}) {
                    reveal(name);
                    const auto& rect=boxes.at(byname.at(name).front());
                    req(rect.Max.x<=content_window()->InnerRect.Max.x,"No horizontally clipped board filter control");
                }
            };
            unsigned requests=board_queries[0][1].load();
            click(jp?"ランキング":"Leaderboards");
            wait_row("Arcade Fixed QA");
            req(board_queries[0][1]>requests && profile.top_scoring_fixes[0]==1,"Fresh Arcade Top 10 fetches Fixed");
            assert_controls();
            screenshot(jp?"leaderboards-top-ja":"leaderboards-top-en");
            score_action(original);wait_row("Arcade Original QA");
            score_action("Sega Saturn");wait_row("Saturn Fixed QA");
            score_action("Arcade");wait_row("Arcade Original QA");
            req(profile.top_scoring_fixes[0]==0 && profile.top_scoring_fixes[1]==1,"Top 10 preserves independent edition selection");
            click("Full leaderboard");wait_row("Arcade Fixed QA");
            req(profile.board_scoring_fixes[0]==1,"Full leaderboard has its own Fixed starting view");
            assert_controls();
            screenshot(jp?"leaderboards-full-ja":"leaderboards-full-en");
            score_action(original);wait_row("Arcade Original QA");
            auto pick_edition=[&](const char* name) {
                ImGui::SetScrollY(content_window(),0.f);wait();
                const auto id=ImHashStr("Edition",0,content_window()->ID);
                if (!byname.count("Edition") && boxes.count(id)) byname["Edition"]={id};
                target("Edition",0);
                click("Edition");
                click(name);
            };
            pick_edition("Sega Saturn");wait_row("Saturn Fixed QA");
            score_action(original);wait_row("Saturn Original QA");
            pick_edition("Arcade");wait_row("Arcade Original QA");
            pick_edition("Sega Saturn");wait_row("Saturn Original QA");
            req(profile.board_scoring_fixes[0]==0 && profile.board_scoring_fixes[1]==0 &&
                profile.top_scoring_fixes[1]==1, "Full board editions persist without modifying Top 10");
            for (int ed=0; ed<2; ++ed) for (int fix=0; fix<2; ++fix)
                req(board_queries[ed][fix]>0,"All categories retain the canonical leaderboard routes");
            std::ifstream saved(profile_settings);
            const std::string actual{std::istreambuf_iterator<char>{saved},std::istreambuf_iterator<char>{}};
            req(actual==original_setting,"Leaderboard filters never rewrite game scoring preference");
            permit_fake_boards=false;
            shown=&wizard;wait();
        }
        std::cout<<"PASS EN/JA Arcade and Saturn Fixed defaults, explicit Original, mocked routes/rows and untouched game settings.\n";
    };
    verify_board_categories();
    auto verify_tab_order=[&] {
        // Keep a private unresolved request so tab activation makes no network call.
        std::promise<setup::ReplayBoard> offline_board;
        wizard.top_tens[1].request=offline_board.get_future();
        for (bool japanese : {false,true}) {
            wizard.launcher_japanese=japanese;wait();
            const char* board=japanese ? "ランキング" : "Leaderboards";
            const char* files=japanese ? "ファイル" : "Files";
            const auto& left=boxes.at(byname.at(board).front());
            const auto& right=boxes.at(byname.at(files).front());
            req(left.Min.y==right.Min.y && right.Min.x-left.Max.x>=0 && right.Min.x-left.Max.x<=3,
                "Leaderboards immediately left of Files");
            screenshot(japanese ? "navigation-tabs-ja" : "navigation-tabs-en");
            click(board);
            req(wizard.page==setup::Page::Leaderboards,"Leaderboard tab reachable by mouse");
            press(ImGuiKey_GamepadR1);
            req(wizard.page==setup::Page::Files,"Right shoulder moves from Leaderboards to Files");
            press(ImGuiKey_GamepadL1);
            req(wizard.page==setup::Page::Leaderboards,"Left shoulder moves from Files to Leaderboards");
            // Give the visible Files tab keyboard focus, without changing the page.
            auto* nav=ImGui::FindWindowByName("###setup");
            ImGui::FocusWindow(nav);
            auto id=byname.at(files).front();
            auto rect=boxes.at(id);
            rect.Translate({-nav->Pos.x,-nav->Pos.y});
            ImGui::SetNavID(id, ImGuiNavLayer_Main, nav->NavRootFocusScopeId, rect);
            ImGui::SetNavCursorVisible(true);
            press(ImGuiKey_Enter);
            req(wizard.page==setup::Page::Files,"Keyboard activates Files next to Leaderboards");
            click(japanese ? "プレイ" : "Play");
        }
        wizard.launcher_japanese=false;wait();
    };
    if (ww/scale<700) {
        wizard.has_arcade=true;wizard.show_page(setup::Page::Ready);wait();
        verify_tab_order();
        for (bool jp : {false,true}) {
            wizard.launcher_japanese=jp;wait();
            check_quick_position(jp);
            no_banner();
            eight_levels();
            screenshot(jp ? "compact-play-ja" : "compact-play-en");
            ImGuiWindow* content=nullptr;
            for (auto* w : GImGui->Windows)
                if (w->Active && std::string_view(w->Name).find("/content")!=std::string_view::npos)
                    content=w;
            req(content != nullptr, "Compact Play content found");
            auto pt=content->InnerRect.GetCenter();
            for (int x=0;x<5;++x) frame([&] { io.AddMousePosEvent(pt.x,pt.y);io.AddMouseWheelEvent(0,-1); });
            wait();
            const auto launch=target(jp ? "Terra Diver を起動（アーケード版）" : "Launch Terra Diver (Arcade)",0);
            req(launch.y < content->InnerRect.Max.y && launch.y > content->InnerRect.Min.y,
                "Compact Play scrolling reaches the Launch action");
            const char* pilot_action=jp ? "設定する" : "Set up pilot";
            const auto link=target(pilot_action,0);
            req(link.y>launch.y && link.y<content->InnerRect.Max.y && std::abs(link.x-launch.x)<120,
                "Compact contextual pilot link is reachable below the centred Launch button");
            screenshot(jp ? "compact-play-bottom-ja" : "compact-play-bottom-en");
            const auto before=transport_calls.load();
            focus_in(pilot_action,content);
            press(jp ? ImGuiKey_GamepadFaceDown : ImGuiKey_Enter);
            req(wizard.page==setup::Page::Pilot && transport_calls==before,
                "Compact keyboard/controller pilot link navigates without touching the account");
            press(jp ? ImGuiKey_GamepadFaceRight : ImGuiKey_Escape);
            req(wizard.page==setup::Page::Ready,"Compact Pilot respects keyboard/controller Back");
            click(jp ? "ファイル" : "Files");
            req(!has_tick(jp ? "BIOSのZIPを選ぶ" : "Choose BIOS ZIP"),"No green tick on unverified fixture");
            screenshot(jp ? "compact-files-ja" : "compact-files-en");
            click(jp ? "プレイ" : "Play");
        }
        verify_hud_layout(true);
        for (bool jp : {false,true}) {
            wizard.launcher_japanese=jp;wizard.show_page(setup::Page::Graphics);wait();
            click("Windowed");
            const float modes=target("Windowed",0).y;
            req(target("##game-window-size",0).y>modes,"Compact Window size is directly below display mode");
            click("Borderless");
            req(target("##output-resolution",0).y>modes,"Compact fullscreen resolution fits in the same position");
            screenshot(jp ? "compact-fullscreen-ja" : "compact-fullscreen-en");
        }
        std::cout<<"PASS EN/JA compact Files, eight Play options, HUD scroll and wrapped navigation.\n";
        return 0;
    }
    for (bool japanese : {false,true}) {
        wizard.launcher_japanese=japanese;
        wizard.show_page(setup::Page::Files);
        wait();
        check_quick_position(japanese);
        simple_files(japanese);
        const char* bios=japanese ? "BIOSのZIPを選ぶ" : "Choose BIOS ZIP";
        const char* arcade=japanese ? "アーケードゲームのZIPを選ぶ" : "Choose Arcade Game ZIP";
        const char* saturn=japanese ? "サターン版のディスクフォルダーを選ぶ" : "Choose Saturn disc folder";
        req(target(bios,0).y < target(arcade,0).y,"BIOS before the Arcade game ZIP");
        if (ww/scale > 770) {
            req(target(bios,0).x < target(saturn,0).x,"Keep two independent setup columns");
            req(target(bios,0).y == target(saturn,0).y,"Align Arcade and Saturn actions");
        }
        req(!has_tick(bios) && !has_tick(arcade),"Fresh unvalidated choices have no ticks");
        screenshot(japanese ? "files-ja" : "files-en");
        wizard.pad_mode=true; wizard.browse_folder=path;
        click(bios);
        req(wizard.choosing_path && wizard.file_dialog==setup::FileDialog::ArcadeBiosZip,"BIOS opens BIOS file picker");
        wizard.close_picker();wait();click(arcade);
        req(wizard.choosing_path && wizard.file_dialog==setup::FileDialog::ArcadeGameZip,"Arcade game opens game file picker");
        wizard.close_picker();wait();click(saturn);
        req(wizard.choosing_path && wizard.file_dialog==setup::FileDialog::SaturnFolder,"Saturn still uses a folder");
        wizard.close_picker();wizard.pad_mode=false;
        const auto bios_fixture=path/"stvbios.zip", game_fixture=path/"sokyugrt.zip";
        std::ofstream(bios_fixture) << "fake UI verified-path fixture";
        std::ofstream(game_fixture) << "fake UI verified-path fixture";
        wizard.arcade_files.bios=bios_fixture; // Existing backend selection QA covers actual hashes.
        wait();
        req(has_tick(bios) && !has_tick(arcade),"Only the already validated BIOS path gets a tick");
        screenshot(japanese ? "files-bios-ready-ja" : "files-bios-ready-en");
        wizard.pad_mode=true;
        click(bios);
        req(wizard.choosing_path && wizard.file_dialog==setup::FileDialog::ArcadeBiosZip,
            "Checked BIOS remains reselectable");
        wizard.close_picker();wizard.pad_mode=false;
        wizard.arcade_files.game=game_fixture;
        frame([&] { io.AddMousePosEvent(5,5); });
        wait();
        req(has_tick(bios) && has_tick(arcade),"Both validated paths have ticks");
        screenshot(japanese ? "files-both-ready-ja" : "files-both-ready-en");
        setup::fs::remove(game_fixture);
        wait();
        req(has_tick(bios) && !has_tick(arcade),"A disappeared file loses its tick");
        wizard.arcade_files={};
    }
    wizard.launcher_japanese=false;
    wizard.has_arcade=true;wizard.has_saturn=false;wizard.show_page(setup::Page::Ready);wait();
    req(wizard.play_edition==setup::Game::Arcade,"Only Arcade defaults to Arcade");
    click("Arcade (ST-V)");
    press(ImGuiKey_RightArrow);press(ImGuiKey_Enter);
    req(wizard.play_edition==setup::Game::Saturn,"Keyboard selection must not launch");
    press(ImGuiKey_GamepadDpadLeft);press(ImGuiKey_GamepadFaceDown);
    req(wizard.play_edition==setup::Game::Arcade,"Controller selection must not launch");
    click("Sega Saturn");req(wizard.play_edition==setup::Game::Saturn,"Mouse selection must not launch");
    req(!wizard.game_process && byname.count("Set up Sega Saturn"),"Missing Saturn should offer setup");
    click("Set up Sega Saturn");req(wizard.page==setup::Page::Files,"Setup should land on Files");
    req(GImGui->NavId==byname.at("Choose Saturn disc folder").front(),"Must focus selected missing edition");
    click("Play");req(wizard.play_edition==setup::Game::Saturn,"Selection survives Files to Play");
    wizard.has_saturn=true;wait();
    eight_levels();
    click("5");
    req(setup::Preferences(path/"settings.ini").get("game","saturn_difficulty","")=="5","Saturn value persisted");
    click("Arcade (ST-V)");eight_levels();click("6");
    press(ImGuiKey_RightArrow);press(ImGuiKey_Enter);
    req(setup::Preferences(path/"settings.ini").get("game","arcade_difficulty","")=="7","Arcade difficulty persisted");
    req(setup::Preferences(path/"settings.ini").get("game","saturn_difficulty","")=="5","Arcade must not alter Saturn");
    auto scoring_selected=[&](const char* label) {
        const auto rect=boxes.at(byname.at(label).front());
        for (auto* list : ImGui::GetDrawData()->CmdLists)
            for(const auto& v : list->VtxBuffer)
                if (v.col==ImGui::GetColorU32(terra_menu::color(pause_theme::gold)) &&
                    (std::abs(v.pos.x-rect.Min.x) < .1f || std::abs(v.pos.x-rect.Max.x) < .1f) &&
                    std::abs(v.pos.y-(rect.Max.y-3.f)) < .1f)
                    return true;
        return false;
    };
    auto scoring_above_launch=[&](const char* score,const char* launch) {
        log_controls=true; frame(); log_controls=false;
        const auto& check=boxes.at(byname.at(score).front());
        const auto& button=boxes.at(byname.at(launch).front());
        const auto title=drawn_text.find(wizard.launcher_japanese
            ? "ボムの得点バグ" : "Bomb scoring bugs");
        const auto context=drawn_text.find(wizard.launcher_japanese
            ? "発売時のアーケード/サターンのルール" : "released Arcade/Saturn rules");
        const auto detail=drawn_text.find(wizard.launcher_japanese
            ? "抜けていたボムボーナスが入り、1回の上限は32,000点です。"
            : "Restores skipped bomb bonuses, caps each at 32,000, and lets you carry more than seven bombs.");
        req(title != std::string::npos && context != std::string::npos && detail != std::string::npos &&
            title < context && context < detail,
            "Bomb scoring bugs precedes the scoring rules and separate factual fix details");
        req(byname.at(score).size()==1 && button.Min.y-check.Max.y >= 53 && button.Min.y-check.Max.y < 126,
            "Both scoring descriptions retain breathing room before the selected launch action");
    };
    auto pilot_caption=[&](const char* expected,const char* link) {
        log_controls=true;frame();log_controls=false;
        req(drawn_text.find(expected)!=std::string::npos && drawn_text.find("Launching with")==std::string::npos &&
            byname.count(link)==1 && byname.at(link).size()==1,
            "Contextual Play shows the saved pilot status and exactly one in-app link");
        const auto& action=boxes.at(byname.at(link).front());
        const auto* content=content_window();
        req(action.Min.x >= content->InnerRect.Min.x && action.Max.x <= content->InnerRect.Max.x,
            "Pilot line stays within the contextual Play content");
    };
    pilot_caption("(No pilot set up, ","Set up pilot");
    std::copy_n("Uncommitted draft",18,wizard.pilot_name_draft);
    pilot_caption("(No pilot set up, ","Set up pilot");
    const auto before_link=transport_calls.load();
    const auto before_settings=setup::fs::last_write_time(path/"settings.ini");
    click("Set up pilot");
    req(wizard.page==setup::Page::Pilot && wizard.return_page==setup::Page::Ready &&
        !wizard.pilot_link.valid() && transport_calls==before_link &&
        setup::fs::last_write_time(path/"settings.ini")==before_settings,
        "Set up pilot opens the in-app Pilot area without browsing, network or settings writes");
    click("Back");
    scoring_above_launch("Fixed","Launch Terra Diver (Arcade)");
    req(scoring_selected("Fixed") && !scoring_selected("Original") &&
        setup::Preferences(path/"settings.ini").get("game","scoring_fixes","").empty(),
        "Unset profile shows Fixed without writing it");
    screenshot("play-arcade-en");
    click("Sega Saturn");
    req(scoring_selected("Fixed"),"Unset Saturn also shows Fixed");
    click("Original");
    click("Arcade (ST-V)");
    req(scoring_selected("Original") && setup::Preferences(path/"settings.ini").get("game","scoring_fixes","")=="false",
        "Explicit Original persists across editions");
    click("Original");press(ImGuiKey_GamepadDpadRight);press(ImGuiKey_GamepadFaceDown);
    req(scoring_selected("Fixed") && setup::Preferences(path/"settings.ini").get("game","scoring_fixes","")=="true",
        "Controller activates Fixed and writes the same scoring key");
    click("HUD");
    req(wizard.rank_units==int(terra_rank::Units::Percentage),"Fresh profile should display percentage");
    click("Absolute");click("Play");click("HUD");
    req(wizard.rank_units==int(terra_rank::Units::Absolute),"Explicit Absolute survives re-entry");
    req(!byname.count("Wireframe"),"Style hidden while hitboxes off");
    click("On");
    req(setup::Preferences(path/"settings.ini").get("display","hitboxes","")=="true","Hitboxes persists same host setting");
    click("Thick outline");
    req(setup::Preferences(path/"settings.ini").get("display","hitboxes_style","")=="thick-outline","Thick style");
    click("Filled");click("Off",2);
    req(!byname.count("Filled"),"Disabled overlay hides style without erasing it");
    click("On");req(setup::Preferences(path/"settings.ini").get("display","hitboxes_style","")=="filled","Filled style retained");
    using Extend = terra_extend::Position;
    click("Bottom left",1);
    req(wizard.next_extend_position==Extend::Off, "Next Extend cannot occupy Rank's bottom-left position");
    click("Top centre",1);
    req(wizard.next_extend_position==Extend::TopCenter, "Next Extend can occupy an unused slot");
    click("Top centre",0);
    req(wizard.rank_location==terra_rank::BottomLeft, "Rank cannot move into Next Extend's position");
    click("Off",0);click("Top centre",0);
    req(wizard.rank_location==terra_rank::BottomLeft, "Stored Rank slot cannot claim active Next Extend");
    click("Bottom right",0);
    click("Graph");
    press(ImGuiKey_GamepadDpadRight);press(ImGuiKey_GamepadFaceDown);
    req(wizard.rank==int(terra_rank::Display::Both),"Controller can re-enable Rank in a free position");
    click("Play");
    const auto settings=path/"settings.ini";
    req(setup::Preferences(settings).get("display","next_extend","")=="true" &&
        setup::Preferences(settings).get("display",terra_extend::position_key,"")=="top-center" &&
        setup::Preferences(settings).get("display","rank_hud_location","")=="bottom-right",
        "Position and legacy checkbox share the existing profile");
    verify_hud_layout(false);
    setup::Preferences old(settings);
    old.set("display",terra_extend::position_key,"");
    old.set("display","next_extend","true");
    old.save();
    using ProfileClock=setup::fs::file_time_type::clock;
    setup::fs::last_write_time(settings,ProfileClock::now()-std::chrono::hours(5));
    const auto stamp=setup::fs::last_write_time(settings);
    click("HUD");
    req(wizard.next_extend_position==Extend::BottomLeft, "Legacy true uses free bottom-left when Rank occupies right");
    click("Play");
    req(setup::fs::last_write_time(settings)==stamp &&
        setup::Preferences(settings).get("display",terra_extend::position_key,"").empty(),
        "Opening and leaving HUD does not write any of the profile");
    old.set("display",terra_extend::position_key,"bottom-right");
    old.save();
    setup::fs::last_write_time(settings,stamp);
    click("HUD");
    req(wizard.next_extend_position==Extend::BottomRight &&
        terra_extend::effective_position(wizard.next_extend_position,terra_rank::Display(wizard.rank),
                                         terra_rank::Location(wizard.rank_location))==Extend::Off,
        "Inherited conflict preserves preference while showing the same game fallback");
    screenshot("grouped-hud-conflict-en");
    click("Play");
    req(setup::fs::last_write_time(settings)==stamp &&
        setup::Preferences(settings).get("display",terra_extend::position_key,"")=="bottom-right",
        "Opening a conflicting legacy profile does not rewrite it");
    click("HUD");click("Off",1);click("Play");
    req(setup::Preferences(settings).get("display","next_extend","")=="false" &&
        setup::Preferences(settings).get("display",terra_extend::position_key,"")=="off",
        "Explicit Off resolves and saves the conflicting profile");
    click("Graphics");click("Lottes Lite");click("Play");
    req(setup::Preferences(path/"settings.ini").get("display","crt_filter","")=="lottes-lite","Lite stable id");
    click("Graphics");click("Lottes");click("Play");
    req(setup::Preferences(path/"settings.ini").get("display","crt_filter","")=="lottes-fast","Lottes stable id");
    click("Graphics");click("Royale");click("Play");
    req(setup::Preferences(path/"settings.ini").get("display","crt_filter","")=="royale","Royale stable id");
    click("Sega Saturn");
    req(byname.count("Launch Terra Diver (Saturn)")&&!byname.count("Launch Terra Diver (Arcade)"),"One active launch button");
    scoring_above_launch("Fixed","Launch Terra Diver (Saturn)");
    screenshot("play-saturn-en");
    req(wizard.save_score_choice(false,"TwentyCharacterPilot"),"An effective configured name may exist with sharing off");
    pilot_caption("(Pilot: TwentyCharacterPilot, ","Change pilot");
    req(wizard.preferences.score_queue().empty(),"Caption does not opt in");
    wizard.launcher_japanese=true;wait();
    pilot_caption("（パイロット：TwentyCharacterPilot、","変更する");
    scoring_above_launch("修正版","Terra Diver を起動（サターン版）");
    screenshot("play-saturn-ja");
    click("アーケード版（ST-V）");
    scoring_above_launch("修正版","Terra Diver を起動（アーケード版）");
    screenshot("play-arcade-ja");
    fake_approved(wizard,"Linked Pilot");
    pilot_caption("（パイロット：Linked Pilot、","変更する");
    focus_in("変更する",content_window());
    press(ImGuiKey_GamepadFaceDown);
    req(wizard.page==setup::Page::Pilot && transport_calls==before_link,
        "Controller activates Change pilot without network or changes to identity");
    press(ImGuiKey_GamepadFaceRight);
    req(wizard.page==setup::Page::Ready,"Back returns to contextual Play");
    req(wizard.preferences.score_queue().empty(),"Link alone with a caption leaves uploads off");
    verify_output_modes();
    verify_window_size();
    verify_tab_order();
    click(std::string("What's new · ")+terra_version);
    req(ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup),"Notes from Play");
    press(ImGuiKey_Escape);
    SDL_Event close{};close.type=SDL_EVENT_WINDOW_CLOSE_REQUESTED;close.window.windowID=SDL_GetWindowID(window);
    wizard.handle_event(close);
    req(wizard.quit_requested,"Removing Exit leaves normal OS window close working");
    std::cout<<"PASS independent difficulties; missing-edition focus; no incidental launch; shared hitboxes/extend/scoring; stable CRT IDs; release notes.\n";
    return 0;
}
