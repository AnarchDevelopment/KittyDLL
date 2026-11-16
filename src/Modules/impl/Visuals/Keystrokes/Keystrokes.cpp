#include "Keystrokes.hpp"
#include "Config/Config.hpp"
#include "GUI/Theme.hpp"
#include "GUI/Widgets.hpp"
#include "Framework/Math.hpp"
#include "GUI/Menu.hpp"
#include "Features/HudRegistry.hpp"
#include "Render/BlurHelper/BlurHelper.hpp"
#include <imgui.h>
#include <windows.h>

#include <cstdio>

namespace mc {

namespace {

bool keyDown(int vk)
{
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

// Clicks por segundo en una ventana de 1s (mismo criterio que el LEGACY).
struct CpsTracker
{
    ULONGLONG times[64] = {};
    int idx = 0;
    bool prev = false;

    void update(bool down)
    {
        if (down && !prev)
        {
            times[idx] = GetTickCount64();
            idx = (idx + 1) % 64;
        }
        prev = down;
    }

    int count()
    {
        const ULONGLONG now = GetTickCount64();
        int n = 0;
        for (int i = 0; i < 64; ++i)
        {
            if (times[i] && now - times[i] < 1000)
                ++n;
            else
                times[i] = 0;
        }
        return n;
    }
};

ImU32 hueColor(float h, float s, float v, float a)
{
    int hi = (int)(h * 6.0f) % 6;
    float f = h * 6.0f - (float)(int)(h * 6.0f);
    float p = v * (1.0f - s);
    float q = v * (1.0f - f * s);
    float t = v * (1.0f - (1.0f - f) * s);
    float r, g, b;
    switch (hi)
    {
    case 0: r = v; g = t; b = p; break;
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    default: r = v; g = p; b = q; break;
    }
    return IM_COL32((int)(r * 255), (int)(g * 255), (int)(b * 255), (int)a);
}

ImU32 mixCol(ImVec4 a, ImVec4 b, float t)
{
    if (t <= 0.0f)
        t = 0.0f;
    if (t >= 1.0f)
        t = 1.0f;
    return ImGui::GetColorU32(ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
                                     a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t));
}

} // namespace

Keystrokes::Keystrokes()
    : Module("Keystrokes", "Shows WASD + space + mouse keystrokes on screen", Category::Visuals, 0)
{
    markHasSettings();
}

void Keystrokes::onRender()
{
    // Con el HUD editor abierto el contenido se sigue dibujando: el editor solo
    // agrega el outline y el handle de escala encima, asi el resize se ve en vivo.
    // Path del hud.json en cada frame (barato: solo string concat)
    hud::Registry::get().setConfigPath(config::baseDir() + "\\hud.json");
    // Escala del HUD editor (handle de la esquina inferior derecha).
    const float hudScale = hud::Registry::get().scale("Keystrokes");

    float dt = ImGui::GetIO().DeltaTime;
    float lerp = dt * animSpeed_;
    if (lerp > 1.0f)
        lerp = 1.0f;

    bool w = keyDown('W');
    bool a = keyDown('A');
    bool s = keyDown('S');
    bool d = keyDown('D');
    bool space = keyDown(VK_SPACE);
    bool lmb = keyDown(VK_LBUTTON);
    bool rmb = keyDown(VK_RBUTTON);

    // ALT+X / ALT+U fuerzan la tecla como presionada (comportamiento LEGACY).
    const bool altHeld = keyDown(VK_MENU);
    const bool altX = altHeld && keyDown('X');
    const bool altU = altHeld && keyDown('U');

    // Clicks: mouse y, con "count X/U as clicks", tambien X/U. Cada fuente tiene
    // su propio contador para que se SUMEN (6 de X + 6 de LMB = 12 CPS).
    const bool xDown = keyDown('X');
    const bool uDown = keyDown('U');
    const bool lmbKey = countXU_ && xDown;
    const bool rmbKey = countXU_ && uDown;
    const bool lmbClick = lmb || lmbKey;
    const bool rmbClick = rmb || rmbKey;

    static CpsTracker lmbMouseCps, lmbKeyCps, rmbMouseCps, rmbKeyCps;
    lmbMouseCps.update(lmb);
    lmbKeyCps.update(lmbKey);
    rmbMouseCps.update(rmb);
    rmbKeyCps.update(rmbKey);
    const int lmbCps = lmbMouseCps.count() + lmbKeyCps.count();
    const int rmbCps = rmbMouseCps.count() + rmbKeyCps.count();

    animW_     += ((w     ? 1.0f : 0.0f) - animW_) * lerp;
    animA_     += ((a     ? 1.0f : 0.0f) - animA_) * lerp;
    animS_     += ((s     ? 1.0f : 0.0f) - animS_) * lerp;
    animD_     += ((d     ? 1.0f : 0.0f) - animD_) * lerp;
    animSpace_ += ((space ? 1.0f : 0.0f) - animSpace_) * lerp;
    animLmb_   += (((lmbClick || altX) ? 1.0f : 0.0f) - animLmb_) * lerp;
    animRmb_   += (((rmbClick || altU) ? 1.0f : 0.0f) - animRmb_) * lerp;

    // Estilo heredado del cliente LEGACY (vista distinta, misma data).
    if (legacyStyle_)
    {
        renderLegacy(hudScale);
        return;
    }

    // --- Layout ---
    float ks = keySize_ * scale_ * hudScale;
    float gp = gap_ * scale_ * hudScale;
    float rnd = rounding_ * scale_ * hudScale;

    float wasdW = ks * 3 + gp * 2;
    float wasdH = ks * 2 + gp;

    float spaceH = showSpace_ ? ks * 0.45f + gp : 0.0f;
    float spaceW = wasdW;

    float mouseW = showMouse_ ? ks * 2 + gp : 0.0f;
    float mouseH = showMouse_ ? ks * 0.5f + gp : 0.0f;

    float totalW = wasdW;
    float totalH = wasdH + spaceH + mouseH;

    // Posicion: reportar al HudRegistry y recibir la pos (editable)
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    ImVec2 defaultPos(20.0f, disp.y - totalH - 20.0f);
    ImVec2 origin = hud::Registry::get().report("Keystrokes", defaultPos,
                                                ImVec2(totalW, totalH), true);

    // Blur disponible (mismo patron que ArrayList)
    bool hasBlur = blur::wanted() && blur::ready() && blur::srv();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const float hue = (float)ImGui::GetTime() * 0.1f;

    // ---- Colores (normal / presionado, para fondo y texto) ----
    // Fondo: normal -> presionado. mul compensa el blur (0.5) y pressOpacity_
    // define cuanto sube el color presionado.
    auto bgCol = [&](float anim, float mul, float hueOff) {
        ImVec4 off = bgColor_;
        off.w *= keyOpacity_ * mul;
        ImVec4 on = bgPressColor_;
        on.w *= keyOpacity_ * mul * pressOpacity_;
        const ImU32 base = mixCol(off, on, anim);
        if (rainbow_ && anim > 0.01f)
            return mixCol(ImGui::ColorConvertU32ToFloat4(base),
                          ImGui::ColorConvertU32ToFloat4(
                              hueColor(fmodf(hue + hueOff, 1.0f), 0.72f, 0.95f,
                                       255.0f * pressOpacity_)),
                          anim);
        return base;
    };
    // Texto: normal -> presionado.
    auto textCol = [&](float anim) {
        ImVec4 off = textColor_;
        off.w *= textOpacity_;
        ImVec4 on = textPressColor_;
        on.w *= textOpacity_;
        return mixCol(off, on, anim);
    };

    // Helper lambda para dibujar una tecla individual
    auto drawKey = [&](const ImVec2& pos, const ImVec2& size, const char* label, float anim,
                       float hueOff) {
        ImVec2 keyMax(pos.x + size.x, pos.y + size.y);

        // SoftShadow: glow negro en los bordes exteriores de la tecla
        widgets::SoftShadow(dl, pos, keyMax, rnd, 22.0f, 5.0f);

        // Fondo: blur del juego + tinte (o solido si no hay blur)
        if (hasBlur)
        {
            ImVec2 uv0(pos.x / disp.x, pos.y / disp.y);
            ImVec2 uv1(keyMax.x / disp.x, keyMax.y / disp.y);
            dl->AddImageRounded(ImTextureRef((void*)blur::srv()), pos, keyMax, uv0, uv1,
                                IM_COL32(255, 255, 255, 255), rnd);
        }
        dl->AddRectFilled(pos, keyMax, bgCol(anim, hasBlur ? 0.5f : 1.0f, hueOff), rnd);

        // Label — tamano proporcional a la tecla (no el default 16px)
        ImFont* font = ImGui::GetFont();
        float fontSize = size.x * 0.42f;
        ImVec2 ts = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, label);
        dl->AddText(font, fontSize,
                    ImVec2(pos.x + (size.x - ts.x) * 0.5f, pos.y + (size.y - ts.y) * 0.5f),
                    textCol(anim), label);
    };

