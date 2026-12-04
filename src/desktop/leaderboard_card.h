#pragma once
#include "pause_theme.h"
#include "score_notice.h"

namespace score_notice {
// Both desktop renderers use the same card. Coordinates are relative to its top-left corner.
inline float subtitle_height(const Presentation& result) { return result.subtitle.empty() ? 0.f : 15.f; }
inline float card_height(const Presentation& result) { return subtitle_height(result) + (result.details.empty() ? 112.f : 136.f); }

template<class Fill, class Label>
inline void draw_card(const Presentation& result, Icon icon, float width, Fill fill, Label label) {
    using namespace pause_theme;
    const float pad = 10, inner = width - 2 * pad;
    const float sub = subtitle_height(result);
    fill(0, 0, width, card_height(result), panel);
    fill(0, 0, width, 27 + sub, header);
    fill(0, 0, width, 2, ember);
    label(pad, 15, 12, inner, result.heading, gold, true, false);
    if (sub) label(pad, 30, 10, inner, result.subtitle, muted, false, false);
    label(pad, 43 + sub, 13, inner, "Total score", muted, false, false);
    label(pad, 65 + sub, 30, inner, result.number, ink, true, false);
    fill(pad, 84 + sub, inner, 1, field);
    label(pad, 98 + sub, 13, inner * .35f, "Rank", muted, false, false);
    label(width - pad, 98 + sub, 21, inner * .65f, result.rank, ink, true, true);
    if (result.details.empty()) return;
    const bool gained = icon == Icon::Gain;
    draw(Icon::Place, pad, 115 + sub, 14, [&](float x, float y, float w, float h) { fill(x, y, w, h, gold); });
    label(pad + 20, 122 + sub, 14, inner - 20, result.details, gained ? highlight : muted, gained, false);
}
}
