#include "Watermark.hpp"

#include "Config/Config.hpp"
#include "Features/HudRegistry.hpp"
#include "Framework/ColorUtils.hpp"
#include "GUI/Theme.hpp"
#include "GUI/Widgets.hpp"
#include "Render/DX11.hpp"
#include "Render/ResourceSprites.hpp"
#include "SDK/Core/Game.hpp"
#include "resource.h"

#include <imgui.h>
#include <windows.h>

#include <cmath>
#include <cstdio>
#include <string>

namespace mc {

Watermark::Watermark()
    : Module("Watermark", "Watermark with FPS and player name", Category::Visuals, 0)
{
    markHasSettings();
    setEnabled(true);
}

void Watermark::onRender()
{
    ImGuiIO& io = ImGui::GetIO();
    float sw = io.DisplaySize.x;
    float sh = io.DisplaySize.y;
    if (sw <= 1.0f || sh <= 1.0f)
        return;

    ImDrawList* d = ImGui::GetForegroundDrawList();

    if (style_ == 2)
        renderRise(d);
    else if (style_ == 1)
        renderSolstice(d);
    else
        renderKitty(d, io);
}

// =============== MODO KITTYDLL (puerto del Watermark LEGACY) ===============
// Dos modos, igual que el original: "Image" dibuja solo el logo PNG (tintado
// con el acento) y "Text" dibuja un contenido propio con gradiente animado,
// glow, outline, shimmer y fondo opcional. La escala sale del HUD editor.

namespace {

ImVec4 lerpColor(const std::vector<ImVec4>& colors, float t)
{
    if (colors.empty())
        return ImVec4(1, 1, 1, 1);
    if (colors.size() == 1)
        return colors[0];

    t -= floorf(t);
    const float scaled = t * (float)(colors.size() - 1);
    const int i1 = (int)scaled;
    const int i2 = (i1 + 1) % (int)colors.size();
    const float k = scaled - (float)i1;
    const ImVec4& a = colors[i1];
    const ImVec4& b = colors[i2];
    return ImVec4(a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k,
                  a.w + (b.w - a.w) * k);
}

// EaseOutBack de las Animations del legacy (entrada "Pop").
float easeOutBack(float t)
{
    const float c1 = 1.70158f;
    const float c3 = c1 + 1.0f;
    const float p = t - 1.0f;
    return 1.0f + c3 * p * p * p + c1 * p * p;
}

float textAdvance(ImFont* font, float size, const char* text)
{
    float w = 0.0f;
    for (const char* p = text; p && *p != '\0'; ++p)
        w += font->CalcTextSizeA(size, FLT_MAX, 0.0f, p, p + 1).x;
    return w;
}

// DrawGradientText del legacy: color por caracter interpolado sobre el ancho
// total, con direccion, espejado, fade lateral y desplazamiento temporal.
void drawGradientText(ImDrawList* d, ImFont* font, float size, ImVec2 pos, const char* text,
                      const std::vector<ImVec4>& colors, float alpha, float timeOffset,
                      bool forward, bool mirrored, bool sideFade)
{
    if (!text || *text == '\0' || alpha <= 0.001f)
        return;

    const float total = textAdvance(font, size, text);
    float x = pos.x;

    for (int i = 0; text[i] != '\0'; ++i)
    {
        const char* c = text + i;
        const float adv = font->CalcTextSizeA(size, FLT_MAX, 0.0f, c, c + 1).x;
        const float t = (total > 0.0f) ? (x - pos.x) / total : 0.0f;

        float ft = forward ? (t + timeOffset) : (1.0f - t + timeOffset);
        if (mirrored)
        {
            ft = fmodf(ft * 2.0f, 2.0f);
            if (ft > 1.0f)
                ft = 2.0f - ft;
        }

        ImVec4 col = lerpColor(colors, ft);
        float a = alpha;
        if (sideFade)
        {
            const float e = 1.0f - powf(fabsf(t - 0.5f) * 2.0f, 4.0f);
            a *= (e > 0.0f ? e : 0.0f);
        }
        col.w = a;

        char buf[2] = {text[i], '\0'};
        d->AddText(font, size, ImVec2(x, pos.y), ImGui::ColorConvertFloat4ToU32(col), buf);
        x += adv;
    }
}

} // namespace

void Watermark::renderKitty(ImDrawList* d, ImGuiIO& io)
{
    hud::Registry::get().setConfigPath(config::baseDir() + "\\hud.json");
    const float hs = hud::Registry::get().scale("Watermark");

    anim_ += ((enabled() ? 1.0f : 0.0f) - anim_) * ImGui::GetIO().DeltaTime * 8.0f;
    if (anim_ < 0.0f)
        anim_ = 0.0f;
    if (anim_ > 1.0f)
        anim_ = 1.0f;
    const float eased = widgets::EaseOutExpo(anim_);

    // ---------------- Image: solo el logo, tintado con el acento ----------------
    void* tex = resources::srv(IDR_UI_LOGO);
    int tw = 0, th = 0;
    if (tex)
        resources::dims(IDR_UI_LOGO, &tw, &th);

    if (useImage_ && tex && tw > 0 && th > 0)
    {
        const float h = imageSize_ * hs;
        const float w = h * (float)tw / (float)th;

        ImVec2 pos = hud::Registry::get().report("Watermark", ImVec2(12.0f, 12.0f),
                                                 ImVec2(w, h), true);

        float slideX = 0.0f;
        if (animStyle_ == 1)
        {
            const float dir = (pos.x > io.DisplaySize.x * 0.5f) ? 1.0f : -1.0f;
            slideX = dir * (1.0f - eased) * slideOffset_;
        }
        const float pop = (animStyle_ == 2) ? (0.5f + 0.5f * easeOutBack(anim_)) : 1.0f;

        ImVec2 p(pos.x + slideX, pos.y);
        const ImVec4& acc = theme::Accent;
        d->AddImage(ImTextureRef(tex), p, ImVec2(p.x + w * pop, p.y + h * pop), ImVec2(0, 0),
                    ImVec2(1, 1),
                    ImGui::ColorConvertFloat4ToU32(
                        ImVec4(acc.x, acc.y, acc.z, eased * imageOpacity_)));
        return;
    }

    // ---------------- Text: contenido propio con los efectos del legacy ----------------
    ImFont* font = ImGui::GetFont();
    const float popScale = (animStyle_ == 2) ? (0.5f + 0.5f * easeOutBack(anim_)) : 1.0f;
    const float renderSize = fontSize_ * hs * popScale;

    const float bw = textAdvance(font, renderSize, text_);
    const float bh = font->CalcTextSizeA(renderSize, FLT_MAX, 0.0f, "A").y;
    const float padX = bgPadX_ * hs;
    const float padY = bgPadY_ * hs;

    ImVec2 pos = hud::Registry::get().report("Watermark", ImVec2(12.0f, 12.0f),
                                             ImVec2(bw + padX * 2.0f, bh + padY * 2.0f), true);

    if (animStyle_ == 1)
    {
        const float dir = (pos.x > io.DisplaySize.x * 0.5f) ? 1.0f : -1.0f;
        pos.x += dir * (1.0f - eased) * slideOffset_;
    }

    const float t0 = chromaText_ ? (float)(GetTickCount64() / 1000.0) * chromaSpeed_ : 0.0f;
    std::vector<ImVec4> colors = chromaText_ ? chromaColors_ : std::vector<ImVec4>{staticColor_};

    if (background_)
    {
        d->AddRectFilled(ImVec2(pos.x - padX, pos.y - padY),
                         ImVec2(pos.x + bw + padX, pos.y + bh + padY),
                         ImGui::ColorConvertFloat4ToU32(ImVec4(bgColor_.x, bgColor_.y, bgColor_.z,
                                                               bgColor_.w * bgOpacity_ * eased)),
                         bgRadius_ * hs);
    }

    if (glow_)
    {
        for (int i = 2; i >= 1; --i)
        {
            const float ga = eased * (0.12f / (float)i);
            drawGradientText(d, font, renderSize, ImVec2(pos.x + i, pos.y), text_, colors, ga, t0,
                             chromaDirection_, mirroredGradient_, edgeFade_);
            drawGradientText(d, font, renderSize, ImVec2(pos.x - i, pos.y), text_, colors, ga, t0,
                             chromaDirection_, mirroredGradient_, edgeFade_);
            drawGradientText(d, font, renderSize, ImVec2(pos.x, pos.y + i), text_, colors, ga, t0,
                             chromaDirection_, mirroredGradient_, edgeFade_);
            drawGradientText(d, font, renderSize, ImVec2(pos.x, pos.y - i), text_, colors, ga, t0,
                             chromaDirection_, mirroredGradient_, edgeFade_);
        }
    }

    if (outline_)
    {
        const std::vector<ImVec4> ocol{outlineColor_};
        const float ow = outlineWidth_ * hs;
        const ImVec2 offs[] = {{-ow, 0.0f},          {ow, 0.0f},
                               {0.0f, -ow},          {0.0f, ow},
                               {-ow * 0.7f, -ow * 0.7f}, {ow * 0.7f, -ow * 0.7f},
                               {-ow * 0.7f, ow * 0.7f},  {ow * 0.7f, ow * 0.7f}};
        for (const auto& off : offs)
            drawGradientText(d, font, renderSize, ImVec2(pos.x + off.x, pos.y + off.y), text_,
                             ocol, eased, 0.0f, true, false, false);
    }

    drawGradientText(d, font, renderSize, pos, text_, colors, eased, t0, chromaDirection_,
                     mirroredGradient_, edgeFade_);

    // Shimmer: franja de luz que recorre el texto.
    if (shimmer_)
    {
        const float time = (float)GetTickCount64() / 1000.0f;
        const float sp = fmodf(time * 0.8f, 2.0f) - 0.5f;
        const float startX = pos.x + bw * sp;
        const float width = 30.0f * hs;
        d->PushClipRect(pos, ImVec2(pos.x + bw, pos.y + bh), true);
        d->AddRectFilledMultiColor(
            ImVec2(startX, pos.y), ImVec2(startX + width, pos.y + bh),
            IM_COL32(255, 255, 255, 0), IM_COL32(255, 255, 255, (int)(eased * 100)),
            IM_COL32(255, 255, 255, (int)(eased * 100)), IM_COL32(255, 255, 255, 0));
        d->PopClipRect();
    }
}

// =============== MODO SOLSTICE (puerto de Watermark.cpp) ===============
// Texto por caracteres con el color del tema fluyendo (getThemedColor de
// i*100), glow circular detras de cada letra, sombra oscura a +1px y
// slide-in desde (-200, -200) con lerp dt*10.
void Watermark::renderSolstice(ImDrawList* d)
{
    float dt = ImGui::GetIO().DeltaTime;
    anim_ += ((enabled() ? 1.0f : 0.0f) - anim_) * dt * 10.0f;
    if (anim_ < 0.0f)
        anim_ = 0.0f;
    if (anim_ > 1.0f)
        anim_ = 1.0f;
    if (anim_ < 0.01f)
        return;

    ImFont* font = dx11::hudFont();
    if (!font)
        font = ImGui::GetFont();

    const char* text = "amatayakul";
    const float size = 45.0f;

    ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);

