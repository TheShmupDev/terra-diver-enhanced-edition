#include "arcade.h"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <deque>
#include <fstream>
#include <future>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace std::chrono_literals;

namespace {
std::string trim(const std::string &text) {
    auto first = text.find_first_not_of(" \t\r\n");
    return first == text.npos ? "" : text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}
void store(const fs::path &path, const std::string &data) {
    auto temp = path;
    temp += "." + std::to_string(SDL_GetPerformanceCounter()) + ".new";
    std::ofstream out(temp, std::ios::binary);
    out << data;
    out.close();
    if (!out)
        throw std::runtime_error("Could not save your choices. Check the available storage and try again.");
    std::error_code ec;
    fs::rename(temp, path, ec);
    if (ec) {
        fs::remove(temp, ec);
        throw std::runtime_error(
            "Could not update your settings. Close any other copy of the game and try again.");
    }
}
// Preserve gamepad profiles, comments and settings the tester changed in the game.
class Preferences {
    using Keys = std::map<std::string, std::string>;
    std::map<std::string, Keys> values, changes;
    fs::path path;
    static std::string header(const std::string &s) {
        return s.size() > 2 && s.front() == '[' && s.back() == ']' ? s.substr(1, s.size() - 2) : "";
    }

  public:
    explicit Preferences(fs::path file) : path(std::move(file)) {
        std::ifstream in(path);
        std::string section;
        for (std::string line; std::getline(in, line);) {
            auto s = trim(line), h = header(s);
            if (!h.empty()) {
                section = h;
                continue;
            }
            auto eq = s.find('=');
            if (!s.empty() && s[0] != ';' && s[0] != '#' && eq != s.npos)
                values[section][trim(s.substr(0, eq))] = trim(s.substr(eq + 1));
        }
    }
    std::string get(const std::string &section, const std::string &key, const std::string &fallback) const {
        auto i = values.find(section);
        if (i != values.end()) {
            auto j = i->second.find(key);
            if (j != i->second.end())
                return j->second;
        }
        return fallback;
    }
    void set(const std::string &section, const std::string &key, const std::string &v) {
        values[section][key] = changes[section][key] = v;
    }
    void save() {
        auto pending = changes;
        std::ifstream in(path);
        std::ostringstream out;
        std::string section;
        auto append = [&] {
            auto it = pending.find(section);
            if (it != pending.end()) {
                for (auto &kv : it->second)
                    out << kv.first << " = " << kv.second << "\n";
                pending.erase(it);
            }
        };
        for (std::string line; std::getline(in, line);) {
            std::string s = trim(line), h = header(s);
            if (!h.empty()) {
                append();
                section = h;
            }
            auto eq = s.find('=');
            auto it = pending.find(section);
            if (eq != s.npos && it != pending.end()) {
                auto k = trim(s.substr(0, eq));
                auto v = it->second.find(k);
                if (v != it->second.end()) {
                    line = k + " = " + v->second;
                    it->second.erase(v);
                }
            }
            out << line << "\n";
        }
        append();
        for (auto &sec : pending)
            if (!sec.second.empty()) {
                out << "\n[" << sec.first << "]\n";
                for (auto &kv : sec.second)
                    out << kv.first << " = " << kv.second << "\n";
            }
        in.close();
        store(path, out.str());
        changes.clear();
    }
};
struct Selection {
    std::mutex mutex;
    bool open = false;
    std::string path, error;
};
void SDLCALL picked(void *context, const char *const *files, int) {
    auto &s = *static_cast<Selection *>(context);
    std::lock_guard<std::mutex> lock(s.mutex);
    if (!files)
        s.error = "Drop the folder here or paste its path.";
    else if (files[0])
        s.path = files[0];
    s.open = false;
}
std::string folder_url(const fs::path &path) {
    std::string out = "file://";
    auto raw = fs::absolute(path).generic_u8string();
    if (raw.front() != '/')
        out += '/';
    constexpr char hex[] = "0123456789ABCDEF";
    for (unsigned char c : raw) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            std::string_view("/:-_.~").find(c) != std::string_view::npos)
            out += char(c);
        else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}
