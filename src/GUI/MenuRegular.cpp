// Menu "Regular": el unico estilo de GUI del cliente.
//
// Heredado del ClickGUI regular del cliente LEGACY (header con logo + tabs
// superiores, chips de filtro, buscador y grilla de tarjetas con icono, gear y
// switch) y adaptado al ModuleManager actual. Todo el dibujo es a mano sobre
// el draw list de la ventana; ImGui solo aporta hit-testing (InvisibleButton)
// para que el look no dependa de los widgets por defecto.

#include "Menu.hpp"

#include "Config/Config.hpp"
#include "Framework/Math.hpp"
#include "GUI/Theme.hpp"
#include "GUI/Widgets.hpp"
#include "Modules/ModuleManager.hpp"
#include "Render/ResourceSprites.hpp"
#include "Scripting/Scripting.hpp"
#include "SDK/Core/Game.hpp"
#include "resource.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace mc::menu {

namespace {

// ---------------------------------------------------------------- estado ----

int g_tab = 0; // 0 = Modules, 1 = Configs, 2 = Info
char g_search[64] = "";
Module* g_settingsPage = nullptr; // modulo abierto en la pagina de ajustes
Module* g_pageShown = nullptr;    // ultimo dibujado (anima la salida)
float g_pageAnim = 0.0f;
float g_contentAnim = 1.0f; // 0..1, reinicia al cambiar tab/filtro (stagger)

ImVec2 g_menuMin(0, 0);
ImVec2 g_menuMax(0, 0);
float g_glassRounding = 14.0f;

// Categorias que pueden aparecer como chip (Combat no tiene modulos).
const Category kFilterCats[] = {Category::Movement, Category::Visuals, Category::Misc,
                               Category::Scripting, Category::Interface};
constexpr int kFilterCatCount = 5;

struct CardAnim
{
    float hover = 0.0f;
    float sw = 0.0f;
    float gear = 0.0f;
    float xClose = 0.0f;
};
std::map<const Module*, CardAnim> g_anims;

// ----------------------------------------------------------------- utils ----

float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

float approach(float cur, float target, float speed, float dt)
{
    return cur + (target - cur) * clamp01(speed * dt);
}

ImU32 accent(float a)
{
    return ImGui::ColorConvertFloat4ToU32(ImVec4(theme::Accent.x, theme::Accent.y, theme::Accent.z, a));
}

// Gradiente del acento (rojo Kitty -> rosa) en t = 0..1.
ImU32 accentGrad(float t, float a)
{
    t = clamp01(t);
    const ImVec4& c0 = theme::Accent;
    const ImVec4& c1 = theme::Accent2;
    return ImGui::ColorConvertFloat4ToU32(
        ImVec4(c0.x + (c1.x - c0.x) * t, c0.y + (c1.y - c0.y) * t, c0.z + (c1.z - c0.z) * t, a));
}

ImU32 lerpCol(ImU32 a, ImU32 b, float t)
{
    t = clamp01(t);
    ImVec4 ca = ImGui::ColorConvertU32ToFloat4(a);
    ImVec4 cb = ImGui::ColorConvertU32ToFloat4(b);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(ca.x + (cb.x - ca.x) * t,
                                                 ca.y + (cb.y - ca.y) * t,
                                                 ca.z + (cb.z - ca.z) * t,
                                                 ca.w + (cb.w - ca.w) * t));
}

const char* keyName(int key)
{
    static char buf[16];
    if (key <= 0)
        return "NONE";
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9'))
    {
        buf[0] = (char)key;
        buf[1] = 0;
        return buf;
    }
    snprintf(buf, sizeof(buf), "VK_%02X", key);
    return buf;
}

bool containsCI(const std::string& hay, const char* needle)
{
    const size_t nl = strlen(needle);
    if (nl == 0)
        return true;
    if (hay.size() < nl)
        return false;
    for (size_t i = 0; i + nl <= hay.size(); ++i)
    {
        size_t j = 0;
        while (j < nl &&
               std::tolower((unsigned char)hay[i + j]) == std::tolower((unsigned char)needle[j]))
            ++j;
        if (j == nl)
            return true;
    }
    return false;
}

int iconFor(const Module* m)
{
    const std::string& n = m->name();
    if (n == "ArrayList") return IDR_UI_ICON_ARRAYLIST;
    if (n == "AutoSprint") return IDR_UI_ICON_AUTOSPRINT;
    if (n == "Keystrokes") return IDR_UI_ICON_KEYSTROKES;
    if (n == "UnlockFPS") return IDR_UI_ICON_UNLOCKFPS;
    if (n == "MotionBlur") return IDR_UI_ICON_MOTIONBLUR;
    if (n == "NoHurtCam") return IDR_UI_ICON_NOHURTCAM;
    if (n == "Watermark") return IDR_UI_ICON_WATERMARK;
    if (n == "SessionStats" || n == "PlayerList") return IDR_UI_ICON_RENDERINFO;
    if (n == "Interface") return IDR_UI_ICON_GEAR;
    switch (m->category())
    {
    case Category::Visuals:
        return IDR_UI_ICON_VISUALS;
    default:
        return IDR_UI_ICON_MISC;
    }
}

// Icono PNG ya cargado, o el glifo de respaldo (inicial) si falta el asset.
void drawIcon(ImDrawList* d, int resId, const char* fallback, ImVec2 c, float box, float alpha, ImU32 tint)
{
    void* srv = resources::srv(resId);
    int w = 0, h = 0;
    if (srv)
        resources::dims(resId, &w, &h);

    if (srv && w > 0 && h > 0)
    {
        float fw = box, fh = box;
        const float ar = (float)w / (float)h;
        if (ar > 1.0f)
            fh = box / ar;
        else
            fw = box * ar;
        d->AddImage(ImTextureRef(srv), ImVec2(c.x - fw * 0.5f, c.y - fh * 0.5f),
                    ImVec2(c.x + fw * 0.5f, c.y + fh * 0.5f), ImVec2(0, 0), ImVec2(1, 1), tint);
        return;
    }

    if (!fallback || !fallback[0])
        return;

    char g0[2] = {fallback[0], 0};
    ImFont* font = ImGui::GetIO().Fonts->Fonts[0];
    const float size = box * 0.82f;
    ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0.0f, g0);
    ImU32 col = (tint & 0x00FFFFFF) | ((ImU32)(alpha * 200.0f) << 24);
    d->AddText(font, size, ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), col, g0);
}