    hud::Registry::get().setConfigPath(config::baseDir() + "\\hud.json");
    ImVec2 pos = hud::Registry::get().report("WatermarkSol", ImVec2(20.0f, 20.0f), ts);

    // Slide-in desde (-200, -200) con la animacion.
    pos.x = -200.0f + (pos.x + 200.0f) * anim_;
    pos.y = -200.0f + (pos.y + 200.0f) * anim_;

    float x = pos.x;
    for (int i = 0; text[i] != '\0'; ++i)
    {
        const char* c = text + i;
        ImVec2 cs = font->CalcTextSizeA(size, FLT_MAX, 0.0f, c, c + 1);

        ImU32 col = colors::getThemedColor((float)(i * 100), 1.0f);
        ImVec4 colV = ImGui::ColorConvertU32ToFloat4(col);
        ImVec2 center(x + cs.x * 0.5f, pos.y + cs.y * 0.5f);

        // AddShadowCircle aproximado: anillos concentricos con caida cubica
        // (radio size/3, peak anim*0.75 como el original).
        if (glow_)
        {
            float peak = anim_ * 0.75f;
            const int layers = 7;
            for (int l = 0; l < layers; ++l)
            {
                float t = (float)l / (float)(layers - 1);
                float r = 6.0f + (size / 3.0f) * t;
                float f = 1.0f - t;
                int a = (int)(peak * f * f * f * 255.0f);
                if (a <= 0)
                    continue;
                d->AddCircleFilled(center, r, (col & 0x00FFFFFFu) | ((unsigned)a << 24));
            }
        }

        // Sombria del caracter: color * 0.25 a +1px (alpha 0.925 del original).
        ImU32 shadowCol = IM_COL32((int)(colV.x * 0.25f * 255.0f),
                                   (int)(colV.y * 0.25f * 255.0f),
                                   (int)(colV.z * 0.25f * 255.0f),
                                   (int)(0.925f * 255.0f));
        d->AddText(font, size, ImVec2(x + 1.0f, pos.y + 1.0f), shadowCol, c, c + 1);

        // Caracter principal en el color del tema.
        d->AddText(font, size, ImVec2(x, pos.y), col, c, c + 1);

        x += cs.x;
    }
}