struct Paths {
    fs::path home, engine, font;
};
Paths paths() {
    const char *base = SDL_GetBasePath();
    if (!base)
        throw std::runtime_error(
            "The game folder could not be opened. Extract the full download and try again.");
    char *pref = SDL_GetPrefPath("Terra Diver", "Playtest");
    if (!pref)
        throw std::runtime_error("Your computer could not create a folder for game saves.");
    fs::path home = fs::u8path(pref), root = fs::u8path(base);
    SDL_free(pref);
#ifdef __APPLE__
    return {home, root / ".." / "MacOS" / "TerraDiver", root / "Inter-Regular.ttf"};
#elif defined(_WIN32)
    return {home, root / "Game" / "TerraDiver.exe", root / "Inter-Regular.ttf"};
#else
    return {home, root / "Game" / "TerraDiver", root / "Inter-Regular.ttf"};
#endif
}
const ImVec4 muted{0.68f, 0.75f, 0.80f, 1}, mint{0.50f, 0.93f, 0.77f, 1}, error_color{1, 0.70f, 0.56f, 1};
void copy(const std::string &t, ImVec4 color = ImVec4(0.90f, 0.93f, 0.95f, 1)) {
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(t.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}
void title(const char *text) {
    ImGui::PushFont(nullptr, 34);
    copy(text);
    ImGui::PopFont();
    ImGui::Spacing();
}
void label(const char *text) {
    ImGui::Spacing();
    ImGui::PushFont(nullptr, 20);
    copy(text);
    ImGui::PopFont();
}
bool button(const char *text, bool primary = false) {
    if (primary) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.21f, .49f, .42f, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.25f, .60f, .50f, 1));
    }
    bool hit = ImGui::Button(text, ImVec2(0, 40));
    if (primary)
        ImGui::PopStyleColor(2);
    return hit;
}
enum class Page { Disc, Controls, Picture, Ready };

