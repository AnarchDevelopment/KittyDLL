#include "GUI/Splash.hpp"

#include "Framework/Log.hpp"
#include "GUI/Theme.hpp"
#include "GUI/Widgets.hpp"
#include "Render/ResourceSprites.hpp"
#include "resource.h"

#include <imgui.h>
#include <windows.h>

#include <cmath>
#include <cstdio>

namespace mc::splash {

namespace {

// ---- Estado ----
bool s_started = false;
bool s_active = false;

ULONGLONG s_injectAt = 0; // Bootstrap
ULONGLONG s_start = 0;    // primer Present con device
float s_alpha = 0.0f;

int s_bgChoice = 0; // 0 = random, 1 = BG1, 2 = BG2
int s_bgId = IDR_UI_BG1;

// ---- Preload ----
int s_queue[32] = {};
int s_queueCount = 0;
int s_queueNext = 0;
int s_loadedOk = 0;
bool s_preloadDone = false;
float s_doneAt = -1.0f; // segundo del timeline en que termino el preload

// ---- Assets del splash ----
void* s_bgSrv = nullptr;
int s_bgW = 0, s_bgH = 0;
void* s_amatSrv = nullptr;
int s_amatW = 0, s_amatH = 0;
void* s_kittySrv = nullptr;
int s_kittyW = 0, s_kittyH = 0;

// ---- Timeline ----
constexpr float kFadeIn = 0.45f;
constexpr float kFadeOut = 0.55f;
constexpr float kInjectedPhase = 0.75f;
constexpr float kFinishedHold = 0.55f;
constexpr float kGreetHold = 1.65f;

float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

float easeOutCubic(float t)
{
    const float u = 1.0f - clamp01(t);
    return 1.0f - u * u * u;
}

float easeOutBack(float t)
{
    t = clamp01(t);
    const float c1 = 1.70158f;
    const float c3 = c1 + 1.0f;
    const float u = t - 1.0f;
    return 1.0f + c3 * u * u * u + c1 * u * u;
}

// Imagen "cover": llena la pantalla sin deformar (recorta lo que sobra).
void imageCover(ImDrawList* d, void* srv, ImVec2 mn, ImVec2 mx, float zoom, ImU32 tint, int texW,
                int texH)
{
    if (!srv || texW <= 0 || texH <= 0)
        return;

    const ImVec2 size(mx.x - mn.x, mx.y - mn.y);
    if (size.x <= 0.0f || size.y <= 0.0f)
        return;

    const float screenAspect = size.x / size.y;
    const float texAspect = (float)texW / (float)texH;

    ImVec2 uv0(0.0f, 0.0f), uv1(1.0f, 1.0f);
    if (texAspect > screenAspect)
    {
        const float visible = screenAspect / texAspect;
        const float pad = (1.0f - visible) * 0.5f;
        uv0.x = pad;
        uv1.x = 1.0f - pad;
    }
    else
    {
        const float visible = texAspect / screenAspect;
        const float pad = (1.0f - visible) * 0.5f;
        uv0.y = pad;
        uv1.y = 1.0f - pad;
    }

    if (zoom != 1.0f)
    {
        const ImVec2 center((uv0.x + uv1.x) * 0.5f, (uv0.y + uv1.y) * 0.5f);
        const ImVec2 half((uv1.x - uv0.x) * 0.5f / zoom, (uv1.y - uv0.y) * 0.5f / zoom);
        uv0 = ImVec2(center.x - half.x, center.y - half.y);
        uv1 = ImVec2(center.x + half.x, center.y + half.y);
    }

    d->AddImage(ImTextureRef(srv), mn, mx, uv0, uv1, tint);
}

void grabBg()
{
    if (s_bgSrv)
        return;
    s_bgSrv = resources::srv(s_bgId);
    resources::dims(s_bgId, &s_bgW, &s_bgH);
}

void grabLogos()
{
    if (!s_amatSrv)
    {
        s_amatSrv = resources::srv(IDR_UI_AMAT_LOGO);
        resources::dims(IDR_UI_AMAT_LOGO, &s_amatW, &s_amatH);
    }
    if (!s_kittySrv)
    {
        s_kittySrv = resources::srv(IDR_UI_KITTY_LOGO);
        resources::dims(IDR_UI_KITTY_LOGO, &s_kittyW, &s_kittyH);
    }
}

// Un recurso por frame: mantiene la animacion fluida mientras precarga.
void preloadStep()
{
    if (s_preloadDone || s_queueNext >= s_queueCount)
        return;

    if (resources::srv(s_queue[s_queueNext]))
        ++s_loadedOk;
    ++s_queueNext;

    grabBg();
    grabLogos();

    if (s_queueNext >= s_queueCount)
        s_preloadDone = true;
}

} // namespace

void markInjection()
{
    if (s_injectAt == 0)
        s_injectAt = GetTickCount64();
}

void setBackground(int choice)
{
    s_bgChoice = (choice < 0 || choice > 2) ? 0 : choice;
}

int background()
{
    return s_bgChoice;
}

void begin()
{
    // Fondo: aleatorio entre los dos, o el fijado en Interface.
    if (s_bgChoice == 1)
        s_bgId = IDR_UI_BG1;
    else if (s_bgChoice == 2)
        s_bgId = IDR_UI_BG2;
    else
        s_bgId = ((GetTickCount64() & 1) != 0) ? IDR_UI_BG2 : IDR_UI_BG1;

    // Cola de precarga: fondo elegido, logos, logo del menu e iconos.
    s_queueCount = 0;
    s_queueNext = 0;
    s_loadedOk = 0;
    s_preloadDone = false;
    s_doneAt = -1.0f;

    s_queue[s_queueCount++] = s_bgId;
    s_queue[s_queueCount++] = IDR_UI_AMAT_LOGO;
    s_queue[s_queueCount++] = IDR_UI_KITTY_LOGO;
    s_queue[s_queueCount++] = IDR_UI_KITTY_LOGO_HEAD;
    s_queue[s_queueCount++] = IDR_UI_LOGO;
    for (int id = IDR_UI_ICON_ARRAYLIST; id <= IDR_UI_ICON_EDIT; ++id)
        s_queue[s_queueCount++] = id;

    s_bgSrv = nullptr;
    s_amatSrv = nullptr;
    s_kittySrv = nullptr;

    s_start = GetTickCount64();
    s_alpha = 0.0f;
    s_active = true;
    s_started = true;

    MC_LOG("[Splash] begin (bg=%d, %d recursos en cola)", s_bgId, s_queueCount);
}

bool active()
{
    return s_active;
}

void frame()
{
    if (!s_active)
        return;

    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    if (disp.x <= 1.0f || disp.y <= 1.0f)
        return;

    const float t = (float)(GetTickCount64() - s_start) / 1000.0f;

    // El device puede tardar un frame: reintentar assets.
    preloadStep();
    grabBg();
    grabLogos();
    if (!s_preloadDone && s_doneAt < 0.0f && s_queueNext >= s_queueCount)
        s_preloadDone = true;

    // El texto de precarga se muestra al menos hasta 1.25s, aunque los assets
    // carguen al instante, para que la secuencia de textos se lea.
    if (s_preloadDone && s_doneAt < 0.0f)
        s_doneAt = (t < 1.25f) ? 1.25f : t;

    // Duracion total: fin del preload + "Finished!" + saludo + fade out.
    float endT = (s_doneAt > 0.0f ? s_doneAt : 4.0f) + kFinishedHold + kGreetHold + kFadeOut;
    if (endT < 3.2f)
        endT = 3.2f;

    if (t < kFadeIn)
        s_alpha = clamp01(t / kFadeIn);
    else if (t > endT - kFadeOut)
        s_alpha = clamp01(1.0f - (t - (endT - kFadeOut)) / kFadeOut);
    else
        s_alpha = 1.0f;

    if (t >= endT)
    {
        s_active = false;
        s_alpha = 0.0f;
        return;
    }

    if (s_alpha <= 0.005f)
        return;

    ImDrawList* d = ImGui::GetForegroundDrawList();
    const int a = (int)(255.0f * s_alpha);

    // ── Fondo: imagen cover + oscurecido + vignette ──
    d->AddRectFilled(ImVec2(0.0f, 0.0f), disp, IM_COL32(6, 7, 10, a));

    if (s_bgSrv && s_bgW > 0 && s_bgH > 0)
    {
        const float zoom = 1.015f + 0.035f * clamp01(t / endT);
        imageCover(d, s_bgSrv, ImVec2(0.0f, 0.0f), disp, zoom, IM_COL32(255, 255, 255, a), s_bgW,
                   s_bgH);
    }

    // Oscurecido parejo (legibilidad de los logos) + vignette en los bordes.
    d->AddRectFilled(ImVec2(0.0f, 0.0f), disp, IM_COL32(5, 6, 9, (int)(135.0f * s_alpha)));
    {
        const ImU32 edge = IM_COL32(0, 0, 0, (int)(130.0f * s_alpha));
        const ImU32 clear = IM_COL32(0, 0, 0, 0);
        d->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(disp.x, disp.y * 0.5f), edge,
                                   edge, clear, clear);
        d->AddRectFilledMultiColor(ImVec2(0.0f, disp.y * 0.5f), ImVec2(disp.x, disp.y), clear,
                                   clear, edge, edge);
    }

