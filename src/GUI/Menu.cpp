#include "Menu.hpp"

#include "Config/Config.hpp"
#include "Features/HudRegistry.hpp"
#include "Features/PlaceStats.hpp"
#include "Framework/Log.hpp"
#include "Framework/Math.hpp"
#include "GUI/Theme.hpp"
#include "GUI/Widgets.hpp"
#include "Input/InputSystem.hpp"
#include "Input/WheelHook.hpp"
#include "Modules/ModuleManager.hpp"
#include "Render/DX11.hpp"
#include "Render/BlurHelper/BlurHelper.hpp"
#include "Scripting/Scripting.hpp"
#include "SDK/Core/Game.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <windows.h>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace mc::menu {

static bool g_visible = false;
static bool g_hudEditing = false;
static bool g_uiCapture = false;
static float g_anim = 0.0f;


bool visible()
{
    return g_visible;
}

void requestClose()
{
    g_visible = false;
    config::saveAll();
}

float animationAlpha()
{
    return g_anim;
}

bool hudEditing()
{
    return g_hudEditing;
}

void setHudEditing(bool v)
{
    if (g_hudEditing == v)
        return;
    g_hudEditing = v;
    // Mantiene sincronizado el OR de captura con el pipeline de input (flanco
    // de uiOwns). El puntero del juego no se toca: la UI usa el cursor
    // software de ImGui cuando el real esta oculto.
    input::refreshUiCapture();
}

void setUiCapture(bool on)
{
    if (g_uiCapture == on)
        return;
    g_uiCapture = on;

    // Sincroniza el flanco de uiOwnsInput() sin esperar al proximo updateFrame.
    // uiOwnsInput() sigue siendo el OR de todas las fuentes, asi que si el menu
    // esta abierto esto no le quita la captura al menu.
    input::refreshUiCapture();
}

bool uiCapture()
{
    return g_uiCapture;
}

bool uiOwnsInput()
{
    return g_visible || g_hudEditing || g_uiCapture;
}

void handleInput()
{
    static bool wasDown = false;
    bool isDown = (GetAsyncKeyState(VK_INSERT) & 0x8000) != 0;
    if (isDown && !wasDown)
    {
        g_visible = !g_visible;
        if (!g_visible)
            config::saveAll();
    }
    wasDown = isDown;

    // El editor de HUD captura mouse y teclado exactamente igual que el menu.
    // Si se queda armado con el menu cerrado, uiOwnsInput() no vuelve nunca a
    // false: el juego pierde raw input, rueda y cursor de forma permanente
    // (sintoma: "el cursor y el scroll estan muertos en el juego"). El editor
    // es parte del menu, asi que se cierra con el.
    if (!g_visible && g_hudEditing)
    {
        g_hudEditing = false;
        hud::Registry::get().save();
        MC_LOG("[Menu] HUD editor closed with the menu");
    }

}

namespace detail {

// easeExpoOut a 0.85x: exponencial con exponente suavizado (menos agresivo
// que el 10x original — se asienta sin sentirse cortado).
float easeExpoOut(float t)
{
    return t >= 1.0f ? 1.0f : 1.0f - std::pow(2.0f, -8.5f * t);
}

} // namespace detail

// Boton center-bottom para entrar/salir del HUD editor
// Solo visible con el menu abierto
static void drawHudEditorButton()
{
    // El boton solo aparece con el menu abierto
    if (g_anim <= 0.01f)
        return;

    // Asegurar que el registry tenga el path del config (para que las
    // posiciones carguen correctamente incluso tras reinyectar)
    hud::Registry::get().setConfigPath(config::baseDir() + "\\hud.json");

    ImVec2 disp = ImGui::GetIO().DisplaySize;
    ImDrawList* d = ImGui::GetForegroundDrawList();
    ImVec2 mouse = ImGui::GetIO().MousePos;

    float bw = 90.0f;
    float bh = 24.0f;
    ImVec2 bMin(disp.x * 0.5f - bw * 0.5f, disp.y - bh - 8.0f);
    ImVec2 bMax(bMin.x + bw, bMin.y + bh);

    bool hovered = mouse.x >= bMin.x && mouse.x <= bMax.x && mouse.y >= bMin.y && mouse.y <= bMax.y;
    bool clicked = hovered && ImGui::IsMouseClicked(0);

    if (clicked)
    {
        g_hudEditing = !g_hudEditing;
        if (!g_hudEditing)
            hud::Registry::get().save();
    }

    ImU32 bg = g_hudEditing ? IM_COL32(60, 200, 120, 200) : IM_COL32(20, 22, 28, 180);
    ImU32 tx = g_hudEditing ? IM_COL32(255, 255, 255, 255) : IM_COL32(180, 185, 192, 220);
    if (hovered)
    {
        bg = g_hudEditing ? IM_COL32(80, 220, 140, 220) : IM_COL32(30, 32, 40, 200);
        tx = IM_COL32(255, 255, 255, 255);
    }

    d->AddRectFilled(bMin, bMax, bg, bh * 0.5f);
    const char* label = g_hudEditing ? "Exit Editor" : "Edit HUD";
    ImVec2 ts = ImGui::CalcTextSize(label);
    d->AddText(ImVec2(bMin.x + (bw - ts.x) * 0.5f, bMin.y + (bh - ts.y) * 0.5f), tx, label);
}