struct Wizard {
    SDL_Window *win;
    Paths files;
    Preferences prefs;
    Selection selection;
    disc::Progress progress;
    std::future<std::string> import_job;
    Page page;
    arcade::Files arcade_files;
    std::deque<std::string> drops;
    bool stv = false;
    bool has_saturn = false, has_arcade = false, editing_files = false;
    bool done = false, show_path = false;
    char typed[2048]{};
    std::string trouble, feedback;
    SDL_AudioStream *sound = nullptr;
    SDL_Process *playing = nullptr;
    std::map<SDL_JoystickID, SDL_Gamepad *> controllers;
    int capture = -1;
    bool capture_pad = false, focus_next = true;
    bool trigger_ready[2]{};
    int volume = 85;
    bool fullscreen = false, early = true, arcade_early = false, integer = false;
    int vsync = 0, reflex = 2, crt = 0, rank = 0;
    const char *crt_ids[3] = {"off", "lottes-fast", "royale"};
    const char *rank_ids[4] = {"off", "number", "graph", "both"};
    const char *sync_ids[3] = {"off", "on", "adaptive"};
    const char *reflex_ids[3] = {"off", "on", "boost"};
    const char *binding_keys[13] = {"start", "a", "b", "c", "up", "down", "left", "right", "x", "y", "z", "l", "r"};
    const char *pad_defaults[13] = {"start", "x", "a", "b", "dpup", "dpdown", "dpleft", "dpright", "y", "lefttrigger", "righttrigger", "leftshoulder", "rightshoulder"};
    std::string pad_section(SDL_JoystickID id) const {
        char guid[33];
        SDL_GUIDToString(SDL_GetGamepadGUIDForID(id), guid, sizeof guid);
        return std::string("gamepad ") + guid;
    }
    std::string pad_value(SDL_JoystickID id, int i) const {
        return prefs.get(pad_section(id), binding_keys[i],
                         prefs.get("gamepad", binding_keys[i], pad_defaults[i]));
    }
    std::string friendly_pad(SDL_Gamepad *pad, const std::string &value) const {
        if (value == "start")
            return "Start / Menu";
        if (value == "lefttrigger") return "Left trigger";
        if (value == "righttrigger") return "Right trigger";
        auto b = SDL_GetGamepadButtonFromString(value.c_str());
        if (b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) return "Left shoulder";
        if (b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) return "Right shoulder";
        if (b >= SDL_GAMEPAD_BUTTON_SOUTH && b <= SDL_GAMEPAD_BUTTON_NORTH) {
            switch (SDL_GetGamepadButtonLabel(pad, b)) {
            case SDL_GAMEPAD_BUTTON_LABEL_A:
                return "A";
            case SDL_GAMEPAD_BUTTON_LABEL_B:
                return "B";
            case SDL_GAMEPAD_BUTTON_LABEL_X:
                return "X";
            case SDL_GAMEPAD_BUTTON_LABEL_Y:
                return "Y";
            case SDL_GAMEPAD_BUTTON_LABEL_CROSS:
                return "Cross";
            case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE:
                return "Circle";
            case SDL_GAMEPAD_BUTTON_LABEL_SQUARE:
                return "Square";
            case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE:
                return "Triangle";
            default:
                break;
            }
        }
        return value;
    }
    const char *defaults[13] = {"Return", "Z", "X", "C", "Up", "Down", "Left", "Right", "A", "S", "D", "Q", "W"};
    static int pad_input(const std::string &name) {
        if (name == "lefttrigger") return SDL_GAMEPAD_BUTTON_COUNT;
        if (name == "righttrigger") return SDL_GAMEPAD_BUTTON_COUNT + 1;
        return SDL_GetGamepadButtonFromString(name.c_str());
    }
    bool conflicts(bool pad, SDL_JoystickID id, int candidate) const {
        for (int i = 0; i < 13; ++i) {
            if (i == capture)
                continue;
            std::istringstream names(pad ? pad_value(id, i) : prefs.get("keyboard", binding_keys[i], defaults[i]));
            for (std::string name; std::getline(names, name, ',');) {
                auto key = trim(name);
                int bound = pad ? pad_input(key) : int(SDL_GetScancodeFromName(key.c_str()));
                if (bound == candidate)
                    return true;
            }
        }
        return false;
    }
    void refresh_games() {
        has_saturn = disc::installed(files.home / "disc");
        has_arcade = arcade::installed(files.home / "stv");
    }
    void edit_files(bool arcade) {
        stv = arcade;
        editing_files = true;
        typed[0] = 0;
        show_path = false;
        go(Page::Disc);
    }
    void load_choices() {
        fullscreen = prefs.get("display", "fullscreen", "false") == "true";
        early = prefs.get("display", "early_sprites", "true") == "true";
        arcade_early = prefs.get("display", "arcade_early_sprites", "false") == "true";
        integer = prefs.get("display", "picture_scale", "tv") == "integer";
        for (int i = 0; i < 3; ++i) {
            if (prefs.get("display", "vsync", "off") == sync_ids[i])
                vsync = i;
            if (prefs.get("display", "reflex", "boost") == reflex_ids[i])
                reflex = i;
        }
        for (int i = 0; i < 3; ++i)
            if (prefs.get("display", "crt_filter", "off") == crt_ids[i])
                crt = i;
        for (int i = 0; i < 4; ++i)
            if (prefs.get("display", "rank_hud", "off") == rank_ids[i])
                rank = i;
        try {
            volume = std::clamp(std::stoi(prefs.get("audio", "volume", "85")), 0, 100);
        } catch (const std::exception &) {
        }
    }
    explicit Wizard(SDL_Window *w, Paths p)
        : win(w), files(std::move(p)), prefs(files.home / "settings.ini") {
        refresh_games();
        bool completed = (has_saturn && fs::exists(files.home / "setup-complete")) ||
                         (has_arcade && fs::exists(files.home / "stv-setup-complete"));
        go(completed ? Page::Ready : Page::Disc);
        load_choices();
        int count = 0;
        auto ids = SDL_GetGamepads(&count);
        for (int i = 0; i < count; ++i)
            add(ids[i]);
        SDL_free(ids);
    }
    ~Wizard() {
        progress.cancel = true;
        if (import_job.valid())
            import_job.wait();
        for (auto &entry : controllers)
            SDL_CloseGamepad(entry.second);
        if (sound)
            SDL_DestroyAudioStream(sound);
        if (playing)
            SDL_DestroyProcess(playing);
    }
    void add(SDL_JoystickID id) {
        if (!controllers.count(id))
            if (auto *c = SDL_OpenGamepad(id))
                controllers[id] = c;
    }
    void go(Page p) {
        page = p;
        capture = -1;
        feedback.clear();
        trouble.clear();
        focus_next = true;
    }
    bool dialog_open() {
        std::lock_guard<std::mutex> l(selection.mutex);
        return selection.open;
    }
    void browse(bool zip = false) {
        {
            std::lock_guard<std::mutex> l(selection.mutex);
            if (selection.open)
                return;
            selection.open = true;
        }
        static const SDL_DialogFileFilter filter{"Arcade ZIP", "zip"};
        if (zip) SDL_ShowOpenFileDialog(picked, &selection, win, &filter, 1, nullptr, false);
        else SDL_ShowOpenFolderDialog(picked, &selection, win, nullptr, false);
    }
    void start_import(std::string path) {
        if (import_job.valid() || path.empty())
            return;
        if (path.size() > 1 && path.front() == '"' && path.back() == '"')
            path = path.substr(1, path.size() - 2);
        trouble.clear();
        feedback.clear();
        const auto source = fs::u8path(path);
        try {
            auto name = source.filename().u8string();
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            if (name == "stvbios.zip" || name == "sokyugrt.zip") stv = true;
            else if (source.extension() == ".cue" || (!editing_files && source.extension() == ".bin")) stv = false;
            else if (!editing_files && fs::is_directory(source))
                stv = fs::exists(source / "sokyugrt.zip") || fs::exists(source / "stvbios.zip") || arcade::installed(source);
            editing_files = true;
            if (stv) {
                arcade_files.select(source);
                if (!arcade_files.complete()) {
                    feedback = arcade_files.game.empty() ? "BIOS ready. Choose sokyugrt.zip." : "Game ready. Choose stvbios.zip.";
                    return;
                }
            }
        } catch (const fs::filesystem_error &) {
            trouble = "Cannot open that folder.";
            return;
        } catch (const std::exception &e) {
            trouble = e.what();
            return;
        }
        progress.cancel = false;
        progress.tracks = 0;
        import_job = std::async(std::launch::async, [this, source, arcade_mode = stv, zips = arcade_files] {
            try {
                if (arcade_mode) arcade::import(zips, files.home / "stv", progress);
                else disc::import(source, files.home / "disc", progress);
                return std::string{};
            } catch (const fs::filesystem_error &) {
                return std::string("Cannot copy files. Check folder access and free space.");
            } catch (const std::exception &e) {
                return std::string(e.what());
            }
        });
    }
    void poll() {
        std::string path;
        {
            std::lock_guard<std::mutex> l(selection.mutex);
            path.swap(selection.path);
            if (!selection.error.empty()) {
                trouble = selection.error;
                selection.error.clear();
                show_path = true;
            }
        }
        if (!path.empty())
            start_import(path);
        if (import_job.valid() && import_job.wait_for(0ms) == std::future_status::ready) {
            trouble = import_job.get();
            if (trouble.empty()) {
                refresh_games();
                editing_files = false;
                show_path = false;
                typed[0] = 0;
                go(Page::Disc);
            }
        }
        if (!import_job.valid() && !drops.empty()) {
            std::string next = std::move(drops.front());
            drops.pop_front();
            start_import(next);
        }
    }
    void event(const SDL_Event &e) {
        if (e.type == SDL_EVENT_QUIT ||
            (e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && e.window.windowID == SDL_GetWindowID(win))) {
            if (!dialog_open()) {
                done = true;
                progress.cancel = true;
            }
        }
        if (e.type == SDL_EVENT_DROP_FILE && e.drop.data && page == Page::Disc)
            drops.emplace_back(e.drop.data);
        if (e.type == SDL_EVENT_GAMEPAD_ADDED)
            add(e.gdevice.which);
        if (e.type == SDL_EVENT_GAMEPAD_REMOVED) {
            auto it = controllers.find(e.gdevice.which);
            if (it != controllers.end()) {
                SDL_CloseGamepad(it->second);
                controllers.erase(it);
            }
        }
        if (page != Page::Controls)
            return;
        if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
            auto sc = e.key.scancode;
            std::string key = SDL_GetScancodeName(sc);
            if (capture >= 0) {
                if (sc == SDL_SCANCODE_ESCAPE) {
                    capture = -1;
                    return;
                }
                if (capture_pad)
                    return;
                if (key.empty() || key.find_first_of(",=;#") != key.npos) {
                    feedback = "Choose a letter, number or function key.";
                    return;
                }
                if (sc == SDL_SCANCODE_F11 || sc == SDL_SCANCODE_F12 || sc == SDL_SCANCODE_AC_BACK) {
                    feedback = "The game uses that key for a shortcut. Choose a different key.";
                    return;
                }
                if (conflicts(false, 0, sc)) {
                    feedback = "That key already drives another action. Choose a different key.";
                    return;
                }
                prefs.set("keyboard", binding_keys[capture], key);
                capture = -1;
                feedback = "Key saved for this setup.";
            } else if (!key.empty())
                feedback = "Keyboard detected  /  " + key;
        } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
            bool axis = e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION;
            auto it = controllers.find(axis ? e.gaxis.which : e.gbutton.which);
            if (it == controllers.end()) return;
            const char *b;
            if (axis) {
                if (e.gaxis.axis != SDL_GAMEPAD_AXIS_LEFT_TRIGGER && e.gaxis.axis != SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
                    if (std::abs(int(e.gaxis.value)) > 23000) feedback = "Controller stick detected";
                    return;
                }
                int index = e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
                if (capture >= 0 && capture_pad && it == controllers.begin()) {
                    if (e.gaxis.value < 8000) trigger_ready[index] = true;
                    if (!trigger_ready[index]) return;
                }
                if (e.gaxis.value <= 16384) return;
                b = index ? "righttrigger" : "lefttrigger";
            } else {
                b = SDL_GetGamepadStringForButton(SDL_GamepadButton(e.gbutton.button));
            }
            if (!b) return;
            if (capture >= 0 && capture_pad) {
                if (it != controllers.begin()) {
                    feedback = "Use the first controller listed.";
                    return;
                }
                int input = pad_input(b);
                if (input == SDL_GAMEPAD_BUTTON_BACK || input == SDL_GAMEPAD_BUTTON_GUIDE) {
                    feedback = "That button opens the pause menu. Choose another.";
                    return;
                }
                if (conflicts(true, it->first, input)) {
                    feedback = "That button already drives another action. Choose a different button.";
                    return;
                }
                prefs.set(pad_section(it->first), binding_keys[capture], b);
                capture = -1;
            }
            feedback = std::string(SDL_GetGamepadName(it->second)) + "  /  " + friendly_pad(it->second, b);
        }
    }
    void test_audio() {
        if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            feedback = "No speaker is available. Check the selected audio output.";
            return;
        }
        if (!sound) {
            SDL_AudioSpec spec{SDL_AUDIO_F32, 1, 44100};
            sound = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        }
        if (!sound) {
            feedback = "No speaker could be opened. Check your audio output and try again.";
            return;
        }
        std::array<float, 13230> samples{};
        for (size_t i = 0; i < samples.size(); i++) {
            float t = float(i) / 44100;
            samples[i] = .20f * std::sin(2 * 3.14159265f * 440 * t) * std::min(1.f, t * 100) *
                         std::min(1.f, (.30f - t) * 18);
        }
        SDL_ClearAudioStream(sound);
        SDL_SetAudioStreamGain(sound, volume / 100.f);
        if (!SDL_PutAudioStreamData(sound, samples.data(), int(samples.size() * sizeof(float))) ||
            !SDL_ResumeAudioStreamDevice(sound))
            feedback = "The speaker test could not play. Check your audio output.";
        else
            feedback = volume ? "Playing a short tone." : "Volume is at zero. Raise it to hear the tone.";
    }
    void finish_setup() {
        prefs.set("display", "vsync", sync_ids[vsync]);
        prefs.set("display", "crt_filter", crt_ids[crt]);
        prefs.set("display", "rank_hud", rank_ids[rank]);
        prefs.set("display", "reflex", reflex_ids[reflex]);
        prefs.set("display", "early_sprites", early ? "true" : "false");
        prefs.set("display", "arcade_early_sprites", arcade_early ? "true" : "false");
        prefs.set("display", "picture_scale", integer ? "integer" : "tv");
        prefs.set("display", "fullscreen", fullscreen ? "true" : "false");
        prefs.set("audio", "volume", std::to_string(volume));
        try {
            prefs.save();
            if (has_saturn) store(files.home / "setup-complete", "1\n");
            if (has_arcade) store(files.home / "stv-setup-complete", "1\n");
            go(Page::Ready);
        } catch (const std::exception &e) { trouble = e.what(); }
    }
    void launch(bool arcade) {
        refresh_games();
        if (!(arcade ? has_arcade : has_saturn)) {
            edit_files(arcade);
            trouble = "Game files missing. Add them again.";
            return;
        }
        auto game = files.engine;
        if (arcade) game.replace_filename("TerraDiverSTV" + game.extension().string());
        if (!fs::is_regular_file(game)) {
            trouble = "Game program missing. Reinstall the playtest.";
            return;
        }
        std::string engine = fs::absolute(game).lexically_normal().u8string(),
                    cwd = files.home.u8string();
        const char *argv[] = {engine.c_str(), arcade ? "--cartridge" : "--cue",
                              arcade ? "stv/cartridge.bin" : "disc/game.cue", "--settings", "settings.ini",
                              "--save", arcade ? "stv.eep" : "backup.bin", nullptr};
        auto props = SDL_CreateProperties();
        SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv);
        SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, cwd.c_str());
        // The engine loads relative ASCII paths, including under a Unicode Windows user name.
        auto logfile = files.home / "last-game.log";
        SDL_IOStream *log = SDL_IOFromFile(logfile.u8string().c_str(), "wb");
        if (log) {
            SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_REDIRECT);
            SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_POINTER, log);
        }
        playing = SDL_CreateProcessWithProperties(props);
        SDL_DestroyProperties(props);
        if (log)
            SDL_CloseIO(log);
        if (!playing) {
            trouble = "Cannot start the game. Reinstall the playtest.";
            return;
        }
        SDL_HideWindow(win);
    }
    void files_page() {
        title("Your games");
        copy("Add one or both.", muted);
        ImGui::BeginDisabled(import_job.valid() || dialog_open());
        if (ImGui::BeginTable("games", 3, ImGuiTableFlags_SizingStretchProp)) {
            for (int row = 0; row < 2; ++row) {
                bool arcade = row == 1, present = arcade ? has_arcade : has_saturn;
                ImGui::PushID(row);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(arcade ? "ST-V Arcade" : "Saturn");
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                copy(present ? "Ready" : "Needs files", present ? mint : muted);
                ImGui::TableNextColumn();
                if (ImGui::Button(present ? "Replace files" : "Add files")) edit_files(arcade);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::EndDisabled();
        if (!editing_files) return;
        ImGui::Spacing();
        copy(stv ? "Choose the folder with sokyugrt.zip and stvbios.zip, or drop the ZIPs here."
                 : "Choose or drop your Saturn BIN folder (Japanese Rev A, T-10616G V2.000).", muted);
        if (!feedback.empty()) copy(feedback, mint);
        if (import_job.valid()) {
            int n = progress.tracks.load();
            int total = stv ? 3 : 52;
            auto msg = "Checking " + std::to_string(n) + " / " + std::to_string(total);
            ImGui::ProgressBar(float(n) / total, ImVec2(-1, 24), msg.c_str());
            if (button("Cancel import"))
                progress.cancel = true;
        } else {
            if (button("Choose folder", true))
                browse();
            ImGui::SameLine();
            if (stv) {
                if (button("Choose ZIP")) browse(true);
                ImGui::SameLine();
            }
            if (button("Paste path"))
                show_path = !show_path;
            if (show_path) {
                ImGui::SetNextItemWidth(-1);
                bool submit =
                    ImGui::InputTextWithHint("##path", "File or folder path", typed,
                                             sizeof typed, ImGuiInputTextFlags_EnterReturnsTrue);
                if (button("Import") || submit)
                    start_import(trim(typed));
            }
        }
    }
    void controls_page() {
        title("Controls");
        for (auto &c : controllers)
            copy(SDL_GetGamepadName(c.second), mint);
        copy(feedback.empty() ? "Press a key or controller button to test." : feedback, muted);
        ImGui::Spacing();
        copy("Move with arrows, D-pad or left stick.");
        struct Row { int binding; const char *label; const char *pad; bool show; };
        const Row rows[] = {{0, "Start", "Start / Menu", true},
                            {1, "Fire / lock-on", "Left face button", true},
                            {2, "Bomb", "Bottom face button", true},
                            {3, "Switch web", "Right face button", true},
                            {11, "Autofire (Saturn)", "Left shoulder", has_saturn},
                            {10, "Autofire (arcade)", "Right trigger", has_arcade},
                            {8, "Coin (arcade)", "Top face button", has_arcade}};
        if (ImGui::BeginTable("bindings", 3, ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch, 1.35f);
            ImGui::TableSetupColumn("Keyboard");
            ImGui::TableSetupColumn("Controller");
            ImGui::TableHeadersRow();
            for (const auto &row : rows) {
                if (!row.show) continue;
                int i = row.binding;
                ImGui::PushID(i);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(row.label);
                ImGui::TableNextColumn();
                auto key = prefs.get("keyboard", binding_keys[i], defaults[i]);
                if (key == "Return")
                    key = "Enter";
                if (ImGui::Button(capture == i && !capture_pad ? "Press a key..." : key.c_str(),
                                  ImVec2(-1, 0))) {
                    capture = i;
                    capture_pad = false;
                    feedback = "Press the new key, or Esc to cancel.";
                }
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                if (controllers.empty())
                    ImGui::TextUnformatted(row.pad);
                else {
                    auto it = controllers.begin();
                    auto text = capture == i && capture_pad
                                    ? "Press a button..."
                                    : friendly_pad(it->second, pad_value(it->first, i));
                    ImGui::PushID("pad");
                    if (ImGui::Button(text.c_str(), ImVec2(-1, 0))) {
                        capture = i;
                        capture_pad = true;
                        trigger_ready[0] = SDL_GetGamepadAxis(it->second, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) < 8000;
                        trigger_ready[1] = SDL_GetGamepadAxis(it->second, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) < 8000;
                        feedback = "Press a button or trigger, or Esc to cancel.";
                    }
                    ImGui::PopID();
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        copy("Select a binding to change it.", muted);
    }
    void picture_page() {
        title("Picture & sound");
        ImGui::Checkbox("Full screen", &fullscreen);
        ImGui::Checkbox("Integer scaling", &integer);
        ImGui::Checkbox("Reduce input lag (Saturn)", &early);
        ImGui::Checkbox("Reduce sprite lag (ST-V Arcade)", &arcade_early);
        const char *sync[] = {"Off  /  quickest response", "On  /  smooth picture",
                              "Adaptive  /  when supported"};
        ImGui::SetNextItemWidth(292);
        ImGui::Combo("Screen sync (VSync)", &vsync, sync, 3);
#ifdef _WIN32
        const char *reflex_options[] = {"Off", "On", "Boost"};
        ImGui::SetNextItemWidth(292);
        ImGui::Combo("NVIDIA Reflex", &reflex, reflex_options, 3);
        copy("Requires a supported NVIDIA GPU.", muted);
#endif
        ImGui::Spacing();
        ImGui::SetNextItemWidth(292);
        ImGui::SliderInt("Game volume", &volume, 0, 100, "%d%%");
        if (button("Test speakers"))
            test_audio();
        if (!feedback.empty())
            copy(feedback, mint);
        if (ImGui::TreeNode("More picture options")) {
            const char *filters[] = {"Off", "Arcade monitor / lighter", "Arcade monitor / detailed"};
            const char *ranks[] = {"Off", "Number", "Graph", "Number and graph"};
            ImGui::SetNextItemWidth(235);
            ImGui::Combo("Screen filter", &crt, filters, 3);
            ImGui::SetNextItemWidth(235);
            ImGui::Combo("Difficulty overlay", &rank, ranks, 4);
            ImGui::TreePop();
        }
    }
    void ready_page() {
        title("Play");
        if (has_saturn && button("Play Saturn", true)) launch(false);
        if (has_saturn && has_arcade) ImGui::SameLine();
        if (has_arcade && button("Play ST-V Arcade", true)) launch(true);
        const char* languages[] = {"Japanese", "English (basic)"};
        int language = prefs.get("game", "language", "japanese") == "english";
        ImGui::SetNextItemWidth(180);
        if (ImGui::Combo("Game language", &language, languages, 2)) {
            prefs.set("game", "language", language ? "english" : "japanese");
            try { prefs.save(); }
            catch (const std::exception &e) {
                trouble = e.what();
                prefs = Preferences(files.home / "settings.ini");
            }
        }
        auto start = prefs.get("keyboard", "start", "Return");
        if (start == "Return") start = "Enter";
        auto pad = controllers.empty() ? std::string("Start") : friendly_pad(controllers.begin()->second, pad_value(controllers.begin()->first, 0));
        copy("Start: " + start + " / " + pad, muted);
        if (has_arcade) {
            auto key = prefs.get("keyboard", "x", "A");
            auto button_name = controllers.empty() ? std::string("top face button") : friendly_pad(controllers.begin()->second, pad_value(controllers.begin()->first, 8));
            copy("Arcade coin: " + key + " / " + button_name, muted);
        }
        ImGui::Spacing();
        if (button("Controls"))
            go(Page::Controls);
        ImGui::SameLine();
        if (button("Picture & sound"))
            go(Page::Picture);
        ImGui::Spacing();
        if (ImGui::SmallButton("Manage games")) { editing_files = false; go(Page::Disc); }
        ImGui::SameLine();
        if (ImGui::SmallButton("Saves & logs")) {
            if (!SDL_OpenURL(folder_url(files.home).c_str()))
                trouble = "Could not open the folder. Your files are in " + files.home.u8string();
        }
    }
    void draw() {
        auto *v = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(v->WorkPos);
        ImGui::SetNextWindowSize(v->WorkSize);
        ImGui::Begin("Terra Diver setup", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoSavedSettings);
        copy("TERRA DIVER", mint);
        ImGui::SameLine();
        ImGui::TextDisabled(" /  Setup");
        ImGui::Spacing();
        if (page != Page::Ready) {
            auto i = int(page);
            copy("Step " + std::to_string(i + 1) + " of 3", muted);
            auto pos = ImGui::GetCursorScreenPos();
            auto w = ImGui::GetContentRegionAvail().x;
            for (int j = 0; j < 3; j++)
                ImGui::GetWindowDrawList()->AddRectFilled(
                    {pos.x + j * w / 3, pos.y}, {pos.x + (j + 1) * w / 3 - 5, pos.y + 3},
                    j <= i ? IM_COL32(111, 209, 180, 255) : IM_COL32(53, 69, 77, 255));
            ImGui::Dummy({0, 8});
        }
        ImGui::BeginChild("content", ImVec2(0, -62), ImGuiChildFlags_None);
        switch (page) {
        case Page::Disc:
            files_page();
            break;
        case Page::Controls:
            controls_page();
            break;
        case Page::Picture:
            picture_page();
            break;
        case Page::Ready:
            ready_page();
            break;
        }
        if (!trouble.empty()) {
            ImGui::Spacing();
            copy(trouble, error_color);
        }
        ImGui::EndChild();
        ImGui::Separator();
        ImGui::Spacing();
        if (page == Page::Controls || page == Page::Picture) {
            if (button("Back"))
                go(page == Page::Controls ? Page::Disc : Page::Controls);
        }
        if (page != Page::Ready) {
            if (page == Page::Disc)
                ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - 150);
            else
                ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - 150);
            ImGui::BeginDisabled((!has_saturn && !has_arcade) || import_job.valid() || !drops.empty() || dialog_open());
            if (ImGui::Button(page == Page::Picture ? "Done" : "Continue", {150, 40})) {
                if (page == Page::Disc) go(Page::Controls);
                else if (page == Page::Controls) go(Page::Picture);
                else finish_setup();
            }
            ImGui::EndDisabled();
            if (focus_next) {
                ImGui::SetItemDefaultFocus();
                focus_next = false;
            }
        }
        ImGui::End();
    }
};
} // namespace
int main(int, char **) {
    try {
        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD))
            throw std::runtime_error(
                "The setup window could not open. Check that your display is connected.");
        auto p = paths();
        SDL_Window *window = SDL_CreateWindow("Terra Diver — Playtest setup", 760, 610,
                                              SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
        if (!window)
            throw std::runtime_error("The setup window could not open.");
        SDL_SetWindowMinimumSize(window, 560, 470);
        SDL_Renderer *renderer = SDL_CreateRenderer(window, nullptr);
        if (!renderer)
            throw std::runtime_error("Could not start the setup display.");
        SDL_SetRenderVSync(renderer, 1);
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        auto &io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
        if (fs::exists(p.font))
            io.Fonts->AddFontFromFileTTF(p.font.u8string().c_str(), 17);
        auto &style = ImGui::GetStyle();
        style.FontSizeBase = 17;
        style.WindowPadding = {28, 22};
        style.FramePadding = {10, 6};
        style.ItemSpacing = {10, 9};
        style.FrameRounding = 5;
        style.Colors[ImGuiCol_WindowBg] = {.075f, .105f, .13f, 1};
        style.Colors[ImGuiCol_FrameBg] = {.15f, .21f, .25f, 1};
        style.Colors[ImGuiCol_Button] = {.18f, .27f, .31f, 1};
        style.Colors[ImGuiCol_ButtonHovered] = {.25f, .40f, .43f, 1};
        style.Colors[ImGuiCol_ButtonActive] = {.18f, .48f, .40f, 1};
        style.Colors[ImGuiCol_CheckMark] = mint;
        style.Colors[ImGuiCol_SliderGrab] = mint;
        ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
        ImGui_ImplSDLRenderer3_Init(renderer);
        {
            Wizard wizard(window, p);
            while (!wizard.done) {
                SDL_Event e;
                while (SDL_PollEvent(&e)) {
                    bool binding = wizard.capture >= 0 &&
                                   (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
                    wizard.event(e);
                    if (!binding)
                        ImGui_ImplSDL3_ProcessEvent(&e);
                }
                if (wizard.playing) {
                    int code = 0;
                    if (SDL_WaitProcess(wizard.playing, false, &code)) {
                        SDL_DestroyProcess(wizard.playing);
                        wizard.playing = nullptr;
                        wizard.prefs = Preferences(wizard.files.home / "settings.ini");
                        wizard.load_choices();
                        wizard.refresh_games();
                        wizard.go(Page::Ready);
                        if (code != 0) wizard.trouble = "Game closed unexpectedly. Open Saves & logs.";
                        SDL_ShowWindow(window);
                    } else {
                        SDL_Delay(80);
                        continue;
                    }
                }
                wizard.poll();
                ImGui_ImplSDLRenderer3_NewFrame();
                ImGui_ImplSDL3_NewFrame();
                ImGui::NewFrame();
                wizard.draw();
                ImGui::Render();
                SDL_SetRenderDrawColor(renderer, 20, 27, 32, 255);
                SDL_RenderClear(renderer);
                ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
                SDL_RenderPresent(renderer);
                SDL_Delay(10);
            }
        }
        ImGui_ImplSDLRenderer3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 0;
    } catch (const std::exception &e) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Terra Diver setup", e.what(), nullptr);
        SDL_Quit();
        return 1;
    }
}