// ------------------------------------------------------------- superficies ----

void switchControl(ImDrawList* d, ImVec2 mn, float prog, float alpha)
{
    const float w = 46.0f, h = 24.0f;
    ImVec2 mx(mn.x + w, mn.y + h);
    // Todo el control respeta el alpha de la tarjeta (antes la bolita quedaba
    // opaca mientras el fondo se desvanecia y se veia como un globo raro).
    const int ia = (int)(255.0f * alpha);
    const ImU32 trackOff = IM_COL32(255, 255, 255, (int)(30.0f * alpha));
    // Pastilla en UNA sola forma redondeada. Antes se armaba con dos
    // semicirculos + rectangulo y el antialias de las uniones dejaba una linea
    // vertical de 1px en cada extremo del tramo central.
    const ImU32 track = lerpCol(trackOff, accentGrad(0.5f, 0.95f * alpha), prog);
    d->AddRectFilled(mn, mx, track, h * 0.5f);
    d->AddRect(mn, mx, IM_COL32(255, 255, 255, (int)(22.0f * alpha)), h * 0.5f, 0, 1.0f);

    const float pad = 2.5f;
    const float kr = (h - pad * 2.0f) * 0.5f;
    const float kx = mn.x + pad + kr + prog * (w - pad * 2.0f - kr * 2.0f);
    const ImU32 knob = lerpCol(IM_COL32(226, 230, 236, ia), IM_COL32(255, 255, 255, ia), prog);
    d->AddCircleFilled(ImVec2(kx, mn.y + h * 0.5f), kr, knob, 16);
}

// ----------------------------------------------------------------- header ----

void drawHeader(ImDrawList* d, const ImVec2& mn, const ImVec2& mx, float alpha, float dt)
{
    const float headerH = 74.0f;
    const ImVec2 hMin = mn;
    const ImVec2 hMax(mx.x, mn.y + headerH);

    // Logos del cliente: "Amatayakul | Kitty" en fila, igual que el splash.
    // El logo de Kitty solo aparece con el preset "Kitty and Amatayakul" (el
    // unico con gradiente: Accent != Accent2); en temas planos queda solo
    // Amatayakul. Se usa Kitty-logo2.png, recortado para este header.
    {
        const bool kittyTheme = theme::Accent2.x != theme::Accent.x ||
                                theme::Accent2.y != theme::Accent.y ||
                                theme::Accent2.z != theme::Accent.z;
        void* srvA = resources::srv(IDR_UI_AMAT_LOGO);
        void* srvK = kittyTheme ? resources::srv(IDR_UI_KITTY_LOGO_HEAD) : nullptr;
        int aw = 0, ah = 0, kw = 0, kh = 0;
        if (srvA)
            resources::dims(IDR_UI_AMAT_LOGO, &aw, &ah);
        if (srvK)
            resources::dims(IDR_UI_KITTY_LOGO_HEAD, &kw, &kh);

        // Alineacion optica: se iguala la altura de mayusculas (no la del PNG,
        // que trae margenes y colas distintos) y se comparte la linea base.
        // Amatayakul-logo.png: 1024x273, mayusculas 0.707h, baseline 0.751h.
        // Kitty-logo2.png:      503x227, mayusculas 0.749h, baseline 0.828h.
        const float capH = 26.0f;
        const float hA = capH / 0.707f;
        const float hK = capH / 0.749f;
        const float baseY = hMin.y + 47.0f;
        const float yA = baseY - hA * 0.751f;
        const float yK = baseY - hK * 0.828f;

        const float wA = (srvA && ah > 0) ? hA * (float)aw / (float)ah : 0.0f;
        const float wK = (srvK && kh > 0) ? hK * (float)kw / (float)kh : 0.0f;
        const float gap = 15.0f;
        const float divW = 1.5f;
        const int tint = (int)(240.0f * alpha);

        float x = hMin.x + 24.0f;

        if (wA > 0.0f)
        {
            d->AddImage(ImTextureRef(srvA), ImVec2(x, yA), ImVec2(x + wA, yA + hA), ImVec2(0, 0),
                        ImVec2(1, 1), IM_COL32(255, 255, 255, tint));
            x += wA;

            if (wK > 0.0f)
            {
                x += gap;
                d->AddRectFilled(ImVec2(x, baseY - capH * 0.96f), ImVec2(x + divW, baseY + 1.0f),
                                 IM_COL32(255, 255, 255, (int)(95.0f * alpha)), divW * 0.5f);
                x += divW + gap;
            }
        }

        if (wK > 0.0f)
        {
            d->AddImage(ImTextureRef(srvK), ImVec2(x, yK), ImVec2(x + wK, yK + hK), ImVec2(0, 0),
                        ImVec2(1, 1), IM_COL32(255, 255, 255, tint));
        }
        else if (wA <= 0.0f)
        {
            ImFont* font = ImGui::GetIO().Fonts->Fonts[0];
            const float size = ImGui::GetFontSize() * 1.22f;
            d->AddText(font, size, ImVec2(hMin.x + 24.0f, hMin.y + (headerH - size) * 0.5f),
                       accentGrad(0.0f, alpha), "AMATAYAKUL | KITTY");
        }
    }

    // Tabs superiores centrados.
    static const char* kTabs[] = {"Modules", "Configs", "Info"};
    const float tabH = 40.0f;

    float widths[3] = {0, 0, 0};
    float total = 0.0f;
    for (int i = 0; i < 3; ++i)
    {
        widths[i] = ImGui::CalcTextSize(kTabs[i]).x + 44.0f;
        total += widths[i] + (i ? 8.0f : 0.0f);
    }

    float x = hMin.x + (mx.x - hMin.x) * 0.5f - total * 0.5f;
    const float tabY = hMin.y + (headerH - tabH) * 0.5f;

    for (int i = 0; i < 3; ++i)
    {
        ImVec2 tMin(x, tabY);
        ImVec2 tMax(x + widths[i], tabY + tabH);
        ImGui::SetCursorScreenPos(tMin);
        ImGui::InvisibleButton(("##tab" + std::to_string(i)).c_str(), ImVec2(widths[i], tabH));
        const bool hov = ImGui::IsItemHovered();
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && g_tab != i)
        {
            g_tab = i;
            g_contentAnim = 0.0f;
            g_search[0] = '\0';
            g_settingsPage = nullptr;
        }

        static float hoverA[3] = {};
        hoverA[i] = approach(hoverA[i], hov && g_tab != i ? 1.0f : 0.0f, 14.0f, dt);

        const bool active = (g_tab == i);
        if (active)
        {
            d->AddRectFilled(tMin, tMax, accent(0.14f * alpha), 9.0f);
            d->AddRect(tMin, tMax, accent(0.26f * alpha), 9.0f, 0, 1.0f);
        }
        else if (hoverA[i] > 0.01f)
        {
            d->AddRectFilled(tMin, tMax, IM_COL32(255, 255, 255, (int)(16.0f * hoverA[i] * alpha)),
                             9.0f);
        }

        ImVec2 ts = ImGui::CalcTextSize(kTabs[i]);
        const ImU32 tcol = active ? accentGrad((float)i * 0.5f, alpha)
                                  : IM_COL32(198, 203, 212, (int)(alpha * (170.0f + 40.0f * hoverA[i])));
        d->AddText(ImVec2(tMin.x + (widths[i] - ts.x) * 0.5f, tMin.y + (tabH - ts.y) * 0.5f),
                   tcol, kTabs[i]);

        x += widths[i] + 8.0f;
    }

    // Separador bajo el header.
    d->AddLine(ImVec2(mn.x, hMax.y), ImVec2(mx.x, hMax.y),
               IM_COL32(255, 255, 255, (int)(22.0f * alpha)), 1.0f);

    // Boton HUD: abre/cierra el editor de HUD (mover y escalar modulos).
    {
        const float bw = 68.0f, bh = 32.0f;
        ImVec2 bMin(mx.x - bw - 62.0f, mn.y + (headerH - bh) * 0.5f);
        ImGui::SetCursorScreenPos(bMin);
        ImGui::InvisibleButton("##hud_edit", ImVec2(bw, bh));
        const bool hov = ImGui::IsItemHovered();
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
            setHudEditing(!hudEditing());

        static float hudHov = 0.0f;
        hudHov = approach(hudHov, hov ? 1.0f : 0.0f, 16.0f, dt);
        const bool on = hudEditing();
        ImVec2 bMax(bMin.x + bw, bMin.y + bh);
        const ImU32 bg = on ? accent(0.88f * alpha)
                            : IM_COL32(255, 255, 255,
                                       (int)((12.0f + 10.0f * hudHov) * alpha));
        d->AddRectFilled(bMin, bMax, bg, 8.0f);

        ImVec2 ts = ImGui::CalcTextSize("HUD");
        d->AddText(ImVec2(bMin.x + (bw - ts.x) * 0.5f, bMin.y + (bh - ts.y) * 0.5f),
                   on ? IM_COL32(14, 15, 19, (int)(255.0f * alpha))
                      : IM_COL32(212, 217, 226, (int)((200.0f + 40.0f * hudHov) * alpha)),
                   "HUD");
    }

    // Cerrar (X animada).
    {
        const float bs = 32.0f;
        ImVec2 bMin(mx.x - bs - 20.0f, mn.y + (headerH - bs) * 0.5f);
        ImGui::SetCursorScreenPos(bMin);
        ImGui::InvisibleButton("##close_menu", ImVec2(bs, bs));
        const bool hov = ImGui::IsItemHovered();
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
            requestClose();

        CardAnim& a = g_anims[nullptr];
        a.xClose = approach(a.xClose, hov ? 1.0f : 0.0f, 16.0f, dt);
        if (hov)
            d->AddRectFilled(bMin, ImVec2(bMin.x + bs, bMin.y + bs),
                             IM_COL32(255, 255, 255, (int)(18.0f * alpha)), 7.0f);

        const ImVec2 c(bMin.x + bs * 0.5f, bMin.y + bs * 0.5f);
        const float r = 6.0f + 0.7f * a.xClose;
        const float ang = 0.7853981f + a.xClose * 0.7853981f;
        const float ca = cosf(ang), sa = sinf(ang);
        const ImU32 col = a.xClose > 0.01f ? accent(alpha) : IM_COL32(190, 196, 206, (int)(210.0f * alpha));
        auto rot = [&](float px, float py) { return ImVec2(c.x + px * ca - py * sa, c.y + px * sa + py * ca); };
        d->AddLine(rot(-r, -r), rot(r, r), col, 1.6f);
        d->AddLine(rot(-r, r), rot(r, -r), col, 1.6f);
    }
}