// =============== MODO RISE (watermark de ModernInterface.java) ===============
// Rise dibuja el nombre del cliente a 36px MEDIUM en (6, 6) con gradiente POR
// CARACTER (ColorUtil.a: lerp(rA, rB, sin(i*0.095)*0.5+0.5)) y sombra; despues,
// en la misma Y, el nombre de usuario a 18px en blanco alpha 170 con sombra
// (o el Custom Client Name en color rB, sin sombra, si esta configurado).
void Watermark::renderRise(ImDrawList* d)
{
    ImFont* font = dx11::riseFont();
    if (!font)
        font = ImGui::GetFont();

    // rA/rB del tema. Para el tema funcion (Rainbow) se calculan en runtime
    // como Themes.rA()/rB() = getAccentColor((0,0)) / ((0,50)).
    auto rA = []() { return theme::AccentRainbow ? theme::rainbowAt(0.0f, 0.0f) : theme::Accent; };
    auto rB = []() { return theme::AccentRainbow ? theme::rainbowAt(0.0f, 50.0f) : theme::Accent2; };

    // Nombre del jugador (cacheado 1s, como el modo Amatayakul).
    Game& game = Game::get();
    ULONGLONG now = GetTickCount64();
    static std::string playerName;
    static ULONGLONG lastName = 0;
    if (now - lastName > 1000)
    {
        playerName = game.localFound() ? game.localPlayer().name() : "";
        lastName = now;
    }

    // Texto secundario: Custom Client Name (rB, sin sombra) o el nombre del
    // jugador (blanco alpha 170, con sombra).
    bool custom = (customName_[0] != '\0');
    const char* second = custom ? customName_ : playerName.c_str();

    const char* logo = "Amatayakul";
    const float logoSz = 36.0f;
    const float nameSz = 18.0f;

    // Ancho del logo sumando caracter a caracter + 0.5 (como ColorUtil.a).
    float logoW = 0.0f;
    ImVec2 logoTs(0.0f, logoSz);
    for (int i = 0; logo[i] != '\0'; ++i)
    {
        ImVec2 cs = font->CalcTextSizeA(logoSz, FLT_MAX, 0.0f, logo + i, logo + i + 1);
        logoW += cs.x + 0.5f;
        if (cs.y > logoTs.y)
            logoTs.y = cs.y;
    }

    float secondW = 0.0f;
    if (second && second[0] != '\0')
        secondW = font->CalcTextSizeA(nameSz, FLT_MAX, 0.0f, second).x;

    // (6, 6) como Rise; movable con el HUD editor.
    ImVec2 size(logoW + 2.0f + secondW, logoTs.y);
    hud::Registry::get().setConfigPath(config::baseDir() + "\\hud.json");
    ImVec2 pos = hud::Registry::get().report("WatermarkRise", ImVec2(6.0f, 6.0f), size);

    // Logo: gradiente por caracter con sombra (Font.b = drawStringWithShadow).
    float x = pos.x;
    for (int i = 0; logo[i] != '\0'; ++i)
    {
        const char* c = logo + i;
        ImVec2 cs = font->CalcTextSizeA(logoSz, FLT_MAX, 0.0f, c, c + 1);

        float f = sinf((float)i * 0.095f) * 0.5f + 0.5f;
        ImVec4 a = rA();
        ImVec4 b = rB();
        ImVec4 colV(a.x + (b.x - a.x) * f,
                    a.y + (b.y - a.y) * f,
                    a.z + (b.z - a.z) * f, 1.0f);

        ImU32 shadowCol = IM_COL32((int)(colV.x * 0.25f * 255.0f),
                                   (int)(colV.y * 0.25f * 255.0f),
                                   (int)(colV.z * 0.25f * 255.0f),
                                   (int)(0.925f * 255.0f));
        d->AddText(font, logoSz, ImVec2(x + 1.0f, pos.y + 1.0f), shadowCol, c, c + 1);
        d->AddText(font, logoSz, ImVec2(x, pos.y),
                   ImGui::ColorConvertFloat4ToU32(colV), c, c + 1);

        x += cs.x + 0.5f;
    }

    // Texto secundario en 6 + anchoLogo + 2, misma Y (Font.b para el usuario,
    // Font.a sin sombra para el Custom Client Name).
    if (secondW > 0.0f)
    {
        ImVec2 secondPos(pos.x + logoW + 2.0f, pos.y);
        if (custom)
        {
            d->AddText(font, nameSz, secondPos,
                       ImGui::ColorConvertFloat4ToU32(rB()), second);
        }
        else
        {
            d->AddText(font, nameSz, ImVec2(secondPos.x + 1.0f, secondPos.y + 1.0f),
                       IM_COL32(64, 64, 64, 170), second);
            d->AddText(font, nameSz, secondPos,
                       IM_COL32(255, 255, 255, 170), second);
        }
    }
}

