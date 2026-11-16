#include "Widgets.hpp"

#include "Framework/ColorUtils.hpp"
#include "GUI/Theme.hpp"
#include "Render/DX11.hpp"
#include "Render/BlurHelper/BlurHelper.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <cmath>
#include <cstring>
#include <map>

namespace mc::widgets {

float EaseOutExpo(float t)
{
    return (t >= 1.0f) ? 1.0f : 1.0f - powf(2.0f, -10.0f * t);
}

// Sombra suave (glow negro): capas de rects redondeados con caida cubica.
void SoftShadow(ImDrawList* d, const ImVec2& min, const ImVec2& max,
                float rounding, float strength, float spread)
{
    const int layers = 9;
    for (int i = 0; i < layers; ++i)
    {
        float t = (float)i / (float)(layers - 1);
        float pad = spread * t;
        float f = 1.0f - t;
        f = f * f * f;
        int a = (int)(strength * f);
        if (a <= 0)
            continue;
        d->AddRectFilled(ImVec2(min.x - pad, min.y - pad),
                         ImVec2(max.x + pad, max.y + pad),
                         IM_COL32(0, 0, 0, a), rounding + pad);
    }
}

// Glow negro solo en los bordes EXTERIORES de una pila de rects (staircase ArrayList).
// Cada borde se dibuja de forma independiente para evitar sangrado en seams interiores:
//   - Lado izquierdo de cada rect: tiras verticales clippeadas a [rMin.y, rMax.y].
//   - Tope del primer rect y base del ultimo rect: tiras horizontales.
// rects: ordenados de arriba a abajo, cada elemento es {min, max}.
void GlowBorder(ImDrawList* d,
                const std::vector<std::pair<ImVec2, ImVec2>>& rects,
                float strength, float spread)
{
    if (rects.empty() || strength <= 0.f || spread <= 0.f)
        return;

    const int layers = 9;
    for (int i = 0; i < layers; ++i)
    {
        float t   = (float)i / (float)(layers - 1);
        float pad = spread * t;
        float f   = 1.f - t;
        f = f * f * f;
        int a = (int)(strength * f);
        if (a <= 0)
            continue;
        ImU32 col = IM_COL32(0, 0, 0, a);

        // Lado izquierdo de cada fila: tira vertical clippeada a la altura de ESA fila.
        // pad=0 en i=0 → el rect tiene ancho 0 (invisible), y crece hacia la izquierda.
        // Esto garantiza que NO hay sangrado vertical entre filas adyacentes.
        for (const auto& [rMin, rMax] : rects)
            d->AddRectFilled(ImVec2(rMin.x - pad, rMin.y),
                             ImVec2(rMin.x,       rMax.y), col);

        // Borde superior del bloque completo (encima del primer rect).
        {
            const ImVec2& fMin = rects.front().first;
            const ImVec2& fMax = rects.front().second;
            d->AddRectFilled(ImVec2(fMin.x - pad, fMin.y - pad),
                             ImVec2(fMax.x,       fMin.y), col);
        }

        // Borde inferior del bloque completo (debajo del ultimo rect).
        {
            const ImVec2& lMin = rects.back().first;
            const ImVec2& lMax = rects.back().second;
            d->AddRectFilled(ImVec2(lMin.x - pad, lMax.y),
                             ImVec2(lMax.x,       lMax.y + pad), col);
        }
    }
}


// Panel acrilico: el vidrio lo compone el BlurHelper en el backbuffer con el
// shader Glass (rounded-rect SDF + refraccion + luz de borde), igual que el
// menu. Aqui solo se registra el rect para el pase de blur y se pinta el
// scrim tenue + borde por encima. Sin blur disponible: tarjeta solida.
void AcrylicPanel(ImDrawList* d, const ImVec2& min, const ImVec2& max,
                  float rounding, float alpha, float sw, float sh,
                  float shadowStrength, float shadowSpread, bool drawBorder)
{
    if (alpha <= 0.01f)
        return;

    SoftShadow(d, min, max, rounding, shadowStrength * alpha, shadowSpread);

    // Modo Native: panel acrilico via BlurHelper (DX11).
    const bool haveGlass = blur::ready() && blur::srv();
    if (haveGlass)
        blur::addAcrylicRect(min.x, min.y, max.x, max.y, rounding, alpha);
    else
        d->AddRectFilled(min, max, IM_COL32(31, 31, 33, (int)(200.0f * alpha)), rounding);

    d->AddRectFilled(min, max, IM_COL32(16, 20, 28, (int)(66.0f * alpha)), rounding);
    if (drawBorder)
        d->AddRect(min, max, IM_COL32(255, 255, 255, (int)(22.0f * alpha)), rounding, 0, 1.0f);
}

static float EaseInExpo(float t)
{
    return (t <= 0.0f) ? 0.0f : powf(2.0f, 10.0f * (t - 1.0f));
}

static const char* labelEnd(const char* s)
{
    const char* h = strstr(s, "##");
    return h ? h : s + (int)strlen(s);
}

static ImU32 accentU32(float alpha)
{
    return ImGui::ColorConvertFloat4ToU32(
        ImVec4(theme::Accent.x, theme::Accent.y, theme::Accent.z, alpha));
}

// ============================ CCombo ============================

bool CCombo(const char* label, int* current_item, const std::vector<std::string>& items)
{
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems)
        return false;