    // --- W ---
    drawKey(ImVec2(origin.x + ks + gp, origin.y), ImVec2(ks, ks), "W", animW_, hue);

    // --- A S D ---
    float rowY = origin.y + ks + gp;
    drawKey(ImVec2(origin.x, rowY), ImVec2(ks, ks), "A", animA_, hue + 0.1f);
    drawKey(ImVec2(origin.x + ks + gp, rowY), ImVec2(ks, ks), "S", animS_, hue + 0.2f);
    drawKey(ImVec2(origin.x + ks * 2 + gp * 2, rowY), ImVec2(ks, ks), "D", animD_, hue + 0.3f);

    float yOff = rowY + ks + gp;

    // --- SPACE ---
    if (showSpace_)
    {
        ImVec2 spacePos(origin.x, yOff);
        ImVec2 spaceSize(spaceW, ks * 0.45f);
        ImVec2 spaceMax(spacePos.x + spaceSize.x, spacePos.y + spaceSize.y);

        // SoftShadow para la barra
        widgets::SoftShadow(dl, spacePos, spaceMax, rnd, 22.0f, 5.0f);

        if (hasBlur)
        {
            ImVec2 uv0(spacePos.x / disp.x, spacePos.y / disp.y);
            ImVec2 uv1(spaceMax.x / disp.x, spaceMax.y / disp.y);
            dl->AddImageRounded(ImTextureRef((void*)blur::srv()), spacePos, spaceMax, uv0, uv1,
                                IM_COL32(255, 255, 255, 255), rnd);
        }
        dl->AddRectFilled(spacePos, spaceMax,
                          bgCol(animSpace_, hasBlur ? 0.5f : 1.0f, 0.4f), rnd);

        yOff += spaceSize.y + gp;
    }

