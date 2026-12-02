#pragma once
#include "imgui.h"
#include "inter_semibold.h"

inline ImFont* terra_edition_font() {
    ImFontConfig config;
    config.FontDataOwnedByAtlas = false;
    return ImGui::GetIO().Fonts->AddFontFromMemoryTTF(
        const_cast<unsigned char*>(inter_semibold), sizeof(inter_semibold), 20, &config);
}
