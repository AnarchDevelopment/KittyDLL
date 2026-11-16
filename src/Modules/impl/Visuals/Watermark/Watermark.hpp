#pragma once

#include "Modules/Module.hpp"

#include <vector>

namespace mc {

// Watermark con dos familias de render:
//   0 = KittyDLL Mode: puerto fiel del watermark LEGACY (imagen o texto).
//   1 = Solstice, 2 = Rise: modos heredados, se mantienen por compatibilidad.
class Watermark : public Module
{
public:
    Watermark();

    void onRender() override;
    void drawSettings() override;

    nlohmann::json saveSettings() const override;
    void loadSettings(const nlohmann::json& j) override;

private:
    void renderKitty(ImDrawList* d, ImGuiIO& io);
    void renderSolstice(ImDrawList* d);
    void renderRise(ImDrawList* d);

    int style_ = 0; // 0 = KittyDLL (legacy), 1 = Solstice, 2 = Rise

    // ---- KittyDLL Mode (LEGACY Watermark.cpp) ----
    bool useImage_ = true;                      // Display Mode: Image / Text
    char text_[128] = "Amatayakul";             // Content
    float fontSize_ = 32.0f;                    // Size
    bool chromaText_ = true;                    // Gradient Animation
    std::vector<ImVec4> chromaColors_ = {
        ImVec4(1.0f, 0.4f, 0.8f, 1.0f),
        ImVec4(0.6f, 0.5f, 1.0f, 1.0f),
        ImVec4(0.4f, 0.8f, 1.0f, 1.0f),
    };
    float chromaSpeed_ = 1.0f;
    bool chromaDirection_ = true;
    bool mirroredGradient_ = true;
    bool edgeFade_ = false;
    ImVec4 staticColor_ = ImVec4(1.0f, 0.4f, 0.8f, 1.0f);
    bool glow_ = true;      // compartido con Solstice
    bool shimmer_ = false;
    bool outline_ = false;
    ImVec4 outlineColor_ = ImVec4(0.0f, 0.0f, 0.0f, 1.0f);
    float outlineWidth_ = 1.5f;
    bool background_ = false;
    float bgOpacity_ = 0.5f;
    ImVec4 bgColor_ = ImVec4(0.02f, 0.02f, 0.04f, 1.0f);
    float bgRadius_ = 5.0f;
    float bgPadX_ = 10.0f;
    float bgPadY_ = 5.0f;
    int animStyle_ = 0; // 0 = Fade, 1 = Slide, 2 = Pop
    float slideOffset_ = 40.0f;
    float imageSize_ = 50.0f;
    float imageOpacity_ = 1.0f;

    // ---- Comunes ----
    float anim_ = 0.0f;         // fade de entrada (y slide de Solstice)
    char customName_[64] = "";  // Custom Client Name de Rise
};

}