    // --- MOUSE (LMB / RMB) + CPS ---
    if (showMouse_)
    {
        const float mH = ks * 0.5f;
        const float mW = (spaceW - gp) * 0.5f;
        ImFont* font = ImGui::GetFont();

        struct MouseKey
        {
            const char* label;
            float anim;
            float hueOff;
            int cps;
            bool alt;
        };
        const MouseKey keys[2] = {
            {"LMB", animLmb_, 0.5f, lmbCps, altX},
            {"RMB", animRmb_, 0.6f, rmbCps, altU},
        };

        for (int i = 0; i < 2; ++i)
        {
            ImVec2 pos(origin.x + (float)i * (mW + gp), yOff);
            ImVec2 posMax(pos.x + mW, pos.y + mH);

            widgets::SoftShadow(dl, pos, posMax, rnd, 22.0f, 5.0f);

            if (hasBlur)
            {
                ImVec2 uv0(pos.x / disp.x, pos.y / disp.y);
                ImVec2 uv1(posMax.x / disp.x, posMax.y / disp.y);
                dl->AddImageRounded(ImTextureRef((void*)blur::srv()), pos, posMax, uv0, uv1,
                                    IM_COL32(255, 255, 255, 255), rnd);
            }
            dl->AddRectFilled(pos, posMax,
                              bgCol(keys[i].anim, hasBlur ? 0.5f : 1.0f, keys[i].hueOff), rnd);

            // Etiqueta y, si esta activado, el CPS debajo.
            const float mFontSize = mH * (showCps_ ? 0.34f : 0.44f);
            const ImU32 col = textCol(keys[i].anim);
            ImVec2 ts = font->CalcTextSizeA(mFontSize, FLT_MAX, 0.0f, keys[i].label);
            const float labelY = showCps_ ? pos.y + mH * 0.15f : pos.y + (mH - ts.y) * 0.5f;
            dl->AddText(font, mFontSize, ImVec2(pos.x + (mW - ts.x) * 0.5f, labelY), col,
                        keys[i].label);

            if (showCps_)
            {
                char sub[24];
                if (keys[i].alt)
                    snprintf(sub, sizeof(sub), "ALT %c!", i == 0 ? 'X' : 'U');
                else
                    snprintf(sub, sizeof(sub), "%d CPS", keys[i].cps);
                const float subSize = mH * 0.26f;
                ImVec2 sts = font->CalcTextSizeA(subSize, FLT_MAX, 0.0f, sub);
                dl->AddText(font, subSize,
                            ImVec2(pos.x + (mW - sts.x) * 0.5f, pos.y + mH * 0.56f), col, sub);
            }
        }
    }
}