    ImGuiContext& g = *GImGui;
    const ImGuiStyle& style = g.Style;
    const ImGuiID id = window->GetID(label);

    const float width = ImGui::CalcItemWidth();
    const float height = ImGui::GetFrameHeight();
    const ImVec2 pos = window->DC.CursorPos;
    const ImRect bb(pos, ImVec2(pos.x + width, pos.y + height));

    ImGui::ItemSize(bb, style.FramePadding.y);
    if (!ImGui::ItemAdd(bb, id))
        return false;

    bool hovered = false;
    bool held = false;
    bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);

    const ImGuiID popup_id = ImHashStr("##CComboPopup", 0, id);
    ImGuiStorage* storage = ImGui::GetStateStorage();
    const ImGuiID prevKey = ImHashStr("##CComboPrev", 0, id);
    const ImGuiID closeKey = ImHashStr("##CComboClosing", 0, id);

    bool openPrev = storage->GetInt(prevKey, 0) != 0;
    bool pendingClose = storage->GetInt(closeKey, 0) != 0;

    if (pressed)
    {
        if (pendingClose)
        {
            pendingClose = false;
        }
        else if (openPrev || ImGui::IsPopupOpen(popup_id, ImGuiPopupFlags_None))
        {
            if (ImGui::IsPopupOpen(popup_id, ImGuiPopupFlags_None))
                ImGui::ClosePopupsOverWindow(window->RootWindow, false);
            pendingClose = false;
        }
        else
        {
            ImGui::OpenPopupEx(popup_id, ImGuiPopupFlags_None);
        }
    }

    bool openNow = ImGui::IsPopupOpen(popup_id, ImGuiPopupFlags_None);
    if (!openNow)
        pendingClose = false;

    float anim_progress = storage->GetFloat(id, 0.0f);
    const float anim_speed = 5.0f * g.IO.DeltaTime;
    if (openNow && !pendingClose)
        anim_progress = ImMin(anim_progress + anim_speed, 1.0f);
    else
        anim_progress = ImMax(anim_progress - anim_speed, 0.0f);
    storage->SetFloat(id, anim_progress);
    storage->SetInt(closeKey, pendingClose ? 1 : 0);
    storage->SetInt(prevKey, openNow ? 1 : 0);

    ImDrawList* draw_list = window->DrawList;

    // WinUI: relleno subtle (blanco 6%), hover blanco 10%.
    ImU32 bg_color = ImGui::GetColorU32(hovered ? ImVec4(1.00f, 1.00f, 1.00f, 0.105f)
                                                : ImVec4(1.00f, 1.00f, 1.00f, 0.061f));
    ImU32 border_color = openNow ? accentU32(0.90f)
                                 : ImGui::GetColorU32(ImVec4(1.00f, 1.00f, 1.00f, 0.12f));
    ImU32 text_color = ImGui::GetColorU32(ImVec4(0.953f, 0.953f, 0.961f, 1.00f));
    ImU32 arrow_color = ImGui::GetColorU32(ImVec4(1.00f, 1.00f, 1.00f, 0.60f));

    const float rounding = 4.0f;

    draw_list->AddRectFilled(bb.Min, bb.Max, bg_color, rounding);
    draw_list->AddRect(bb.Min, bb.Max, border_color, rounding, 0, openNow ? 1.5f : 1.0f);

    const char* item_text =
        (*current_item >= 0 && *current_item < (int)items.size()) ? items[*current_item].c_str() : "";
    ImVec2 text_size = ImGui::CalcTextSize(item_text);
    float text_y_pos = bb.Min.y + std::floor((height - text_size.y) * 0.5f);
    ImVec2 text_pos = ImVec2(bb.Min.x + style.FramePadding.x, text_y_pos);
    draw_list->AddText(g.Font, g.FontSize, text_pos, text_color, item_text, nullptr, 0.0f, nullptr);

    ImVec2 arrow_center = ImVec2(bb.Max.x - 14.0f, bb.Min.y + std::floor(height * 0.5f));
    const ImVec2 arrow_pts[3] = {
        ImVec2(arrow_center.x - 4.0f, arrow_center.y - 2.0f),
        ImVec2(arrow_center.x, arrow_center.y + 2.0f),
        ImVec2(arrow_center.x + 4.0f, arrow_center.y - 2.0f),
    };
    draw_list->AddPolyline(arrow_pts, 3, arrow_color, 0, 1.5f);

    if (label && *label)
    {
        const char* end = labelEnd(label);
        if (end > label)
        {
            ImVec2 label_size = ImGui::CalcTextSize(label, end);
            float label_y_pos = bb.Min.y + std::floor((height - label_size.y) * 0.5f);
            draw_list->AddText(ImVec2(bb.Max.x + style.ItemInnerSpacing.x, label_y_pos),
                               ImGui::GetColorU32(ImGuiCol_Text), label, end);
        }
    }

    bool value_changed = false;

    if (openNow)
    {
        float eased_progress = pendingClose ? EaseInExpo(anim_progress)
                                            : EaseOutExpo(anim_progress);

        const float item_height = 28.0f;
        const float max_popup_height =
            ImMin((float)items.size() * item_height + style.WindowPadding.y * 2.0f, 200.0f);
        const float current_popup_height = ImMax(max_popup_height * eased_progress, 4.0f);
        const float current_alpha = ImMin(eased_progress * 1.2f, 1.0f);

        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4.0f, 4.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 8.0f);
        ImGui::PushStyleColor(ImGuiCol_PopupBg,
                              ImVec4(0.169f, 0.169f, 0.176f, current_alpha * 0.98f));
        ImGui::PushStyleColor(ImGuiCol_Border,
                              ImVec4(theme::Accent.x, theme::Accent.y, theme::Accent.z,
                                     current_alpha * 0.45f));

        ImGui::SetNextWindowPos(ImVec2(bb.Min.x, bb.Max.y + 4.0f));
        ImGui::SetNextWindowSize(ImVec2(width, current_popup_height));

        ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                 ImGuiWindowFlags_NoScrollbar;

        if (ImGui::BeginPopupEx(popup_id, flags))
        {
            for (int i = 0; i < (int)items.size(); i++)
            {
                ImGui::PushID(i);
                bool is_selected = (*current_item == i);

                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                ImGui::PushStyleColor(ImGuiCol_Header,
                                      ImVec4(theme::Accent.x, theme::Accent.y, theme::Accent.z,
                                             current_alpha * 0.22f));
                ImGui::PushStyleColor(ImGuiCol_HeaderHovered,
                                      ImVec4(1.0f, 1.0f, 1.0f, current_alpha * 0.08f));
                ImGui::PushStyleColor(ImGuiCol_HeaderActive,
                                      ImVec4(theme::Accent.x, theme::Accent.y, theme::Accent.z,
                                             current_alpha * 0.34f));

                ImVec2 item_top = ImGui::GetCursorScreenPos();
                if (ImGui::Selectable("##item", is_selected, 0, ImVec2(0, item_height)))
                {
                    *current_item = i;
                    value_changed = true;
                    pendingClose = true;
                }

                // Texto via drawlist: no se toca el cursor del layout
                // (SetCursorPos con posiciones post-item dispara el check
                // de boundaries de ImGui 1.92).
                ImVec2 item_text_size = ImGui::CalcTextSize(items[i].c_str());
                ImGui::GetWindowDrawList()->AddText(
                    ImVec2(item_top.x + style.FramePadding.x,
                           item_top.y + std::floor((item_height - item_text_size.y) * 0.5f)),
                    ImGui::GetColorU32(ImGuiCol_Text), items[i].c_str());

                ImGui::PopStyleColor(3);
                ImGui::PopStyleVar();

                if (is_selected)
                    ImGui::SetItemDefaultFocus();
                ImGui::PopID();
            }

            if (pendingClose && anim_progress <= 0.001f)
            {
                ImGui::CloseCurrentPopup();
                pendingClose = false;
                anim_progress = 0.0f;
                storage->SetFloat(id, 0.0f);
            }

            ImGui::EndPopup();
        }
        else
        {
            pendingClose = false;
        }

        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(3);
    }

    storage->SetInt(closeKey, pendingClose ? 1 : 0);
    storage->SetInt(prevKey, ImGui::IsPopupOpen(popup_id, ImGuiPopupFlags_None) ? 1 : 0);

    return value_changed;
}