    // ── Logos: "Amatayakul | Kitty" en fila, centrados ──
    const float rowIn = clamp01((t - 0.05f) / 0.7f);
    const float rowEase = easeOutBack(rowIn);
    const float rise = (1.0f - easeOutCubic(rowIn)) * 24.0f;

    float logoH = disp.y * 0.16f;
    if (logoH < 72.0f)
        logoH = 72.0f;
    if (logoH > 150.0f)
        logoH = 150.0f;
    logoH *= (0.90f + 0.10f * rowEase);

    float wA = 0.0f, wK = 0.0f;
    if (s_amatSrv && s_amatW > 0 && s_amatH > 0)
        wA = logoH * (float)s_amatW / (float)s_amatH;
    if (s_kittySrv && s_kittyW > 0 && s_kittyH > 0)
        wK = logoH * (float)s_kittyW / (float)s_kittyH;

    const float gap = 30.0f;
    const float divW = 2.0f;
    const float totalW = wA + gap + divW + gap + wK;
    const float cx = disp.x * 0.5f;
    const float cy = disp.y * 0.5f - 26.0f + rise;
    const float x0 = cx - totalW * 0.5f;
    const int logoA = (int)(255.0f * s_alpha * clamp01(rowIn * 1.5f));

    // Halo suave detras del bloque.
    d->AddCircleFilled(ImVec2(cx, cy), logoH * 1.05f,
                       IM_COL32(255, 255, 255, (int)(9.0f * s_alpha)), 64);