// Puerto del Keystrokes del cliente LEGACY (Modules/Visuals/Keystrokes):
// contenedor de 130px, WASD con la W centrada, LMB/RMB con contador de CPS y
// barra espaciadora dibujada como "___".
void Keystrokes::renderLegacy(float hudScale)
{
    const float u = scale_ * hudScale;
    const float containerW = 130.0f * u;
    const float spacing = 1.63f * u;
    const float keyH = 38.0f * u;
    const float pad = 6.0f * u;
    const float rounding = 11.0f * u;

    const int rows = 2 + (showMouse_ ? 1 : 0) + (showSpace_ ? 1 : 0);
    const float totalH = pad * 2.0f + (float)rows * keyH + (float)(rows - 1) * spacing;

    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const ImVec2 defaultPos(20.0f, disp.y - totalH - 20.0f);
    const ImVec2 origin = hud::Registry::get().report("Keystrokes", defaultPos,
                                                     ImVec2(containerW, totalH), true);

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = ImGui::GetFont();
    if (!dl || !font)
        return;

    // Colores configurables (normal -> presionado), compartidos con el moderno.
    const ImVec4 bgOff = ImVec4(bgColor_.x, bgColor_.y, bgColor_.z, bgColor_.w * keyOpacity_);
    const ImVec4 bgOn = ImVec4(bgPressColor_.x, bgPressColor_.y, bgPressColor_.z,
                               bgPressColor_.w * keyOpacity_ * pressOpacity_);
    const ImVec4 txOff = ImVec4(textColor_.x, textColor_.y, textColor_.z,
                                textColor_.w * textOpacity_);
    const ImVec4 txOn = ImVec4(textPressColor_.x, textPressColor_.y, textPressColor_.z,
                               textPressColor_.w * textOpacity_);

    const float hueBase = (float)ImGui::GetTime() * 0.1f;
    auto keyBg = [&](float anim, float hueOff) {
        if (rainbow_ && anim > 0.01f)
            return mixCol(ImGui::ColorConvertU32ToFloat4(mixCol(bgOff, bgOn, anim)),
                          ImGui::ColorConvertU32ToFloat4(hueColor(fmodf(hueBase + hueOff, 1.0f),
                                                                  0.72f, 0.95f,
                                                                  255.0f * pressOpacity_)),
                          anim);
        return mixCol(bgOff, bgOn, anim);
    };
    auto keyText = [&](float anim) { return mixCol(txOff, txOn, anim); };

    auto key = [&](const ImVec2& p, const ImVec2& sz, const char* label, float anim,
                   float fontSize, float tx, float ty, float hueOff) {
        dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), keyBg(anim, hueOff), rounding);
        if (label && label[0])
            dl->AddText(font, fontSize, ImVec2(p.x + tx, p.y + ty), keyText(anim), label);
    };

    // --- CPS de LMB/RMB (ventana de 1s), igual que el LEGACY ---
    static CpsTracker lmbMouseCps, lmbKeyCps, rmbMouseCps, rmbKeyCps;
    lmbMouseCps.update(keyDown(VK_LBUTTON));
    lmbKeyCps.update(countXU_ && keyDown('X'));
    rmbMouseCps.update(keyDown(VK_RBUTTON));
    rmbKeyCps.update(countXU_ && keyDown('U'));
    const int lmbCps = lmbMouseCps.count() + lmbKeyCps.count();
    const int rmbCps = rmbMouseCps.count() + rmbKeyCps.count();

    const bool altHeld = keyDown(VK_MENU);
    const bool altX = altHeld && keyDown('X');
    const bool altU = altHeld && keyDown('U');

    // --- Filas W / A S D ---
    const float asdW = (containerW - 2.0f * spacing) / 3.0f;
    const float wX = origin.x + (containerW - asdW) * 0.5f;
    float y = origin.y + pad;

    key(ImVec2(wX, y), ImVec2(asdW, keyH), "W", animW_, 16.0f * u, 12.0f * u, 8.0f * u, 0.0f);
    y += keyH + spacing;

    key(ImVec2(origin.x, y), ImVec2(asdW, keyH), "A", animA_, 18.0f * u, 10.0f * u, 6.0f * u, 0.1f);
    key(ImVec2(origin.x + asdW + spacing, y), ImVec2(asdW, keyH), "S", animS_, 18.0f * u,
        10.0f * u, 6.0f * u, 0.2f);
    key(ImVec2(origin.x + (asdW + spacing) * 2.0f, y), ImVec2(asdW, keyH), "D", animD_,
        18.0f * u, 10.0f * u, 6.0f * u, 0.3f);
    y += keyH + spacing;

    // --- LMB / RMB con CPS ---
    if (showMouse_)
    {
        const float mW = (containerW - spacing) * 0.5f;

        ImVec2 lmb(origin.x, y);
        key(lmb, ImVec2(mW, keyH), "LMB", animLmb_, 14.0f * u, 15.0f * u, 3.0f * u, 0.4f);
        if (showCps_)
        {
            char sub[24];
            if (altX)
                snprintf(sub, sizeof(sub), "ALT X!");
            else
                snprintf(sub, sizeof(sub), "%d CPS", lmbCps);
            dl->AddText(font, 11.0f * u, ImVec2(lmb.x + 15.0f * u, lmb.y + 22.0f * u),
                        keyText(animLmb_), sub);
        }

        ImVec2 rmb(origin.x + mW + spacing, y);
        key(rmb, ImVec2(mW, keyH), "RMB", animRmb_, 14.0f * u, 15.0f * u, 3.0f * u, 0.5f);
        if (showCps_)
        {
            char sub[24];
            if (altU)
                snprintf(sub, sizeof(sub), "ALT U!");
            else
                snprintf(sub, sizeof(sub), "%d CPS", rmbCps);
            dl->AddText(font, 11.0f * u, ImVec2(rmb.x + 15.0f * u, rmb.y + 22.0f * u),
                        keyText(animRmb_), sub);
        }

        y += keyH + spacing;
    }

    // --- Barra espaciadora ("___") ---
    if (showSpace_)
    {
        const float sh = keyH * 0.7f;
        ImVec2 sp(origin.x, y);
        dl->AddRectFilled(sp, ImVec2(sp.x + containerW, sp.y + sh), keyBg(animSpace_, 0.6f),
                          rounding);
        const float fs = 16.0f * u;
        ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, "___");
        dl->AddText(font, fs,
                    ImVec2(sp.x + (containerW - ts.x) * 0.5f, sp.y + (sh - ts.y) * 0.5f),
                    keyText(animSpace_), "___");
    }
}

