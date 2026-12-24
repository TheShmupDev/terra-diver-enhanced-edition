// Build terra_check_launcher_ui and run: <exe> 1 960 660 <empty scratch directory>.
#include "../setup/wizard.h"
#include "../setup/launcher_layout.h"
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
#include "../src/desktop/menu_renderer.h"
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
static std::atomic<unsigned> transport_calls{}, upload_calls{}, authenticated_uploads{}, native_creates{}, native_starts{}, native_create_attempts{};
enum class NativeReply { Success, Unavailable, Reserved, LostResponse };
static std::atomic<bool> permit_fake_native{false}, permit_fake_boards{false};
static std::promise<void> release_rank;
static std::atomic<unsigned> rank_checks{};
enum class RenameReply { Success, Reserved, Unavailable, WrongOwner, Lost };
static std::atomic<RenameReply> rename_reply{RenameReply::Success};
static std::atomic<bool> permit_fake_rename{false};
static std::atomic<unsigned> rename_attempts{};
static std::string rename_fixture_name;
static std::atomic<NativeReply> native_reply{NativeReply::Success};
static std::atomic<unsigned> board_queries[3][2]{};
static const char* fixture_program=nullptr;
static std::string native_fixture_name;
namespace setup {
SDL_Process *start_curl(const char *const *args, bool) {
    bool upload=false, account=false, header=false, owner=false, has_name=false;
    bool rename_body=false, rename_post=false, browser_headers=false;
    std::string endpoint;
    for (; *args; ++args) {
        const std::string_view arg=*args;
        upload |= arg=="--data-binary";
        account |= arg=="X-Terra-Account: 1";
        header |= !arg.empty() && arg.front()=='@' && arg.find("authorization")!=arg.npos;
        owner |= arg.rfind("X-Terra-Owner: ",0)==0;
        has_name |= permit_fake_native && arg=="{\"name\":\""+native_fixture_name+"\"}";
        if (permit_fake_rename)
            rename_body |= arg=="{\"id\":\""+std::string(32,'a')+"\",\"name\":\""+rename_fixture_name+"\"}";
        rename_post |= arg=="POST";
        browser_headers |= arg.rfind("Origin:",0)==0 || arg.rfind("Sec-Fetch-Site:",0)==0;
        if (arg.rfind("https://",0)==0) endpoint=arg;
    }
    if (upload) {
        ++upload_calls;
        if (account && header && owner) ++authenticated_uploads;
    }
    ++transport_calls;
    if (SDL_getenv("TERRA_SCORE_DELIVERY_ONLY") && endpoint.find("&verification=verified")!=std::string::npos) {
        if (endpoint.find("&edition=arcade&board=combined&settings=all&scoring_fixes=off&difficulty=1&")==std::string::npos)
            return nullptr;
        if (++rank_checks==1) release_rank.get_future().wait_for(std::chrono::seconds(5));
        const char* args[]={fixture_program,"--mock-native-http","TDS8\t0\n200",nullptr};
        return SDL_CreateProcess(args,true);
    }
    if (permit_fake_boards && endpoint.find("/leaderboard?format=single-credit&levels=1&pending=1&stages=1&edition=")!=std::string::npos) {
        const char* keys[]={"all","arcade","saturn"};
        const char* labels[]={"All","Arcade","Saturn"};
        const char* levels[]={"4","4","5"};
        for (int edition=0; edition<3; ++edition) for (int fixed=0; fixed<2; ++fixed) {
            const bool second = endpoint.find("&page=2") != std::string::npos;
            const std::string filter=std::string{"&edition="}+keys[edition]+
                "&board=combined&settings=all&scoring_fixes="+(fixed?"on":"off")+
                "&difficulty="+levels[edition]+(second ? "&page=2" : "&page=1");
            if (endpoint.find(filter)==std::string::npos) continue;
            ++board_queries[edition][fixed];
            const std::string name=second ? "Next batch QA" : std::string{labels[edition]}+(fixed?" Fixed":" Original")+" QA";
            std::string response=std::string("TDS8")+(second?"\t0\n21":"\t1\n1")+"\t2\t0\t4\t0123456789abcdef0123456789abcdef\t"+
                name+"\t1,234\t"+(edition==2?"saturn\t":"arcade\t")+"Difficulty "+levels[edition]+" · Scoring fixes "+(fixed?"on":"off");
            if (!second) {
                for (int place=2;place<=20;++place) {
                    response += "\n"+std::to_string(place)+"\t1\t0\t3\t0123456789abcdef0123456789abcd"+
                        char('0'+place/10)+char('0'+place%10)+"\tPilot "+std::to_string(place)+"\t"+std::to_string(1100-place*21)+"\t"+
                        (edition==1?"arcade\tDifficulty 4":"saturn\tDifficulty 5");
                }
            }
            response += "\n200";
            const char* params[]={fixture_program,"--mock-native-http",response.c_str(),nullptr};
            return SDL_CreateProcess(params,true);
        }
        const char* args[]={fixture_program,"--mock-native-http","400",nullptr};
        return SDL_CreateProcess(args,true);
    }
    if (permit_fake_rename && endpoint.find("/api/pilot/device/rename")!=std::string::npos &&
        header && rename_body && rename_post && !browser_headers) {
        ++rename_attempts;
        std::string response;
        switch(rename_reply.load()) {
        case RenameReply::Success: response=std::string(32,'a')+"\n"+rename_fixture_name+"200"; break;
        case RenameReply::WrongOwner: response=std::string(32,'b')+"\n"+rename_fixture_name+"200"; break;
        case RenameReply::Reserved: response="Reserved409"; break;
        case RenameReply::Unavailable: response="Retired410"; break;
        case RenameReply::Lost: return nullptr;
        }
        const char* args[]={fixture_program,"--mock-native-http",response.c_str(),nullptr};
        return SDL_CreateProcess(args,true);
    }
    if (permit_fake_native && endpoint.find("/api/pilot/device/")!=std::string::npos) {
        std::string response;
        if (endpoint.find("/start")!=std::string::npos) {
            ++native_starts;
            response="ABCD2356\n"+std::string(64,'b')+"200";
        } else if (endpoint.find("/create")!=std::string::npos && has_name && header) {
            ++native_create_attempts;
            switch (native_reply.load()) {
            case NativeReply::Unavailable: response="Unavailable404"; break;
            case NativeReply::Reserved: response="That name is reserved. Sign in to your pilot or choose another name.409"; break;
            case NativeReply::LostResponse: return nullptr;
            case NativeReply::Success:
                ++native_creates;
                response=std::string(32,'b')+"\n"+native_fixture_name+"200";
                break;
            }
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
    // A high-density Mac window starts with an unscaled renderer.
    SDL_SetRenderScale(renderer,1.f,1.f);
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
    bool log_controls=false, startup_display=false;
    using StartupAction=setup::Wizard::StartupUpdateAction;
    auto startup_action=StartupAction::Wait;
    std::string drawn_text;
    auto frame=[&](std::function<void()> before=[]{}){
        ImGui_ImplSDLRenderer3_NewFrame(); ImGui_ImplSDL3_NewFrame();
        io.DisplaySize.x/=scale;io.DisplaySize.y/=scale;
        io.DisplayFramebufferScale.x*=scale;io.DisplayFramebufferScale.y*=scale;
        if (log_controls) io.DeltaTime=.1f;
        before();ImGui::NewFrame();boxes.clear();byname.clear();item_flags.clear();
        if (log_controls) ImGui::LogToBuffer();
        if (startup_display) {
            const auto action=shown->draw_startup_update();
            if (action!=StartupAction::Wait) startup_action=action;
        } else shown->draw(logo.get());
        if (log_controls) {
            drawn_text=GImGui->LogBuffer.c_str();
            ImGui::LogFinish();
        }
        ImGui::Render();
        SDL_SetRenderDrawColor(renderer,20,27,32,255);SDL_RenderClear(renderer);
        terra_menu::render(renderer);
    };
    auto req=[&](bool ok,const char* why){if(!ok) throw std::runtime_error(why);};
    {
        const auto saved=io.DisplayFramebufferScale;
        io.DisplayFramebufferScale={1,1};
        auto* normal=logo.get();
        io.DisplayFramebufferScale={2,2};
        auto* retina=logo.get();
        io.DisplayFramebufferScale={1,1};
        req(normal && retina && retina->w==2*normal->w && retina->h==2*normal->h && logo.get()==normal,
            "Launcher logo follows the display scale in both directions");
        io.DisplayFramebufferScale=saved;
    }
    {
        namespace fs = setup::fs;
        auto root = path / "controls-reassign";
        fs::create_directories(root);
        const auto settings = root / "settings.ini";
        std::ofstream(settings) << "[keyboard]\na = Z, V\nb = X\nc = X, C\n[gamepad]\na = x\nb = a\n";
        SDL_VirtualJoystickDesc d{};
        SDL_INIT_INTERFACE(&d);
        d.name = "Assignment QA";
        d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        d.vendor_id = 0xf01d;
        d.product_id = 0x704;
        const auto first = SDL_AttachVirtualJoystick(&d);
        ++d.product_id;
        const auto second = SDL_AttachVirtualJoystick(&d);
        req(first && second,"Virtual controllers attached");
        {
            setup::Wizard controls(window,{root,root/"engine",root/"no-font"});
            controls.has_arcade = controls.has_saturn = true;
            controls.select_control(1,false);
            controls.assign_control(false,0,SDL_SCANCODE_V);
            req(controls.feedback=="Already assigned." &&
                controls.preferences.get("keyboard","a","")=="Z, V","Same-slot alternate is not reordered");
            controls.select_control(1,false);
            controls.assign_control(false,0,SDL_SCANCODE_X);
            req(controls.preferences.get("keyboard","a","")=="X, V" &&
                controls.preferences.get("keyboard","b","missing").empty() &&
                controls.preferences.get("keyboard","c","")=="C" &&
                controls.feedback.find("now unassigned")!=std::string::npos,
                "One save clears both conflicting owners, retaining alternates");
            controls.select_control(setup::Wizard::coin_binding,true);
            controls.assign_control(true,first,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
            const auto section=controls.pad_section(first);
            req(controls.gamepad_binding(first,setup::Wizard::coin_binding)=="rightshoulder" &&
                controls.gamepad_binding(first,setup::Wizard::saturn_r)=="rightshoulder" &&
                controls.gamepad_binding(second,setup::Wizard::coin_binding)=="leftshoulder",
                "Arcade Coin does not unset Saturn R or edit another pad profile");
            controls.select_control(1,true);
            controls.assign_control(true,first,SDL_GAMEPAD_BUTTON_SOUTH);
            req(controls.preferences.get(section,"a","")=="a" &&
                controls.preferences.get(section,"b","missing").empty() &&
                controls.gamepad_binding(second,2)=="a" &&
                controls.preferences.get("gamepad","b","")=="a",
                "Controller conflict is removed only on the selected pad");
            controls.select_control(2,true);
            controls.select_control(-1,false);
            controls.assign_control(true,first,SDL_GAMEPAD_BUTTON_EAST);
            req(controls.preferences.get(section,"b","missing").empty(),"Cancelled capture cannot bind");
        }
        SDL_DetachVirtualJoystick(second);
        SDL_DetachVirtualJoystick(first);
        std::cout<<"PASS launcher immediate keyboard/controller conflicts, alternate/no-op/cancel and edition/device isolation.\n";
    }
    auto wait=[&]{for(int i=0;i<3;++i)frame();};
    const auto child_combo=[](std::string_view label) {
        for (const auto* name : {"##rank-position","##extend-position","##fps-position","##credits-position","##p2-position","##output-resolution","##game-window-size","##recording","Edition","Settings","Difficulty"})
            if (label==name) return true;
        return false;
    };
    auto target=[&](std::string s,int index){
        if(!byname.count(s) && (s=="##quick-edition" || s=="##launcher-language")) {
            auto* main=ImGui::FindWindowByName("###setup");
            auto id=ImHashStr(s.c_str(),0,main->ID);
            if(boxes.count(id)) byname[s].push_back(id);
        }
        if(!byname.count(s) && (child_combo(s) || s=="設定" || s=="難易度"))
            for(auto* w:GImGui->Windows) if(w->Active && (std::string_view(w->Name).find("/content")!=std::string_view::npos || (w->Flags&ImGuiWindowFlags_Popup))) {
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
    const auto scroll_to=[&](const char* label) {
        auto reachable=[&] {
            return (byname.count(label) || (child_combo(label) && boxes.count(ImHashStr(label,0,content_window()->ID)))) && content_window()->InnerRect.Contains(target(label,0));
        };
        if (!reachable()) {
            ImGui::SetScrollY(content_window(),0);
            wait();
        }
        for (int i=0; !reachable() && i<30; ++i) {
            const auto centre=content_window()->InnerRect.GetCenter();
            frame([&]{io.AddMousePosEvent(centre.x,centre.y);io.AddMouseWheelEvent(0,-1.f);});
            wait();
        }
        if(!reachable()) {
            std::cerr<<"Launcher control not reachable: "<<label<<"; controls:";
            for (const auto& entry : byname) std::cerr<<" "<<entry.first;
            std::cerr<<"\n";
        }
        req(reachable(), "Launcher controls remain reachable by scrolling");
    };

    auto pick_position=[&](const char* field, const char* value) {
        scroll_to(field); click(field);
        auto* popup=GImGui->OpenPopupStack.back().Window;
        const auto point=boxes.at(popup->GetID(value)).GetCenter();
        auto move=[&]{io.AddMousePosEvent(point.x,point.y);};
        frame(move); frame([&]{move();io.AddMouseButtonEvent(0,true);});
        frame([&]{move();io.AddMouseButtonEvent(0,false);});wait();
    };
    auto slot_blocked=[&](const char* field, const char* value) {
        scroll_to(field); click(field);
        auto* popup=GImGui->OpenPopupStack.back().Window;
        const bool blocked=item_flags.at(popup->GetID(value)) & ImGuiItemFlags_Disabled;
        press(ImGuiKey_Escape);
        return blocked;
    };
    auto fixture_existing_pilot=[&](setup::Wizard& profile,const char* name) {
        const std::string code="ABCD2345";
        const auto folder=profile.files.home/"pilot-devices"/code;
        setup::fs::create_directories(folder);
        setup::write_settings_file(folder/"authorization", "Authorization: Bearer " + std::string(64,'a') + "\n");
        profile.pilot_profile.set("pilot","id",std::string(32,'a'));
        profile.pilot_profile.set("pilot","device",code);
        profile.pilot_profile.save();
        profile.preferences.set("online","board_name",name);
        profile.preferences.set("replays","pilot",name);
        profile.preferences.save();
        profile.next_pilot_check=SDL_GetTicks()+60000;
        profile.poll_scores();
        req(profile.pilot_linked() && profile.preferences.leaderboard_name()==name,
            "The fixture is an already verified profile, not a new browser flow");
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
    if (SDL_getenv("TERRA_SCORE_DELIVERY_ONLY")) {
        using namespace setup;
        using namespace terra_replay;
        Wizard view(window,make_profile("score-delivery"));
        fixture_existing_pilot(view,"Test Pilot");
        req(view.save_score_choice(true,"Test Pilot"),"Enable isolated score queue");
        score_queue=view.preferences.score_queue();
        fs::create_directories(score_queue);
        view.game_notice_file=view.files.home/"score-toast-123.txt";
#ifdef _WIN32
        // Windows parents may pass only uppercase environment keys.
        SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(),"SystemRoot");
        req(fs::is_regular_file(fs::u8path(system_curl())),"Find system curl independently of environment casing");
        _putenv_s("TERRA_SCORE_TOAST","score-toast-123.txt");
#else
        setenv("TERRA_SCORE_TOAST","score-toast-123.txt",1);
#endif
        const char* child[]={fixture_program,"--mock-native-http","",nullptr};
        view.game_process=SDL_CreateProcess(child,true);
        req(view.game_process!=nullptr,"Create fixture game");
        tape.arcade=true;
        tape.difficulty=4; // Native operator changed the actual level after boot.
        auto credit=[&](bool exiting) {
            observe_score(1,0x0200,0,0,0x0800);
            observe_score(2,0x0a02,0,1,0);
            observe_score(3,0x0602,1121760,1,0x0400,0,false,0);
            tape.fields=4;
            if (exiting) finish_recording();
            else observe_score(4,0x0602,1121760,1,0,0,true,0);
            req(!new_local_score,"Only one presenter per credit");
            view.next_score_check=0;
            view.poll_scores();
            req(view.score_rank.valid(),"Claim credit before upload");
            if (!exiting) {
                view.next_score_check=0;
                view.poll_scores();
                req(!view.score_upload.valid() && !upload_calls,"A delayed snapshot must block verification");
                release_rank.set_value();
            }
            view.score_rank.wait();
            view.poll_scores();
            const auto& message=view.score_toast;
            const auto card=score_notice::present(message.icon,message.text);
            req(card.heading=="NEW BEST!" && card.number=="1,121,760" && card.rank=="#1" &&
                card.subtitle=="ST-V Arcade · Difficulty 1 · Original scoring","First credit has its own level and place");
            std::ifstream input(view.game_notice_file,std::ios::binary);
            req(exiting ? !input : std::string(std::istreambuf_iterator<char>(input),{})==score_notice::encode(message),"Correct launcher or game destination");
        };
        credit(false);
        fs::remove(view.game_notice_file);
        SDL_DestroyProcess(view.game_process);
        view.game_process=nullptr;
        view.toast_until=0;
        view.next_score_check=0;
        view.poll_scores();
        req(view.score_upload.valid(),"Upload released after snapshot");
        view.score_upload.wait();
        view.poll_scores();
        req(upload_calls==1 && rank_checks==1 && view.score_notices.empty(),"One lookup before one mock upload");
        fs::remove_all(score_queue);
        fs::create_directories(score_queue);
        credit(true);
        req(rank_checks==2 && view.toast_until>SDL_GetTicks(),"Exit notice delivered by launcher");
        std::cout<<"PASS first difficulty-one credit, pre-upload snapshot, game handoff and exit.\n";
        return 0;
    }
    if (SDL_getenv("TERRA_LAST_EDITION_ONLY")) {
        using namespace setup;
        // Child SDL uses an inherited environment, separately from the hidden parent.
        SDL_SetEnvironmentVariable(SDL_GetEnvironment(),"SDL_VIDEO_DRIVER","dummy",true);
        SDL_SetEnvironmentVariable(SDL_GetEnvironment(),"SDL_AUDIO_DRIVER","dummy",true);
        SDL_SetEnvironmentVariable(SDL_GetEnvironment(),"SDL_RENDER_DRIVER","software",true);
        const auto* stv=SDL_getenv("TERRA_LAST_EDITION_STV");
        const auto* saturn=SDL_getenv("TERRA_LAST_EDITION_SATURN");
        const auto* engines=SDL_getenv("TERRA_LAST_EDITION_ENGINES");
        req(stv && saturn && engines, "Use strictly private installed Arc/Saturn media and native binaries");
        auto paths=make_profile("remember-last-native");
        const auto ini=paths.home/"launcher.ini", game=paths.home/"settings.ini";
        const auto engine_dir=paths.home/"native";
        fs::create_directories(engine_dir);
        paths.engine=engine_dir/"TerraDiver";
        fs::create_symlink(fs::path(engines)/"TerraDiver",paths.engine);
        fs::create_symlink(fs::path(engines)/"TerraDiverSTV",engine_dir/"TerraDiverSTV");
        auto install=[&](bool arcade) {
            fs::create_directory_symlink(fs::path(arcade?stv:saturn),paths.home/(arcade?"stv":"disc"));
        };
        auto uninstall=[&](bool arcade) { fs::remove(paths.home/(arcade?"stv":"disc")); };
        auto saved=[&] { return Preferences(ini).get("interface","last_play_edition",""); };
        auto default_is=[&](std::optional<Game> wanted) {
            Wizard opened(window,paths);
            req(bool(opened.score_font) == wanted.has_value() && bool(opened.menu_ship) == wanted.has_value(),
                "Each installed edition supplies the original menu tiles independently");
            req(opened.play_edition==wanted, "Cold launcher chooses the correct configured edition");
        };
        default_is(std::nullopt);
        install(false);
        default_is(Game::Saturn);
        uninstall(false); install(true);
        default_is(Game::Arcade);
        install(false);
        default_is(Game::Arcade); // Fresh with both editions retains Arcade fallback.
        req(saved().empty(), "Opening any fresh profile never writes the edition");
        write_settings_file(ini,"[practise]\nsetup = 5 0 4 2 6 boss continue 2\n");
        {
            Wizard legacy(window,paths);
            const auto& o=legacy.practise_setup;
            req(o.rank==160 && o.stage==5 && o.boss && o.power==4 && o.bombs==2 && o.lives==6 &&
                o.ship==2 && !o.repeat, "Upgrade only the old zero rank");
        }
        write_settings_file(ini,"[interface]\nlanguage = en\nfuture_option = keep\nlast_play_edition = invalid\n");
        default_is(Game::Arcade);
        req(saved()=="invalid", "Bad saved value is ignored but not overwritten by opening");
        write_settings_file(game,"[game]\narcade_difficulty = 2\nsaturn_difficulty = 4\nscoring_fixes = false\n");
        auto check_game_settings=[&] {
            Preferences cfg(game);
            req(cfg.get("game","arcade_difficulty","")=="2" && cfg.get("game","saturn_difficulty","")=="4" &&
                cfg.get("game","scoring_fixes","")=="false", "No changes to gameplay preferences");
        };
        auto close_game=[&](Wizard& view) {
            req(view.game_process!=nullptr,"Actual native process exists");
            req(SDL_GetWindowFlags(window)&SDL_WINDOW_HIDDEN, "Launcher hides while playing");
            SDL_KillProcess(view.game_process,true);
            SDL_WaitProcess(view.game_process,true,nullptr);
            view.poll_running_game();
            req(!view.game_process,"Only the fixture child was closed");
            req(!(SDL_GetWindowFlags(window)&SDL_WINDOW_HIDDEN), "Launcher reappears after game exit");
            wait();
        };
        auto booted=[&](Wizard& view,const char* expected,const char* boot,int timeout=10) {
            req(view.game_process && saved()==expected,"Remembered before game exits");
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(timeout);
            while (std::chrono::steady_clock::now()<deadline) {
                std::ifstream in(paths.home/"last-game.log");
                const std::string captured{std::istreambuf_iterator<char>{in}, {}};
                if (captured.find(boot)!=std::string::npos) return;
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
            }
            throw std::runtime_error("Missing actual native entry point");
        };
        {
            Wizard view(window,paths);
            view.show_launcher();
            req(!(SDL_GetWindowFlags(window)&SDL_WINDOW_HIDDEN), "Launcher is shown on startup");
            setup_fixture(view,false);
            screenshot("installed-arcade");
            click("##quick-edition"); click("Sega Saturn"); // Browsing is not remembering.
            screenshot("installed-saturn");
            click("Record replay");
            req(view.record_run() && !view.sharing_scores(), "Recording without a pilot is private");
            req(view.play_edition==Game::Saturn && saved()=="invalid","Select does not persist");
            click("Play###quick-play");
            booted(view,"saturn","boot: SOQ");
            req(view.recording_replay && view.active_replay.extension()==".tdr" &&
                view.active_replay.parent_path().parent_path()==paths.home/"replays", "Quick Play starts a local replay");
            default_is(Game::Saturn); // Startup proof while the first child is alive.
            close_game(view);
            req(saved()=="saturn","Later forced close keeps the launched edition");
            click("Record replay");
            req(!view.record_run(), "Play can opt out of recording again");
            check_game_settings();
            const auto replay=paths.home/"temporary.tdr";
            view.launch(Game::Arcade,false,replay,false);
            close_game(view);
            req(saved()=="saturn","Watching a replay never overwrites the last played edition");
            view.launch(Game::Arcade,false,replay,true);
            close_game(view);
            req(saved()=="saturn","Recording independently doesn't overwrite the last played edition");
            const auto arcade_exe=engine_dir/"TerraDiverSTV";
            fs::remove(arcade_exe);
            write_settings_file(arcade_exe,"An ordinary non-executable file.");
            view.launch(Game::Arcade,false);
            if (view.game_process) close_game(view);
            req(saved()=="saturn","Failed native spawn preserves last successful edition");
            fs::remove(arcade_exe);
            fs::create_symlink(fs::path(engines)/"TerraDiverSTV",arcade_exe);
            view.show_page(Page::Ready);
            wait();
            click("Arcade (ST-V)");
            req(saved()=="saturn","Main Play edition selector does not persist");
            fixture_existing_pilot(view, "Test Pilot");
            req(view.save_score_choice(true,"Test Pilot") && !view.record_run(),
                "Explicit opt-out survives enabled score sharing");
            const auto queue = view.preferences.score_queue();
            fs::remove(queue);
            click("Play (Arcade)");
            booted(view,"arcade","boot: FIRMWARE");
            close_game(view);
            check_game_settings();
            req(!fs::exists(queue) && !view.recording_replay, "An opted-out run never creates the upload queue");
            click("Record replay");
            click("Play (Arcade)");
            booted(view,"arcade","boot: FIRMWARE");
            req(fs::is_directory(queue) && view.active_replay.empty(), "Recording with sharing uses the ranked queue");
            close_game(view);
            fs::remove(queue);
            press(ImGuiKey_GamepadR1);
            req(view.page==Page::Practise, "Practise is next to Play");
            req(view.practise_setup.rank==24, "Fresh practise starts at the opening rank");
            const int starts[]={24,60,88,120,154,190}, bosses[]={36,65,97,131,160,209};
            for (int i=0; i<6; ++i) {
                click(std::to_string(i+1).c_str());
                req(view.practise_setup.rank==starts[i], "Stage entry rank");
                click("Boss");
                req(view.practise_setup.rank==bosses[i], "Boss entry rank");
                click("Stage start");
                req(view.practise_setup.rank==starts[i], "Back to stage entry rank");
            }
            click("3"); click("Boss"); click("Hoga"); click("Continue");
            for (int i=0; i<4; ++i) {
                const auto rect=boxes.at(byname.at("##value").at(i));
                auto move=[&]{io.AddMousePosEvent(rect.Max.x-2,rect.GetCenter().y);};
                frame(move); frame([&]{move();io.AddMouseButtonEvent(0,true);});
                frame([&]{move();io.AddMouseButtonEvent(0,false);}); wait();
            }
            const auto selected=view.practise_setup;
            req(selected.rank==255 && selected.power==5 && selected.lives==10 && selected.bombs==view.practise_bomb_limit(),
                "All four practise sliders adjust their own values");
            req(view.practise_setup.stage==3 && view.practise_setup.boss && view.practise_setup.ship==3 &&
                !view.practise_setup.repeat && !byname.count("Obu"), "Stage, boss, ship and clear behaviour");
            click("##quick-edition"); click("Sega Saturn");
            click("Start practise");
            booted(view,"saturn","Practising stage 3 boss",60);
            close_game(view);
            req(view.page==Page::Practise && !fs::exists(queue) && !view.recording_replay,
                "Practise bypasses both recording choices and returns to setup");
            Wizard reopened(window,paths);
            req(reopened.practise_setup.stage==3 && reopened.practise_setup.boss &&
                reopened.practise_setup.ship==3 && !reopened.practise_setup.repeat &&
                reopened.practise_setup.rank==selected.rank && reopened.practise_setup.power==selected.power &&
                reopened.practise_setup.lives==selected.lives && reopened.practise_setup.bombs==selected.bombs,
                "Remember the last setup");
            click("##quick-edition"); click("Arcade (ST-V)");
            click("Stage start"); click("Repeat");
            req(view.practise_setup.rank==88, "Changing the start replaces the previous custom rank");
            const auto rank_slider=boxes.at(byname.at("##value").front());
            auto minimum=[&]{io.AddMousePosEvent(rank_slider.Min.x+2,rank_slider.GetCenter().y);};
            frame(minimum); frame([&]{minimum();io.AddMouseButtonEvent(0,true);});
            frame([&]{minimum();io.AddMouseButtonEvent(0,false);}); wait();
            req(view.practise_setup.rank==0, "Zero remains selectable");
            click("Start###quick-play");
            booted(view,"arcade","Practising stage 3",60);
            close_game(view);
            req(Wizard(window,paths).practise_setup.rank==0, "Remember an explicitly selected zero");
            check_game_settings();
            shown=&wizard;
        }
        default_is(Game::Arcade);
        uninstall(true);
        default_is(Game::Saturn);
        req(saved()=="arcade","Fallback when remembered files disappear is not a new choice");
        uninstall(false);
        default_is(std::nullopt);
        install(true); install(false);
        default_is(Game::Arcade);
        req(Preferences(ini).get("interface","future_option","")=="keep",
            "Launch writes only its launcher preference and preserves unrelated keys");
        std::cout<<"PASS last edition: native header/Play, alive and restarted, missing/invalid media, failure/replay/record unchanged.\n";
        return 0;
    }
    const auto logged_text=[&] {
        log_controls=true;frame();log_controls=false;return drawn_text;
    };
    if (SDL_getenv("TERRA_LAUNCHER_TABS_ONLY")) {
        using namespace setup;
        for (bool jp : {false,true}) {
            auto paths=make_profile(jp?"tabs-ja":"tabs-en");
            if (const auto* stv=SDL_getenv("TERRA_LAST_EDITION_STV"))
                fs::create_directory_symlink(fs::path(stv),paths.home/"stv");
            Wizard view(window,paths);
            view.has_arcade=view.has_saturn=true;
            setup_fixture(view,jp);
            permit_fake_boards=true;
            const std::pair<Page,const char*> pages[] = {
                {Page::Ready,"play"},{Page::Practise,"practise"},{Page::GameSettings,"game"},{Page::Controls,"controls"},
                {Page::Graphics,"graphics"},{Page::Sound,"sound"},{Page::Hud,"hud"},{Page::Replays,"replays"},
                {Page::Leaderboards,"leaderboards"},{Page::Files,"files"}};
            for (const auto& [page,name] : pages) {
                view.show_page(page);
                if (view.board_request.valid()) view.board_request.wait();
                wait();
                std::string filename = std::string{name}+(jp?"-ja":"-en");
                screenshot(filename.c_str());
                auto* panel=content_window();
                req(view.page==page && panel && panel->Size.y>0 && panel->ScrollMax.x==0,
                    "Each tab fits the available width");
                // Check the rendered panel, not just the ImGui layout. A missing
                // scale can leave all the controls clickable on a blank page.
                // On Play, sample the actual click target below the midpoint.
                // At 2x, the broken renderer draws nothing there.
                const auto& rect = page==Page::Ready
                    ? boxes.at(byname.at(jp ? "プレイ（アーケード版）" : "Play (Arcade)").front())
                    : panel->InnerRect;
                SDL_Rect region{int(rect.Min.x*scale), int(rect.Min.y*scale),
                                int(rect.GetWidth()*scale), int(rect.GetHeight()*scale)};
                auto* content=SDL_RenderReadPixels(renderer,&region);
                req(content!=nullptr,"Read visible tab content");
                int bright=0;
                for (int y=0; y<content->h && bright<50; ++y)
                    for (int x=0; x<content->w; ++x) {
                        Uint8 r,g,b,a;
                        if (SDL_ReadSurfacePixel(content,x,y,&r,&g,&b,&a) && r>150 && g>150)
                            ++bright;
                    }
                SDL_DestroySurface(content);
                req(bright>=50,"Visible text inside the Play button and each tab panel");
                if (ww/scale >= launcher_layout::preferred_width)
                    req(target(jp?"プレイ":"Play",0).y==target(jp?"ファイル":"Files",0).y,
                        "All ten tabs share one row at the preferred width");
                if (page==Page::Ready) {
                    const char* toggle=jp ? "リプレイを記録" : "Record replay";
                    const char* play=jp ? "プレイ（アーケード版）" : "Play (Arcade)";
                    req(!view.record_run() && target(toggle,0).y > target(play,0).y &&
                        target(toggle,0).y < panel->InnerRect.Max.y, "Recording defaults off below Play without a pilot");
                    req(logged_text().find(jp ? "リプレイの送信には記録が必要です。" : "Required for replay uploads.")!=std::string::npos,
                        "The upload requirement is visible before launch");
                    fixture_existing_pilot(view,"Recording Pilot");
                    wait();
                    req(view.record_run() && !view.sharing_scores(), "A pilot defaults to local recording without sharing");
                    click(toggle);
                    req(!view.record_run() && view.save_score_choice(true,"Recording Pilot") && view.sharing_scores(),
                        "Turning recording off does not prevent explicit sharing setup");
                    const auto queue=view.preferences.score_queue();
                    Wizard reopened(window,paths);
                    req(!reopened.record_run() && !queue.empty(), "Recording choice survives a restart and pilot setup");
                    click(toggle);
                    req(view.record_run() && view.preferences.score_queue()==queue, "Recording never changes upload permission");
                    screenshot(jp ? "play-recording-ja" : "play-recording-en");
                }
                if (page==Page::Sound) {
                    auto select_buffer = [&](const char* label, const char* value) {
                        scroll_to(label);
                        click(label);
                        req(Preferences(paths.home/"settings.ini").get("audio","buffering","")==value,
                            "Sound buffering is saved in the shared game profile");
                    };
                    req(!byname.count(jp?"低":"Low"), "Only Normal and High are available");
                    select_buffer(jp?"高":"High", "high");
                    select_buffer(jp?"標準":"Normal", "normal");
                }
                if (page==Page::Practise) {
                    req(panel->ScrollMax.y==0, "Practise setup and Start fit together");
                    req(logged_text().find(jp ? "ランク (0-255)" : "Rank (0-255)")!=std::string::npos,
                        "Practise shows the full rank range beside the slider");
                }
            }
            permit_fake_boards=false;
            shown=&wizard;wait();
        }
        std::cout<<"PASS all ten launcher tabs at this viewport in English and Japanese.\n";
        return 0;
    }
    auto verify_settings_reset=[&] {
        using namespace setup;
        const auto read=[](const fs::path& path) {
            std::ifstream file(path,std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(file), {});
        };
        const std::string settings_before=
            "; preserve comment\r\n[game]\r\narcade_difficulty=8\r\nsaturn_difficulty=1\r\nlanguage=english\r\n"
            "scoring_fixes=false\r\nenhanced_bonus_cap=false\r\narcade_saturn_music=false\r\n"
            "future_option = keep\r\nsave_slot=32\r\n[display]\r\nfullscreen=true\r\n"
            "reduce_input_delay=false\r\nearly_sprites=false\r\narcade_early_sprites=false\r\npreview_sprites=false\r\n"
            "exclusive_fullscreen=true\r\nwindow_size=custom:1234x789\r\nvsync=adaptive\r\ncrt_filter=royale\r\n"
            "rank_hud=graph\r\nrank_hud_location=bottom-right\r\nrank_units=percentage\r\n"
            "show_enemy_base_points=true\r\nshow_enemy_awarded_points=true\r\nshow_pickup_points=true\r\nshow_boss_health=true\r\nshow_enemy_health=true\r\nshow_lock_on_points=true\r\n"
            "next_extend=true\r\nnext_extend_location=top-center\r\nhitboxes=true\r\nhitboxes_style=filled\r\n"
            "[audio]\r\nvolume=27\r\nmenu_music=false\r\nmusic_volume=45\r\nmenu_volume=52\r\nbuffering=high\r\n"
            "[keyboard]\r\na=P\r\nsave_state=K\r\n[gamepad]\r\na=leftstick\r\nstick=81\r\n"
            "[gamepad 123456789abcdef0123456789abcdef0]\r\na=start\r\nfuture = keep\r\n"
            "[touch]\r\nstyle=japanese\r\n[online]\r\nautomatic_scores = 12345\r\nscore_uploads = true\r\n"
            "replay_uploads = true\r\nboard_name = Existing Pilot\r\n[replays]\r\npilot = Existing Pilot\r\n"
            "[game]\r\narcade_difficulty=6\r\nscoring_fixes=true\r\n[custom]\r\nkept = exact";
        const std::string launcher_before=
            "[interface]\nlanguage=ja\n[display]\nrenderer=opengl\noutput_resolution=1280x960\nfuture = preserve\n";
        const std::string launcher_after="[interface]\nlanguage=ja\n[display]\nfuture = preserve\n";
        const std::string online="[online]\r\nautomatic_scores = 12345\r\nscore_uploads = true\r\n"
                                 "replay_uploads = true\r\nboard_name = Existing Pilot\r\n[replays]\r\npilot = Existing Pilot\r\n";
        const std::vector<std::pair<std::string,std::string>> preserve={
            {"stv/cartridge.bin","arcade import"},{"disc/game.cue","Saturn import"},{"ps1-oubu/ship.data","PlayStation import"},
            {"backup.bin","Saturn save"},{"stv.eep","Arcade save"},{"replays/example.tdr","recorded run"},
            {"pending-scores/12345/run.tdr","pending consenting run"},{"pilot.ini","[pilot]\nid=known\n"},
            {"pilot-devices/ABCD2345/authorization","fake-credential-for-qa-only"},{"game/history.json","local history"}};
        for (bool jp : {false,true}) {
            const auto dst=make_profile(jp?"settings-reset-ja":"settings-reset-en");
            const auto settings=dst.home/"settings.ini";
            const auto launcher=dst.home/"launcher.ini";
            write_settings_file(settings,settings_before);
            write_settings_file(launcher,launcher_before);
            for(const auto& [relative,bytes] : preserve) {
                const auto file=dst.home/relative;
                fs::create_directories(file.parent_path());
                write_settings_file(file,bytes);
            }
            Wizard profile(window,dst);
            profile.has_saturn=profile.has_arcade=true;
            setup_fixture(profile,jp);
            click(jp?"ゲーム":"Game");
            req(profile.page==Page::GameSettings,"Gameplay names the actual Reset entry point");
            const char* open=jp?"設定をリセット":"Reset settings";
            const char* cancel=jp?"キャンセル":"Cancel";
            const char* reset=jp?"両方をリセット":"Reset both editions";
            auto popup=[] {
                for(auto* w : GImGui->Windows)
                    if(w->Active && (w->Flags & ImGuiWindowFlags_Modal)) return w;
                return static_cast<ImGuiWindow*>(nullptr);
            };
            auto untouched=[&] {
                return read(settings)==settings_before && read(launcher)==launcher_before;
            };
            const auto requests=transport_calls.load();
            req(profile.window_mode==terra_window::Fullscreen && profile.volume==27 && untouched(),
                "Edited settings remain active before explicit confirmation");
            scroll_to(open);
            click(open);
            req(untouched() && popup(),"Opening reset only shows a confirmation");
            for(const auto* label : {cancel,reset}) {
                target(label,0);
                const auto rect=boxes.at(byname.at(label).front());
                req(rect.Min.x>=popup()->InnerRect.Min.x && rect.Max.x<=popup()->InnerRect.Max.x &&
                    rect.Max.y<=popup()->InnerRect.Max.y,"Both modal actions fit the current locale and scale");
            }
            const auto summary=logged_text();
            req(summary.find(jp?"次の起動から":"next time you play")!=std::string::npos &&
                summary.find(jp?"公開設定はそのまま":"sharing settings stay")!=std::string::npos,
                "Confirmation distinguishes defaults gone and data that stays");
            screenshot(jp?"reset-settings-ja":"reset-settings-en");
            req(GImGui->NavId==byname.at(cancel).front(),"Cancel gets the actual initial focus");
            press(ImGuiKey_Enter);
            req(!popup() && untouched(),"Default Enter cancels and writes nothing");
            click(open);press(ImGuiKey_Escape);
            req(!popup() && untouched(),"Escape cancels and writes nothing");
            focus_in(open,content_window());press(ImGuiKey_GamepadFaceDown);
            req(popup(),"Controller can open Reset settings");
            press(ImGuiKey_GamepadFaceRight);
            req(!popup() && untouched(),"Controller Back cancels and writes nothing");

            // Keep a real child handle installed while attempting to open the
            // reset. This process is only the QA harness and never runs a game.
            const char* active_args[]={fixture_program,"--mock-native-http","",nullptr};
            profile.game_process=SDL_CreateProcess(active_args,true);
            req(profile.game_process!=nullptr,"Started disposable active-child placeholder");
            wait();
            req(disabled(open),"Reset is not available while the game child is active");
            click(open);
            req(!popup() && untouched() && profile.game_process!=nullptr,"Reset cannot end or restart an active game");
            SDL_DestroyProcess(profile.game_process);
            profile.game_process=nullptr;
            wait();

            fs::rename(launcher,dst.home/"original-launcher.ini");
            fs::create_directory(launcher);
            click(open);click(reset);
            req(!popup() && read(settings)==settings_before && fs::is_directory(launcher) &&
                !profile.error_message.empty() && profile.volume==27,
                "Save failure neither changes any preferences nor reports success");
            fs::remove(launcher);
            fs::rename(dst.home/"original-launcher.ini",launcher);

            click(open);
            press(ImGuiKey_GamepadDpadRight);
            req(GImGui->NavId==byname.at(reset).front(),"Controller must choose the non-default Reset action");
            press(ImGuiKey_GamepadFaceDown);
            const auto after=read(settings);
            req(!popup() && !profile.feedback.empty() && profile.error_message.empty() &&
                after.find(online)!=std::string::npos && after.find("; preserve comment\r\n")!=std::string::npos &&
                after.find("save_slot=32\r\n")!=std::string::npos && after.find("future_option = keep\r\n")!=std::string::npos &&
                after.find("future = keep\r\n")!=std::string::npos && after.find("kept = exact")!=std::string::npos &&
                read(launcher)==launcher_after,
                "Only known settings change; consent, launcher language, save slot and unrelated lines survive");
            req(profile.window_mode==terra_window::Windowed && profile.volume==terra_audio::master.initial &&
                profile.preferences.get("audio","buffering","normal")=="normal" &&
                profile.reduce_input_delay && profile.rank_units==int(terra_rank::default_units) &&
                profile.next_extend_position==terra_extend::Position::Off && profile.output_size==output_resolution::native_mode &&
                profile.preferences.get("keyboard","a",Wizard::keyboard_default(1))=="Z" &&
                profile.preferences.get("gamepad","a",Wizard::pad_default(1))=="x" &&
                profile.preferences.get("gamepad 123456789abcdef0123456789abcdef0","a","")=="",
                "Launcher immediately reads normal modes, volume, HUD, and default keys after reset");
            req(profile.preferences.get("game","scoring_fixes","").empty(),
                "Explicit Gameplay Reset restores the unset Original scoring default");
            for (const auto* key : {"show_enemy_base_points", "show_enemy_awarded_points", "show_pickup_points", "show_boss_health", "show_enemy_health", "show_lock_on_points"})
                req(profile.preferences.get("display", key, "false") == "false",
                    "Reset disables each point HUD toggle without changing protected settings");
            for(bool arcade : {false,true})
                req(profile.preferences.get("game",arcade?"arcade_difficulty":"saturn_difficulty","")==(arcade?"4":"5"),
                    "Reset restores the per-edition app defaults without altering native saves");
            for(const auto& [relative,bytes] : preserve)
                req(read(dst.home/relative)==bytes,"Media, save, replay, history and pilot fixture bytes have not changed");
            req(profile.preferences.score_queue()==dst.home/"pending-scores/12345" &&
                profile.preferences.leaderboard_name()=="Existing Pilot" && transport_calls==requests,
                "The existing opting-in pilot and queue are unchanged; no transfer or process started");

            {
                Wizard reopened(window,dst);
                req(reopened.launcher_japanese && reopened.volume==terra_audio::master.initial &&
                    reopened.output_size==output_resolution::native_mode && reopened.preferences.score_queue()==profile.preferences.score_queue(),
                    "A fresh launcher instance reloads default game settings while preserving interface and consent");
            }
            click(open);click(reset);
            req(read(settings)==after && read(launcher)==launcher_after,"Repeated reset is byte-idempotent");
            for(const auto& entry:fs::directory_iterator(dst.home))
                req(entry.path().filename().u8string().find(".settings-reset-")!=0,"No successful reset leaves a staging backup behind");
            shown=&wizard;wait();
        }
        std::cout<<"PASS localized Gameplay Reset, keyboard/controller confirmation and cancel, safe failure, both editions and profile preservation.\n";
    };
    if (SDL_getenv("TERRA_LANGUAGE_LABELS_ONLY")) {
        using namespace setup;
        const auto paths = make_profile("separate-language-labels");
        Wizard profile(window, paths);
        profile.has_arcade = profile.has_saturn = true;
        profile.show_page(Page::Ready);
        setup_fixture(profile, false);
        for (bool jp : {false, true}) {
            const auto* header = jp ? "ランチャーの言語" : "Launcher language";
            const auto* game = jp ? "ゲーム内の言語" : "In-game language";
            const auto* notes = jp ? "更新内容" : "What's new";
            auto report = logged_text();
            req(report.find(header) != std::string::npos && report.find(game) == std::string::npos &&
                report.find(notes) != std::string::npos, "Play labels only the launcher language");
            target("##launcher-language",0);
            const auto* pane = ImGui::FindWindowByName("###setup");
            const auto rect = boxes.at(byname.at("##launcher-language").front());
            req(rect.Min.x >= pane->InnerRect.Min.x && rect.Max.x <= pane->InnerRect.Max.x,
                "Launcher language combo fits the narrow window");
            click(jp ? "ゲーム" : "Game");
            req(logged_text().find(game) != std::string::npos, "Game tab explicitly labels game language");
            click("##launcher-language");
            click(jp ? "English" : "日本語");
            req(profile.launcher_japanese != jp, "The dropdown still changes interface language");
            req(Preferences(paths.home/"launcher.ini").get("interface","language","") == (jp ? "en" : "ja") &&
                Preferences(paths.home/"settings.ini").get("game","language","").empty(),
                "The two stored language preferences remain independent");
            click(jp ? "Play" : "プレイ");
        }
        std::cout << "PASS distinct launcher/game language labels, layout, and independent preferences.\n";
        return 0;
    }
    const bool difficulty_only = SDL_getenv("TERRA_DIFFICULTY_ONLY") != nullptr;
    if (difficulty_only || SDL_getenv("TERRA_SLOWDOWN_ONLY")) {
        using namespace setup;
        for (bool jp : {false, true}) {
            const auto paths = make_profile(jp ? "slowdown-ja" : "slowdown-en");
            const auto ini = paths.home / "settings.ini";
            if (jp) {
                Preferences old(ini);
                old.set("game", "no_slowdown", "false");
                old.set("game", "enhanced_bonus_cap", "false");
                old.save();
            }
            Wizard profile(window, paths);
            profile.has_arcade = profile.has_saturn = true;
            profile.show_page(Page::Ready);
            setup_fixture(profile, jp);
            req(!byname.count("1"), "Play leaves difficulty to Game");
            click(jp ? "ゲーム" : "Game");
            req(profile.page == Page::GameSettings && byname.count("1"), "Game has the difficulty controls");
            req(logged_text().find(jp ? "処理落ち" : "Slowdown") == std::string::npos,
                "Game leaves slowdown to Play");
            auto level_saved = [&](const char* key) { return Preferences(ini).get("game", key, ""); };
            req(level_saved("arcade_difficulty").empty() && level_saved("saturn_difficulty").empty(),
                "Opening Game preserves both native difficulty defaults");
            for (int level = 2; level <= 8; ++level)
                req(target(std::to_string(level), 0).y == target("1", 0).y, "All eight difficulty choices fit one row");
            req(logged_text().find(jp ? "4：アーケードの標準" : "4 · Arcade default") != std::string::npos,
                "Game labels the selected Arcade edition and reference");
            click("6"); press(ImGuiKey_RightArrow); press(ImGuiKey_Enter);
            req(level_saved("arcade_difficulty") == "7", "Keyboard selects independent Arcade difficulty");
            click("##quick-edition"); click(jp ? "セガサターン版" : "Sega Saturn");
            req(logged_text().find(jp ? "5：標準（アーケードの標準に相当）" : "5 · Default (Arcade equivalent)") != std::string::npos,
                "Game updates to Saturn's Arcade-equivalent tip");
            click("5");
            req(level_saved("saturn_difficulty").empty(), "Unconfigured Saturn selects five without a write");
            click("4");
            req(level_saved("saturn_difficulty") == "4", "An explicit native Normal choice stays available");
            click("5"); press(ImGuiKey_GamepadDpadRight); press(ImGuiKey_GamepadFaceDown);
            req(level_saved("saturn_difficulty") == "6" && level_saved("arcade_difficulty") == "7",
                "Gamepad can change Saturn difficulty without affecting Arcade");
            click("##quick-edition"); click(jp ? "アーケード版（ST-V）" : "Arcade (ST-V)");
            req(profile.page == Page::GameSettings && byname.count("1"), "Game follows the selected edition");
            screenshot(jp ? "difficulty-game-ja" : "difficulty-game-en");
            const auto* original = jp ? "オリジナル" : "Original";
            const auto* none = jp ? "なし" : "None";
            const auto* fixed = jp ? "修正版" : "Fixed";
            const auto* launch = jp ? "プレイ（アーケード版）" : "Play (Arcade)";
            auto saved = [&] { return Preferences(ini).get("game", "prevent_arcade_slowdown", ""); };
            click(jp ? "プレイ" : "Play");
            req(!byname.count("1") && byname.at(original).size() == 2 && byname.count(none),
                "Play has separate scoring and slowdown choices");
            req(target(fixed, 0).y == target(none, 0).y, "Both rule selectors align on the same row");
            req(saved().empty(), "Opening Play preserves the existing speed preference");
            click(jp ? original : none, jp ? 1 : 0);
            req(saved().empty(), "Fresh profiles select None and legacy Original stays selected");
            click(none);
            click(original, 1);
            req(saved() == "false", "Original persists the shared slowdown setting");
            press(ImGuiKey_GamepadDpadRight); press(ImGuiKey_GamepadFaceDown);
            req(saved() == "true", "Controller selects None");
            req(Preferences(ini).get("game", "scoring_fixes", "").empty(), "Speed does not change scoring");
            if (jp) req(Preferences(ini).get("game", "no_slowdown", "") == "false", "Legacy key retained");
            if (difficulty_only) { shown = &wizard; wait(); continue; }
            const char* explanation = jp ? "ボムボーナス" : "skipped bomb bonuses";
            const auto control = boxes.at(byname.at(original).front());
            auto dwell = [&](ImVec2 point) {
                log_controls=true;
                for(int i=0;i<9;++i) frame([&]{io.AddMousePosEvent(point.x,point.y);});
                log_controls=false;
                return drawn_text;
            };
            req(dwell({3,3}).find(explanation)==std::string::npos, "Scoring help starts hidden");
            for (auto pos : {control.GetCenter(), target(fixed,0), ImVec2(control.Min.x+8,control.Min.y-ImGui::GetTextLineHeight()/2-4)}) {
                const auto text = dwell(pos);
                req(text.find(explanation)!=std::string::npos, "Scoring label and both choices show hover help");
                if (jp) req(text.find("以前の個別設定")!=std::string::npos,"Mixed legacy settings explained on hover");
            }
            req(dwell(target(launch,0)).find(explanation)==std::string::npos,"Moving away dismisses scoring help");
            click(fixed);
            req(Preferences(ini).get("game","scoring_fixes","")=="true","Scoring still saves its own choice");
            screenshot(jp ? "play-options-ja" : "play-options-en");

            if (jp) req(profile.save_score_choice(false, "WWWWWWWWWWWWWWWWWWWW"), "Set a maximum-width pilot name");
            wait();
            auto* content = content_window();
            const auto* link = jp ? "変更する" : "Change pilot";
            const auto footer_link = boxes.at(byname.at(link).front());
            const auto launch_box = boxes.at(byname.at(launch).front());
            req(content->InnerRect.Contains(launch_box), "Full launch button is visible without scrolling");
            req(footer_link.Min.y > content->InnerRect.Max.y && footer_link.Max.y < io.DisplaySize.y &&
                footer_link.Max.x > content->InnerRect.Max.x - 30.f && footer_link.Max.x <= io.DisplaySize.x,
                "Pilot link is visible below the Play divider at the right edge");
            screenshot(jp ? "play-footer-ja" : "play-footer-en");
            focus_in(link, ImGui::FindWindowByName("###setup"));
            press(jp ? ImGuiKey_GamepadFaceDown : ImGuiKey_Enter);
            req(profile.page == Page::Pilot && profile.return_page == Page::Ready, "Footer link opens the pilot editor from Play");
            if (io.WantTextInput) press(ImGuiKey_Escape);
            press(jp ? ImGuiKey_GamepadFaceRight : ImGuiKey_Escape);
            req(profile.page == Page::Ready, "Pilot editor returns to Play");
        }
        std::cout << "PASS bilingual edition-specific Difficulty choices, defaults, and keyboard/controller.\n";
        if (!difficulty_only)
            std::cout << "PASS bilingual Slowdown selector, default, explicit choice and legacy preference.\n";
        return 0;
    }
    if (SDL_getenv("TERRA_STOCK_HUD_ONLY")) {
        using namespace setup;
        using terra_hud::Position;
        for (bool jp : {false,true}) {
            const auto paths=make_profile(jp?"stock-hud-ja":"stock-hud-en");
            const auto ini=paths.home/"settings.ini";
            write_settings_file(ini,"[display]\nrank_hud = off\nrank_hud_location = bottom-left\n");
            Wizard profile(window,paths);
            profile.has_saturn=profile.has_arcade=true;
            setup_fixture(profile,jp);
            profile.show_page(Page::Hud);
            wait();
            req(profile.credits_position==Position::BottomCenter &&
                profile.player2_prompt_position==Position::TopRight,"Launcher exact native layout defaults");

            const char* off=jp?"オフ":"Off";
            const char* top_right=jp?"右上":"Top right";
            const char* center=jp?"下中央":"Bottom centre";
            req(slot_blocked("##credits-position",top_right),"Stock prompt reserves Top right");
            req(slot_blocked("##fps-position",center),"Credits reserves Bottom centre");
            pick_position("##p2-position",off);
            req(profile.player2_prompt_position==Position::Off,"Player 2 toggle releases Top right");
            pick_position("##credits-position",top_right);
            req(profile.credits_position==Position::TopRight,"Credits uses the vacated corner");
            req(slot_blocked("##p2-position",top_right),"Prompt cannot overwrite moved Credits");
            pick_position("##fps-position",center);
            req(profile.fps_position==Position::BottomCenter,"FPS uses the vacated centre");
            click(jp?"プレイ":"Play");
            Preferences saved(ini);
            req(saved.get("display",terra_hud::credits_key,"")=="top-right" &&
                saved.get("display",terra_hud::p2_key,"")=="off" &&
                saved.get("display",terra_fps::key,"")=="bottom-center" &&
                saved.get("display","rank_hud_location","")=="bottom-left",
                "Actual launcher saves selected independent controls, not Rank's old placement");
        }
        std::cout<<"PASS bilingual stock HUD defaults, reciprocal occupancy, reachable controls and save.\n";
        return 0;
    }
    if (SDL_getenv("TERRA_FPS_COUNTER_ONLY")) {
        using namespace setup;
        using Position = terra_fps::Position;
        const auto paths = make_profile("fps-layout");
        const auto ini = paths.home/"settings.ini";
        write_settings_file(ini, "[display]\nrank_hud = number\nrank_hud_location = bottom-left\n"
                                 "next_extend_location = bottom-right\n");
        Wizard profile(window, paths);
        profile.has_arcade = profile.has_saturn = true;
        profile.show_page(Page::Ready);
        setup_fixture(profile,false);
        profile.show_page(Page::Hud);
        wait();
        const auto exact = [&](Position p) { return profile.fps_position==p; };
        const auto saved = [&] { return Preferences(ini).get("display",terra_fps::key,""); };
        req(logged_text().find("FPS counter")!=std::string::npos && exact(Position::Off) && saved().empty(),
            "Real launcher HUD starts with an unpersisted Off counter");
        req(slot_blocked("##fps-position","Bottom left") && slot_blocked("##fps-position","Bottom right"),"FPS cannot take Rank or Extend positions");
        pick_position("##fps-position","Top centre");
        req(exact(Position::TopCenter) && slot_blocked("##rank-position","Top centre") && slot_blocked("##extend-position","Top centre"),
            "Rank and Next Extend cannot move into the now active FPS position");
        click("Play");
        req(saved()=="top-center","Leaving the HUD saves the selected FPS position alongside other slots");
        click("HUD");
        req(exact(Position::TopCenter),"Reopening the real HUD keeps the selected slot");
        shown=&wizard;
        write_settings_file(ini,"[display]\nrank_hud = number\nrank_hud_location = bottom-left\n"
                                "next_extend_location = bottom-right\nfps_position = bottom-left\n");
        Wizard conflicting(window,paths);
        conflicting.has_arcade = conflicting.has_saturn = true;
        conflicting.show_page(Page::Ready);
        setup_fixture(conflicting,false);
        conflicting.show_page(Page::Hud);
        wait();
        req(logged_text().find("Hidden · position in use")!=std::string::npos && saved()=="bottom-left",
            "Conflicting imported choice is visibly hidden without rewriting its setting");
        pick_position("##fps-position","Top centre");click("Play");
        req(saved()=="top-center","A previously hidden imported FPS choice can be repaired explicitly");
        shown=&wizard;
        std::cout<<"PASS actual launcher FPS placement, reciprocal conflicts, saved choices and imported collision.\n";
        return 0;
    }
    if (SDL_getenv("TERRA_POINT_DISPLAY_ONLY")) {
        using namespace setup;
        for (bool jp : {false, true}) {
            const auto paths = make_profile(jp ? "point-display-ja" : "point-display-en");
            Wizard profile(window, paths);
            setup_fixture(profile, jp);
            profile.page = Page::Hud;
            wait();
            for (auto* w : GImGui->Windows)
                if (w->Active && std::string_view(w->Name).find("/content") != std::string_view::npos)
                    ImGui::SetScrollY(w, w->ScrollMax.y);
            wait();
            const char* base=jp ? "敵の基本点" : "Enemy base points";
            const char* award=jp ? "撃破時の獲得点" : "Points earned on defeat";
            const char* bomb=jp ? "ボムの得点を表示" : "Show bomb points";
            const char* health=jp ? "ボスの体力" : "Boss health";
            const char* enemy_health=jp ? "敵の体力ゲージを表示" : "Show enemy health bars";
            auto read = [&](const char* key){
                return Preferences(paths.home / "settings.ini").get("display", key, "false");
            };
            const auto rows = logged_text();
            req(rows.find(jp ? "プレイ中の表示" : "Gameplay overlays") != std::string::npos,
                "Point displays are grouped with gameplay overlays");
            req(rows.find(jp ? "ボムの得点を表示" : "Show bomb points") != std::string::npos &&
                rows.find(jp ? "アイテムの得点" : "Pickup points") == std::string::npos,
                "The launcher labels the inherited toggle as bomb-only");
            req(read("hitboxes") == "false" && read("show_enemy_base_points") == "false" &&
                read("show_enemy_awarded_points") == "false" && read("show_pickup_points") == "false" &&
                read("show_boss_health") == "false" && read("show_enemy_health") == "false", "All gameplay overlays default off");
            const char* locks = jp ? "ロックオンポイントを表示" : "Show Lock-On Points";
            req(read("show_lock_on_points") == "false", "Lock-on point markers default off");
            scroll_to(locks);click(locks);
            req(read("show_lock_on_points") == "true" && read("show_enemy_base_points") == "false",
                "Lock-on point markers persist independently of score overlays");
            scroll_to(enemy_health);click(enemy_health);
            req(read("show_enemy_health") == "true" && read("show_boss_health") == "false",
                "Enemy health works independently of boss health");
            scroll_to(health);click(health);
            req(read("show_boss_health") == "true" && read("show_enemy_base_points") == "false",
                "Boss health works independently of base points");
            scroll_to(base);click(base);
            req(read("show_enemy_base_points") == "true" && read("show_enemy_awarded_points") == "false",
                "Base shows independently");
            scroll_to(award);click(award);
            req(read("show_enemy_base_points") == "true" && read("show_enemy_awarded_points") == "true" &&
                read("hitboxes") == "false", "Awards show independently of hitboxes");
            scroll_to(bomb);click(bomb);
            req(read("show_pickup_points") == "true" && read("show_enemy_base_points") == "true" &&
                read("show_enemy_awarded_points") == "true" && read("hitboxes") == "false",
                "Bomb valuation uses its own durable setting");
            scroll_to(base);click(base);
            req(read("show_enemy_base_points") == "false" && read("show_enemy_awarded_points") == "true",
                "Changing base cannot change the awards choice");
            req(read("show_pickup_points") == "true", "Changing base cannot change bomb display");
            req(read("show_boss_health") == "true" && read("show_enemy_health") == "true",
                "Changing points preserves both health choices");
            scroll_to(enemy_health);
            screenshot(jp ? "point-display-ja" : "point-display-en");
        }
        std::cout << "PASS Independent point and health choices, durable profiles and bilingual HUD.\n";
        return 0;
    }
    if (SDL_getenv("TERRA_RESET_SETTINGS_ONLY")) {
        verify_settings_reset();
        return 0;
    }
    if (SDL_getenv("TERRA_REPLAYS_NAV_ONLY")) {
        using namespace setup;
        for(bool jp : {false,true}) {
            const auto dst=make_profile(jp?"replay-navigation-ja":"replay-navigation-en");
            Wizard profile(window,dst);
            profile.has_arcade=profile.has_saturn=true;
            setup_fixture(profile,jp);
            const auto replay=dst.home/"replays"/"navigation-fixture"/"navigation-fixture.tdr";
            fs::create_directories(replay.parent_path());
            terra_replay::Tape tape;tape.fields=60;terra_replay::write(replay,tape);
            profile.save_score_choice(true,"QA Pilot");
            click(jp?"リプレイ":"Replays");
            req(profile.page==Page::Replays && !byname.count("Online leaderboard"),"No duplicate board button or focus target");
            req(byname.count("Record Arcade") && byname.count("Record Saturn") &&
                byname.count("Import replay...") && byname.count("Import copied link"),
                "Both fresh record options and both import options remain");
            req(std::find(profile.replay_library.begin(),profile.replay_library.end(),replay)!=profile.replay_library.end(),
                "Local replay library is loaded as before");
            profile.selected_replay=replay;wait();
            for(int n=0;n<6 && !byname.count("Share & copy link");++n) {
                const auto centre=content_window()->InnerRect.GetCenter();
                frame([&]{io.AddMousePosEvent(centre.x,centre.y);io.AddMouseWheelEvent(0,-1);});
                wait();
            }
            req(byname.count("Play replay") && byname.count("Export replay...") && byname.count("Share & copy link"),
                "An existing recording can still play, export and share");
            ImGui::SetScrollY(content_window(),0.f);wait();
            const auto first=focus_in("Record Arcade",content_window());
            press(ImGuiKey_GamepadDpadRight);
            req(GImGui->NavId!=first && GImGui->NavId==byname.at("Record Saturn").front(),
                "Controller travels directly between the two record actions");
            // Keyboard navigation starts on real controls without a ghost board action.
            focus_in("Record Arcade",content_window());press(ImGuiKey_Tab);
            req(GImGui->NavId==byname.at("Record Saturn").front(),"Tab goes to the visible next replay action");
            press(ImGuiKey_GamepadR1);
            req(profile.page==Page::Leaderboards && !byname.count("Full leaderboard"),
                "Controller opens the single leaderboard directly");
            shown=&wizard;wait();
        }
        std::cout<<"PASS Replays record/library, no duplicate focus target, keyboard/controller and dedicated leaderboard.\n";
        return 0;
    }
    auto verify_update_prompt=[&] {
        if (SDL_getenv("TERRA_UPDATE_MODAL_ONLY")) {
            if (const auto* stv=SDL_getenv("TERRA_LAST_EDITION_STV")) {
                setup::fs::create_directory_symlink(setup::fs::path(stv),wizard.files.home/"stv");
                wizard.refresh_games();
                req(wizard.menu_ship.has_value(),"Update offer uses installed menu tiles");
            }
        }
        using State=setup::LauncherUpdate::State;
        auto capture_bounds=[&](const char* action) -> const ImRect& {
            target(action,0);
            return boxes.at(byname.at(action).front());
        };
        for (bool jp : {false,true}) {
            const char* install=jp?"更新する":"Download and install";
            const char* later=jp?"あとで":"Later";
            const char* notes=jp?"更新内容":"What's new";
            wizard.launcher_japanese=jp;
            wizard.update.state=State::Available;
            wizard.update.package=setup::ReleasePackage{"99.0.0","fixture",std::string(64,'0'),1};
            wizard.update.notes={"Fixture first note that must never be drawn", "Fixture second note that must never be drawn"};
            auto begin=[&] {
                startup_display=false;wait();
                startup_action=StartupAction::Wait;
                startup_display=true;wait();
            };
            begin();
            const auto summary=logged_text();
            req(summary.find("99.0.0")!=std::string::npos && summary.find("must never be drawn")==std::string::npos,
                "Startup displays only version and a link, not full notes");
            const auto& large=capture_bounds(install);
            const auto& safe=capture_bounds(later);
            auto* modal=ImGui::FindWindowByName("###startup-update");
            req(modal && large.GetWidth()>=ImGui::CalcTextSize(install).x+44 && large.GetHeight()>=48 &&
                large.GetWidth()==safe.GetWidth() && large.Min.x>=modal->InnerRect.Min.x &&
                large.Max.x<=modal->InnerRect.Max.x && safe.Max.y<=modal->InnerRect.Max.y,
                "Large arcade startup action and safe Later fit, including Japanese and compact layouts");
            bool gold=false;
            for(auto* list : ImGui::GetDrawData()->CmdLists)
                for(const auto& vertex : list->VtxBuffer)
                    if (large.Contains(vertex.pos) &&
                        vertex.col==IM_COL32(248,192,0,255)) gold=true;
            req(gold,"Startup action uses the same gold marker as Play");
            screenshot(jp?"startup-update-ja":"startup-update-en");
            const auto requests=transport_calls.load();
            press(ImGuiKey_Enter);
            req(startup_action==StartupAction::Later && transport_calls==requests,"Initial Enter safely chooses Later");
            begin();press(ImGuiKey_Escape);
            req(startup_action==StartupAction::Later,"Escape safely defers");
            begin();press(ImGuiKey_GamepadFaceRight);
            req(startup_action==StartupAction::Later,"Controller Back safely defers");
            begin();click(notes);
            req(startup_action==StartupAction::ReadNotes && transport_calls==requests,
                "What's new dispatches only the external-link action");
            begin();click(install);
            req(startup_action==StartupAction::Install && transport_calls==requests,
                "Only clicking Download and install selects installation");
            wizard.update.fraction=.42f;
            wizard.update.state=State::Downloading;
            startup_action=StartupAction::Wait;
            const auto download=logged_text();
            req(download.find(jp?"更新をダウンロード中":"Downloading update")!=std::string::npos &&
                download.find("42%")!=std::string::npos && !byname.count(install) && !byname.count(later),
                "Startup download remains in modal and exposes byte-based progress, not Play");
            press(ImGuiKey_Escape);
            req(startup_action==StartupAction::Wait,"Escape does not dismiss an active download into Play");
            wizard.update.state=State::Installing;
            const auto stage=logged_text();
            req(stage.find(jp?"更新をインストール中":"Installing update")!=std::string::npos &&
                stage.find("42%")==std::string::npos && !byname.count(install) && !byname.count(later),
                "Verified package staging remains in the same modal with indeterminate progress");
            press(ImGuiKey_GamepadFaceRight);
            req(startup_action==StartupAction::Wait,"Controller Back cannot expose Play during staging");
            wizard.update.state=State::Failed;
            wizard.update.message="Fixture integrity error";
            wait(); // The centered auto-sized modal needs to settle before moving the mouse.
            req(startup_action==StartupAction::Wait, "A startup failure must never retry without consent");
            req(logged_text().find("Fixture integrity error")!=std::string::npos && byname.count(later),
                "Recoverable startup failure keeps details and offers Later");
            click(jp?"再試行":"Retry update");
            req(startup_action==StartupAction::Install,"Retry still requires an explicit action");
            wizard.update.state=State::Available;
            startup_display=false;wait();
            check_quick_position(jp,"99.0.0");
            req(capture_bounds(install).GetWidth()>=ImGui::CalcTextSize(install).x+44,
                "Regular in-launcher update action localizes and does not clip too");
            wizard.update.notes.clear();wait();
            req(byname.count(notes_label(jp,"99.0.0")) && !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup),
                "Offered version's changelog link remains visible when optional notes could not be fetched");
            wizard.update.package.reset();
            wizard.update.state=State::Current;wait();
        }
        req(setup::release_notes_url("0.4.31",true)=="https://shmupdev.com/downloads/v0.4.31/terra-diver-release-notes.txt" &&
            setup::release_notes_url("0.4.31",false)=="https://github.com/TheShmupDev/terra-diver-enhanced-edition/releases/tag/v0.4.31" &&
            setup::release_notes_url("0.4.31/../../other",true).empty(),
            "Exact first-party notes and official per-version fallback never take arbitrary feed paths");
        wizard.launcher_japanese=false;wait();
        std::cout<<"PASS localized startup/late update controls, safe Enter/Esc/controller Back, official notes link and large arcade action.\n";
    };
    auto verify_pilot_cta=[&] {
        using namespace setup;
        auto green=[&](const ImRect& rect) {
            for (const auto* draw : ImGui::GetDrawData()->CmdLists)
                for (const auto& v : draw->VtxBuffer)
                    if (rect.Contains(v.pos) &&
                        (v.col==IM_COL32(106,221,167,255) || v.col==IM_COL32(145,240,192,255))) return true;
            return false;
        };
        for (bool jp : {false,true}) {
            const auto* start=jp?"パイロットを設定###leaderboards-pilot":"Set up pilot###leaderboards-pilot";
            const auto* settings=jp?"パイロット###leaderboards-pilot":"Pilot###leaderboards-pilot";
            Wizard profile(window,make_profile(jp?"pilot-cta-ja":"pilot-cta-en"));
            setup_fixture(profile,jp);
            auto settle_board=[&] {
                if (profile.board_request.valid()) profile.board_request.wait();
                wait();
            };
            auto badge=[&](const char* name) {
                target(name,0);
                return boxes.at(byname.at(name).front());
            };
            profile.show_page(Page::Leaderboards);settle_board();
            auto id=byname.at(start).front();
            auto rect=badge(start);
            req(!profile.pilot_linked() && !byname.count(settings) && green(rect) &&
                rect.Max.x<=content_window()->InnerRect.Max.x && rect.Max.x>content_window()->InnerRect.Max.x-24,
                "Unlinked Leaderboards shows the right-aligned localized primary setup action");
            req(profile.save_score_choice(false,"Existing Local"),"Fixture retains a previously saved local name");
            wait();
            req(byname.at(start).front()==id && green(badge(start)),
                "A saved name without a verified credential does not change the setup CTA");
            screenshot(jp?"pilot-cta-unlinked-ja":"pilot-cta-unlinked-en");
            const auto before=transport_calls.load();
            focus_in(start,content_window());
            press(jp?ImGuiKey_GamepadFaceDown:ImGuiKey_Enter);
            req(profile.page==Page::Pilot && !profile.pilot_link.valid() && !profile.sharing_scores() &&
                transport_calls==before, "Keyboard/controller opens the same in-app Pilot without consent or network");
            fixture_existing_pilot(profile,"Linked Pilot");
            profile.show_page(Page::Leaderboards);
            settle_board();
            req(profile.page==Page::Leaderboards && !profile.sharing_scores() && profile.pilot_linked() &&
                byname.at(settings).front()==id && !green(badge(settings)) && !byname.count(start),
                "Verified pilot with sharing Off shows neutral Pilot, retaining the same control identity");
            screenshot(jp?"pilot-cta-linked-ja":"pilot-cta-linked-en");
            const auto linked_before=transport_calls.load();
            focus_in(settings,content_window());press(ImGuiKey_Enter);
            req(profile.page==Page::Pilot && !profile.sharing_scores() && transport_calls==linked_before,
                "Neutral Pilot opens settings without changing sharing");
            shown=&wizard;wait();
        }
        std::cout<<"PASS EN/JA Leaderboards setup CTA, saved unlinked names, neutral linked state and keyboard/controller focus.\n";
    };
    if (SDL_getenv("TERRA_PILOT_LINK_BUTTON_ONLY")) { verify_pilot_cta(); return 0; }
    const bool badge_test = SDL_getenv("TERRA_FILE_BADGES_ONLY") != nullptr;
    const bool board_only = SDL_getenv("TERRA_LEADERBOARD_ONLY");
    const bool score_defaults_test = SDL_getenv("TERRA_SCORING_DEFAULTS_ONLY") || board_only;
    if (!badge_test && !score_defaults_test) verify_update_prompt();
    if (SDL_getenv("TERRA_UPDATE_MODAL_ONLY")) return 0;
    const auto type_pilot=[&](const char* value) {
        auto* content=content_window();
        req(content!=nullptr,"Pilot form has a content window");
        ImGui::SetScrollY(content,0.f);wait();
        const auto draft=boxes.at(ImHashStr("##pilot-name",0,content->ID)).GetCenter();
        auto point=[&]{io.AddMousePosEvent(draft.x,draft.y);};
        frame([&]{point();io.AddMouseButtonEvent(0,true);});
        frame([&]{point();io.AddMouseButtonEvent(0,false);});
        const auto modifier=io.ConfigMacOSXBehaviors ? ImGuiMod_Super : ImGuiMod_Ctrl;
        frame([&]{io.AddKeyEvent(modifier,true);io.AddKeyEvent(ImGuiKey_A,true);});
        frame([&]{io.AddKeyEvent(ImGuiKey_A,false);io.AddKeyEvent(modifier,false);});
        frame([&]{io.AddInputCharactersUTF8(value);});wait();
    };
    if (SDL_getenv("TERRA_TOOLTIP_MENU_ONLY")) {
        using namespace setup;
        const auto open_popup=[] {
            return ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup);
        };
        const auto dwell=[&](std::function<void()> before=[]{}) {
            log_controls=true;
            for(int i=0;i<9;++i) frame(i==0?before:std::function<void()>{[]{}});
            log_controls=false;
            return drawn_text;
        };
        const auto hover=[&](const char* label,int index=0) {
            auto pos=target(label,index);
            return dwell([&]{io.AddMousePosEvent(pos.x,pos.y);});
        };
        const auto away=[&] { return dwell([&]{io.AddMousePosEvent(3,3);}); };
        for(bool jp : {false,true}) {
            Wizard profile(window,make_profile(jp?"tooltip-menu-ja":"tooltip-menu-en"));
            profile.has_arcade=profile.has_saturn=true;
            setup_fixture(profile,jp);
            const std::string fullscreen=jp?"ゲームの描画だけを変えます":"Changes the game's fullscreen render size";
            const std::string sizing=jp?"ゲームのウィンドウだけを変えます":"Game window only.";
            const auto clear_help=[&](const std::string& text) {
                return text.find(fullscreen)==std::string::npos && text.find(sizing)==std::string::npos &&
                       text.find(terra_input_delay::help)==std::string::npos;
            };
            click(jp?"画面":"Graphics");
            click("Borderless");
            profile.output_modes.id=SDL_GetDisplayForWindow(window);
            profile.output_modes_refresh=Uint64(-1);
            profile.output_modes.modes={{1920,1080},{1280,720}};
            wait();
            req(hover("##output-resolution").find(fullscreen)!=std::string::npos,"Normal fullscreen help still works after a deliberate mouse hover");
            click("##output-resolution");
            req(open_popup() && clear_help(dwell()),"Fullscreen dropdown never displays the underlying tip");
            click("1280x720");
            req(!open_popup() && profile.output_size==output_resolution::Mode{1280,720},"The fullscreen dropdown still selects its value");
            req(clear_help(away()),"Fullscreen tooltip closes even though its last keyboard focus survives mouse movement");
            req(hover("##output-resolution").find(fullscreen)!=std::string::npos,"A new mouse hover rearms fullscreen help");
            click("##output-resolution");
            press(ImGuiKey_Escape);
            req(!open_popup() && clear_help(dwell()),"Stationary pointer does not immediately bring the old tooltip back after closing the menu");
            click("##output-resolution");
            req(open_popup() && clear_help(dwell()),"Reopening at the same mouse position has no obstructive tip");
            press(ImGuiKey_Escape);
            away();focus_in("##output-resolution",content_window());
            GImGui->NavHighlightItemUnderNav=true;
            req(dwell().find(fullscreen)!=std::string::npos,"Deliberate keyboard focus still gives useful fullscreen help");
            press(ImGuiKey_Enter);
            req(open_popup() && clear_help(dwell()),"Keyboard activation dismisses the anchor tooltip");
            press(ImGuiKey_DownArrow);press(ImGuiKey_Enter);
            req(!open_popup() && clear_help(dwell()),"Keyboard selection does not resurrect the tooltip while focus returns to the anchor");
            press(ImGuiKey_GamepadFaceDown);
            req(open_popup() && clear_help(dwell()),"Controller can reopen the same dropdown without stale help");
            press(ImGuiKey_GamepadFaceRight);
            req(!open_popup() && clear_help(dwell()),"Controller back keeps old help dismissed");

            click("Windowed");
            req(hover("##game-window-size").find(sizing)!=std::string::npos,"Window size keeps its own mouse help");
            click("##game-window-size");
            req(open_popup() && clear_help(dwell()),"Window size dropdown blocks closed-control help");
            click(jp?"カスタム":"Custom");
            req(!open_popup() && clear_help(away()),"Window size never competes with another setting");
            hover("##game-window-size");click("##game-window-size");press(ImGuiKey_Escape);
            req(clear_help(dwell()),"Window size uses the same post-popup stationary policy");

            scroll_to(terra_input_delay::label);
            req(hover(terra_input_delay::label).find(terra_input_delay::help)!=std::string::npos,
                "Reduce input delay retains deliberate mouse help");
            focus_in(terra_input_delay::label,content_window());
            GImGui->NavHighlightItemUnderNav=true;
            req(dwell().find(terra_input_delay::help)!=std::string::npos,"Reduce input delay retains real keyboard/controller help");
            req(clear_help(away()),"The adjacent input delay hint also stops once the mouse takes over");
            ImGui::SetScrollY(content_window(),0.f);wait();
            click("HUD");
            req(clear_help(dwell()),"Changing panels clears old Graphics help");
            click("##quick-edition");
            req(open_popup() && clear_help(dwell()),"Header edition popup never displays previous panel help");
            click(jp?"セガサターン版":"Sega Saturn");
            req(profile.play_edition==Game::Saturn && clear_help(away()),"Changing the header edition has no leftover tooltip");
            click("##launcher-language");
            req(open_popup() && clear_help(dwell()),"Language popup does not borrow any previous tooltip");
            click(jp?"English":"日本語");
            req(profile.launcher_japanese!=jp && clear_help(away()),"Changing the interface language cannot leave the old help in place");
            click("##launcher-language");click(jp?"日本語":"English");

            click(jp?"ランキング":"Leaderboards");
            if (profile.board_request.valid()) profile.board_request.wait();
            wait();
            click(jp?"フィルター###score-filters":"Filters###score-filters");
            for(const char* label : {jp?"設定":"Settings", jp?"難易度":"Difficulty"}) {
                click(label);
                req(open_popup() && clear_help(dwell()),"Leaderboard selectors have no background tooltip");
                press(ImGuiKey_Escape);
            }
            press(ImGuiKey_Escape);
            const auto sample=profile.files.home/"replays"/"tooltip"/"tooltip.tdr";
            fs::create_directories(sample.parent_path());
            terra_replay::Tape tape;tape.fields=60;terra_replay::write(sample,tape);
            click(jp?"リプレイ":"Replays");
            scroll_to("##recording");click("##recording");
            req(open_popup() && clear_help(dwell()),"Replay selector never displays abandoned Graphics help");
            press(ImGuiKey_Escape);
            req(!open_popup() && clear_help(dwell()),"Replay selector closes cleanly");
            shown=&wizard;wait();
        }
        std::cout<<"PASS launcher tooltip lifetime, stationary mouse, keyboard/controller, and every dropdown per locale.\n";
        return 0;
    }
    if (SDL_getenv("TERRA_PILOT_RENAME_ONLY")) {
        using namespace setup;
        const auto read=[](const fs::path& file) {
            std::ifstream in(file,std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(in),{});
        };
        for(bool jp : {false,true}) {
            const auto dst=make_profile(jp?"pilot-rename-ja":"pilot-rename-en");
            Wizard profile(window,dst);
            setup_fixture(profile,jp);
            profile.show_page(Page::Pilot);wait();
            const char* change=jp?"パイロット名を変更":"Change pilot name";
            const char* save=jp?"新しい名前を保存":"Save new name";
            const char* saving=jp?"名前を変更中…":"Changing name…";
            const char* cancel=jp?"キャンセル":"Cancel";
            req(!byname.count(change),"The rename action is reachable only with a verified device");
            const std::string original=jp?"Original Pilot":"Pilot Typo";
            fixture_existing_pilot(profile,original.c_str());
            const auto account=dst.home/"pilot.ini";
            const auto settings=dst.home/"settings.ini";
            const auto auth=dst.home/"pilot-devices"/"ABCD2345"/"authorization";
            const auto old_identity=read(account), old_credential=read(auth);
            fs::path queue, queued;
            if (!jp) {
                req(profile.save_score_choice(true,original),"Synthetic legacy pilot has active consent");
                queue=profile.preferences.score_queue();
            } else {
                profile.pilot_profile.set("pilot","device_owned","true");
                profile.pilot_profile.save();
            }
            const auto identity=read(account), old_settings=read(settings);
            const auto upload_baseline=upload_calls.load();
            const auto rename_baseline=rename_attempts.load();
            scroll_to(change);click(change);scroll_to(save);
            req(disabled(save),"An unchanged name cannot make an API request");
            click(save);
            req(rename_attempts==rename_baseline,"No-op reassigns neither identity nor consent");
            auto type_rename=[&](const char* name) {
                auto* content=content_window();
                ImGui::SetScrollY(content,0.f);wait();
                click("##new-pilot-name");
                const auto modifier=io.ConfigMacOSXBehaviors ? ImGuiMod_Super : ImGuiMod_Ctrl;
                frame([&]{io.AddKeyEvent(modifier,true);io.AddKeyEvent(ImGuiKey_A,true);});
                frame([&]{io.AddKeyEvent(ImGuiKey_A,false);io.AddKeyEvent(modifier,false);});
                frame([&]{io.AddInputCharactersUTF8(name);});wait();
            };
            type_rename("Invalid@Name");
            scroll_to(save);
            req(disabled(save) && rename_attempts==rename_baseline,"Invalid input is not sent");
            scroll_to(cancel);click(cancel);
            req(!profile.show_pilot_rename && profile.preferences.leaderboard_name()==original &&
                read(settings)==old_settings && rename_attempts==rename_baseline,
                "Cancelling changes no file or network state");
            scroll_to(change);click(change);
            auto failed_attempt=[&](RenameReply reply,const char* expected) {
                rename_reply=reply;
                scroll_to(save);click(save);
                req(profile.pilot_rename.valid() && disabled(saving) &&
                    profile.preferences.leaderboard_name()==original && read(settings)==old_settings,
                    "Rename in flight keeps the previous identity and sharing settings");
                profile.pilot_rename.wait();profile.poll_scores();wait();
                req(profile.show_pilot_rename && profile.pilot_rename_error.find(expected)!=std::string::npos &&
                    read(settings)==old_settings && read(account)==identity && read(auth)==old_credential &&
                    profile.preferences.leaderboard_name()==original,
                    "Typed draft/error and prior verified name survive a failed rename");
            };
            rename_fixture_name="Corrected Pilot";
            type_rename(rename_fixture_name.c_str());
            permit_fake_rename=true;
            failed_attempt(RenameReply::Reserved,jp?"この名前は使われています":"name is taken");
            failed_attempt(RenameReply::Unavailable,jp?"名前を変更できません":"not available yet");
            failed_attempt(RenameReply::WrongOwner,jp?"変更を確認できません":"Could not verify");
            failed_attempt(RenameReply::Lost,jp?"通信を確認し":"Check your connection");
            req(rename_attempts==rename_baseline+4,"Each failure sends exactly one owner-authenticated POST");
            rename_reply=RenameReply::Success;
            scroll_to(save);
            ImGui::ClearActiveID();focus_in(save,content_window());press(jp?ImGuiKey_GamepadFaceDown:ImGuiKey_Enter);
            req(profile.pilot_rename.valid(),"Keyboard and controller can submit the same explicit name");
            if (!queue.empty()) {
                queued=queue/"unchanged"/"run.tdr";fs::create_directories(queued.parent_path());
                terra_replay::Tape tape;tape.fields=60;terra_replay::write(queued,tape);
            }
            profile.pilot_rename.wait();
            const char* active_args[]={fixture_program,"--mock-native-http","",nullptr};
            profile.game_process=SDL_CreateProcess(active_args,true);
            req(profile.game_process!=nullptr,"Harmless active-child placeholder starts");
            profile.next_score_check=0;
            profile.poll_scores();
            req(profile.pilot_rename.valid() && read(settings)==old_settings &&
                !profile.score_upload.valid() && upload_calls==upload_baseline,
                "No local rename or score transfer is started while the game is active");
            SDL_DestroyProcess(profile.game_process);profile.game_process=nullptr;
            profile.next_score_check=SDL_GetTicks()+60000;
            profile.poll_scores();wait();
            req(profile.pilot_linked() && !profile.show_pilot_rename && profile.pilot_rename_error.empty() &&
                profile.preferences.leaderboard_name()==rename_fixture_name && rename_attempts==rename_baseline+5 &&
                profile.preferences.score_queue()==queue && profile.sharing_scores()==!jp &&
                read(account)==identity && read(auth)==old_credential && (queued.empty() || fs::is_regular_file(queued)) &&
                upload_calls==upload_baseline && logged_text().find(rename_fixture_name)!=std::string::npos,
                "Verified rename updates only the label, with the same credential, privacy choice and queued run");
            screenshot(jp?"verified-pilot-renamed-ja":"verified-pilot-renamed-en");

            // A casing-only typo can be corrected without a new identity.
            scroll_to(change);click(change);
            rename_fixture_name="corrected Pilot";
            type_rename(rename_fixture_name.c_str());scroll_to(save);click(save);
            profile.pilot_rename.wait();profile.poll_scores();wait();permit_fake_rename=false;
            Preferences persisted(settings);
            req(persisted.leaderboard_name()==rename_fixture_name &&
                persisted.get("replays","pilot","")==rename_fixture_name && persisted.score_queue()==queue &&
                read(account)==identity && read(auth)==old_credential && rename_attempts==rename_baseline+6,
                "The verified casing-only rename remains on disk with the same pilot and privacy state");
            shown=&wizard;wait();
        }
        std::cout<<"PASS authenticated Pilot rename, case-only correction, EN/JA keyboard/controller, retired route, offline/name conflict, same identity and privacy.\n";
        return 0;
    }
    auto verify_first_run=[&] {
        using namespace setup;
        const auto base_requests=transport_calls.load();
        const auto read_flags=[](const Wizard& launch) {
            return launch.preferences.online_enabled("score_uploads") ||
                   launch.preferences.online_enabled("replay_uploads") ||
                   !launch.preferences.score_queue().empty();
        };
        setup_fixture(wizard,false);
        req(wizard.page==Page::Files && wizard.preferences.leaderboard_name().empty() && !read_flags(wizard) &&
            !wizard.pilot_link.valid() && !fs::exists(wizard.files.home/"pilot.ini") && transport_calls==base_requests,
            "Fresh profile starts on Files with no default name, requests, credential or uploads");
        { Wizard reopened(window,wizard.files);
          req(reopened.page==Page::Files && reopened.preferences.leaderboard_name().empty() && !read_flags(reopened),
              "Fresh profile stays unnamed when reopened"); }
        for (bool jp : {false,true}) {
            wizard.launcher_japanese=jp;wait();
            check_quick_position(jp);
            simple_files(jp);
            req(disabled(jp ? "プレイ###quick-play" : "Play###quick-play") &&
                byname.count(jp?"ランキング":"Leaderboards") && transport_calls==base_requests,
                "Files and Leaderboards are immediately available, without account setup or transport");
        }
        wizard.launcher_japanese=false;wait();
        const char* share="Share scores and replays";
        const char* create="Create pilot";
        const char* retry="Retry creating pilot";
        click("Leaderboards");
        req(wizard.page==Page::Leaderboards && !byname.count(share) && !read_flags(wizard) && !wizard.pilot_link.valid(),
            "Leaderboards is browsable without an unverified share switch");
        click("Set up pilot###leaderboards-pilot");
        scroll_to(create);
        req(wizard.page==Page::Pilot && std::string_view(wizard.pilot_name_draft).empty() && disabled(create),
            "The fresh Pilot page demands a typed name; the hint is never a value");
        const auto before_form=transport_calls.load();
        type_pilot("Pilot name");scroll_to(create);
        req(disabled(create) && wizard.preferences.leaderboard_name().empty() && transport_calls==before_form,
            "A typed placeholder is still invalid and sends nothing");
        type_pilot("Valid@Invalid");scroll_to(create);
        req(disabled(create) && logged_text().find("Choose your own name")!=std::string::npos && transport_calls==before_form,
            "Invalid characters are explained without a network attempt");
        type_pilot("Fresh Manual");
        scroll_to(create);
        req(std::string_view(wizard.pilot_name_draft)=="Fresh Manual" && !disabled(create) &&
            wizard.preferences.leaderboard_name().empty() && transport_calls==before_form && byname.count(share) &&
            !wizard.pilot_share_draft && logged_text().find("future eligible scores and replays will be public")!=std::string::npos,
            "Typing does not persist an identity or make a request; sharing is a separate unchecked choice");
        click(create);
        scroll_to("Creating pilot…");
        req(wizard.pilot_link.valid() && disabled("Creating pilot…") && !read_flags(wizard) && disabled(share) && !wizard.creating_pilot_share,
            "The pending create has one disabled stable activity state and freezes the separate unchecked choice");
        wizard.pilot_link.wait();wizard.poll_scores();wait();
        req(!read_flags(wizard) && wizard.preferences.leaderboard_name().empty() && !wizard.pilot_linked() && upload_calls==0 &&
            wizard.score_settings_error.find("Could not connect")!=std::string::npos,
            "Offline failure keeps sharing off and shows a meaningful retry");
        native_fixture_name="Fresh Manual";permit_fake_native=true;native_reply=NativeReply::Unavailable;
        scroll_to(retry);focus_in(retry,content_window());press(ImGuiKey_Enter);
        req(wizard.pilot_link.valid(),"One explicit retry is enough when the service was offline");
        wizard.pilot_link.wait();wizard.poll_scores();wait();
        permit_fake_native=false;
        req(!read_flags(wizard) && !wizard.pilot_linked() && upload_calls==0 &&
            wizard.score_settings_error.find("not available yet")!=std::string::npos,
            "Known unavailable creation leaves sharing off and does not assign the name");
        req(!byname.count("Link an existing pilot") && !byname.count("Manage pilot and devices"),
            "Unavailable new-pilot creation does not expose a browser fallback");
        press(ImGuiKey_GamepadFaceRight);
        req(wizard.page==Page::Leaderboards,"Controller Back returns to the accessible leaderboards");
        click("Files");simple_files(false);

        auto native_files=make_profile("native-share-profile");
        Wizard native(window,native_files);
        setup_fixture(native,true);
        const auto local_replay=native_files.home/"replays"/"prior-local.tdr";
        fs::create_directories(local_replay.parent_path());
        terra_replay::Tape tape;tape.fields=60;terra_replay::write(local_replay,tape);
        click("ランキング");click("パイロットを設定###leaderboards-pilot");
        const char* create_ja="パイロットを作成";
        const char* retry_ja="作成を再試行";
        const char* share_ja="スコアとリプレイを公開する";
        const auto start_baseline=native_starts.load();
        const auto create_baseline=native_create_attempts.load();
        type_pilot("Reserved Fixture");
        req(!native.pilot_share_draft,"Japanese sharing draft is unchecked by default too");
        scroll_to(share_ja);click(share_ja);
        req(native.pilot_share_draft && !read_flags(native) && !native.pilot_link.valid() &&
            native_create_attempts==create_baseline,
            "Explicitly checking sharing sets only a draft; it never makes a request or persists uploads");
        native_fixture_name="Reserved Fixture";permit_fake_native=true;native_reply=NativeReply::Reserved;
        scroll_to(create_ja);click(create_ja);
        req(native.pilot_link.valid() && native.creating_pilot && !read_flags(native) && disabled("パイロットを作成中…") &&
            disabled(share_ja) && native.creating_pilot_share,
            "Opt-in is captured but can neither be changed nor publish while creating");
        screenshot("explicit-pilot-creating-ja");
        native.pilot_link.wait();native.poll_scores();wait();
        req(native.score_settings_error.find("この名前は使われています")!=std::string::npos && disabled(create_ja) &&
            std::string_view(native.pilot_name_draft)=="Reserved Fixture" && !native.pilot_linked() &&
            native_starts==start_baseline+1 && native_create_attempts==create_baseline+1 && !read_flags(native),
            "A reserved name is reported, preserved and blocked until the user edits it");
        type_pilot("Chosen Pilot");
        native_fixture_name="Chosen Pilot";native_reply=NativeReply::LostResponse;
        scroll_to(create_ja);click(create_ja);
        native.pilot_link.wait();native.poll_scores();wait();
        req(native.score_settings_error.find("接続できません")!=std::string::npos &&
            std::string_view(native.pilot_name_draft)=="Chosen Pilot" &&
            native.pilot_profile.get(native_pilot_section,"attempted_name","")=="Chosen Pilot" &&
            native_starts==start_baseline+1 && native_create_attempts==create_baseline+2 && !read_flags(native),
            "Lost response preserves the explicitly typed name and exact original credential for a retry");
        native_reply=NativeReply::Success;
        scroll_to(retry_ja);click(retry_ja);
        native.pilot_link.wait();
        const char* active_args[]={fixture_program,"--mock-native-http","",nullptr};
        native.game_process=SDL_CreateProcess(active_args,true);
        req(native.game_process!=nullptr,"Active-child fixture starts a harmless process");
        native.poll_scores();
        req(native.pilot_link.valid() && native.creating_pilot && !read_flags(native) && !native.pilot_linked(),
            "A ready grant cannot activate sharing or identity while the game child is active");
        SDL_DestroyProcess(native.game_process);
        native.game_process=nullptr;
        native.poll_scores();wait();
        permit_fake_native=false;
        const auto new_queue=native.preferences.score_queue();
        req(native_creates==1 && native_starts==start_baseline+1 && native_create_attempts==create_baseline+3 &&
            native.pilot_linked() && !native.creating_pilot &&
            native.preferences.leaderboard_name()=="Chosen Pilot" && native.sharing_scores() &&
            read_flags(native) && !new_queue.empty() && fs::is_empty(new_queue) &&
            fs::is_regular_file(local_replay) && upload_calls==0,
            "One verified same-name retry enables future sharing once; a prior private replay stays local");
        native.has_arcade=true;
        native.show_page(Page::Ready);wait();
        const auto play_on=logged_text();
        req(play_on.find("Chosen Pilot")!=std::string::npos &&
            play_on.find("スコアとリプレイの公開：オン")!=std::string::npos,
            "Play shows the real pilot and verified sharing On in Japanese");
        click("変更する");
        req(native.page==Page::Pilot,"Play's change link goes straight to Pilot");
        click(share_ja);
        req(native.pilot_linked() && !read_flags(native),"Turning sharing off does not unlink a verified pilot");
        click(share_ja);
        req(native.sharing_scores() && native_creates==1,"Linked pilot can turn sharing on with no second account");
        const auto linked_copy=logged_text();
        req(linked_copy.find("オンライン名はまだ変更できません。")==std::string::npos &&
            linked_copy.find("名前だけでは復旧できません。")==std::string::npos,
            "Japanese Pilot no longer shows the restriction and backup warnings");

        auto link_files=make_profile("link-only-profile");
        Wizard link_only(window,link_files);
        setup_fixture(link_only,false);
        link_only.show_page(Page::Leaderboards);wait();click("Set up pilot###leaderboards-pilot");
        fixture_existing_pilot(link_only,"Linked Pilot");wait();
        req(link_only.pilot_linked() && !read_flags(link_only) && upload_calls==0 &&
            logged_text().find("Pilot: Linked Pilot")!=std::string::npos,
            "An existing verified pilot is preserved and does not enable sharing");
        click(share);
        req(link_only.sharing_scores() && native_creates==1,"A verified manually linked pilot can toggle directly");

        for (bool jp : {false,true}) {
            auto abandoned_files=make_profile(jp?"old-pending-ja":"old-pending-en");
            const auto legacy=abandoned_files.home/"pilot.ini";
            const std::string saved="[pilot]\npending = ABCD2348\n";
            write_settings_file(legacy,saved);
            const auto legacy_header=abandoned_files.home/"pilot-devices"/"ABCD2348"/"authorization";
            fs::create_directories(legacy_header.parent_path());
            write_settings_file(legacy_header,"Authorization: Bearer " + std::string(64,'c') + "\n");
            const auto before=transport_calls.load();
            Wizard abandoned(window,abandoned_files);
            setup_fixture(abandoned,jp);abandoned.poll_scores();
            req(abandoned.page==Page::Files && !abandoned.pilot_link.valid() && transport_calls==before,
                "Legacy pending browser state does not initiate a connection");
            abandoned.show_page(Page::Pilot);wait();
            const auto pilot_copy=logged_text();
            req(pilot_copy.find("passkey")==std::string::npos && pilot_copy.find("shmupdev.com/pilot")==std::string::npos &&
                pilot_copy.find("承認待ち")==std::string::npos && !byname.count("Open pilot page") &&
                !byname.count(jp?"既存のパイロットを連携":"Link an existing pilot") &&
                disabled(jp?"パイロットを作成":"Create pilot") && transport_calls==before,
                "Old pending browser records stay inert; only explicit native setup is offered");
            std::ifstream disk(legacy);
            const std::string after{std::istreambuf_iterator<char>{disk},std::istreambuf_iterator<char>{}};
            req(after==saved && fs::is_regular_file(legacy_header),"Removing old browser UI preserves pending data and credentials");
        }
        auto old_files=make_profile("old-disabled-profile");
        Preferences old(old_files.home/"settings.ini");old.initialize_leaderboard_defaults();
        old.set("online","launcher_setup","pending");old.save();
        const auto last=fs::last_write_time(old_files.home/"settings.ini");
        { Wizard older(window,old_files);
          req(older.page==Page::Files && older.preferences.leaderboard_name().empty() && !read_flags(older) &&
              fs::last_write_time(old_files.home/"settings.ini")==last,
              "Existing skipped/pending or disabled profiles go to Files without new names or disk changes"); }
        auto old_queue_files=make_profile("old-enabled-profile");
        Preferences old_online(old_queue_files.home/"settings.ini");old_online.save_leaderboard_profile(true,"Existing Pilot");
        const auto queue=old_online.score_queue();
        const auto keep=queue/"kept";
        fs::create_directories(keep);terra_replay::write(keep/"run.tdr",tape);
        { Wizard older(window,old_queue_files);
          older.poll_scores();
          req(older.page==Page::Files && older.preferences.score_queue()==queue && fs::exists(keep/"run.tdr") &&
              !older.score_upload.valid() && upload_calls==0,
              "Older explicit opt-in keeps its exact waiting queue but never uploads without authentication");
          setup_fixture(older,false);older.show_page(Page::Pilot);wait();
          req(logged_text().find("1 eligible run saved")!=std::string::npos,"Pilot shows the actual opted-in local queue count");
          older.next_score_check=0;
          fixture_existing_pilot(older,"Approved Pilot");
          req(older.score_upload.valid(),"Existing verified credential allows the previously opted-in queue");
          older.score_upload.wait();older.poll_scores();
          req(upload_calls==1 && authenticated_uploads==1 && fs::exists(keep/"run.tdr") && older.preferences.score_queue()==queue,
              "Only an authenticated consented run attempts transfer; offline failure preserves it");
          auto snapshot=[](const fs::path& path) {
              std::ifstream file(path,std::ios::binary);
              return std::string{std::istreambuf_iterator<char>{file},std::istreambuf_iterator<char>{}};
          };
          const auto profile=old_queue_files.home/"pilot.ini";
          const auto header=old_queue_files.home/"pilot-devices"/"ABCD2345"/"authorization";
          const auto saved_profile=snapshot(profile),saved_auth=snapshot(header);
          std::promise<PilotLink> expired;expired.set_value({"ABCD2345",{},{},true});
          older.pilot_link=expired.get_future();
          older.next_score_check=0;older.poll_scores();wait();
          req(!older.pilot_linked() && !older.sharing_scores() && upload_calls==1 && !older.score_upload.valid() &&
              snapshot(profile)==saved_profile && snapshot(header)==saved_auth && older.preferences.score_queue()==queue &&
              fs::exists(keep/"run.tdr") && logged_text().find("This pilot cannot be verified")!=std::string::npos,
              "Revoked legacy device stops sharing without changing credential, display name or queued replay"); }

        // Create succeeds without consent. Verify both a genuinely fresh profile
        // and an older unlinked profile whose prior queue must not be reused.
        for(bool jp : {false,true}) {
            auto unshared_files=make_profile(jp ? "native-older-no-share" : "native-fresh-no-share");
            fs::path old_run;
            if (jp) {
                Preferences opted_in(unshared_files.home/"settings.ini");
                opted_in.save_leaderboard_profile(true,"Earlier Pilot");
                old_run=opted_in.score_queue()/"older"/"run.tdr";
                fs::create_directories(old_run.parent_path());terra_replay::write(old_run,tape);
                // Previously duplicated keys must not override the new Off selection.
                std::ofstream duplicate(unshared_files.home/"settings.ini",std::ios::app);
                duplicate << "\n[online]\nscore_uploads = true\nreplay_uploads = true\n";
            }
            Wizard unshared(window,unshared_files);setup_fixture(unshared,jp);unshared.show_page(Page::Pilot);wait();
            const auto current_uploads=upload_calls.load();
            const auto current_creates=native_creates.load();
            native_fixture_name=jp ? "New Identity" : "Private Runs";
            type_pilot(native_fixture_name.c_str());
            req(!unshared.pilot_share_draft,"No inherited share checkbox on a new identity");
            const char* create_label=jp?"パイロットを作成":"Create pilot";
            permit_fake_native=true;native_reply=NativeReply::Success;
            scroll_to(create_label);
            if (jp) { ImGui::ClearActiveID();focus_in(create_label,content_window());press(ImGuiKey_GamepadFaceDown); }
            else click(create_label);
            req(unshared.pilot_link.valid(),"Create pilot is available without opting in");
            unshared.pilot_link.wait();unshared.poll_scores();wait();permit_fake_native=false;
            const auto copy=logged_text();
            req(native_creates==current_creates+1 && unshared.pilot_linked() && !read_flags(unshared) &&
                !unshared.sharing_scores() && unshared.preferences.leaderboard_name()==native_fixture_name &&
                upload_calls==current_uploads && (old_run.empty() || fs::is_regular_file(old_run)),
                "Creating without consent leaves current or old runs local, even with an earlier eligible queue");
            req(copy.find("This online name cannot be changed yet")==std::string::npos &&
                copy.find("Back up this profile")==std::string::npos &&
                copy.find("オンライン名はまだ変更できません")==std::string::npos &&
                copy.find("名前だけでは復旧できません")==std::string::npos,
                "Neither language shows the removed warning paragraphs");
            screenshot(jp?"pilot-created-without-sharing-ja":"pilot-created-without-sharing-en");
            {
                Wizard reopened(window,unshared_files);
                reopened.poll_scores();
                req(reopened.pilot_linked() && reopened.preferences.score_queue().empty() &&
                    !reopened.preferences.online_enabled("score_uploads") && !reopened.preferences.online_enabled("replay_uploads") &&
                    !reopened.pilot_link.valid() && upload_calls==current_uploads,
                    "Verified identity reopens private with no stale consent or upload");
            }
        }
        setup_fixture(wizard,false);
        wizard.has_arcade=true;
        wizard.show_page(Page::Ready);wait();
        const auto play_off=logged_text();
        req(play_off.find("No pilot set up")!=std::string::npos &&
            play_off.find("Share scores and replays: Off")!=std::string::npos,
            "English Play shows no pilot and sharing Off; the draft is never shown as a name");
        const auto before_change=transport_calls.load();
        click("Change pilot");
        req(wizard.page==Page::Pilot && transport_calls==before_change,
            "English Play links directly to Pilot without opening a browser or account");
        wizard.has_arcade=false;wait();
        click("Files");simple_files(false);
        std::cout<<"PASS Files-first unnamed Pilot; typed name, pending, offline, duplicate, exact retry, no retroactive upload and existing device credentials.\n";
    };
    if (!badge_test && !score_defaults_test) verify_first_run();
    if (SDL_getenv("TERRA_PILOT_FLOW_ONLY")) return 0;
    if (badge_test) {
        using namespace setup;
        req(argc==10,"File badges fixture expects the four read-only game inputs");
        setup_fixture(wizard,false);
        wizard.show_page(Page::Files);wait();
        const char* en[]={"Choose BIOS ZIP","Choose Arcade Game ZIP","Choose Saturn disc folder","Choose PlayStation disc"};
        const char* ja[]={"BIOSのZIPを選ぶ","アーケードゲームのZIPを選ぶ","サターン版のディスクフォルダーを選ぶ","PlayStation版のディスクを選ぶ"};
        auto tick=[&](int i,bool expected,bool japanese=false) {
            const auto label=(japanese?ja:en)[i];
            scroll_to(label);
            req(!disabled(label) && has_tick(label)==expected,"Badge state and picker usability match the actual verification");
        };
        auto import=[&](const fs::path& source,Game which,bool good,arcade::ZipKind kind=arcade::ZipKind::Auto) {
            wizard.start_import(source.u8string(),which,kind);
            req(wizard.import_job.valid(),"Import starts using the existing picker path");
            wait();
            const auto pending=logged_text();
            req(!byname.count(en[0]) && !byname.count(en[1]) && !byname.count(en[2]) &&
                !byname.count(en[3]) && (pending.find("Importing")!=std::string::npos ||
                pending.find("Checking")!=std::string::npos),
                "Pending import shows progress, not a misleading checkmark");
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(50);
            while (wizard.import_job.valid() && std::chrono::steady_clock::now()<deadline) {
                wizard.poll_import();std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            req(!wizard.import_job.valid() && wizard.error_message.empty()==good && wizard.page==Page::Files,
                "Import success or actionable failure is shown on Files");
            ImGui::SetScrollY(content_window(),0.f);wait();
        };
        for(int i=0;i<4;++i)tick(i,false);
        const auto bad=path/"bad-input";
        fs::create_directory(bad);
        std::ofstream(bad/"bad.iso")<<"not a disc";
        std::ofstream(bad/"stvbios.zip")<<"not a ZIP";
        import(bad,Game::Saturn,false);tick(2,false);
        import(bad/"bad.iso",Game::PlayStation,false);tick(3,false);
        import(bad/"stvbios.zip",Game::Arcade,false,arcade::ZipKind::Bios);tick(0,false);tick(1,false);
        import(fs::u8path(argv[5]),Game::Arcade,true,arcade::ZipKind::Game);tick(0,true);tick(1,true);
        import(fs::u8path(argv[7]),Game::Saturn,true);tick(2,true);tick(3,false);
        import(fs::u8path(argv[9]),Game::PlayStation,true);tick(3,true);
        import(bad/"bad.iso",Game::PlayStation,false);tick(3,true); // An intact earlier import stays valid.
        import(bad,Game::Saturn,false);tick(2,true);

        for (bool japanese : {false,true}) {
            wizard.launcher_japanese=japanese;wizard.show_page(Page::Files);
            ImGui::SetScrollY(content_window(),0.f);wait();
            const FileDialog pickups[]={FileDialog::ArcadeBiosZip,FileDialog::ArcadeGameZip,FileDialog::SaturnFolder,FileDialog::PlayStationDisc};
            for (int i=0;i<4;++i) {
                tick(i,true,japanese);
                wizard.pad_mode=true;wizard.browse_folder=path;
                click((japanese?ja:en)[i]);
                req(wizard.choosing_path && wizard.file_dialog==pickups[i],
                    "A checked action keeps its existing, correctly typed picker");
                wizard.close_picker();wizard.pad_mode=false;wait();
            }
            screenshot(japanese?"validated-four-ja":"validated-four-en");
        }
        wizard.launcher_japanese=false;wait();
        // Reopening an existing library rechecks it asynchronously; a merely
        // same-size replacement should never earn the green tick.
        auto bytes=[&](const fs::path& where,bool restore,char prior=0) {
            std::fstream file(where,std::ios::binary|std::ios::in|std::ios::out);
            char value=0;file.get(value);req(file.good(),"Fixture data byte exists");
            file.seekp(0);file.put(restore?prior:static_cast<char>(value^0x40));file.close();
            fs::last_write_time(where,fs::last_write_time(where)+std::chrono::seconds(2));
            return value;
        };
        auto check_now=[&] { wizard.files_badges_checked=0;wizard.refresh_file_badges();wait(); };
        auto await_saturn=[&] {
            if (wizard.saturn_badge_check.valid()) wizard.saturn_badge_check.wait();
            check_now();
        };
        const auto track=path/"disc"/"track01.bin";
        const auto original=bytes(track,false);
        check_now();tick(2,false);
        await_saturn();tick(2,false);
        bytes(track,true,original);
        check_now();await_saturn();tick(2,true);
        const auto ship=path/"ps1-oubu"/"oubu.bin";
        const auto donor=bytes(ship,false);
        check_now();tick(3,false);
        bytes(ship,true,donor);
        check_now();tick(3,true);
        fs::rename(ship,path/"removed-oubu.bin");check_now();tick(3,false);tick(2,true);
        fs::rename(track,path/"removed-track01.bin");check_now();tick(2,false);
        std::cout<<"PASS real four imports, pending/invalid state, available pickers EN/JA, same-size corruption, revalidation and removal.\n";
        return 0;
    }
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
        req(wizard.page==setup::Page::Ready && byname.count("Play (Saturn)"),
            "Play tab reflects the header selection");
        click("Arcade (ST-V)");
        req(wizard.play_edition==Game::Arcade && byname.count("Play (Arcade)"),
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
            const char* visible=jp ? "当たり判定を表示" : "Show hitboxes";
            scroll_to("##rank-position");
            const auto rank_y=target("##rank-position",0).y;
            req(target("##extend-position",0).y>rank_y,"Position selectors have distinct rows");
            const char* health=jp ? "ボスの体力" : "Boss health";
            scroll_to(health);
            req(content_window()->InnerRect.Contains(target(health,0)),"Boss health is reachable in the content area");
            const char* enemy_health=jp ? "敵の体力ゲージを表示" : "Show enemy health bars";
            scroll_to(enemy_health);
            req(content_window()->InnerRect.Contains(target(enemy_health,0)),"Enemy health is reachable in the content area");
            scroll_to(visible);
            req(content_window()->InnerRect.Contains(target(visible,0)),"Hitboxes is reachable in the content area");
            screenshot(jp ? "grouped-hud-ja" : "grouped-hud-en");
            if (!compact) {
                const auto hits=jp ? "攻撃やダメージの当たり判定を表示します。" : "Show attack and damage areas.";
                auto hover_tip=[&](const char* label,int index,const char* expected) {
                    scroll_to(label);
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
                hover_tip("##rank-position",0,jp ? "ゲーム画面の中でランクの位置" : "Place Rank inside the game picture");
                hover_tip("##extend-position",0,jp ? "次のエクステンドに必要な得点" : "Shows the score needed for the next extra life");
                hover_tip(jp ? "塗りつぶし" : "Filled",0,jp ? "細い線、太い線、半透明" : "Choose thin lines, thick outlines");
                scroll_to(jp ? "数値" : "Number");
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
            const unsigned requests=board_queries[0][0].load();
            click(jp?"ランキング":"Leaderboards");
            wait_row("All Original QA");
            req(!byname.count("Full leaderboard") && board_queries[0][0]>requests, "Tab opens page one directly");
            const auto* watch = jp?"再生":"Watch";
            wait();
            const auto pos=target(watch,0);
            frame([&]{io.AddMousePosEvent(2,2);});wait();
            req(logged_text().find("Scoring fixes off")==std::string::npos,"Run settings stay out of ordinary rows");
            screenshot(jp?"leaderboards-top-ja":"leaderboards-top-en");
            frame([&]{io.AddMousePosEvent(pos.x,pos.y);});wait();
            const auto row_text=logged_text();
            req(row_text.find("Scoring fixes off")!=std::string::npos,"Hover reveals this run's settings");
            frame([&]{io.AddMousePosEvent(content_window()->InnerRect.Min.x+85,pos.y);});wait();
            req(logged_text().find("Scoring fixes off")!=std::string::npos,"Pilot name opens the same run details");
            frame([&]{io.AddMousePosEvent(2,2);});wait();
            auto select_fixed=[&] {
                ImGui::SetScrollY(content_window(),0);wait();
                click(jp?"フィルター###score-filters":"Filters###score-filters");
                click(fixed);
                press(ImGuiKey_Escape);
            };
            const auto fetched=board_queries[0][0].load();
            score_action(jp?"次へ":"Next");wait_row("Pilot 11");
            req(profile.board_page==2 && board_queries[0][0]==fetched, "Ten more local results need no refetch");
            score_action(jp?"次へ":"Next");wait_row("Next batch QA");
            req(profile.board_page==3 && !profile.online_board->more,"The final batch has no Next action");
            score_action(jp?"前へ":"Previous");wait_row("Pilot 11");
            score_action(jp?"前へ":"Previous");wait_row("All Original QA");
            score_action(jp?"次へ":"Next");wait_row("Pilot 11");
            select_fixed();wait_row("All Fixed QA");
            req(profile.board_page==1,"Changing scoring on page two returns to page one");
            score_action(jp?"アーケード":"Arcade");wait_row("Arcade Original QA");select_fixed();wait_row("Arcade Fixed QA");
            score_action(jp?"サターン":"Saturn");wait_row("Saturn Original QA");select_fixed();wait_row("Saturn Fixed QA");
            score_action(jp?"全バージョン":"All editions");wait_row("All Fixed QA");
            req(profile.board_scoring_fixes[0] && profile.board_scoring_fixes[1] && profile.board_scoring_fixes[2],
                "Each edition remembers its scoring filter");
            for (int ed=0; ed<3; ++ed) for (int fix=0; fix<2; ++fix)
                req(board_queries[ed][fix]>0,"All categories retain the canonical leaderboard routes");
            std::ifstream saved(profile_settings);
            const std::string actual{std::istreambuf_iterator<char>{saved},std::istreambuf_iterator<char>{}};
            req(actual==original_setting,"Leaderboard filters never rewrite game scoring preference");
            permit_fake_boards=false;
            shown=&wizard;wait();
        }
        std::cout<<"PASS EN/JA row hover, ten scores per page, forward/back across server batches, filters and saved settings.\n";
    };
    verify_board_categories();
    if (board_only) return 0;
    if (score_defaults_test) {
        using namespace setup;
        // The launch uses SDL's inherited environment as well as a hidden fixture parent.
        SDL_SetEnvironmentVariable(SDL_GetEnvironment(),"SDL_VIDEO_DRIVER","dummy",true);
        SDL_SetEnvironmentVariable(SDL_GetEnvironment(),"SDL_AUDIO_DRIVER","dummy",true);
        SDL_SetEnvironmentVariable(SDL_GetEnvironment(),"SDL_RENDER_DRIVER","software",true);
        for (const char* value : {"", "auto", "false", "true"}) {
            auto paths=make_profile(value[0]?value:"unset-play");
            const auto* stv=SDL_getenv("TERRA_SCORING_QA_STV_LIBRARY");
            const auto* saturn=SDL_getenv("TERRA_SCORING_QA_SATURN_LIBRARY");
            const auto* engines=SDL_getenv("TERRA_SCORING_QA_ENGINES");
            const bool launch_native=stv && saturn && engines;
            if (launch_native) {
                fs::create_directory_symlink(fs::path(stv),paths.home/"stv");
                fs::create_directory_symlink(fs::path(saturn),paths.home/"disc");
                paths.engine=fs::path(engines)/"TerraDiver";
            }
            const auto file=paths.home/"settings.ini";
            const std::string initial=std::string("[game]\n")+(value[0]?std::string("scoring_fixes = ")+value+"\n":"");
            write_settings_file(file,initial);
            Wizard profile(window,paths);
            profile.has_arcade=true;profile.has_saturn=true;
            profile.show_page(Page::Ready);
            setup_fixture(profile,false);
            for (const char* edition : {"Arcade (ST-V)", "Sega Saturn"}) {
                click(edition);
                const bool fixed=std::string_view(value)=="true";
                click(fixed?"Fixed":"Original"); // Already selected: must not write a preference.
                req(profile.preferences.get("game","scoring_fixes","")==value,
                    "Play already displays the selected scoring treatment without saving it");
                if (launch_native) {
                    const bool arcade=std::string_view(edition)=="Arcade (ST-V)";
                    click(arcade?"Play (Arcade)":"Play (Saturn)");
                    req(profile.game_process!=nullptr,"Actual Play action starts the matching native engine");
                    const auto log_file=paths.home/"last-game.log";
                    const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(12);
                    bool matched=false;
                    while (std::chrono::steady_clock::now()<until) {
                        std::ifstream log(log_file);
                        const std::string lines{std::istreambuf_iterator<char>(log),{}};
                        if (lines.find(fixed?"Bomb scoring rules: Fixed (7)":"Bomb scoring rules: Original (0)") != std::string::npos &&
                            lines.find(arcade?"boot: FIRMWARE":"boot: SOQ") != std::string::npos) {
                            matched=true;break;
                        }
                        std::this_thread::sleep_for(std::chrono::milliseconds(18));
                    }
                    SDL_KillProcess(profile.game_process,true);
                    SDL_WaitProcess(profile.game_process,true,nullptr);
                    profile.poll_running_game();
                    wait();
                    req(matched,"Actual engine launch retained the launcher's scoring preference");
                }
            }
            // Existing online onboarding may materialize unrelated defaults; it must not seed scoring.
            req(Preferences(file).get("game","scoring_fixes","")==value,
                "Opening, launching, returning from Play preserve the exact scoring preference");
            shown=&wizard;wait();
        }
        std::cout<<"PASS actual Play in both editions: unset/auto Original, explicit Original/Fixed unchanged.\n";
        return 0;
    }

    auto verify_tab_order=[&] {
        // Keep a private unresolved request so tab activation makes no network call.
        std::promise<setup::ReplayBoard> offline_board;
        wizard.board_request=offline_board.get_future();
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
            click(jp ? "ゲーム" : "Game");eight_levels();
            click(jp ? "プレイ" : "Play");
            screenshot(jp ? "compact-play-ja" : "compact-play-en");
            ImGuiWindow* content=nullptr;
            for (auto* w : GImGui->Windows)
                if (w->Active && std::string_view(w->Name).find("/content")!=std::string_view::npos)
                    content=w;
            req(content != nullptr, "Compact Play content found");
            const auto toggle = boxes.at(byname.at(jp ? "リプレイを記録" : "Record replay").front());
            req(toggle.Max.y <= content->InnerRect.Max.y && content->ScrollMax.y == 0,
                "Compact Play shows Record replay without scrolling");
            auto pt=content->InnerRect.GetCenter();
            for (int x=0;x<5;++x) frame([&] { io.AddMousePosEvent(pt.x,pt.y);io.AddMouseWheelEvent(0,-1); });
            wait();
            const auto launch=target(jp ? "プレイ（アーケード版）" : "Play (Arcade)",0);
            req(launch.y < content->InnerRect.Max.y && launch.y > content->InnerRect.Min.y,
                "Compact Play scrolling reaches the Launch action");
            const char* pilot_action=jp ? "変更する" : "Change pilot";
            const auto link=target(pilot_action,0);
            req(link.y > content->InnerRect.Max.y && link.y < GImGui->IO.DisplaySize.y && link.x > launch.x,
                "Compact pilot link is visible at bottom right outside the scrolling content");
            screenshot(jp ? "compact-play-bottom-ja" : "compact-play-bottom-en");
            const auto before=transport_calls.load();
            focus_in(pilot_action,ImGui::FindWindowByName("###setup"));
            press(jp ? ImGuiKey_GamepadFaceDown : ImGuiKey_Enter);
            req(wizard.page==setup::Page::Pilot && transport_calls==before,
                "Compact keyboard/controller pilot link navigates without touching the account");
            if (io.WantTextInput) press(ImGuiKey_Escape); // Leave the newly focused pilot-name editor first.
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
        wizard.arcade_files.bios_stamp=setup::media::stamp(bios_fixture);
        wait();
        req(has_tick(bios) && !has_tick(arcade),"Only the already validated BIOS path gets a tick");
        screenshot(japanese ? "files-bios-ready-ja" : "files-bios-ready-en");
        wizard.pad_mode=true;
        click(bios);
        req(wizard.choosing_path && wizard.file_dialog==setup::FileDialog::ArcadeBiosZip,
            "Checked BIOS remains reselectable");
        wizard.close_picker();wizard.pad_mode=false;
        wizard.arcade_files.game=game_fixture;
        wizard.arcade_files.game_stamp=setup::media::stamp(game_fixture);
        frame([&] { io.AddMousePosEvent(5,5); });
        wait();
        req(has_tick(bios) && has_tick(arcade),"Both validated paths have ticks");
        screenshot(japanese ? "files-both-ready-ja" : "files-both-ready-en");
        std::ofstream(game_fixture) << "replaced after the first validation";
        wait();
        req(has_tick(bios) && !has_tick(arcade),"A replaced ZIP loses its tick even at the same path");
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
    req(!byname.count("1"), "Play has no duplicate difficulty");
    click("Game");eight_levels();
    req(logged_text().find("5 · Default (Arcade equivalent)") != std::string::npos, "Saturn equivalence is visible");
    click("5");
    req(setup::Preferences(path/"settings.ini").get("game","saturn_difficulty","").empty(),"Unconfigured five needs no preference write");
    click("4");click("5");
    req(setup::Preferences(path/"settings.ini").get("game","saturn_difficulty","")=="5","Explicit Saturn value persisted");
    click("##quick-edition");click("Arcade (ST-V)");eight_levels();click("6");
    press(ImGuiKey_RightArrow);press(ImGuiKey_Enter);
    req(setup::Preferences(path/"settings.ini").get("game","arcade_difficulty","")=="7","Arcade difficulty persisted");
    req(setup::Preferences(path/"settings.ini").get("game","saturn_difficulty","")=="5","Arcade must not alter Saturn");
    click("Play");
    auto scoring_selected=[&](const char* label) {
        const auto rect=boxes.at(byname.at(label).front());
        for (auto* list : ImGui::GetDrawData()->CmdLists)
            for(const auto& v : list->VtxBuffer)
                if (v.col==IM_COL32(248,192,0,255) && std::abs(v.pos.x-rect.Min.x) < .1f &&
                    std::abs(v.pos.y-rect.Min.y) < .1f)
                    return true;
        return false;
    };
    auto scoring_above_launch=[&](const char* score,const char* launch) {
        log_controls=true; frame(); log_controls=false;
        const auto& check=boxes.at(byname.at(score).front());
        const auto& button=boxes.at(byname.at(launch).front());
        const auto title=drawn_text.find(wizard.launcher_japanese
            ? "ボムの得点バグ" : "Bomb scoring bugs");
        req(title != std::string::npos && button.Min.y > check.Max.y,
            "Play shows scoring above Launch");
    };
    auto pilot_caption=[&](const char* expected,const char* link) {
        log_controls=true;frame();log_controls=false;
        req(drawn_text.find(expected)!=std::string::npos && drawn_text.find("Launching with")==std::string::npos &&
            drawn_text.find(wizard.launcher_japanese ? "スコアとリプレイの公開：オフ" : "Share scores and replays: Off")!=std::string::npos &&
            byname.count(link)==1 && byname.at(link).size()==1,
            "Contextual Play shows the saved pilot status and exactly one in-app link");
        const auto& action=boxes.at(byname.at(link).front());
        const auto* content=content_window();
        req(action.Min.y > content->InnerRect.Max.y && action.Max.y < GImGui->IO.DisplaySize.y &&
            action.Max.x > content->InnerRect.Max.x - 30 && action.Max.x <= GImGui->IO.DisplaySize.x,
            "Pilot link sits below the divider at the right edge of the Play footer");
    };
    pilot_caption("(No pilot set up, ","Change pilot");
    std::copy_n("Uncommitted draft",18,wizard.pilot_name_draft);
    pilot_caption("(No pilot set up, ","Change pilot");
    const auto before_link=transport_calls.load();
    const auto before_settings=setup::fs::last_write_time(path/"settings.ini");
    click("Change pilot");
    req(wizard.page==setup::Page::Pilot && wizard.return_page==setup::Page::Ready &&
        !wizard.pilot_link.valid() && transport_calls==before_link &&
        setup::fs::last_write_time(path/"settings.ini")==before_settings,
        "Change pilot opens the in-app Pilot area without browsing, network or settings writes");
    scroll_to("Back");click("Back");
    scoring_above_launch("Original","Play (Arcade)");
    req(scoring_selected("Original") && !scoring_selected("Fixed") &&
        setup::Preferences(path/"settings.ini").get("game","scoring_fixes","").empty(),
        "Unset profile shows Original without writing it");
    screenshot("play-arcade-en");
    click("Sega Saturn");
    req(scoring_selected("Original"),"Unset Saturn also shows Original");
    click("Fixed");
    click("Original");
    click("Arcade (ST-V)");
    req(scoring_selected("Original") && setup::Preferences(path/"settings.ini").get("game","scoring_fixes","")=="false",
        "Explicit Original persists across editions");
    click("Original");press(ImGuiKey_GamepadDpadRight);press(ImGuiKey_GamepadFaceDown);
    req(scoring_selected("Fixed") && setup::Preferences(path/"settings.ini").get("game","scoring_fixes","")=="true",
        "Controller activates Fixed and writes the same scoring key");
    click("HUD");
    req(wizard.rank_units==int(terra_rank::Units::Absolute),"Fresh profile should display Absolute");
    click("Percentage");click("Play");click("HUD");
    req(wizard.rank_units==int(terra_rank::Units::Percentage) &&
        setup::Preferences(path/"settings.ini").get("display","rank_units","")=="percentage",
        "Explicit Percentage survives re-entry and settings reload");
    click("Absolute");click("Play");click("HUD");
    req(wizard.rank_units==int(terra_rank::Units::Absolute),"Explicit Absolute survives re-entry");
    req(!byname.count("Wireframe"),"Style hidden while hitboxes off");
    scroll_to("Show hitboxes");click("Show hitboxes");
    req(setup::Preferences(path/"settings.ini").get("display","hitboxes","")=="true","Hitboxes persists same host setting");
    click("Thick outline");
    req(setup::Preferences(path/"settings.ini").get("display","hitboxes_style","")=="thick-outline","Thick style");
    click("Filled");click("Show hitboxes");
    req(!byname.count("Filled"),"Disabled overlay hides style without erasing it");
    click("Show hitboxes");req(setup::Preferences(path/"settings.ini").get("display","hitboxes_style","")=="filled","Filled style retained");
    using Extend = terra_extend::Position;
    req(slot_blocked("##extend-position","Bottom left"),"Occupied Rank position is disabled");
    req(wizard.next_extend_position==Extend::Off, "Next Extend cannot occupy Rank's bottom-left position");
    pick_position("##extend-position","Top centre");
    req(wizard.next_extend_position==Extend::TopCenter, "Next Extend can occupy an unused slot");
    req(slot_blocked("##rank-position","Top centre"),"Occupied Extend position is disabled");
    req(wizard.rank_location==terra_rank::BottomLeft, "Rank cannot move into Next Extend's position");
    scroll_to("Off");click("Off",0);req(slot_blocked("##rank-position","Top centre"),"Rank Off still respects occupied slots");
    req(wizard.rank_location==terra_rank::BottomLeft, "Stored Rank slot cannot claim active Next Extend");
    pick_position("##rank-position","Bottom right");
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
    click("HUD");pick_position("##extend-position","Off");click("Play");
    req(setup::Preferences(settings).get("display","next_extend","")=="false" &&
        setup::Preferences(settings).get("display",terra_extend::position_key,"")=="off",
        "Explicit Off resolves and saves the conflicting profile");
    click("Graphics");scroll_to("Lottes Lite");click("Lottes Lite");click("Play");
    req(setup::Preferences(path/"settings.ini").get("display","crt_filter","")=="lottes-lite","Lite stable id");
    click("Graphics");scroll_to("Lottes");click("Lottes");click("Play");
    req(setup::Preferences(path/"settings.ini").get("display","crt_filter","")=="lottes-fast","Lottes stable id");
    click("Graphics");scroll_to("PVM");click("PVM");click("Play");
    req(setup::Preferences(path/"settings.ini").get("display","crt_filter","")=="pvm","PVM stable id");
    click("Graphics");scroll_to("Royale");click("Royale");click("Play");
    req(setup::Preferences(path/"settings.ini").get("display","crt_filter","")=="royale","Royale stable id");
    click("Sega Saturn");
    req(byname.count("Play (Saturn)")&&!byname.count("Play (Arcade)"),"One active launch button");
    scoring_above_launch("Fixed","Play (Saturn)");
    screenshot("play-saturn-en");
    req(wizard.save_score_choice(false,"TwentyCharacterPilot"),"An effective configured name may exist with sharing off");
    pilot_caption("(Pilot: TwentyCharacterPilot, ","Change pilot");
    req(wizard.preferences.score_queue().empty(),"Caption does not opt in");
    wizard.launcher_japanese=true;wait();
    pilot_caption("（パイロット：TwentyCharacterPilot、","変更する");
    scoring_above_launch("修正版","プレイ（サターン版）");
    screenshot("play-saturn-ja");
    click("アーケード版（ST-V）");
    scoring_above_launch("修正版","プレイ（アーケード版）");
    screenshot("play-arcade-ja");
    fixture_existing_pilot(wizard,"Linked Pilot");
    pilot_caption("（パイロット：Linked Pilot、","変更する");
    focus_in("変更する",ImGui::FindWindowByName("###setup"));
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