bool CCombo(const char* label, int* current_item, const char* const items[], int count)
{
    std::vector<std::string> tmp;
    tmp.reserve((size_t)count);
    for (int i = 0; i < count; ++i)
        tmp.emplace_back(items[i]);
    return CCombo(label, current_item, tmp);
}

// ============================ CSlider (WinUI) ============================

// Slider WinUI: usa el slider nativo de ImGui (el valor se dibuja DENTRO de la
// pista, asi nunca se pisa con la etiqueta y el arrastre siempre responde) y
// dibuja la etiqueta a la derecha, clipeada al borde de la ventana.
static bool SliderWinUI(const char* label, float* v, float v_min, float v_max,
                        const char* format, bool is_int)
{
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems || !v)
        return false;

    const ImGuiStyle& style = ImGui::GetStyle();

    ImGui::PushID(label);

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 4.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(1.00f, 1.00f, 1.00f, 0.07f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(1.00f, 1.00f, 1.00f, 0.11f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(1.00f, 1.00f, 1.00f, 0.14f));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, theme::Accent);
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, theme::Accent);
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.00f, 1.00f, 1.00f, 0.10f));

    ImGui::SetNextItemWidth(ImGui::CalcItemWidth());

    bool changed = false;
    if (is_int)
    {
        int iv = (int)(*v + (*v >= 0.0f ? 0.5f : -0.5f));
        // SliderInt solo acepta formato de enteros.
        const char* fmt = (format && strchr(format, 'd')) ? format : "%d";
        if (ImGui::SliderInt("##v", &iv, (int)v_min, (int)v_max, fmt))
        {
            *v = (float)iv;
            changed = true;
        }
    }
    else
    {
        changed = ImGui::SliderFloat("##v", v, v_min, v_max, format ? format : "%.2f",
                                     ImGuiSliderFlags_AlwaysClamp);
    }

    // Etiqueta a la derecha del control (nunca entra en la pista).
    {
        const char* end = labelEnd(label);
        if (end > label && !window->SkipItems)
        {
            const ImVec2 mn = ImGui::GetItemRectMin();
            const ImVec2 mx = ImGui::GetItemRectMax();
            const float lx = mx.x + style.ItemInnerSpacing.x;
            const ImVec2 sz = ImGui::CalcTextSize(label, end);
            ImDrawList* dl = window->DrawList;
            dl->PushClipRect(ImVec2(lx, mn.y), ImVec2(window->WorkRect.Max.x, mx.y), true);
            dl->AddText(ImVec2(lx, mn.y + (mx.y - mn.y - sz.y) * 0.5f),
                        ImGui::GetColorU32(ImGuiCol_Text), label, end);
            dl->PopClipRect();
        }
    }

    ImGui::PopStyleColor(6);
    ImGui::PopStyleVar(3);
    ImGui::PopID();
    return changed;
}

bool Checkbox(const char* label, bool* v)
{
    return ImGui::Checkbox(label, v);
}

bool InputText(const char* label, char* buf, size_t size)
{
    return ImGui::InputText(label, buf, size);
}

bool ColorEdit3(const char* label, float* col3, ImGuiColorEditFlags flags)
{
    return ImGui::ColorEdit3(label, col3, flags);
}

bool ColorEdit4(const char* label, float* col4, ImGuiColorEditFlags flags)
{
    return ImGui::ColorEdit4(label, col4, flags);
}

bool CSlider(const char* label, float* v, float v_min, float v_max, const char* format)
{
    return SliderWinUI(label, v, v_min, v_max, format, false);
}

bool CSlider(const char* label, int* v, int v_min, int v_max, const char* format)
{
    float fv = (float)*v;
    if (!SliderWinUI(label, &fv, (float)v_min, (float)v_max, format, true))
        return false;
    int iv = (int)(fv >= 0.0f ? fv + 0.5f : fv - 0.5f);
    if (iv != *v)
    {
        *v = iv;
        return true;
    }
    return false;
}

}