// ------------------------------------------------------------- tarjetas ----

// Tarjeta rectangular: icono centrado, nombre debajo, switch abajo y el gear
// de ajustes en la esquina superior derecha. Todo el cuerpo togglea.
void drawCard(ImDrawList* d, Module* m, ImVec2 pos, float cardW, float cardH, float alpha, float dt)
{
    ModuleManager& mgr = ModuleManager::get();
    CardAnim& a = g_anims[m];

    const bool on = m->enabled();
    const bool hasSet = m->hasSettings();

    ImGui::SetCursorScreenPos(pos);
    ImGui::PushID(m);
    ImGui::InvisibleButton("##card", ImVec2(cardW, cardH));
    const bool hov = ImGui::IsItemHovered();
    const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
    const bool rightClicked = ImGui::IsItemClicked(ImGuiMouseButton_Right);

    // Zonas: gear (esquina superior derecha) y switch (franja inferior).
    const ImVec2 mp(ImGui::GetIO().MousePos.x - pos.x, ImGui::GetIO().MousePos.y - pos.y);
    // Gear: zona de click amplia y siempre activa (tambien en modulos sin
    // ajustes, que muestran su ficha con el aviso correspondiente).
    const float gearS = 56.0f;
    const bool gearHover = hov && mp.x > cardW - gearS && mp.y < gearS;
    const bool swHover = hov && mp.y > cardH - 42.0f;

    if (hov)
    {
        char tip[320];
        snprintf(tip, sizeof(tip), "%s", m->description().c_str());
        ImGui::SetTooltip("%s", tip);
    }

    if (clicked)
    {
        if (gearHover)
        {
            g_settingsPage = (g_settingsPage == m) ? nullptr : m;
            g_contentAnim = 1.0f;
        }
        else
        {
            m->setEnabled(!on);
        }
    }
    if (rightClicked)
    {
        if (mgr.binding() == m)
            mgr.setBinding(nullptr);
        else
            mgr.setBinding(m);
    }

    a.hover = approach(a.hover, hov ? 1.0f : 0.0f, 16.0f, dt);
    a.sw = approach(a.sw, on ? 1.0f : 0.0f, 15.0f, dt);
    a.gear = approach(a.gear, gearHover ? 1.0f : 0.0f, 16.0f, dt);

    const float lift = a.hover * 3.0f;
    ImVec2 mn(pos.x, pos.y - lift);
    ImVec2 mx(pos.x + cardW, pos.y + cardH - lift);

    // Fondo: rectangulo oscuro; encendida se tine de acento.
    ImU32 bgOff = IM_COL32(16, 17, 22, (int)(150.0f * alpha));
    ImU32 bgHover = IM_COL32(25, 27, 34, (int)(172.0f * alpha));
    ImU32 bg = lerpCol(bgOff, bgHover, a.hover);
    if (a.sw > 0.01f)
        bg = lerpCol(bg, accent(0.16f * alpha), a.sw * 0.7f);

    const float rnd = 8.0f;
    if (a.hover > 0.01f)
        widgets::SoftShadow(d, mn, mx, rnd, 18.0f * a.hover * alpha, 14.0f);

    d->AddRectFilled(mn, mx, bg, rnd);

    // Borde: acento al hover / activo, hairline si no.
    ImU32 border = IM_COL32(255, 255, 255, (int)(26.0f * alpha));
    if (a.sw > 0.01f)
        border = lerpCol(border, accent(0.45f * alpha), a.sw);
    if (a.hover > 0.01f)
        border = lerpCol(border, accent(0.65f * alpha), a.hover);
    d->AddRect(mn, mx, border, rnd, 0, 1.0f);

    // Icono centrado.
    const ImVec2 iconC(mn.x + cardW * 0.5f, mn.y + 58.0f);
    d->AddCircleFilled(iconC, 38.0f, IM_COL32(255, 255, 255, (int)(10.0f * alpha)), 48);
    if (a.sw > 0.01f)
        d->AddCircleFilled(iconC, 38.0f, accent(0.10f * a.sw * alpha), 48);
    drawIcon(d, iconFor(m), m->name().c_str(), iconC, 40.0f, alpha,
             on ? IM_COL32(255, 255, 255, (int)(250.0f * alpha))
                : IM_COL32(222, 226, 234, (int)(175.0f * alpha)));

    // Nombre centrado.
    {
        ImFont* font = ImGui::GetFont();
        const float fs = 17.0f;
        ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, m->name().c_str());
        d->PushClipRect(ImVec2(mn.x + 8.0f, mn.y + 104.0f),
                        ImVec2(mx.x - 8.0f, mn.y + 130.0f), true);
        d->AddText(font, fs, ImVec2(mn.x + (cardW - ts.x) * 0.5f, mn.y + 106.0f),
                   on ? accent(alpha) : IM_COL32(236, 239, 245, (int)(240.0f * alpha)),
                   m->name().c_str());
        d->PopClipRect();
    }

    // Gear de ajustes (esquina superior derecha).
    {
        const ImVec2 gc(mx.x - 28.0f, mn.y + 28.0f);
        if (a.gear > 0.01f)
            d->AddCircleFilled(gc, 20.0f, IM_COL32(255, 255, 255, (int)(20.0f * a.gear * alpha)),
                               28);
        drawIcon(d, IDR_UI_ICON_GEAR, "S", gc, 22.0f, alpha,
                 a.gear > 0.01f ? accent(alpha)
                                : IM_COL32(176, 184, 198, (int)((hasSet ? 215.0f : 140.0f) * alpha)));
    }

    // Switch centrado abajo.
    switchControl(d, ImVec2(mn.x + (cardW - 46.0f) * 0.5f, mx.y - 44.0f), a.sw, alpha);

    // Keybind: solo si hay tecla asignada (o si se esta capturando), sin "NONE".
    {
        const bool binding = (mgr.binding() == m);
        if (binding || m->keybind() > 0)
            d->AddText(ImVec2(mn.x + 12.0f, mn.y + 10.0f),
                       binding ? IM_COL32(255, 210, 90, (int)(255.0f * alpha))
                               : IM_COL32(122, 130, 144, (int)(195.0f * alpha)),
                       binding ? "[ ... ]" : keyName(m->keybind()));
    }

    ImGui::PopID();
}