void Watermark::drawSettings()
{
    const char* styles[] = {"KittyDLL Mode", "Solstice", "Rise"};
    widgets::CCombo("Mode##wm", &style_, styles, 3);
    if (style_ < 0 || style_ > 2)
        style_ = 0;

    if (style_ != 0)
    {
        if (style_ == 1)
            widgets::Checkbox("Glow##wm", &glow_);
        else
            widgets::InputText("Custom Name##wm", customName_, sizeof(customName_));
        return;
    }

    // ---- KittyDLL Mode ----
    const char* modes[] = {"Text", "Image"};
    int mode = useImage_ ? 1 : 0;
    if (widgets::CCombo("Display Mode##wm", &mode, modes, 2))
        useImage_ = (mode == 1);

    if (useImage_)
    {
        ImGui::SeparatorText("Image");
        widgets::CSlider("Height##wm", &imageSize_, 10.0f, 200.0f, "%.0f px");
        widgets::CSlider("Opacity##wm", &imageOpacity_, 0.0f, 1.0f, "%.2f");
        ImGui::TextDisabled("Shows only the logo, tinted with the accent color.");
        return;
    }

    ImGui::SeparatorText("Text");
    widgets::InputText("Content##wm", text_, sizeof(text_));
    widgets::CSlider("Size##wm", &fontSize_, 12.0f, 72.0f, "%.0f px");

    const char* anims[] = {"Fade", "Slide", "Pop"};
    widgets::CCombo("Animation##wm", &animStyle_, anims, 3);
    if (animStyle_ == 1)
        widgets::CSlider("Slide Distance##wm", &slideOffset_, 5.0f, 120.0f, "%.0f px");

    ImGui::SeparatorText("Color");
    widgets::Checkbox("Gradient Animation##wm", &chromaText_);
    if (chromaText_)
    {
        for (int i = 0; i < (int)chromaColors_.size(); ++i)
        {
            ImGui::PushID(i);
            char label[32];
            snprintf(label, sizeof(label), "Color %d##wm_color", i + 1);
            widgets::ColorEdit4(label, (float*)&chromaColors_[i], ImGuiColorEditFlags_NoInputs);
            ImGui::PopID();
        }
        widgets::CSlider("Speed##wm", &chromaSpeed_, 0.1f, 5.0f, "%.1fx");
        widgets::Checkbox("Forward Direction##wm", &chromaDirection_);
        widgets::Checkbox("Mirrored Gradient##wm", &mirroredGradient_);
        widgets::Checkbox("Side Alpha Fade##wm", &edgeFade_);
    }
    else
    {
        widgets::ColorEdit4("Static Color##wm", (float*)&staticColor_,
                            ImGuiColorEditFlags_NoInputs);
    }

    ImGui::SeparatorText("Effects");
    widgets::Checkbox("Glow##wm", &glow_);
    widgets::Checkbox("Shimmer##wm", &shimmer_);
    widgets::Checkbox("Outline##wm", &outline_);
    if (outline_)
    {
        widgets::ColorEdit4("Outline Color##wm", (float*)&outlineColor_,
                            ImGuiColorEditFlags_NoInputs);
        widgets::CSlider("Outline Width##wm", &outlineWidth_, 0.5f, 4.0f, "%.1f px");
    }
    widgets::Checkbox("Background##wm", &background_);
    if (background_)
    {
        widgets::CSlider("Background Opacity##wm", &bgOpacity_, 0.0f, 1.0f, "%.2f");
        widgets::ColorEdit4("Background Color##wm", (float*)&bgColor_,
                            ImGuiColorEditFlags_NoInputs);
        widgets::CSlider("Background Radius##wm", &bgRadius_, 0.0f, 20.0f, "%.0f px");
        widgets::CSlider("Padding X##wm", &bgPadX_, 0.0f, 30.0f, "%.0f px");
        widgets::CSlider("Padding Y##wm", &bgPadY_, 0.0f, 30.0f, "%.0f px");
    }
}

