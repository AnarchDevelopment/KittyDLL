#include "Interface.hpp"

#include "Config/Config.hpp"
#include "GUI/Splash.hpp"
#include "GUI/Theme.hpp"
#include "GUI/Widgets.hpp"
#include "Render/BlurHelper/BlurHelper.hpp"

#include <imgui.h>

namespace mc {

namespace {

const char* kFontNames[] = {
    "Roboto (Default)",
    "Comfortaa",
    "Comfortaa Bold",
    "Mojangles",
    "Mojangles Bold",
    "Open Sans",
    "Open Sans Bold",
    "Product Sans",
    "Product Sans Bold",
    "SF Pro",
    "SF Pro Bold",
    "Sarabun"
};
const int kFontCount = 12;

} // namespace

InterfaceModule::InterfaceModule()
    : Module("Interface", "Customize the client appearance", Category::Interface, 0)
{
    markHasSettings();
    // Siempre visible, no es toggleable de la misma manera que otros módulos.
    setEnabled(true);
}

void InterfaceModule::drawSettings()
{
    // ---- Color de acento ----
    ImGui::SeparatorText("Accent Color");
    float col3[3] = {theme::Accent.x, theme::Accent.y, theme::Accent.z};
    if (widgets::ColorEdit3("##accent_color", col3,
                            ImGuiColorEditFlags_NoInputs |
                                ImGuiColorEditFlags_PickerHueWheel |
                                ImGuiColorEditFlags_DisplayHex))
    {
        theme::Accent.x = col3[0];
        theme::Accent.y = col3[1];
        theme::Accent.z = col3[2];

        // AccentDeep = mismo tono mas oscuro (usado por los controles).
        theme::AccentDeep.x = col3[0] * 0.62f;
        theme::AccentDeep.y = col3[1] * 0.62f;
        theme::AccentDeep.z = col3[2] * 0.62f;

        // Sin gradientes animados: el acento es plano por diseño.
        theme::Accent2 = ImVec4(col3[0], col3[1], col3[2], 1.0f);
        theme::Accent3 = ImVec4(col3[0], col3[1], col3[2], 1.0f);
        theme::AccentTri = false;
        theme::AccentRainbow = false;

        theme::apply();
        config::saveAll();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("Primary accent");

    ImGui::TextDisabled("Presets:");
    ImGui::SameLine();
    // second = color final del gradiente; si es negativo el preset es plano.
    struct Preset { const char* name; float r, g, b; float r2, g2, b2; };
    static const Preset kPresets[] = {
        {"Kitty and Amatayakul", 1.000f, 0.235f, 0.235f, 1.000f, 0.360f, 0.620f},
        {"KittyDLL Red",    1.000f, 0.235f, 0.235f, -1.0f, 0.0f, 0.0f},
        {"Blue",            0.298f, 0.761f, 1.000f, -1.0f, 0.0f, 0.0f},
        {"Purple",          0.678f, 0.384f, 1.000f, -1.0f, 0.0f, 0.0f},
        {"Green",           0.282f, 0.870f, 0.549f, -1.0f, 0.0f, 0.0f},
        {"Orange",          1.000f, 0.592f, 0.196f, -1.0f, 0.0f, 0.0f},
        {"Pink",            1.000f, 0.400f, 0.706f, -1.0f, 0.0f, 0.0f},
        {"White",           0.950f, 0.950f, 0.960f, -1.0f, 0.0f, 0.0f},
    };
    for (int i = 0; i < (int)(sizeof(kPresets) / sizeof(kPresets[0])); ++i)
    {
        if (i > 0)
            ImGui::SameLine();
        ImGui::PushID(i);
        float pc[3] = {kPresets[i].r, kPresets[i].g, kPresets[i].b};
        // Los presets con gradiente se muestran con el color intermedio.
        if (kPresets[i].r2 >= 0.0f)
        {
            pc[0] = (pc[0] + kPresets[i].r2) * 0.5f;
            pc[1] = (pc[1] + kPresets[i].g2) * 0.5f;
            pc[2] = (pc[2] + kPresets[i].b2) * 0.5f;
        }
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(pc[0] * 0.35f, pc[1] * 0.35f, pc[2] * 0.35f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(pc[0] * 0.55f, pc[1] * 0.55f, pc[2] * 0.55f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(pc[0], pc[1], pc[2], 1.0f));
        if (ImGui::SmallButton(kPresets[i].name))
        {
            theme::Accent.x = pc[0];
            theme::Accent.y = pc[1];
            theme::Accent.z = pc[2];
            theme::AccentDeep.x = pc[0] * 0.62f;
            theme::AccentDeep.y = pc[1] * 0.62f;
            theme::AccentDeep.z = pc[2] * 0.62f;
            if (kPresets[i].r2 >= 0.0f)
            {
                // Gradiente: el acento interpola hacia el segundo color.
                theme::Accent2 = ImVec4(kPresets[i].r2, kPresets[i].g2, kPresets[i].b2, 1.0f);
                theme::Accent3 = theme::Accent2;
            }
            else
            {
                theme::Accent2 = ImVec4(kPresets[i].r, kPresets[i].g, kPresets[i].b, 1.0f);
                theme::Accent3 = theme::Accent2;
            }
            theme::AccentTri = false;
            theme::AccentRainbow = false;
            theme::apply();
            config::saveAll();
        }
        ImGui::PopStyleColor(3);
        ImGui::PopID();
    }

    ImGui::Spacing();

    // ---- Backdrop ----
    ImGui::SeparatorText("Backdrop");
    ImGui::TextDisabled("Acrylic blur is always on and uses the live DX11 frame capture.");
    ImGui::TextDisabled("State: %s", (blur::ready() ? "Active" : "Unavailable"));

    ImGui::Spacing();

    // ---- Loading screen ----
    ImGui::SeparatorText("Loading Screen");
    {
        static const char* kBgs[] = {"Random (Kitty BG1 / BG2)", "Kitty BG1", "Kitty BG2"};
        int bg = splash::background();
        if (widgets::CCombo("Splash background##iface", &bg, kBgs, 3))
        {
            splash::setBackground(bg);
            config::saveAll();
        }
    }

    ImGui::Spacing();

    // ---- Layout ----
    ImGui::SeparatorText("Layout");
    if (widgets::CSlider("Window Rounding##iface", &theme::WindowRounding, 0.0f, 22.0f, "%.0f px"))
        theme::apply();
    if (ImGui::IsItemDeactivatedAfterEdit())
        config::saveAll();

    if (widgets::CSlider("Item Spacing##iface", &theme::ItemSpacingY, 2.0f, 14.0f, "%.0f px"))
        theme::apply();
    if (ImGui::IsItemDeactivatedAfterEdit())
        config::saveAll();

    ImGui::Spacing();

    // ---- Tipografia ----
    ImGui::SeparatorText("Typography");
    if (widgets::CCombo("Global Font", &theme::FontIndex, kFontNames, kFontCount))
    {
        ImGuiIO& io = ImGui::GetIO();
        if (theme::FontIndex >= 0 && theme::FontIndex < io.Fonts->Fonts.Size)
        {
            io.FontDefault = io.Fonts->Fonts[theme::FontIndex];
            config::saveAll();
        }
    }

    ImGui::Spacing();

    // ---- Sistema ----
    ImGui::SeparatorText("System");
    ImGui::TextDisabled("Renderer: DX11  |  Backend: ImGui %s", ImGui::GetVersion());
    ImGui::TextDisabled("Display: %.0f x %.0f", ImGui::GetIO().DisplaySize.x, ImGui::GetIO().DisplaySize.y);
    ImGui::TextDisabled("FPS: %.1f  (%.2f ms/frame)", ImGui::GetIO().Framerate, 1000.0f / ImGui::GetIO().Framerate);
}

nlohmann::json InterfaceModule::saveSettings() const
{
    nlohmann::json j;
    j["accent_r"]       = theme::Accent.x;
    j["accent_g"]       = theme::Accent.y;
    j["accent_b"]       = theme::Accent.z;
    j["deep_r"]         = theme::AccentDeep.x;
    j["deep_g"]         = theme::AccentDeep.y;
    j["deep_b"]         = theme::AccentDeep.z;
    j["win_rounding"]   = theme::WindowRounding;
    j["item_spacing_y"] = theme::ItemSpacingY;
    j["accent2_r"]      = theme::Accent2.x;
    j["accent2_g"]      = theme::Accent2.y;
    j["accent2_b"]      = theme::Accent2.z;
    j["font_index"]     = theme::FontIndex;
    j["splash_bg"]      = splash::background();
    return j;
}

void InterfaceModule::loadSettings(const nlohmann::json& j)
{
    if (j.contains("accent_r")) theme::Accent.x    = j["accent_r"].get<float>();
    if (j.contains("accent_g")) theme::Accent.y    = j["accent_g"].get<float>();
    if (j.contains("accent_b")) theme::Accent.z    = j["accent_b"].get<float>();
    if (j.contains("deep_r"))   theme::AccentDeep.x = j["deep_r"].get<float>();
    if (j.contains("deep_g"))   theme::AccentDeep.y = j["deep_g"].get<float>();
    if (j.contains("deep_b"))   theme::AccentDeep.z = j["deep_b"].get<float>();
    if (j.contains("win_rounding"))
        theme::WindowRounding = j["win_rounding"].get<float>();
    if (j.contains("item_spacing_y"))
        theme::ItemSpacingY = j["item_spacing_y"].get<float>();
    if (j.contains("font_index"))
        theme::FontIndex = j["font_index"].get<int>();
    if (j.contains("splash_bg"))
        splash::setBackground(j["splash_bg"].get<int>());

    // Segundo color del gradiente. Si el config es viejo y no lo trae, el acento
    // vuelve a ser plano (color primario).
    if (j.contains("accent2_r") && j.contains("accent2_g") && j.contains("accent2_b"))
        theme::Accent2 = ImVec4(j["accent2_r"].get<float>(), j["accent2_g"].get<float>(),
                                j["accent2_b"].get<float>(), 1.0f);
    else
    {
        // Config viejo: si el acento guardado es el rojo del cliente se mantiene
        // el gradiente por defecto (rojo -> rosa); si no, el tema queda plano.
        const bool defaultRed =
            std::fabs(theme::Accent.x - 1.0f) < 0.01f && std::fabs(theme::Accent.y - 0.235f) < 0.01f;
        if (!defaultRed)
            theme::Accent2 = ImVec4(theme::Accent.x, theme::Accent.y, theme::Accent.z, 1.0f);
    }
    theme::Accent3 = theme::Accent2;
    theme::AccentTri = false;
    theme::AccentRainbow = false;

    // NO tocar ImGui aqui: loadSettings corre en Bootstrap, ANTES del primer
    // Present donde ImGui::CreateContext() ocurre. El primer Present ya aplica
    // FontIndex: io.FontDefault = io.Fonts->Fonts[theme::FontIndex];
}

MC_REGISTER_MODULE(InterfaceModule);

}