void Keystrokes::drawSettings()
{
    ImGui::SeparatorText("Style");
    widgets::Checkbox("Legacy style##ks", &legacyStyle_);
    ImGui::TextDisabled("LEGACY: grey keys, centred W, LMB/RMB with CPS counter, dashes for space.");

    ImGui::SeparatorText("Layout");
    widgets::CSlider("Scale##ks", &scale_, 0.5f, 2.5f, "%.1f");
    widgets::CSlider("Key size##ks", &keySize_, 24.0f, 64.0f, "%.0f px");
    widgets::CSlider("Gap##ks", &gap_, 0.0f, 16.0f, "%.0f px");
    widgets::CSlider("Rounding##ks", &rounding_, 0.0f, 16.0f, "%.0f px");
    widgets::CSlider("Pos X##ks", &posX_, 0.0f, 2000.0f, "%.0f");
    widgets::CSlider("Pos Y##ks", &posY_, -2000.0f, 2000.0f, "%.0f");
    if (posY_ < 0.0f)
        ImGui::TextDisabled("(negative = anchored from bottom)");

    ImGui::SeparatorText("Colors");
    widgets::ColorEdit4("Background##ks", (float*)&bgColor_,
                        ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_NoInputs);
    widgets::ColorEdit4("Background pressed##ks", (float*)&bgPressColor_,
                        ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_NoInputs);
    widgets::ColorEdit4("Text##ks", (float*)&textColor_,
                        ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_NoInputs);
    widgets::ColorEdit4("Text pressed##ks", (float*)&textPressColor_,
                        ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_NoInputs);

    ImGui::SeparatorText("Visual");
    widgets::Checkbox("Rainbow##ks", &rainbow_);
    widgets::CSlider("Key opacity##ks", &keyOpacity_, 0.1f, 1.0f, "%.2f");
    widgets::CSlider("Press opacity##ks", &pressOpacity_, 0.1f, 1.0f, "%.2f");
    widgets::CSlider("Text opacity##ks", &textOpacity_, 0.1f, 1.0f, "%.2f");
    widgets::CSlider("Anim speed##ks", &animSpeed_, 4.0f, 24.0f, "%.0f");

    ImGui::SeparatorText("Keys");
    widgets::Checkbox("Show space bar##ks", &showSpace_);
    widgets::Checkbox("Show mouse buttons##ks", &showMouse_);
    widgets::Checkbox("Show CPS##ks", &showCps_);
    widgets::Checkbox("Count X/U as clicks##ks", &countXU_);
    ImGui::TextDisabled("ALT + X / ALT + U always flash LMB / RMB (LEGACY behaviour).");
}

MC_REGISTER_MODULE(Keystrokes);

}
