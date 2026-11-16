#pragma once

#include "Modules/Module.hpp"

namespace mc {

class Keystrokes : public Module
{
public:
    Keystrokes();

    void onRender() override;
    void drawSettings() override;

    // Estilo heredado del cliente LEGACY: teclas grises translucidas, WASD
    // centrado, LMB/RMB con contador de CPS y barra espaciadora "___".
    void renderLegacy(float hudScale);

    nlohmann::json saveSettings() const override
    {
        return nlohmann::json{
            {"scale", scale_},
            {"keySize", keySize_},
            {"gap", gap_},
            {"rounding", rounding_},
            {"rainbow", rainbow_},
            {"legacyStyle", legacyStyle_},
            {"bgColor", {bgColor_.x, bgColor_.y, bgColor_.z, bgColor_.w}},
            {"bgPressColor", {bgPressColor_.x, bgPressColor_.y, bgPressColor_.z, bgPressColor_.w}},
            {"textColor", {textColor_.x, textColor_.y, textColor_.z, textColor_.w}},
            {"textPressColor",
             {textPressColor_.x, textPressColor_.y, textPressColor_.z, textPressColor_.w}},
            {"showCps", showCps_},
            {"countXU", countXU_},
            {"showSpace", showSpace_},
            {"showMouse", showMouse_},
            {"animSpeed", animSpeed_},
            {"keyOpacity", keyOpacity_},
            {"pressOpacity", pressOpacity_},
            {"textOpacity", textOpacity_},
            {"posX", posX_},
            {"posY", posY_},
        };
    }

    void loadSettings(const nlohmann::json& j) override
    {
        scale_ = j.value("scale", scale_);
        keySize_ = j.value("keySize", keySize_);
        gap_ = j.value("gap", gap_);
        rounding_ = j.value("rounding", rounding_);
        rainbow_ = j.value("rainbow", rainbow_);
        legacyStyle_ = j.value("legacyStyle", legacyStyle_);

        // Colores: fondo y texto, en estado normal y presionado.
        auto readColor = [&](const char* key, ImVec4& out) {
            if (j.contains(key) && j[key].is_array() && j[key].size() >= 4)
                out = ImVec4(j[key][0].get<float>(), j[key][1].get<float>(),
                             j[key][2].get<float>(), j[key][3].get<float>());
        };
        readColor("bgColor", bgColor_);
        readColor("bgPressColor", bgPressColor_);
        // Compat: configs viejas guardaban el color de pulsacion como "pressColor".
        readColor("pressColor", bgPressColor_);
        readColor("textColor", textColor_);
        readColor("textPressColor", textPressColor_);
        showCps_ = j.value("showCps", showCps_);
        countXU_ = j.value("countXU", countXU_);
        showSpace_ = j.value("showSpace", showSpace_);
        showMouse_ = j.value("showMouse", showMouse_);
        animSpeed_ = j.value("animSpeed", animSpeed_);
        keyOpacity_ = j.value("keyOpacity", keyOpacity_);
        pressOpacity_ = j.value("pressOpacity", pressOpacity_);
        textOpacity_ = j.value("textOpacity", textOpacity_);
        posX_ = j.value("posX", posX_);
        posY_ = j.value("posY", posY_);
    }

private:
    // Layout
    float scale_ = 1.0f;
    float keySize_ = 40.0f;
    float gap_ = 5.0f;
    float rounding_ = 8.0f;
    float posX_ = 20.0f;
    float posY_ = -20.0f; // negativo = desde abajo

    // Visual
    bool rainbow_ = false;
    bool legacyStyle_ = false;

    // Colores configurables: fondo y texto, normal y presionado.
    ImVec4 bgColor_ = ImVec4(0.063f, 0.071f, 0.086f, 0.55f);
    ImVec4 bgPressColor_ = ImVec4(1.000f, 0.235f, 0.235f, 0.90f);
    ImVec4 textColor_ = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
    ImVec4 textPressColor_ = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
    bool showCps_ = true;
    bool countXU_ = false;
    float keyOpacity_ = 0.55f;
    float pressOpacity_ = 0.78f;
    float textOpacity_ = 0.88f;
    float animSpeed_ = 12.0f;

    // Teclas
    bool showSpace_ = true;
    bool showMouse_ = false;

    // Animaciones
    float animW_ = 0.0f;
    float animA_ = 0.0f;
    float animS_ = 0.0f;
    float animD_ = 0.0f;
    float animSpace_ = 0.0f;
    float animLmb_ = 0.0f;
    float animRmb_ = 0.0f;
};

}
