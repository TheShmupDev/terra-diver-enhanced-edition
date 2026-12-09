#include "wizard.h"
#include "wizard_widgets.h"
#include <algorithm>
#include <cctype>

namespace setup {
void Wizard::list_folder(const fs::path& folder) {
    browse_folder = folder;
    file_choices.clear();
    folder_error.clear();
    std::error_code error;
    for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        const auto& path = it->path();
        std::error_code status;
        const bool dir = it->is_directory(status);
        auto ext = path.extension().u8string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        auto name = path.filename().u8string();
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        const bool match = (file_dialog == FileDialog::ArcadeBiosZip && name == "stvbios.zip") ||
            (file_dialog == FileDialog::ArcadeGameZip && name == "sokyugrt.zip") ||
            (file_dialog == FileDialog::PlayStationDisc && (ext == ".iso" || ext == ".bin" || ext == ".cue")) ||
            (file_dialog == FileDialog::ImportReplay && ext == ".tdr");
        if (dir || (match && it->is_regular_file(status))) file_choices.push_back({path,dir});
    }
    if (error) folder_error = tr("Could not read this folder. Choose another location.", "このフォルダーを開けません。別の場所を選んでください。");
    std::sort(file_choices.begin(), file_choices.end(), [](const auto& a, const auto& b) {
        return a.folder != b.folder ? a.folder : a.path < b.path;
    });
    focus_content = true;
}

void Wizard::close_picker() {
    choosing_path = false;
    focus_content = true;
}

void Wizard::controller_files() {
    const bool exporting = file_dialog == FileDialog::ExportReplay;
    const char* title = exporting ? "Export replay" : file_dialog == FileDialog::GameFiles ? tr("Choose a game folder", "ゲームのフォルダーを選ぶ") :
        file_dialog == FileDialog::SaturnFolder ? tr("Choose Saturn disc folder", "サターン版のディスクフォルダーを選ぶ") :
        file_dialog == FileDialog::ArcadeBiosZip ? tr("Choose BIOS ZIP", "BIOSのZIPを選ぶ") :
        file_dialog == FileDialog::ArcadeGameZip ? tr("Choose Arcade Game ZIP", "アーケードゲームのZIPを選ぶ") :
        file_dialog == FileDialog::PlayStationDisc ? tr("Choose a PlayStation disc", "PlayStation版のディスクを選ぶ") : "Choose a replay";
    ImGui::SeparatorText(title);
    body_text(browse_folder.u8string(), muted);
    const auto parent = browse_folder.parent_path();
    fs::path next, chosen;
    if (parent != browse_folder && button(tr("Up a folder", "上の階層へ"))) next = parent;
    if (parent != browse_folder) ImGui::SameLine();
    if (button(tr("Home", "ホーム"))) {
        if (auto path = SDL_GetUserFolder(SDL_FOLDER_HOME)) next = fs::u8path(path);
    }
    ImGui::SameLine();
    if (button(tr("Cancel", "キャンセル"))) { close_picker(); return; }
#ifdef _WIN32
    if (browse_folder == browse_folder.root_path()) {
        for (char drive = 'A'; drive <= 'Z'; ++drive) {
            std::string root = std::string(1, drive) + ":/";
            std::error_code ec;
            if (fs::is_directory(root, ec) && button(root.c_str())) next = fs::u8path(root);
        }
    }
#endif
    if (!folder_error.empty()) body_text(folder_error, error_color);
    if ((file_dialog == FileDialog::GameFiles || file_dialog == FileDialog::SaturnFolder) && button(tr("Import this folder", "このフォルダーを取り込む"), true)) chosen = browse_folder;
    if (exporting) {
        body_text(selected_replay.filename().u8string(), muted);
        if (button("Save a copy here", true)) {
            std::error_code ec;
            const auto target = browse_folder / selected_replay.filename();
            // Controller export uses the recording's name. Never overwrite an existing recording.
            if (fs::copy_file(selected_replay, target, fs::copy_options::none, ec)) {
                feedback = "Exported to " + target.u8string();
                close_picker();
            } else folder_error = ec == std::errc::file_exists ? "That replay already exists here. Choose another folder." :
                                                                  "Could not write here. Choose another folder.";
        }
    }
    for (const auto& item : file_choices) {
        ImGui::PushID(item.path.u8string().c_str());
        const auto name = item.path.filename().u8string();
        // Filesystem names may contain ImGui's hidden-label delimiter.
        const auto pos = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable("##entry", false, 0, {0, 32})) {
            if (item.folder) next = item.path;
            else chosen = item.path;
        }
        ImGui::GetWindowDrawList()->AddText({pos.x + 6, pos.y + 4}, ImGui::GetColorU32(ImGuiCol_Text),
                                             ((item.folder ? ">  " : "    ") + name).c_str());
        ImGui::PopID();
    }
    if (!next.empty()) { list_folder(next); ImGui::SetScrollY(0); }
    if (!chosen.empty()) {
        std::lock_guard<std::mutex> lock(selection.mutex);
        selection.paths = {chosen.u8string()};
        close_picker();
    }
}
}