// ------------------------------------------------------- pagina de ajustes ----
//
// Como en el LEGACY: el gear de una tarjeta abre una PAGINA dedicada que
// reemplaza la grilla, con flecha de volver, titulo y los ajustes del modulo
// en una columna scrolleable. Nada de panel flotante encima de las tarjetas.

void drawSettingsPage(ImDrawList* d, const ImVec2& mn, const ImVec2& mx, float alpha, float dt)
{
    const bool open = (g_settingsPage != nullptr);
    if (open)
        g_pageShown = g_settingsPage;

    g_pageAnim = approach(g_pageAnim, open ? 1.0f : 0.0f, 18.0f, dt);

    if (!g_pageShown || g_pageAnim <= 0.01f)
    {
        if (!open)
        {
            g_pageShown = nullptr;
            g_pageAnim = 0.0f;
        }
        return;
    }

    Module* m = g_pageShown;
    const float ease = widgets::EaseOutExpo(g_pageAnim);
    const float a = alpha * ease;

    // Volver (flecha) + titulo.
    const float headH = 32.0f;
    {
        ImGui::SetCursorScreenPos(ImVec2(mn.x, mn.y - 2.0f));
        ImGui::InvisibleButton("##page_back", ImVec2(headH, headH));
        const bool hov = ImGui::IsItemHovered();
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
            g_settingsPage = nullptr;

        const ImVec2 c(mn.x + headH * 0.5f, mn.y - 2.0f + headH * 0.5f);
        if (hov)
            d->AddCircleFilled(c, headH * 0.5f, IM_COL32(255, 255, 255, (int)(20.0f * a)), 24);
        const ImU32 col = hov ? accent(a) : IM_COL32(214, 218, 226, (int)(235.0f * a));
        d->AddLine(ImVec2(c.x + 3.0f, c.y - 6.0f), ImVec2(c.x - 4.0f, c.y), col, 2.0f);
        d->AddLine(ImVec2(c.x - 4.0f, c.y), ImVec2(c.x + 3.0f, c.y + 6.0f), col, 2.0f);
    }

    {
        ImFont* font = ImGui::GetFont();
        const float fs = ImGui::GetFontSize() * 1.08f;
        ImVec2 tp(mn.x + headH + 8.0f, mn.y + 3.0f);
        d->AddText(font, fs, tp, accent(a), m->name().c_str());

        const char* hint = "SETTINGS";
        ImVec2 hs = ImGui::CalcTextSize(hint);
        d->AddText(ImVec2(mx.x - hs.x - 2.0f, mn.y + 6.0f),
                   IM_COL32(140, 147, 160, (int)(200.0f * a)), hint);
    }

    // ---- Hoja de ajustes: tarjeta redondeada con el contenido adentro ----
    // Rediseno: una sola "hoja" oscura con padding real, columna de controles
    // de ancho fijo y secciones separadas. Al usar los sliders nativos de ImGui
    // (valor dentro de la pista) ya no hay textos pisados ni zonas muertas.
    const float sheetTop = mn.y + headH + 16.0f;
    ImVec2 sMin(mn.x - 10.0f, sheetTop);
    ImVec2 sMax(mx.x + 10.0f, mx.y);
    if (sMax.y - sMin.y < 140.0f)
        return;

    widgets::SoftShadow(d, sMin, sMax, 12.0f, 26.0f * a, 18.0f);
    d->AddRectFilled(sMin, sMax, IM_COL32(17, 18, 23, (int)(168.0f * a)), 12.0f);
    d->AddRect(sMin, sMax, IM_COL32(255, 255, 255, (int)(26.0f * a)), 12.0f, 0, 1.0f);

    // Encabezado de la hoja (nombre + descripcion dentro del panel).
    ImGui::SetCursorScreenPos(ImVec2(sMin.x + 24.0f, sMin.y + 18.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10.0f, 12.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.953f, 0.953f, 0.961f, a));
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, ImVec4(0.614f, 0.614f, 0.627f, a));
    ImGui::PushStyleColor(ImGuiCol_Separator, ImVec4(1.0f, 1.0f, 1.0f, 0.10f * a));

    if (ImGui::BeginChild("##settings_body",
                          ImVec2((sMax.x - sMin.x) - 48.0f, (sMax.y - sMin.y) - 36.0f), false))
    {
        const float availW = ImGui::GetContentRegionAvail().x;

        if (!m->description().empty())
        {
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + availW - 6.0f);
            ImGui::TextDisabled("%s", m->description().c_str());
            ImGui::PopTextWrapPos();
        }

        ImGui::Dummy(ImVec2(1.0f, 2.0f));

        if (!m->hasSettings())
        {
            ImGui::Separator();
            ImGui::Spacing();
            ImGui::TextDisabled("This module has no settings.");
        }
        else
        {
            // Columna de controles: ancho fijo legible. La etiqueta va a la
            // derecha del control y el valor dentro de la pista, sin solapes.
            const float colW = (availW > 780.0f) ? 720.0f : (availW - 4.0f);
            ImGui::PushItemWidth(colW * 0.66f);
            m->drawSettings();
            ImGui::PopItemWidth();
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextDisabled("ESC or the arrow returns to the module list.");
    }
    ImGui::EndChild();

    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(2);
}