// HUD Editor: arrastrar elementos, botones Save / Reset en center-top
static int s_hudSnap = 0; // 0 = sin snap
static bool s_hudTabWasDown = false;

static void renderHudEditor()
{
    // El editor solo vive mientras el menu esta abierto: con el menu oculto
    // seguiria dibujando sus botones y capturando el mouse del juego.
    if (!g_hudEditing || !g_visible)
        return;

    auto& reg = hud::Registry::get();
    ImDrawList* d = ImGui::GetForegroundDrawList();
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    ImVec2 mouse = ImGui::GetIO().MousePos;

    // TAB: ciclar snap distance
    bool tabDown = (GetAsyncKeyState(VK_TAB) & 0x8000) != 0;
    if (tabDown && !s_hudTabWasDown)
    {
        s_hudSnap += 5;
        if (s_hudSnap > 100)
            s_hudSnap = 0;
    }
    s_hudTabWasDown = tabDown;

    // Grid de snap
    if (s_hudSnap > 0)
    {
        for (float x = 0; x < disp.x; x += s_hudSnap)
            d->AddLine(ImVec2(x, 0), ImVec2(x, disp.y), IM_COL32(255, 255, 255, 15));
        for (float y = 0; y < disp.y; y += s_hudSnap)
            d->AddLine(ImVec2(0, y), ImVec2(disp.x, y), IM_COL32(255, 255, 255, 15));
    }

    // Overlay oscurecido
    d->AddRectFilled(ImVec2(0, 0), disp, IM_COL32(0, 0, 0, 50));

    static bool dragging = false;
    static hud::Element* dragged = nullptr;
    static ImVec2 dragOffset(0, 0);

    static bool resizing = false;
    static hud::Element* resizeTarget = nullptr;
    static ImVec2 resizeStartMouse(0, 0);
    static ImVec2 resizeStartSize(0, 0);
    static float resizeStartScale = 1.0f;

    const float kHandle = 14.0f; // esquina inferior derecha (resize)

    // Iniciar resize (esquina) o drag (cuerpo)
    if (ImGui::IsMouseClicked(0) && !dragging && !resizing)
    {
        hud::Element* corner = nullptr;
        for (auto& e : reg.all())
        {
            if (!e.visible || !e.resizable || e.size.x <= 0)
                continue;
            if (mouse.x >= e.pos.x + e.size.x - kHandle && mouse.x <= e.pos.x + e.size.x &&
                mouse.y >= e.pos.y + e.size.y - kHandle && mouse.y <= e.pos.y + e.size.y)
            {
                corner = &e;
                break;
            }
        }

        if (corner)
        {
            resizing = true;
            resizeTarget = corner;
            resizeStartMouse = mouse;
            resizeStartSize = ImVec2(corner->size.x < 8.0f ? 8.0f : corner->size.x,
                                     corner->size.y);
            resizeStartScale = corner->scale;
        }
        else
        {
            hud::Element* hit = reg.hitTest(mouse);
            if (hit)
            {
                dragging = true;
                dragged = hit;
                dragOffset = ImVec2(mouse.x - hit->pos.x, mouse.y - hit->pos.y);
            }
        }
    }

    // Durante el resize (escala uniforme, como el HudElement de LEGACY)
    if (resizing && resizeTarget)
    {
        if (ImGui::IsMouseDown(0))
        {
            const float dx = mouse.x - resizeStartMouse.x;
            float ratio = (resizeStartSize.x + dx) / resizeStartSize.x;
            float s = resizeStartScale * ratio;
            if (s < 0.4f)
                s = 0.4f;
            if (s > 4.0f)
                s = 4.0f;
            resizeTarget->scale = s;
        }
        else
        {
            resizing = false;
            resizeTarget = nullptr;
            reg.save();
        }
    }

    // Durante el drag
    if (dragging && dragged)
    {
        ImVec2 newPos(mouse.x - dragOffset.x, mouse.y - dragOffset.y);

        // Snap a grid
        if (s_hudSnap > 0)
        {
            newPos.x = std::round(newPos.x / s_hudSnap) * s_hudSnap;
            newPos.y = std::round(newPos.y / s_hudSnap) * s_hudSnap;
        }

        if (newPos.x < 0) newPos.x = 0;
        if (newPos.y < 0) newPos.y = 0;
        if (newPos.x + dragged->size.x > disp.x) newPos.x = disp.x - dragged->size.x;
        if (newPos.y + dragged->size.y > disp.y) newPos.y = disp.y - dragged->size.y;

        dragged->pos = newPos;

        if (!ImGui::IsMouseDown(0))
        {
            dragging = false;
            dragged = nullptr;
        }
    }

    // Outlines + labels de todos los elementos
    for (auto& e : reg.all())
    {
        if (!e.visible || e.size.x <= 0)
            continue;

        ImU32 outline = (&e == dragged) ? theme::AccentU32(0.9f) : IM_COL32(255, 255, 255, 100);
        if (&e == resizeTarget)
            outline = theme::AccentU32(1.0f);
        d->AddRect(e.pos, ImVec2(e.pos.x + e.size.x, e.pos.y + e.size.y), outline, 4.0f, 0, 2.0f);

        ImVec2 ts = ImGui::CalcTextSize(e.id.c_str());
        d->AddRectFilled(ImVec2(e.pos.x, e.pos.y - ts.y - 4),
                        ImVec2(e.pos.x + ts.x + 8, e.pos.y), IM_COL32(0, 0, 0, 160), 3.0f);
        d->AddText(ImVec2(e.pos.x + 4, e.pos.y - ts.y - 2),
                   IM_COL32(255, 255, 255, 200), e.id.c_str());

        // Handle de resize + porcentaje de escala (solo modulos que la respetan).
        if (e.resizable)
        {
            ImVec2 h0(e.pos.x + e.size.x - kHandle, e.pos.y + e.size.y - kHandle);
            ImVec2 h1(e.pos.x + e.size.x, e.pos.y + e.size.y);
            d->AddRectFilled(h0, h1, IM_COL32(255, 255, 255, 55), 3.0f);
            d->AddTriangleFilled(ImVec2(h1.x - 2, h1.y - kHandle), ImVec2(h1.x - 2, h1.y - 2),
                                 ImVec2(h1.x - kHandle, h1.y - 2), IM_COL32(255, 255, 255, 210));
        }
        if (e.scale < 0.995f || e.scale > 1.005f)
        {
            char sbuf[24];
            snprintf(sbuf, sizeof(sbuf), "%.0f%%", e.scale * 100.0f);
            d->AddText(ImVec2(e.pos.x, e.pos.y + e.size.y + 3.0f),
                       IM_COL32(255, 255, 255, 150), sbuf);
        }
    }

    // Ayuda del editor.
    {
        const char* hint = "Drag to move  ·  drag the corner to resize  ·  TAB cycles snap grid  ·  ESC saves and exits";
        ImVec2 hts = ImGui::CalcTextSize(hint);
        ImVec2 hMin(disp.x * 0.5f - hts.x * 0.5f - 10.0f, 48.0f);
        d->AddRectFilled(hMin, ImVec2(hMin.x + hts.x + 20.0f, hMin.y + hts.y + 8.0f),
                         IM_COL32(10, 11, 15, 190), 6.0f);
        d->AddText(ImVec2(hMin.x + 10.0f, hMin.y + 4.0f), IM_COL32(190, 196, 208, 230), hint);
    }

    // Botones Save / Reset en center-top
    float btnW = 90.0f;
    float btnH = 28.0f;
    float gap = 10.0f;
    float totalW = btnW * 2 + gap;
    ImVec2 sMin(disp.x * 0.5f - totalW * 0.5f, 12.0f);
    ImVec2 rMin(sMin.x + btnW + gap, sMin.y);

    auto drawBtn = [&](const ImVec2& bMin, const char* label, bool& clickedOut, ImU32 accent)
    {
        ImVec2 bMax(bMin.x + btnW, bMin.y + btnH);
        bool hov = mouse.x >= bMin.x && mouse.x <= bMax.x && mouse.y >= bMin.y && mouse.y <= bMax.y;
        clickedOut = hov && ImGui::IsMouseClicked(0);

        ImU32 bg = hov ? accent : IM_COL32(20, 22, 28, 200);
        d->AddRectFilled(bMin, bMax, bg, btnH * 0.35f);
        ImVec2 ts = ImGui::CalcTextSize(label);
        d->AddText(ImVec2(bMin.x + (btnW - ts.x) * 0.5f, bMin.y + (btnH - ts.y) * 0.5f),
                   IM_COL32(255, 255, 255, 240), label);
    };

    bool saveClicked = false;
    bool resetClicked = false;
    drawBtn(sMin, "Save", saveClicked, IM_COL32(60, 200, 120, 220));
    drawBtn(rMin, "Reset positions", resetClicked, IM_COL32(200, 80, 80, 220));

    if (saveClicked)
    {
        reg.save();
        g_hudEditing = false;
    }
    if (resetClicked)
    {
        reg.reset();
    }

    // Info de snap en la esquina inferior derecha
    if (s_hudSnap > 0)
    {
        char snapText[32];
        snprintf(snapText, sizeof(snapText), "Snap: %d px", s_hudSnap);
        ImVec2 ts = ImGui::CalcTextSize(snapText);
        d->AddText(ImVec2(disp.x - ts.x - 12, disp.y - ts.y - 12),
                   IM_COL32(255, 255, 255, 160), snapText);
    }

    // ESC: salir del editor
    static bool escWasDown = false;
    bool escDown = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
    if (escDown && !escWasDown)
    {
        reg.save();
        g_hudEditing = false;
    }
    escWasDown = escDown;
}

