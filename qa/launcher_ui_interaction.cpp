// Build terra_check_launcher_ui and run: <exe> 1 840 660 <empty scratch directory>.
#include "../setup/wizard.h"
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
int main(int argc,char** argv) {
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
        wizard.draw(logo.get());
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
        if(!byname.count(s) && s=="##quick-edition") {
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
    auto check_quick_position=[&](bool jp) {
        const auto button=target(jp ? "プレイ###quick-play" : "Play###quick-play",0);
        const auto edition=target("##quick-edition",0);
        const auto notes=target((std::string(jp ? "更新内容" : "What's new")+" · "+terra_version).c_str(),0);
        req(edition.x < button.x && button.y == edition.y && button.y < notes.y,"Top-right Play above notes");
    };
    const char* pilot_banner = "Set up your pilot · Optional";
    const char* pilot_banner_ja = "パイロットを設定（任意）";
    auto focus_in=[&](const char* label, ImGuiWindow* window) {
        target(label,0);
        const auto id=byname.at(label).front();
        req(window!=nullptr,"Pilot setup control is focusable");
        ImGui::FocusWindow(window);
        auto rect=boxes.at(id);rect.Translate({-window->Pos.x,-window->Pos.y});
        ImGui::SetNavID(id,ImGuiNavLayer_Main,window->NavRootFocusScopeId,rect);
        ImGui::SetNavCursorVisible(true);
        return id;
    };
    auto check_banner=[&](bool jp) {
        const auto* label=jp ? pilot_banner_ja : pilot_banner;
        const auto centre=target(label,0);
        const auto notes=target((std::string(jp ? "更新内容" : "What's new")+" · "+terra_version).c_str(),0);
        req(centre.y > notes.y && byname.at(label).size()==1,"One Pilot banner below global actions");
        const auto actual=boxes.at(byname.at(label).front());
        const auto* main=ImGui::FindWindowByName("###setup");
        req(actual.GetWidth()>main->Size.x-110,"Pilot banner fills the useful launcher width");
    };
    auto verify_pilot_shortcut=[&] {
        wizard.show_page(setup::Page::Files);wait();
        check_banner(false);
        req(!byname.count("Share scores and replays"),"Files has one optional navigation banner and no opt-in form");
        const auto settings=path/"settings.ini";
        const auto touch=setup::fs::last_write_time(settings);
        auto* main=ImGui::FindWindowByName("###setup");
        focus_in((std::string("What's new · ")+terra_version).c_str(),main);
        press(ImGuiKey_Tab);
        req(GImGui->NavId==byname.at(pilot_banner).front(),"Tab reaches the Pilot banner after release notes");
        press(ImGuiKey_Enter);
        req(wizard.page==setup::Page::Pilot && wizard.return_page==setup::Page::Files &&
            !wizard.pilot_link.valid() && !wizard.top_tens[0].request.valid() &&
            setup::fs::last_write_time(settings)==touch && wizard.preferences.score_queue().empty(),
            "Enter opens Pilot without enabling sharing, contacting the service, or writing preferences");
        req(byname.count("Share scores and replays")&&!byname.count(pilot_banner),
            "Pilot has one consent form, with no redundant self-link");
        const auto input=boxes.at(ImHashStr("##pilot-name",0,GImGui->NavWindow->ID)).GetCenter();
        auto move=[&]{io.AddMousePosEvent(input.x,input.y);};
        frame([&]{move();io.AddMouseButtonEvent(0,true);});
        frame([&]{move();io.AddMouseButtonEvent(0,false);});
        frame([&]{io.AddInputCharactersUTF8("Test Pilot");});wait();
        req(std::string_view(wizard.pilot_name_draft)=="Test Pilot" && !wizard.pilot_link.valid() &&
            setup::fs::last_write_time(settings)==touch && !setup::fs::exists(path/"pilot.ini"),
            "Native name is only an unsaved local draft before explicit browser action");
        click("Back");wait();
        focus_in(pilot_banner,main);
        press(ImGuiKey_GamepadFaceDown);
        req(wizard.page==setup::Page::Pilot && !wizard.pilot_link.valid(),"Controller opens only Pilot settings");
        click("Share scores and replays");
        const auto queue=wizard.preferences.score_queue();
        req(!queue.empty() && byname.count("Create or link pilot") ,"Eligible runs queue locally after explicit consent");
        std::ofstream(queue/"offline-fixture.txt") << "queued local fixture";
        click("Back");wait();
        click(pilot_banner);
        req(byname.count("Create or link pilot") && !wizard.pilot_link.valid()
            && setup::fs::exists(queue/"offline-fixture.txt"),"Returning to Pilot preserves the offline queue without linking");
        press(ImGuiKey_GamepadFaceRight);
        req(wizard.page==setup::Page::Files,"Controller back returns to Files");
        wizard.show_page(setup::Page::Graphics);wait();
        const auto untouched=setup::fs::last_write_time(settings);
        click(pilot_banner);
        req(wizard.page==setup::Page::Pilot && setup::fs::last_write_time(settings)==untouched,
            "Opening Pilot from untouched Graphics writes no display defaults");
        click("Back");
        wizard.show_page(setup::Page::Files);
        wizard.pilot_profile.set("pilot","id",std::string(32,'a'));
        wizard.pilot_profile.set("pilot","device","ABCD2345");
        wizard.launcher_japanese=true;wait();
        check_banner(true);
        const auto local_device=path/"pilot-devices"/"ABCD2345";
        setup::fs::create_directories(local_device);
        std::ofstream(local_device/"authorization") << "fake isolated state; not a credential";
        wait();
        req(!byname.count(pilot_banner_ja),"A locally linked pilot no longer sees the banner");
        wizard.show_page(setup::Page::Pilot);wait();
        req(byname.count("パイロットと端末を管理") && !wizard.pilot_link.valid(),
            "Linked Pilot settings remain accessible without changing the account");
        wizard.show_page(setup::Page::Files);
        wizard.launcher_japanese=false;wait();
        screenshot("files-pilot-linked");
    };
    if (argc>=9) {
        const bool saturn_first=std::string_view(argv[8])=="saturn-first";
        using setup::Game;
        wait();
        check_quick_position(false);
        req(disabled("Play###quick-play") && disabled("##quick-edition"),"Fresh quick play is visibly unavailable");
        req(!byname.count("Play") && !byname.count("Leaderboards"),"No early tabs without installed game");
        req(byname.count("Choose PlayStation disc") && !byname.count("Optional: Join the leaderboard"),
            "Optional ship is visible and no account form is on Files");
        check_banner(false);
        wizard.update.package=setup::ReleasePackage{"99.0.0","fixture",std::string(64,'0'),1};
        wizard.update.notes={"Update fixture, never downloaded"};
        wizard.update.state=setup::LauncherUpdate::State::Available;
        wait();
        req(target(pilot_banner,0).y > target("Download and install",0).y,
            "The Pilot banner stacks below the offered update");
        wizard.update.state=setup::LauncherUpdate::State::Current;
        wizard.update.package.reset();wizard.update.notes.clear();wait();
        const auto empty_settings=setup::fs::last_write_time(path/"settings.ini");
        click(pilot_banner);
        req(wizard.page==setup::Page::Pilot && wizard.return_page==setup::Page::Files &&
            !wizard.has_arcade && !wizard.has_saturn && !wizard.pilot_link.valid() &&
            wizard.preferences.score_queue().empty() && setup::fs::last_write_time(path/"settings.ini")==empty_settings,
            "Fresh pre-import banner opens the optional form without reading the network or opting in");
        click("Back");wait();
        req(wizard.page==setup::Page::Files && byname.count("Choose BIOS ZIP"),"Fresh setup is still accessible");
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
            req(!byname.count("Optional: Join the leaderboard") && !byname.count("Create or link pilot"),
                "Files has no sharing or account prompt");
            req(disabled("Play###quick-play")==false,"Verify quick Play enabled by an imported edition");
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

        verify_pilot_shortcut();
        req(!byname.count("Share scores and replays") && !byname.count("Create or link pilot"),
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
            click("##game-window-size");
            req(!disabled("1x (320x240)"),"1x fits active work area");
            click("1x (320x240)");
            req(setup::Preferences(settings).get("display",key,"")=="1x","Save a windowed-only preset");
            click("Full screen");
            bool showed_size = false;
            for (auto* w : GImGui->Windows)
                if (w->Active && std::string_view(w->Name).find("/content")!=std::string_view::npos)
                    showed_size = showed_size || boxes.count(ImHashStr("##game-window-size",0,w->ID));
            req(!showed_size,"Full screen hides the window-size selector");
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
        }
        auto* env=SDL_CreateEnvironment(false);
        req(configure_child_mode(env,{320,240}) && std::string_view(SDL_GetEnvironmentVariable(env,env_key))=="320x240",
            "Child receives requested dimensions");
        req(configure_child_mode(env,native_mode) && !SDL_GetEnvironmentVariable(env,env_key),"Native removes inherited cap");
        SDL_DestroyEnvironment(env);
        wizard.launcher_japanese=false;
        wizard.show_page(setup::Page::Ready);wait();
    };
    auto verify_tab_order=[&] {
        // Keep a private unresolved request so tab activation makes no network call.
        std::promise<setup::ReplayBoard> offline_board;
        wizard.top_tens[0].request=offline_board.get_future();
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
            check_banner(jp);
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
            screenshot(jp ? "compact-play-bottom-ja" : "compact-play-bottom-en");
            click(jp ? "ファイル" : "Files");
            req(!has_tick(jp ? "BIOSのZIPを選ぶ" : "Choose BIOS ZIP"),"No green tick on unverified fixture");
            screenshot(jp ? "compact-files-ja" : "compact-files-en");
            click(jp ? "プレイ" : "Play");
        }
        verify_hud_layout(true);
        std::cout<<"PASS EN/JA compact Files, eight Play options, HUD scroll and wrapped navigation.\n";
        return 0;
    }
    for (bool japanese : {false,true}) {
        wizard.launcher_japanese=japanese;
        wizard.show_page(setup::Page::Files);
        wait();
        check_quick_position(japanese);
        check_banner(japanese);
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
    wizard.launcher_japanese=true;wait();
    scoring_above_launch("修正版","Terra Diver を起動（サターン版）");
    screenshot("play-saturn-ja");
    click("アーケード版（ST-V）");
    scoring_above_launch("修正版","Terra Diver を起動（アーケード版）");
    screenshot("play-arcade-ja");
    verify_output_modes();
    verify_window_size();
    verify_tab_order();
    click(std::string("What's new · ")+terra_version);
    req(ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup),"Notes from Play");
    std::cout<<"PASS independent difficulties; missing-edition focus; no incidental launch; shared hitboxes/extend/scoring; stable CRT IDs; release notes.\n";
    return 0;
}