// ---------------------------------------------------------------- filtros ----

bool moduleMatches(Module* m)
{
    if (g_search[0] == '\0')
        return true;
    return containsCI(m->name(), g_search) || containsCI(m->description(), g_search);
}

void drawModulesTab(ImDrawList* d, const ImVec2& mn, const ImVec2& mx, float alpha, float dt)
{
    ModuleManager& mgr = ModuleManager::get();

    // Con una pagina de ajustes abierta, la grilla y el buscador desaparecen.
    const bool pageOpen = (g_settingsPage != nullptr) || g_pageAnim > 0.01f;

    if (pageOpen)
    {
        // ESC vuelve al listado (flanco propio: el menu no depende del teclado
        // de ImGui, que el juego puede consumir).
        static bool escWasDown = false;
        const bool escDown = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
        if (escDown && !escWasDown && g_settingsPage && !mgr.binding())
            g_settingsPage = nullptr;
        escWasDown = escDown;

        drawSettingsPage(d, mn, mx, alpha, dt);
        return;
    }

    // ---- Fila superior: titulo + buscador (sin chips de categoria: con pocos
    // modulos el listado completo es mas simple y directo). ----
    const float toolbarH = 46.0f;
    {
        ImFont* font = ImGui::GetFont();
        const float fs = ImGui::GetFontSize() * 1.18f;
        d->AddText(font, fs, ImVec2(mn.x + 2.0f, mn.y + (toolbarH - fs) * 0.5f),
                   IM_COL32(236, 239, 245, (int)(240.0f * alpha)), "Modules");
    }

    {
        const float sw = 300.0f;
        ImVec2 sMin(mx.x - sw, mn.y + 4.0f);
        ImGui::SetCursorScreenPos(sMin);
        ImGui::SetNextItemWidth(sw);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(14.0f, 8.0f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(1, 1, 1, 0.07f * alpha));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(1, 1, 1, 0.10f * alpha));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(1, 1, 1, 0.12f * alpha));
        if (ImGui::InputTextWithHint("##search", "Search modules...", g_search, sizeof(g_search)))
            g_contentAnim = 0.35f;
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar(2);
    }

    // ---- Grilla de tarjetas ------------------------------------------------
    std::vector<Module*> list;
    for (const auto& up : mgr.all())
    {
        Module* m = up.get();
        if (m && moduleMatches(m))
            list.push_back(m);
    }

    const float gridTop = mn.y + toolbarH + 12.0f;
    const float gap = 14.0f;
    const float cardH = 176.0f;
    const float gridW = mx.x - mn.x;

    // Ancho util de la grilla: el child reserva el ancho de la scrollbar, si no
    // la columna derecha queda tapada por ella y el borde de la tarjeta se corta.
    const float scrollW = ImGui::GetStyle().ScrollbarSize + 2.0f;
    const float innerW = gridW - scrollW;

    const int cols = innerW >= 800.0f ? 3 : (innerW >= 500.0f ? 2 : 1);
    const float cardW = (innerW - gap * (float)(cols - 1)) / (float)cols;

    // La grilla vive en un child scrolleable.
    ImGui::SetCursorScreenPos(ImVec2(mn.x, gridTop));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    if (ImGui::BeginChild("##grid", ImVec2(gridW, mx.y - gridTop), false,
                          ImGuiWindowFlags_NoBackground))
    {
        ImDrawList* gd = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetCursorScreenPos();

        if (list.empty())
        {
            gd->AddText(ImVec2(origin.x + 4.0f, origin.y + 6.0f),
                        IM_COL32(150, 157, 170, (int)(210.0f * alpha)), "No modules match");
        }

        for (size_t i = 0; i < list.size(); ++i)
        {
            const int col = (int)i % cols;
            const int row = (int)i / cols;

            // Entrada escalonada: cada tarjeta arranca un poco despues de la previa.
            const float delay = std::min(0.42f, (float)i * 0.035f);
            float p = clamp01((g_contentAnim - delay) / std::max(0.001f, 1.0f - delay));
            p = widgets::EaseOutExpo(p);
            const float slideY = (1.0f - p) * 14.0f;
            const float a = alpha * p;
            if (a <= 0.01f)
                continue;

            ImVec2 pos(origin.x + (cardW + gap) * (float)col,
                       origin.y + (cardH + gap) * (float)row + slideY);
            drawCard(gd, list[i], pos, cardW, cardH, a, dt);
        }

        // Padding inferior para que la ultima fila no quede pegada al borde.
        if (!list.empty())
        {
            const int rows = ((int)list.size() + cols - 1) / cols;
            ImGui::SetCursorScreenPos(
                ImVec2(origin.x, origin.y + (cardH + gap) * (float)rows + 2.0f));
            ImGui::Dummy(ImVec2(1.0f, 1.0f));
        }
        else
        {
            ImGui::Dummy(ImVec2(1.0f, 1.0f));
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
}

// ---------------------------------------------------------------- configs ----

void drawConfigsTab(ImDrawList* d, const ImVec2& mn, const ImVec2& mx, float alpha, float dt)
{
    (void)dt;
    static char newName[64] = "";
    static std::string selected;
    static std::string active; // ultimo preset cargado o creado
    static std::vector<std::string> presets;
    static ULONGLONG lastRefresh = 0;
    static ULONGLONG lastToast = 0;
    static char toast[160] = "";

    auto refresh = [&]() {
        presets = config::listPresets();
        lastRefresh = GetTickCount64();
        if (!selected.empty() &&
            std::find(presets.begin(), presets.end(), selected) == presets.end())
            selected.clear();
        if (!active.empty() && std::find(presets.begin(), presets.end(), active) == presets.end())
            active.clear();
    };
    if (presets.empty() || GetTickCount64() - lastRefresh > 1500)
        refresh();

    ImFont* font = ImGui::GetFont();
    const float fs = ImGui::GetFontSize();

    auto toastNow = [&](const char* msg) {
        snprintf(toast, sizeof(toast), "%s", msg);
        lastToast = GetTickCount64();
    };

    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);

    // ---- Barra superior: titulo + contador a la izquierda, creacion a la derecha.
    // Todo comparte la misma linea vertical para que no queden objetos "bailando".
    const float toolbarH = 46.0f;
    {
        const float titleFs = fs * 1.18f;
        d->AddText(font, titleFs, ImVec2(mn.x + 2.0f, mn.y + (toolbarH - titleFs) * 0.5f),
                   IM_COL32(236, 239, 245, (int)(240.0f * alpha)), "Configs");

        char count[32];
        snprintf(count, sizeof(count), "%d saved", (int)presets.size());
        const float subFs = fs * 0.92f;
        const ImVec2 tsz = font->CalcTextSizeA(titleFs, FLT_MAX, 0.0f, "Configs");
        d->AddText(font, subFs,
                   ImVec2(mn.x + 2.0f + tsz.x + 14.0f,
                          mn.y + (toolbarH - subFs) * 0.5f + 2.0f),
                   IM_COL32(150, 157, 170, (int)(200.0f * alpha)), count);
    }

    // Input + boton del mismo alto, alineados al borde derecho de la barra.
    {
        const float btnW = 96.0f;
        const float inputW = 300.0f;
        const float h = 36.0f;
        const float gap = 8.0f;

        ImGui::SetCursorScreenPos(ImVec2(mx.x - btnW - gap - inputW,
                                         mn.y + (toolbarH - h) * 0.5f));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(13.0f, (h - fs) * 0.5f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(1, 1, 1, 0.07f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(1, 1, 1, 0.10f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(1, 1, 1, 0.12f));
        ImGui::SetNextItemWidth(inputW);
        ImGui::InputTextWithHint("##cfg_name", "New config name...", newName, sizeof(newName));
        ImGui::PopStyleColor(3);

        ImGui::SameLine(0.0f, gap);
        ImGui::PushStyleColor(ImGuiCol_Button,
                              ImVec4(theme::Accent.x, theme::Accent.y, theme::Accent.z, 0.90f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                              ImVec4(theme::Accent.x, theme::Accent.y, theme::Accent.z, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, theme::AccentDeep);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        const bool canCreate = newName[0] != '\0';
        if (!canCreate)
            ImGui::BeginDisabled();
        if (ImGui::Button("Create", ImVec2(btnW, h)) && canCreate)
        {
            if (config::savePreset(newName))
            {
                snprintf(toast, sizeof(toast), "Created: %s", newName);
                lastToast = GetTickCount64();
                selected = newName;
                active = newName;
                newName[0] = '\0';
                refresh();
            }
        }
        if (!canCreate)
            ImGui::EndDisabled();
        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar();
    }

    // ---- Dos paneles alineados: lista a la izquierda, acciones a la derecha ----
    const float top = mn.y + toolbarH + 12.0f;
    const float contentH = mx.y - top;
    if (contentH < 160.0f)
    {
        ImGui::PopStyleVar(2);
        return;
    }

    const float totalW = mx.x - mn.x;
    const float gap = 16.0f;
    const float minRight = 320.0f;
    float leftW = totalW * 0.56f;
    if (leftW > totalW - gap - minRight)
        leftW = totalW - gap - minRight;
    if (leftW < 300.0f)
        leftW = 300.0f;

    const ImVec2 lMin(mn.x, top);
    const ImVec2 lMax(mn.x + leftW, mx.y);
    const ImVec2 rMin(lMax.x + gap, top);
    const ImVec2 rMax(mx.x, mx.y);
    const float rightW = rMax.x - rMin.x;

    auto panel = [&](const ImVec2& a, const ImVec2& b) {
        widgets::SoftShadow(d, a, b, 12.0f, 24.0f * alpha, 16.0f);
        d->AddRectFilled(a, b, IM_COL32(17, 18, 23, (int)(150.0f * alpha)), 12.0f);
        d->AddRect(a, b, IM_COL32(255, 255, 255, (int)(24.0f * alpha)), 12.0f, 0, 1.0f);
    };
    panel(lMin, lMax);
    panel(rMin, rMax);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, ImVec4(0.614f, 0.614f, 0.627f, 1.0f));

    // ---- Lista de configs ----
    ImGui::SetCursorScreenPos(ImVec2(lMin.x + 16.0f, lMin.y + 14.0f));
    if (ImGui::BeginChild("##cfg_left", ImVec2(leftW - 32.0f, contentH - 28.0f), false))
    {
        ImGui::TextDisabled("SAVED CONFIGS");
        ImGui::Dummy(ImVec2(1.0f, 2.0f));

        if (ImGui::BeginChild("##cfg_rows", ImVec2(0.0f, 0.0f), false))
        {
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 4.0f));
            ImDrawList* rd = ImGui::GetWindowDrawList();

            if (presets.empty())
            {
                ImGui::Dummy(ImVec2(1.0f, 4.0f));
                ImGui::TextDisabled("No configs saved yet.");
                ImGui::TextDisabled("Type a name above and press Create.");
            }

            const float rowH = 34.0f;
            const float availW = ImGui::GetContentRegionAvail().x;
            int idx = 0;
            for (const std::string& p : presets)
            {
                ImGui::PushID(idx++);
                const ImVec2 rp = ImGui::GetCursorScreenPos();
                ImGui::InvisibleButton("##row", ImVec2(availW, rowH));
                const bool hov = ImGui::IsItemHovered();
                const bool sel = (p == selected);
                const bool act = (p == active);

                if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
                    selected = p;
                if (hov && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                {
                    if (config::loadPreset(p))
                    {
                        selected = p;
                        active = p;
                        snprintf(toast, sizeof(toast), "Loaded: %s", p.c_str());
                        lastToast = GetTickCount64();
                    }
                }

                if (sel || hov)
                    rd->AddRectFilled(rp, ImVec2(rp.x + availW, rp.y + rowH),
                                      sel ? IM_COL32(255, 255, 255, (int)(26.0f * alpha))
                                          : IM_COL32(255, 255, 255, (int)(12.0f * alpha)),
                                      8.0f);
                if (sel)
                    rd->AddRect(rp, ImVec2(rp.x + availW, rp.y + rowH),
                                accentGrad(0.5f, 0.55f * alpha), 8.0f, 0, 1.0f);
                if (act)
                    rd->AddRectFilled(ImVec2(rp.x, rp.y + 8.0f),
                                      ImVec2(rp.x + 3.0f, rp.y + rowH - 8.0f),
                                      accentGrad(0.5f, 0.95f * alpha), 1.5f);

                const ImU32 nameCol = sel ? accentGrad(0.5f, alpha)
                                          : IM_COL32(226, 230, 236, (int)(235.0f * alpha));
                rd->AddText(font, fs, ImVec2(rp.x + 14.0f, rp.y + (rowH - fs) * 0.5f), nameCol,
                            p.c_str());

                if (act)
                {
                    const float tagFs = fs * 0.82f;
                    const ImVec2 ts = font->CalcTextSizeA(tagFs, FLT_MAX, 0.0f, "ACTIVE");
                    rd->AddText(font, tagFs,
                                ImVec2(rp.x + availW - ts.x - 14.0f,
                                       rp.y + (rowH - tagFs) * 0.5f),
                                accentGrad(0.5f, 0.85f * alpha), "ACTIVE");
                }
                ImGui::PopID();
            }
            ImGui::PopStyleVar();
        }
        ImGui::EndChild();
    }
    ImGui::EndChild();

    // ---- Acciones sobre la seleccion + scripts ----
    ImGui::SetCursorScreenPos(ImVec2(rMin.x + 16.0f, rMin.y + 14.0f));
    if (ImGui::BeginChild("##cfg_right", ImVec2(rightW - 32.0f, contentH - 28.0f), false))
    {
        const float bw = ImGui::GetContentRegionAvail().x;
        const float btnH = 34.0f;
        const bool hasSel = !selected.empty();

        ImGui::TextDisabled("SELECTED CONFIG");
        ImGui::Dummy(ImVec2(1.0f, 2.0f));
        if (hasSel)
            ImGui::TextColored(theme::Accent, "%s", selected.c_str());
        else
            ImGui::TextDisabled("Nothing selected");

        ImGui::Dummy(ImVec2(1.0f, 8.0f));

        ImGui::BeginDisabled(!hasSel);
        ImGui::PushStyleColor(ImGuiCol_Button,
                              ImVec4(theme::Accent.x, theme::Accent.y, theme::Accent.z, 0.90f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                              ImVec4(theme::Accent.x, theme::Accent.y, theme::Accent.z, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, theme::AccentDeep);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        if (ImGui::Button("Load", ImVec2(bw, btnH)) && hasSel)
        {
            if (config::loadPreset(selected))
            {
                active = selected;
                snprintf(toast, sizeof(toast), "Loaded: %s", selected.c_str());
                lastToast = GetTickCount64();
            }
        }
        ImGui::PopStyleColor(4);

        ImGui::Dummy(ImVec2(1.0f, 2.0f));
        const float halfW = (bw - 8.0f) * 0.5f;
        if (ImGui::Button("Save", ImVec2(halfW, btnH)) && hasSel)
        {
            if (config::savePreset(selected))
            {
                active = selected;
                snprintf(toast, sizeof(toast), "Saved: %s", selected.c_str());
                lastToast = GetTickCount64();
            }
        }
        ImGui::SameLine(0.0f, 8.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.45f, 0.45f, 1.0f));
        if (ImGui::Button("Delete", ImVec2(halfW, btnH)) && hasSel)
        {
            if (config::deletePreset(selected))
            {
                snprintf(toast, sizeof(toast), "Deleted: %s", selected.c_str());
                lastToast = GetTickCount64();
                if (active == selected)
                    active.clear();
                selected.clear();
                refresh();
            }
        }
        ImGui::PopStyleColor();
        ImGui::EndDisabled();

        ImGui::Dummy(ImVec2(1.0f, 10.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(1.0f, 8.0f));

        ImGui::TextDisabled("SCRIPTS");
        ImGui::Dummy(ImVec2(1.0f, 2.0f));
        ImGui::TextDisabled("%d loaded", scripts::count());
        ImGui::Dummy(ImVec2(1.0f, 4.0f));
        if (ImGui::Button("Reload scripts", ImVec2(bw, btnH)))
        {
            scripts::reload();
            snprintf(toast, sizeof(toast), "Scripts reloaded (%d)", scripts::count());
            lastToast = GetTickCount64();
        }
        if (scripts::errorCount() > 0)
        {
            ImGui::Dummy(ImVec2(1.0f, 2.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.45f, 0.45f, 1.0f));
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + bw);
            ImGui::TextWrapped("%s", scripts::lastError());
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
        }

        // Aviso: anclado al pie del panel, siempre en la misma linea base.
        if (toast[0] && GetTickCount64() - lastToast < 2500)
        {
            ImGui::SetCursorScreenPos(ImVec2(rMin.x + 16.0f, rMax.y - 30.0f));
            ImGui::TextDisabled("%s", toast);
        }
    }
    ImGui::EndChild();

    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

// ------------------------------------------------------------------- info ----

void drawInfoTab(const ImVec2& mn, const ImVec2& mx, float alpha)
{
    ModuleManager& mgr = ModuleManager::get();
    int total = 0, on = 0;
    for (const auto& up : mgr.all())
    {
        if (!up)
            continue;
        ++total;
        if (up->enabled())
            ++on;
    }

    ImGui::SetCursorScreenPos(mn);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);

    if (ImGui::BeginChild("##info", ImVec2(mx.x - mn.x, mx.y - mn.y), false))
    {
        ImGui::TextColored(theme::Accent, "Amatayakul Client");
        ImGui::TextDisabled("Version 1.1.0  ·  Bedrock Win10 DX11  ·  legit only");
        ImGui::Spacing();
        ImGui::Separator();

        ImGui::TextDisabled("Modules enabled: %d / %d", on, total);
        for (int i = 0; i < kFilterCatCount; ++i)
        {
            auto mods = mgr.byCategory(kFilterCats[i]);
            if (mods.empty())
                continue;
            int catOn = 0;
            for (Module* m : mods)
                if (m && m->enabled())
                    ++catOn;
            ImGui::TextDisabled("  %-10s  %d / %d", categoryName(kFilterCats[i]), catOn,
                                (int)mods.size());
        }

        ImGui::Spacing();
        ImGui::Separator();
        Game& g = Game::get();
        ImGui::TextDisabled("Local player: %s", g.localFound() ? "found" : "not found");
        ImGui::TextDisabled("Remotes: %d shown / %d raw", (int)g.shownRemotesCount(),
                            (int)g.rawRemotesCount());
        ImGui::TextDisabled("Renderer: DX11  ·  ImGui %s  ·  %.0f FPS", ImGui::GetVersion(),
                            ImGui::GetIO().Framerate);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextDisabled("INSERT toggles the menu  ·  right-click a card to bind a key");
        ImGui::TextDisabled("Configs live in the client folder (configs/*).");
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
}

} // namespace

// -------------------------------------------------------------- entrypoint ----

void windowRect(ImVec2& outMin, ImVec2& outMax)
{
    outMin = g_menuMin;
    outMax = g_menuMax;
}

float glassRadius()
{
    return g_glassRounding;
}

void renderRegular(float t)
{
    const float dt = ImGui::GetIO().DeltaTime;
    const float ease = detail::easeExpoOut(t);
    const float scale = 0.955f + 0.045f * ease;

    const ImVec2 disp = ImGui::GetIO().DisplaySize;

    g_glassRounding = 8.0f;
    const float rounding = g_glassRounding;

    ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f, disp.y * 0.5f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(1240.0f * scale, 780.0f * scale), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.0f);

    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.15f + 0.85f * ease);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, rounding);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, 6));

    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
                                   ImGuiWindowFlags_NoScrollWithMouse;

    const bool open = ImGui::Begin("##amatayakul_menu", nullptr, flags);
    if (open)
    {
        theme::apply();

        const ImVec2 winPos = ImGui::GetWindowPos();
        const ImVec2 winSize = ImGui::GetWindowSize();
        g_menuMin = winPos;
        g_menuMax = ImVec2(winPos.x + winSize.x, winPos.y + winSize.y);

        // Panel con blur + scrim oscuro: legible y sin perder el juego detras.
        detail::glassSurface(ImGui::GetWindowDrawList(), g_menuMin, g_menuMax, rounding, ease,
                             disp);

        if (g_contentAnim < 1.0f)
            g_contentAnim = clamp01(g_contentAnim + dt * 2.6f);

        drawHeader(ImGui::GetWindowDrawList(), g_menuMin, g_menuMax, ease, dt);

        const float headerH = 74.0f;
        const float footerH = 40.0f;
        const ImVec2 contentMin(g_menuMin.x + 24.0f, g_menuMin.y + headerH + 18.0f);
        const ImVec2 contentMax(g_menuMax.x - 24.0f, g_menuMax.y - footerH);

        ImDrawList* d = ImGui::GetWindowDrawList();
        switch (g_tab)
        {
        case 0:
            drawModulesTab(d, contentMin, contentMax, ease, dt);
            break;
        case 1:
            drawConfigsTab(d, contentMin, contentMax, ease, dt);
            break;
        default:
            drawInfoTab(contentMin, contentMax, ease);
            break;
        }

        // Footer: solo estado (avisos de binding mientras se captura la tecla).
        {
            if (ModuleManager::get().binding())
                d->AddText(ImVec2(contentMin.x, g_menuMax.y - 26.0f),
                           IM_COL32(255, 210, 90, (int)(235.0f * ease)),
                           "Binding: press a key (ESC cancels)");

        }
    }
    ImGui::End();
    ImGui::PopStyleVar(4);
    ImGui::PopStyleColor();
}

} // namespace mc::menu