void render()
{
    theme::apply();

    // El panel del menu vuelve a componerse con el BlurHelper: el juego se ve
    // difuminado detras y el scrim oscuro de glassSurface mantiene el texto
    // legible.
    blur::setMenuGlass(true);

    float dt = ImGui::GetIO().DeltaTime;
    // El cierre corre mas rapido que la apertura: abrir a 9/s se siente suave,
    // pero para cerrar tiene que ser casi inmediato.
    float speed = dt * (g_visible ? 9.0f : 24.0f);
    if (speed > 1.0f)
        speed = 1.0f;
    float target = g_visible ? 1.0f : 0.0f;
    g_anim += (target - g_anim) * speed;
    if (g_visible && g_anim > 0.995f)
        g_anim = 1.0f;
    if (!g_visible && g_anim < 0.005f)
        g_anim = 0.0f;

    if (!g_visible && g_anim <= 0.0f)
        return;

    // Un solo estilo: el menu Regular (tarjetas + tabs superiores).
    renderRegular(g_anim);
}

namespace detail {

// ---- Glass Fluent surface --------------------------------------------------
// El vidrio en si lo compone el BlurHelper en el backbuffer (rounded-rect SDF
// con refraccion + luz de borde, ver BlurShaders kGlassPS). Aqui solo:
//   - fallback solido translucido si el blur no pudo correr este frame,
//   - un scrim leve para fijar el contraste del contenido,
//   - strokes Fluent (hairline + luz superior).

void glassSurface(ImDrawList* d, const ImVec2& mn, const ImVec2& mx,
                      float rounding, float alpha, const ImVec2& disp)
{
    if (alpha <= 0.01f || disp.x <= 0.0f || disp.y <= 0.0f)
        return;

    // Sombra difusa detras del panel (el vidrio lo compone el BlurHelper).
    widgets::SoftShadow(ImGui::GetBackgroundDrawList(), mn, mx, rounding,
                        46.0f * alpha, 26.0f);

    // Scrim oscuro: solo lo justo para fijar el contraste del texto claro; el
    // menu tiene que dejar ver el juego a traves del blur (96/255 con vidrio,
    // 190/255 si el blur no corrio este frame).
    const bool haveGlass = blur::ready() && blur::srv();
    if (haveGlass)
        d->AddRectFilled(mn, mx, IM_COL32(9, 10, 13, (int)(96.0f * alpha)), rounding);
    else
        d->AddRectFilled(mn, mx, IM_COL32(14, 15, 18, (int)(190.0f * alpha)), rounding);

    // Strokes: borde exterior sutil + highlight interior superior.
    d->AddRect(mn, mx, IM_COL32(255, 255, 255, (int)(30.0f * alpha)), rounding, 0, 1.0f);
    {
        const float inset = rounding + 0.5f;
        d->AddLine(ImVec2(mn.x + inset, mn.y + 0.5f), ImVec2(mx.x - inset, mn.y + 0.5f),
                   IM_COL32(255, 255, 255, (int)(48.0f * alpha)), 1.0f);
    }
}

} // namespace detail

void renderHudChrome()
{
    drawHudEditorButton();
    renderHudEditor();
}

// Las notificaciones ahora las renderiza el modulo Notifications (modos
// Amatayakul / Rise) via ModuleManager::onRender().

}