namespace {

nlohmann::json colorJson(const ImVec4& c)
{
    return nlohmann::json::array({c.x, c.y, c.z, c.w});
}

ImVec4 colorFrom(const nlohmann::json& j, const ImVec4& def)
{
    if (!j.is_array() || j.size() < 4)
        return def;
    return ImVec4(j[0].get<float>(), j[1].get<float>(), j[2].get<float>(), j[3].get<float>());
}

} // namespace

nlohmann::json Watermark::saveSettings() const
{
    nlohmann::json j;
    j["style"] = style_;

    // KittyDLL
    j["useImage"] = useImage_;
    j["text"] = text_;
    j["fontSize"] = fontSize_;
    j["chromaText"] = chromaText_;
    j["chromaSpeed"] = chromaSpeed_;
    j["chromaDirection"] = chromaDirection_;
    j["mirrored"] = mirroredGradient_;
    j["edgeFade"] = edgeFade_;
    j["staticColor"] = colorJson(staticColor_);
    j["shimmer"] = shimmer_;
    j["outline"] = outline_;
    j["outlineColor"] = colorJson(outlineColor_);
    j["outlineWidth"] = outlineWidth_;
    j["background"] = background_;
    j["bgOpacity"] = bgOpacity_;
    j["bgColor"] = colorJson(bgColor_);
    j["bgRadius"] = bgRadius_;
    j["bgPadX"] = bgPadX_;
    j["bgPadY"] = bgPadY_;
    j["animStyle"] = animStyle_;
    j["slideOffset"] = slideOffset_;
    j["imageSize"] = imageSize_;
    j["imageOpacity"] = imageOpacity_;

    nlohmann::json cols = nlohmann::json::array();
    for (const auto& c : chromaColors_)
        cols.push_back(colorJson(c));
    j["chromaColors"] = cols;

    // Solstice / Rise
    j["glow"] = glow_;
    j["customName"] = customName_;
    return j;
}

