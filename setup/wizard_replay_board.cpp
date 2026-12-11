#include "wizard.h"
#include "../src/desktop/ship_icons.h"
#include "../src/desktop/launcher_menu.h"
#include "wizard_widgets.h"
#include <algorithm>
#include <chrono>

namespace setup {

static constexpr const char* scoring_fixes_keys[] = {"off", "on"};
static constexpr const char* settings[] = {"all", "slowdown", "no-slowdown", "original", "four-ships", "reduced-lag", "bonus-step", "bonus-cap", "bomb-stock"};

static void ship_marker(unsigned ship) {
    if (ship) {
        const auto pos = ImGui::GetCursorScreenPos();
        const float scale = ImGui::GetTextLineHeight() / ship_icon::height;
        auto* draw = ImGui::GetWindowDrawList();
        ship_icon::draw(ship, pos.x, pos.y, scale, [&](const SDL_FRect& r, unsigned rgb) {
            draw->AddRectFilled({r.x, r.y}, {r.x+r.w, r.y+r.h}, IM_COL32(rgb >> 16, (rgb >> 8) & 255, rgb & 255, 255));
        });
        ImGui::Dummy({ship_icon::width*scale, ship_icon::height*scale});
        ImGui::SameLine();
    }
}

static constexpr unsigned scores_per_page = 10;

unsigned Wizard::board_batch(unsigned page_number) const {
    return unsigned(std::upper_bound(board_batch_starts.begin(), board_batch_starts.end(), page_number) -
                    board_batch_starts.begin());
}

void Wizard::request_board(unsigned number, bool refresh) {
    const unsigned batch = board_batch(number);
    if (batch != board_batch(board_page)) online_board.reset();
    board_page = number;
    if (online_board && !refresh) return;
    board_error.clear();
    board_request = std::async(std::launch::async, fetch_replay_board, batch, files.home, board_edition_filters[board_edition], settings[board_settings],
                               difficulty_for_request(board_difficulty, board_edition),
                               scoring_fixes_keys[board_scoring_fixes[board_edition]], -1);
}

void Wizard::online_run_controls(const OnlineRun& run, const char* label) {
    if (run.id.empty()) { ImGui::TextDisabled("%s", tr("Unavailable", "再生不可")); return; }
    if (!button(label, false, {0, 0})) return;
    const auto path = online_replay_path(run, files.home);
    const bool saved = std::find(replay_library.begin(), replay_library.end(), path) != replay_library.end();
    error_message.clear();
    feedback = saved ? "Opening replay…" : "Downloading " + run.title() + "…";
    replay_transfer = std::async(std::launch::async, save_online_run, run, files.home);
}

void Wizard::score_rows(const std::vector<OnlineRun>& runs, std::size_t first) {
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, {8, 4});
    if (ImGui::BeginTable("scores", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn(tr("Rank", "順位"), ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn(tr("Pilot", "パイロット"), ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn(tr("Score", "スコア"), ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("##replay", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableHeadersRow();
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {9, 2});
        const auto end = std::min(runs.size(), first + scores_per_page);
        for (auto i = first; i < end; ++i) {
            const auto& run = runs[i];
            ImGui::PushID(run.id.empty() ? run.place.c_str() : run.id.c_str());
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            const auto start = ImGui::GetCursorScreenPos();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(run.place == "1" ? accent : muted, "%s", run.place.empty() ? "–" : run.place.c_str());
            ImGui::TableSetColumnIndex(1);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(run.pilot.c_str());
            ImGui::TableSetColumnIndex(2);
            ImGui::AlignTextToFramePadding();
            const float pad = ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(run.score.c_str()).x;
            if (pad > 0) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + pad);
            ImGui::TextUnformatted(run.score.c_str());
            ImGui::TableSetColumnIndex(3);
            const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
            if (run.unverified) ImGui::TextColored(muted, "%s", tr("Unverified", "未検証"));
            else online_run_controls(run, tr("Watch", "再生"));
            const auto cell = ImGui::GetStyle().CellPadding;
            if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(
                    {start.x-cell.x, start.y-cell.y}, {right+cell.x, start.y+ImGui::GetFrameHeight()+cell.y}, false) &&
                ImGui::BeginTooltip()) {
                ImGui::PushTextWrapPos(ImGui::GetFontSize() * 25.f);
                ship_marker(run.ship);
                ImGui::TextUnformatted(run.pilot.c_str());
                ImGui::TextUnformatted(run.edition == BoardEdition::Arcade ? tr("Arcade", "アーケード") :
                    run.edition == BoardEdition::Saturn ? tr("Saturn", "サターン") : tr("Unknown edition", "バージョン不明"));
                if (run.stage) ImGui::Text(tr("Stage %u", "ステージ %u"), run.stage);
                if (!run.details.empty()) ImGui::TextUnformatted(run.details.c_str());
                ImGui::PopTextWrapPos();
                ImGui::EndTooltip();
            }
            ImGui::PopID();
        }
        ImGui::PopStyleVar();
        ImGui::EndTable();
    }
    ImGui::PopStyleVar();
}

void Wizard::leaderboards_page() {
    using namespace std::chrono_literals;
    if (board_request.valid() && board_request.wait_for(0ms) == std::future_status::ready) {
        try {
            online_board = board_request.get();
            board_batch_starts.resize(board_batch(board_page));
            const unsigned pages = std::max(1u, (unsigned(online_board->runs.size()) + scores_per_page - 1) / scores_per_page);
            const unsigned next_batch = board_batch_starts.back() + pages;
            board_page = std::min(board_page, next_batch - 1);
            if (online_board->more && !online_board->runs.empty()) board_batch_starts.push_back(next_batch);
        } catch (const std::exception& e) {
            board_error = e.what();
            if (online_board) board_error += " Showing previous scores.";
        }
    }

    ImGui::BeginDisabled(replay_transfer.valid());
    const auto right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    const auto align_right = [&](float width) {
        if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + width <=
            ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x)
            ImGui::SameLine(right - width);
        else ImGui::SetCursorPosX(right - width);
    };
    const auto button_width = [](const char* label) {
        return ImGui::CalcTextSize(label, nullptr, true).x + 2 * ImGui::GetStyle().FramePadding.x;
    };
    ImGui::AlignTextToFramePadding();
    ImGui::PushFont(launcher_japanese ? nullptr : enhanced_font, ImGui::GetFontSize() * 1.2f);
    ImGui::TextUnformatted(tr("High scores", "ハイスコア"));
    ImGui::PopFont();
    const bool linked = pilot_linked();
    const char* pilot = linked ? tr("Pilot###leaderboards-pilot", "パイロット###leaderboards-pilot") :
                                 tr("Set up pilot###leaderboards-pilot", "パイロットを設定###leaderboards-pilot");
    align_right(button_width(pilot));
    if (linked ? button(pilot, false, {0, 0}) : terra_launcher::play_button(pilot, {button_width(pilot), 0}))
        show_page(Page::Pilot);

    ImGui::BeginDisabled(board_request.valid());
    bool changed = false;
    const char* editions[] = {tr("All editions", "全バージョン"), tr("Arcade", "アーケード"), tr("Saturn", "サターン")};
    for (int i = 0; i < IM_ARRAYSIZE(editions); ++i) {
        if (i) ImGui::SameLine();
        if (button(editions[i], i == board_edition, {0, 0}) && i != board_edition) {
            board_difficulty = transfer_difficulty_choice(board_difficulty, board_edition, i);
            board_edition = i;
            changed = true;
        }
    }
    auto& mode = board_scoring_fixes[board_edition];
    const int standard = transfer_difficulty_choice(standard_difficulty_choice, 0, board_edition);
    const int count = (board_settings != 0) + (board_difficulty != standard) + (mode != 0);
    std::string filters = tr("Filters", "フィルター");
    if (count) filters += " (" + std::to_string(count) + ")";
    filters += "###score-filters";
    align_right(button_width(filters.c_str()));
    if (button(filters.c_str(), count != 0, {0, 0})) ImGui::OpenPopup("score-filters-popup");
    if (ImGui::BeginPopup("score-filters-popup")) {
        ImGui::BeginGroup();
        ImGui::TextUnformatted(tr("Bomb scoring bugs", "ボムの得点バグ"));
        for (int i = 0; i < 2; ++i) {
            if (i) ImGui::SameLine();
            if (button(i ? tr("Fixed", "修正版") : tr("Original", "オリジナル"), mode == i, {0, 0}) && mode != i) {
                mode = i;
                changed = true;
            }
        }
        ImGui::EndGroup();
        bomb_scoring_tooltip(launcher_japanese, tr("Older Arcade runs can use a subset of the fixes.",
                                                    "古いアーケードの記録には修正が一部だけ適用されています。"));
        const char* levels[] = {tr("Any difficulty", "すべての難易度"), "1", "2", "3", "4", "5", "6", "7", "8"};
        const char* const combined_ja[] = {"すべての難易度", "サターン 1", "アーケード 1 / サターン 2",
            "アーケード 2 / サターン 3", "アーケード 3 / サターン 4", "標準（アーケード 4 / サターン 5）",
            "アーケード 5 / サターン 6", "アーケード 6 / サターン 7", "アーケード 7 / サターン 8", "アーケード 8"};
        const auto& combined = launcher_japanese ? combined_ja : combined_difficulties;
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 15.f);
        if (ImGui::Combo(tr("Difficulty", "難易度"), &board_difficulty,
                board_edition ? levels : combined,
                board_edition ? IM_ARRAYSIZE(levels) : IM_ARRAYSIZE(combined_difficulties))) changed = true;
        const char* settings_labels[] = {tr("All settings", "すべての設定"), tr("Slowdown on", "処理落ちあり"),
            tr("Slowdown off", "処理落ちなし"), tr("Original roster and timing", "オリジナルの機体とタイミング"),
            tr("Four-ship roster", "4機体"), tr("Reduced lag", "入力遅延軽減"),
            tr("Bonus step fix", "ボーナス段階修正"), tr("Bonus cap", "ボーナス上限"), tr("Extended bomb stock", "ボム所持数拡張")};
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 15.f);
        if (ImGui::Combo(tr("Settings", "設定"), &board_settings, settings_labels,
                         board_edition == 1 && mode ? IM_ARRAYSIZE(settings_labels) : 6)) changed = true;
        ImGui::EndPopup();
    }
    if ((board_edition != 1 || !mode) && board_settings >= 6) board_settings = 0;
    if (changed) {
        online_board.reset();
        board_batch_starts = {1};
        request_board(1);
    }
    ImGui::EndDisabled();
    ImGui::Spacing();

    if (board_request.valid()) body_text(tr("Loading scores…", "読み込み中…"), muted);
    if (!board_error.empty()) body_text(board_error, error_color);
    const auto first = std::size_t(board_page - board_batch_starts[board_batch(board_page)-1]) * scores_per_page;
    const bool more = online_board && !online_board->runs.empty() &&
                      (first + scores_per_page < online_board->runs.size() || online_board->more);
    if (online_board) {
        if (!online_board->notice.empty()) body_text(online_board->notice, muted);
        if (online_board->runs.empty()) body_text(tr("No scores yet.", "スコアはまだありません。"), muted);
        else score_rows(online_board->runs, first);
    }

    ImGui::BeginDisabled(board_request.valid());
    if (board_page > 1 || more) {
        ImGui::Spacing();
        unsigned next = board_page;
        ImGui::BeginDisabled(board_page == 1);
        if (button(tr("Previous", "前へ"), false, {0, 0})) --next;
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::Text(tr("Page %u", "%u ページ"), board_page);
        ImGui::SameLine();
        ImGui::BeginDisabled(!more);
        if (button(tr("Next", "次へ"), false, {0, 0})) ++next;
        ImGui::EndDisabled();
        if (next != board_page) {
            request_board(next);
            ImGui::SetScrollY(0);
        }
    }
    ImGui::Spacing();
    ImGui::Separator();
    if (button(tr("Refresh", "更新"), false, {0, 0})) request_board(board_page, true);
    ImGui::EndDisabled();
    ImGui::SameLine();
    online_run_controls(sample_run, tr("Watch Stage 1 sample", "ステージ1の見本を再生"));
    share_scores_control(true);
    if (!feedback.empty()) body_text(feedback, accent);
    ImGui::EndDisabled();
}
} // namespace setup