    float x = x0;
    if (s_amatSrv && wA > 0.0f)
    {
        d->AddImage(ImTextureRef(s_amatSrv), ImVec2(x, cy - logoH * 0.5f),
                    ImVec2(x + wA, cy + logoH * 0.5f), ImVec2(0, 0), ImVec2(1, 1),
                    IM_COL32(255, 255, 255, logoA));
    }
    else
    {
        ImFont* font = ImGui::GetFont();
        const float fs = logoH * 0.42f;
        ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, "AMATAYAKUL");
        d->AddText(font, fs, ImVec2(x, cy - ts.y * 0.5f),
                   IM_COL32(255, 255, 255, logoA), "AMATAYAKUL");
        wA = ts.x;
    }
    x += wA + gap;

    // Separador vertical.
    d->AddRectFilled(ImVec2(x, cy - logoH * 0.38f), ImVec2(x + divW, cy + logoH * 0.38f),
                     IM_COL32(255, 255, 255, (int)(110.0f * s_alpha)), divW * 0.5f);
    x += divW + gap;

    if (s_kittySrv && wK > 0.0f)
    {
        d->AddImage(ImTextureRef(s_kittySrv), ImVec2(x, cy - logoH * 0.5f),
                    ImVec2(x + wK, cy + logoH * 0.5f), ImVec2(0, 0), ImVec2(1, 1),
                    IM_COL32(255, 255, 255, logoA));
    }
    else
    {
        ImFont* font = ImGui::GetFont();
        const float fs = logoH * 0.42f;
        ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, "KITTY");
        d->AddText(font, fs, ImVec2(x, cy - ts.y * 0.5f), IM_COL32(255, 255, 255, logoA),
                   "KITTY");
    }

    // ── Spinner: circulo chico girando con chispas ──
    const float spinR = 14.0f;
    const ImVec2 spinC(disp.x - 56.0f, disp.y - 56.0f);
    const float time = (float)ImGui::GetTime();

    // Pista tenue.
    d->AddCircle(spinC, spinR, IM_COL32(255, 255, 255, (int)(34.0f * s_alpha)), 40, 2.6f);

    // Arco giratorio: segmentos con alpha creciente y punta en el acento.
    {
        const int segs = 16;
        const float span = 2.0f; // radianes de arco
        const float rot = time * 3.4f;
        ImVec2 prev(spinC.x + cosf(rot) * spinR, spinC.y + sinf(rot) * spinR);
        for (int i = 1; i <= segs; ++i)
        {
            const float k = (float)i / (float)segs;
            const float ang = rot + span * k;
            const ImVec2 cur(spinC.x + cosf(ang) * spinR, spinC.y + sinf(ang) * spinR);
            const ImU32 col = (k > 0.75f)
                                  ? theme::AccentU32((0.45f + 0.55f * k) * s_alpha)
                                  : IM_COL32(255, 255, 255, (int)((25.0f + 190.0f * k) * s_alpha));
            d->AddLine(prev, cur, col, 2.9f);
            prev = cur;
        }
    }

    // Chispas alrededor (cuatro puntas, parpadean y orbitan).
    for (int i = 0; i < 5; ++i)
    {
        const float ph = time * 1.1f + (float)i * 1.7f;
        const float ang = ph + (float)i * 1.2566f;
        const float rr = spinR + 11.0f + 4.0f * sinf(ph * 1.6f);
        const ImVec2 sp(spinC.x + cosf(ang) * rr, spinC.y + sinf(ang) * rr);
        float tw = sinf(ph * 2.1f);
        tw = tw * tw; // 0..1
        if (tw <= 0.02f)
            continue;
        const int aa = (int)(210.0f * tw * s_alpha);
        const float sz = 2.0f + 1.7f * tw;
        const ImU32 col = IM_COL32(255, 255, 255, aa);
        d->AddLine(ImVec2(sp.x - sz, sp.y), ImVec2(sp.x + sz, sp.y), col, 1.0f);
        d->AddLine(ImVec2(sp.x, sp.y - sz), ImVec2(sp.x, sp.y + sz), col, 1.0f);
    }

    // ── Texto de estado ──
    {
        char line[160];
        float lineAlpha = 1.0f;

        const float doneT = (s_doneAt > 0.0f ? s_doneAt : 99.0f);

        if (t < kInjectedPhase)
        {
            unsigned long long ms = s_injectAt ? (s_start - s_injectAt) : 0ull;
            snprintf(line, sizeof(line), "DLL Injected in %llums", ms);
        }
        else if (!s_preloadDone)
        {
            snprintf(line, sizeof(line), "Preloading resources... %d/%d", s_loadedOk,
                     s_queueCount);
        }
        else if (t < doneT + kFinishedHold)
        {
            snprintf(line, sizeof(line), "Finished!");
        }
        else
        {
            snprintf(line, sizeof(line), "KittyDLL loaded! This cute witch greets you.");
        }

        // Micro-fade al cambiar de linea.
        const float born = (t < kInjectedPhase) ? 0.0f
                           : (t < doneT + kFinishedHold) ? kInjectedPhase
                                                         : doneT + kFinishedHold;
        if (t - born < 0.15f)
            lineAlpha = (t - born) / 0.15f;

        ImVec2 ts = ImGui::CalcTextSize(line);
        ImVec2 pos(cx - ts.x * 0.5f, cy + logoH * 0.5f + 58.0f + 24.0f);
        const int ta = (int)(255.0f * s_alpha * clamp01(lineAlpha));

        d->AddText(ImVec2(pos.x + 1.0f, pos.y + 1.0f), IM_COL32(0, 0, 0, ta / 2), line);
        d->AddText(pos, IM_COL32(232, 235, 242, ta), line);
    }

    // ── Version al pie ──
    {
        const char* ver = "AMATAYAKUL  |  KITTYDLL  |  1.1.0";
        ImVec2 ts = ImGui::CalcTextSize(ver);
        d->AddText(ImVec2(cx - ts.x * 0.5f, disp.y - 34.0f),
                   IM_COL32(170, 176, 188, (int)(185.0f * s_alpha)), ver);
    }
}

} // namespace mc::splash