void Watermark::loadSettings(const nlohmann::json& j)
{
    style_ = j.value("style", style_);
    if (style_ < 0 || style_ > 2)
        style_ = 0;

    useImage_ = j.value("useImage", useImage_);
    std::string txt = j.value("text", std::string(text_));
    snprintf(text_, sizeof(text_), "%s", txt.c_str());

    fontSize_ = j.value("fontSize", fontSize_);
    if (fontSize_ < 12.0f) fontSize_ = 12.0f;
    if (fontSize_ > 72.0f) fontSize_ = 72.0f;

    chromaText_ = j.value("chromaText", chromaText_);
    chromaSpeed_ = j.value("chromaSpeed", chromaSpeed_);
    if (chromaSpeed_ < 0.1f) chromaSpeed_ = 0.1f;
    if (chromaSpeed_ > 5.0f) chromaSpeed_ = 5.0f;
    chromaDirection_ = j.value("chromaDirection", chromaDirection_);
    mirroredGradient_ = j.value("mirrored", mirroredGradient_);
    edgeFade_ = j.value("edgeFade", edgeFade_);
    if (j.contains("staticColor"))
        staticColor_ = colorFrom(j["staticColor"], staticColor_);

    if (j.contains("chromaColors") && j["chromaColors"].is_array() && !j["chromaColors"].empty())
    {
        std::vector<ImVec4> cols;
        for (const auto& c : j["chromaColors"])
            cols.push_back(colorFrom(c, ImVec4(1, 1, 1, 1)));
        chromaColors_ = cols;
    }

    shimmer_ = j.value("shimmer", shimmer_);
    outline_ = j.value("outline", outline_);
    if (j.contains("outlineColor"))
        outlineColor_ = colorFrom(j["outlineColor"], outlineColor_);
    outlineWidth_ = j.value("outlineWidth", outlineWidth_);

    background_ = j.value("background", background_);
    bgOpacity_ = j.value("bgOpacity", bgOpacity_);
    if (j.contains("bgColor"))
        bgColor_ = colorFrom(j["bgColor"], bgColor_);
    bgRadius_ = j.value("bgRadius", bgRadius_);
    bgPadX_ = j.value("bgPadX", bgPadX_);
    bgPadY_ = j.value("bgPadY", bgPadY_);

    animStyle_ = j.value("animStyle", animStyle_);
    if (animStyle_ < 0 || animStyle_ > 2)
        animStyle_ = 0;
    slideOffset_ = j.value("slideOffset", slideOffset_);
    imageSize_ = j.value("imageSize", imageSize_);
    imageOpacity_ = j.value("imageOpacity", imageOpacity_);

    glow_ = j.value("glow", glow_);
    std::string cn = j.value("customName", std::string());
    snprintf(customName_, sizeof(customName_), "%s", cn.c_str());
}

MC_REGISTER_MODULE(Watermark);

}
