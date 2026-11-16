#include "CustomChat.hpp"

#include "Features/ChatSender.hpp"
#include "Framework/Log.hpp"
#include "Framework/Math.hpp"
#include "Framework/Memory.hpp"
#include "GUI/Menu.hpp"
#include "GUI/Theme.hpp"
#include "GUI/Widgets.hpp"
#include "Render/DX11.hpp"
#include "SDK/Core/Game.hpp"
#include "SDK/Engine/Memory/Offsets.hpp"
#include "SDK/UI/Hooks/KeyGateHook.hpp"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace mc {

namespace {

// Paleta del chat de Minecraft (§0..§f).
constexpr ImU32 kPalette[16] = {
    IM_COL32(0, 0, 0, 255),       IM_COL32(0, 0, 170, 255),
    IM_COL32(0, 170, 0, 255),     IM_COL32(0, 170, 170, 255),
    IM_COL32(170, 0, 0, 255),     IM_COL32(170, 0, 170, 255),
    IM_COL32(255, 170, 0, 255),   IM_COL32(170, 170, 170, 255),
    IM_COL32(85, 85, 85, 255),    IM_COL32(85, 85, 255, 255),
    IM_COL32(85, 255, 85, 255),   IM_COL32(85, 255, 255, 255),
    IM_COL32(255, 85, 85, 255),   IM_COL32(255, 85, 255, 255),
    IM_COL32(255, 255, 85, 255),  IM_COL32(255, 255, 255, 255),
};

constexpr ImU32 kTextColor = IM_COL32(238, 240, 245, 255);
constexpr ImU32 kNameColor = IM_COL32(120, 190, 255, 255);
constexpr ImU32 kSuffixColor = IM_COL32(150, 158, 172, 255);

// Ancho de un mensaje repetido: " [xN]" (mismo formato que otros clientes).

std::string trimCopy(const std::string& s)
{
    size_t b = 0;
    size_t e = s.size();
    while (b < e && std::isspace((unsigned char)s[b]))
        ++b;
    while (e > b && std::isspace((unsigned char)s[e - 1]))
        --e;
    return s.substr(b, e - b);
}

// Quita los codigos § (UTF-8 0xC2 0xA7 o el byte suelto 0xA7).
std::string stripCodes(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i)
    {
        const unsigned char c = (unsigned char)text[i];
        if (c == 0xC2 && i + 1 < text.size() && (unsigned char)text[i + 1] == 0xA7)
        {
            i += 2;
            continue;
        }
        if (c == 0xA7)
        {
            ++i;
            continue;
        }
        out.push_back((char)c);
    }
    return out;
}

std::string normalize(const std::string& text)
{
    std::string out = trimCopy(stripCodes(text));
    for (char& c : out)
        c = (char)std::tolower((unsigned char)c);
    return out;
}

// Convierte el texto en runs con color/negrita ya resueltos. El tipo Run vive
// dentro del modulo; la plantilla permite construirlo aqui sin exponerlo.
template <typename RunT>
std::vector<RunT> parseRuns(const std::string& text, ImU32 base)
{
    std::vector<RunT> out;
    ImU32 color = base;
    bool bold = false;
    std::string cur;

    auto flush = [&]()
    {
        if (!cur.empty())
        {
            out.push_back(RunT{cur, (uint32_t)color, bold});
            cur.clear();
        }
    };

    for (size_t i = 0; i < text.size(); ++i)
    {
        const unsigned char c = (unsigned char)text[i];
        if (c == 0xC2 && i + 1 < text.size() && (unsigned char)text[i + 1] == 0xA7)
        {
            const char code = (char)std::tolower((unsigned char)text[i + 2 < text.size() ? i + 2 : i + 1]);
            i += 2;
            flush();
            if (code >= '0' && code <= '9')
                color = kPalette[code - '0'];
            else if (code >= 'a' && code <= 'f')
                color = kPalette[10 + (code - 'a')];
            else if (code == 'l')
                bold = true;
            else if (code == 'r')
            {
                color = base;
                bold = false;
            }
            continue;
        }
        if (c == 0xA7 && i + 1 < text.size())
        {
            const char code = (char)std::tolower((unsigned char)text[++i]);
            flush();
            if (code >= '0' && code <= '9')
                color = kPalette[code - '0'];
            else if (code >= 'a' && code <= 'f')
                color = kPalette[10 + (code - 'a')];
            else if (code == 'l')
                bold = true;
            else if (code == 'r')
            {
                color = base;
                bold = false;
            }
            continue;
        }
        cur.push_back((char)c);
    }
    flush();
    return out;
}

float measureRun(ImFont* font, ImFont* boldFont, float size, const std::string& s, bool bold)
{
    ImFont* f = (bold && boldFont) ? boldFont : font;
    if (!f)
        f = ImGui::GetFont();
    if (!f || s.empty())
        return 0.0f;
    return f->CalcTextSizeA(size, FLT_MAX, 0.0f, s.c_str(), s.c_str() + s.size()).x;
}

int filterChar(ImGuiInputTextCallbackData* data)
{
    const ImWchar c = data->EventChar;
    if (c == 0 || c == 0xA7 || c == 0x7F)
        return 1;
    if (c < 0x20 && c != 0x09)
        return 1;
    return 0;
}

// Nombre legible de una tecla para el ajuste Open Key.
const char* keyLabel(int vk)
{
    static char buf[16];
    if (vk <= 0)
        return "None";
    if (vk >= 'A' && vk <= 'Z')
    {
        buf[0] = (char)vk;
        buf[1] = '\0';
        return buf;
    }
    if (vk >= '0' && vk <= '9')
    {
        buf[0] = (char)vk;
        buf[1] = '\0';
        return buf;
    }
    if (vk >= VK_F1 && vk <= VK_F12)
    {
        snprintf(buf, sizeof(buf), "F%d", vk - VK_F1 + 1);
        return buf;
    }
    switch (vk)
    {
    case VK_SPACE: return "Space";
    case VK_TAB: return "Tab";
    case VK_RETURN: return "Enter";
    case VK_SHIFT: return "Shift";
    case VK_CONTROL: return "Ctrl";
    case VK_MENU: return "Alt";
    case VK_INSERT: return "Insert";
    case VK_DELETE: return "Delete";
    case VK_HOME: return "Home";
    case VK_END: return "End";
    case VK_PRIOR: return "Page Up";
    case VK_NEXT: return "Page Down";
    case VK_OEM_3: return "`";
    case VK_OEM_MINUS: return "-";
    case VK_OEM_PLUS: return "=";
    case VK_OEM_4: return "[";
    case VK_OEM_6: return "]";
    case VK_OEM_5: return "\\";
    case VK_OEM_1: return ";";
    case VK_OEM_7: return "'";
    case VK_OEM_COMMA: return ",";
    case VK_OEM_PERIOD: return ".";
    case VK_OEM_2: return "/";
    default: break;
    }
    snprintf(buf, sizeof(buf), "0x%02X", vk);
    return buf;
}

} // namespace

CustomChat::CustomChat()
    : Module("Custom Chat", "Replaces the vanilla chat with a custom history panel",
             Category::Interface, 0)
{
    markHasSettings();
}

std::string CustomChat::localName()
{
    if (!Game::get().localFound())
        return {};
    return Game::get().localPlayer().name();
}

// ---------------------------------------------------------------------------
// Captura de input
// ---------------------------------------------------------------------------

void CustomChat::openPanel(bool command)
{
    if (open_)
    {
        command_ = command;
        focusPending_ = true;
        return;
    }

    open_ = true;
    command_ = command;
    focusPending_ = true;
    openedAt_ = ImGui::GetTime();
    input_[0] = '\0';
    if (command)
    {
        input_[0] = '/';
        input_[1] = '\0';
    }
    scrollDirty_ = true;
    lastAtBottom_ = true;
    dbgFrames_ = 0;

    const ImGuiIO& io = ImGui::GetIO();
    MC_LOG("[CustomChat] open cmd=%d display=%.0fx%.0f mouseDrawCursor=%d", command ? 1 : 0,
           io.DisplaySize.x, io.DisplaySize.y, io.MouseDrawCursor ? 1 : 0);

    // Mismo principio que el menu INSERT: uiOwnsInput() pasa a true y el juego
    // pierde mouse/teclas por el gate de raw input. El puntero del juego NO se
    // toca: la UI dibuja su propio cursor (ver InputSystem, cursor virtual).
    menu::setUiCapture(true);
    captured_ = true;
    keygate::setArmed(true);
}

void CustomChat::closePanel()
{
    if (!open_)
        return;
    releaseCapture();
}

void CustomChat::releaseCapture()
{
    open_ = false;
    focusPending_ = false;
    command_ = false;
    input_[0] = '\0';

    // setUiCapture(false) devuelve el input al juego si ninguna otra fuente
    // (menu INSERT / editor de HUD) sigue reclamandolo.
    menu::setUiCapture(false);
    captured_ = false;
    keygate::setArmed(false);
    MC_LOG("[CustomChat] closed");
}

// ---------------------------------------------------------------------------
// Envio
// ---------------------------------------------------------------------------

void CustomChat::sendCurrent()
{
    std::string text = trimCopy(std::string(input_));
    if (text.empty())
    {
        closePanel();
        return;
    }

    const std::string source = localName();
    if (chatsend::send(text))
    {
        sentHistory_.push_back(text);
        if (sentHistory_.size() > 64)
            sentHistory_.pop_front();

        pushMessage(source, text, true);

        Echo echo;
        echo.text = normalize(text);
        echo.time = ImGui::GetTime();
        echoes_.push_back(echo);
        if (echoes_.size() > 16)
            echoes_.erase(echoes_.begin());
    }
    else
    {
        MC_LOG_ERROR("[CustomChat] send failed for '%s'", text.c_str());
    }

    closePanel();
}

// ---------------------------------------------------------------------------
// Historial
// ---------------------------------------------------------------------------

bool CustomChat::consumeEcho(const std::string& plain)
{
    if (plain.empty())
        return false;

    const double now = ImGui::GetTime();
    for (size_t i = 0; i < echoes_.size(); ++i)
    {
        if (echoes_[i].text == plain && (now - echoes_[i].time) <= 6.0)
        {
            echoes_.erase(echoes_.begin() + (ptrdiff_t)i);
            return true;
        }
    }
    return false;
}

void CustomChat::pushMessage(const std::string& source, const std::string& text, bool self)
{
    std::string plain = trimCopy(stripCodes(text));
    if (plain.empty())
        return;

    // El mismo mensaje llega por scrollback y por el HUD en el mismo frame.
    const std::string key = normalize(source) + "\x1f" + normalize(plain);
    if (std::find(frameSeen_.begin(), frameSeen_.end(), key) != frameSeen_.end())
        return;
    frameSeen_.push_back(key);

    // Eco del servidor de un mensaje que acabamos de enviar: ya esta en la
    // lista, no se muestra dos veces.
    if (consumeEcho(normalize(plain)))
        return;

    const double now = ImGui::GetTime();

    if (!history_.empty())
    {
        Entry& last = history_.back();
        if (last.source == source && last.plain == plain && last.self == self &&
            (now - last.lastSeen) < 60.0)
        {
            ++last.repeat;
            last.lastSeen = now;
            last.wrapRepeat = -1; // fuerza re-wrap con el sufijo
            scrollDirty_ = true;
            return;
        }
    }

    Entry e;
    e.source = source;
    e.plain = plain;
    e.self = self;
    e.repeat = 1;
    e.firstSeen = now;
    e.lastSeen = now;

    if (!self && !source.empty())
        e.runs.push_back(Run{"<" + source + "> ", (uint32_t)kNameColor, false});
    for (auto& r : parseRuns<Run>(text, kTextColor))
        e.runs.push_back(std::move(r));

    history_.push_back(std::move(e));
    while ((int)history_.size() > historySize_)
        history_.pop_front();

    scrollDirty_ = true;
}

void CustomChat::drain()
{
    if (!hideVanilla_ || !Game::get().localFound())
        return;

    Client client = Game::get().client();
    if (!client.valid())
        return;

    const uintptr_t helper = client.chatAddr();
    if (!helper || !mem::isReadable(helper, off::chain::ChatHudMessages + 0x10))
        return;

    frameSeen_.clear();

    // El HUD nativo lee la segunda lista: hay que vaciar las DOS para que no
    // quede nada dibujado por el juego.
    drainList(helper, off::chain::ChatMessages);
    drainList(helper, off::chain::ChatHudMessages);
}

void CustomChat::drainList(uintptr_t helper, uintptr_t listOffset)
{
    const uintptr_t base = helper + listOffset;

    uintptr_t begin = 0;
    uintptr_t end = 0;
    if (!mem::rawRead(&begin, base, sizeof(begin)) ||
        !mem::rawRead(&end, base + 8, sizeof(end)))
        return;
    if (!begin || end <= begin)
        return;

    const size_t stride = off::chat::MessageSize;
    const size_t bytes = (size_t)(end - begin);
    if (stride == 0 || (bytes % stride) != 0 || bytes > 0x8000)
        return;

    size_t count = bytes / stride;
    if (count > 64)
        count = 64;

    // La lista del ChatHelper es LIFO: el indice 0 es el mas reciente. Se
    // recorre al reves para agregar en orden cronologico.
    for (size_t i = count; i-- > 0;)
    {
        const uintptr_t entry = begin + i * stride;
        std::string source = mem::readString(entry + off::chat::MsgSourceName);
        std::string text = mem::readString(entry + off::chat::MsgText);
        if (text.empty())
            continue;
        pushMessage(source, text, false);
    }

    // Drenado atomico: size = 0 (equivalente a vector::clear()) sin tocar el
    // buffer ni la capacidad. Leer y vaciar es la misma operacion, asi no se
    // pierde ningun mensaje entre polls.
    mem::rawWrite(base + 8, &begin, sizeof(begin));
}

// ---------------------------------------------------------------------------
// Formato
// ---------------------------------------------------------------------------

void CustomChat::ensureLines(Entry& e, float width, float size)
{
    if (width <= 8.0f)
        width = 8.0f;

    if (e.wrapWidth == width && e.wrapSize == size && e.wrapRepeat == e.repeat &&
        !e.lines.empty())
        return;

    ImFont* font = dx11::gameFont();
    if (!font)
        font = ImGui::GetFont();
    ImFont* boldFont = dx11::gameFontBold();

    std::vector<Run> all = e.runs;
    if (e.repeat > 1)
    {
        char suffix[24];
        std::snprintf(suffix, sizeof(suffix), " [x%d]", e.repeat);
        all.push_back(Run{suffix, (uint32_t)kSuffixColor, false});
    }

    // Tokeniza en palabras y grupos de espacios: el wrap mide por palabra y
    // conserva el formato de cada trozo.
    std::vector<Run> words;
    for (const Run& r : all)
    {
        size_t i = 0;
        while (i < r.text.size())
        {
            const bool space = r.text[i] == ' ';
            size_t j = i;
            while (j < r.text.size() && (r.text[j] == ' ') == space)
                ++j;
            words.push_back(Run{r.text.substr(i, j - i), r.color, r.bold});
            i = j;
        }
    }

    e.lines.clear();
    std::vector<Run> line;
    float x = 0.0f;
    for (const Run& w : words)
    {
        const float ww = measureRun(font, boldFont, size, w.text, w.bold);
        const bool space = !w.text.empty() && w.text[0] == ' ';
        if (space)
        {
            if (line.empty())
                continue; // sin espacios al inicio de linea
        }
        else if (x > 0.0f && x + ww > width)
        {
            e.lines.push_back(line);
            line.clear();
            x = 0.0f;
        }
        line.push_back(w);
        x += ww;
    }
    if (!line.empty())
        e.lines.push_back(line);
    if (e.lines.empty())
        e.lines.push_back(std::vector<Run>{});

    e.wrapWidth = width;
    e.wrapSize = size;
    e.wrapRepeat = e.repeat;
}

float CustomChat::drawLine(ImDrawList* dl, float x, float y, float size,
                           const std::vector<Run>& line, float alpha, bool shadow)
{
    const float a = clampf(alpha, 0.0f, 1.0f);
    if (a <= 0.002f || !dl)
        return 0.0f;

    ImFont* font = dx11::gameFont();
    if (!font)
        font = ImGui::GetFont();
    ImFont* boldFont = dx11::gameFontBold();

    float cursor = x;
    for (const Run& r : line)
    {
        if (r.text.empty())
            continue;

        ImFont* f = (r.bold && boldFont) ? boldFont : font;
        if (!f)
            continue;

        ImU32 col = (ImU32)r.color;
        const int baseAlpha = (int)((col >> IM_COL32_A_SHIFT) & 0xFF);
        const ImU32 colA = (col & ~IM_COL32_A_MASK) |
                           ((ImU32)((float)baseAlpha * a) << IM_COL32_A_SHIFT);

        if (shadow)
        {
            const ImU32 sh = IM_COL32(0, 0, 0, (int)(165.0f * a));
            dl->AddText(f, size, ImVec2(cursor + 1.0f, y + 1.0f), sh,
                        r.text.c_str(), r.text.c_str() + r.text.size());
        }
        dl->AddText(f, size, ImVec2(cursor, y), colA,
                    r.text.c_str(), r.text.c_str() + r.text.size());

        cursor += f->CalcTextSizeA(size, FLT_MAX, 0.0f, r.text.c_str(),
                                   r.text.c_str() + r.text.size())
                      .x;
    }
    return cursor - x;
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------

void CustomChat::onEnable()
{
    // El ChatOpenHook del chat vanilla NO se instala: interceptar OpenChatScreen
    // y devolver 0 deja al cliente en "modo UI sin pantalla" (muestra su puntero
    // y deja de procesar mouse/scroll sin recuperarse). El panel se abre con la
    // hotkey propia y el chat nativo sigue operativo con T / /.
    if (!keygate::install())
        MC_LOG_ERROR("[CustomChat] key gate unavailable");
    keygate::setArmed(false);

    MC_LOG("[CustomChat] enabled (open key armed, vanilla chat untouched)");
}

void CustomChat::onDisable()
{
    releaseCapture();
    keygate::setArmed(false);
    echoes_.clear();
    frameSeen_.clear();
    MC_LOG("[CustomChat] disabled");
}

void CustomChat::onFrame(float dt)
{
    (void)dt;

    // Apertura por hotkey propia. El hook del chat nativo esta retirado, asi que
    // esta es la unica via: pulsar la tecla no altera el estado de UI del juego.
    // Nunca se abre encima del chat nativo (el juego ya tiene su pantalla y su
    // propio cursor) ni con el menu INSERT a la vista.
    if (openKey_ > 0 && openKey_ < 256)
    {
        static bool prevDown = false;
        const bool down = (GetAsyncKeyState(openKey_) & 0x8000) != 0;
        if (down && !prevDown && !open_ && !pickKey_ && !menu::visible() &&
            !Game::get().client().chatOpen())
            openPanel(false);
        prevDown = down;
    }

    drain();

    // Red de seguridad: la captura compartida deja al juego sin mouse. Si el
    // panel no esta abierto y la captura la reclamo ESTE modulo (cierre perdido,
    // fault, cierre del juego), se suelta aqui. No se toca la captura de otros
    // duenos (menu INSERT / editor de HUD).
    if (!open_ && captured_)
    {
        MC_LOG("[CustomChat] captura huerfana liberada");
        menu::setUiCapture(false);
        captured_ = false;
    }

    // Si se sale del mundo con el panel abierto, se suelta la captura.
    if (open_ && !Game::get().localFound())
        closePanel();
}

void CustomChat::onRender()
{
    ImGuiIO& io = ImGui::GetIO();
    if (io.DisplaySize.x <= 1.0f || io.DisplaySize.y <= 1.0f)
        return;

    const float target = open_ ? 1.0f : 0.0f;
    if (animations_)
        anim_ += (target - anim_) * clampf(io.DeltaTime * 18.0f, 0.0f, 1.0f);
    else
        anim_ = target;

    if (!open_ && anim_ <= 0.004f)
    {
        anim_ = 0.0f;
        return;
    }
    if (history_.empty() && !open_)
        return;

    // El HUD usa el foreground drawlist: se oculta mientras el menu esta
    // abierto para no pintarse por encima de sus ventanas.
    if (!open_ && (menu::visible() || menu::hudEditing()))
        return;

    const float alpha = animations_ ? clampf(anim_, 0.0f, 1.0f) : 1.0f;
    if (open_)
    {
        // El cursor lo gobierna el pipeline global de captura (InputSystem):
        // al abrir el panel guarda el cursor del juego y pone el Arrow del
        // CoreWindow. Forzar aqui io.MouseDrawCursor dibujaba una segunda
        // flecha (software) encima y el flag quedaba pegado al cerrar.
        renderPanel(alpha);
    }
    else
    {
        dbgFrames_ = 0;
        renderHud(alpha);
    }
}

void CustomChat::renderHud(float alpha)
{
    ImGuiIO& io = ImGui::GetIO();
    if (history_.empty())
        return;

    const float size = fontSize_;
    const float lineH = size * 1.35f;
    const float width = std::min(panelWidth_, io.DisplaySize.x - 24.0f);
    const double now = ImGui::GetTime();

    // Referencias a las lineas ya ajustadas, en orden cronologico.
    struct Ref
    {
        const std::vector<Run>* line;
        float alpha;
    };
    std::vector<Ref> refs;
    refs.reserve(64);

    for (auto& e : history_)
    {
        ensureLines(e, width, size);

        // Fade por antiguedad: los ultimos 4 s quedan opacos y despues se
        // desvanecen hasta desaparecer (el historial sigue en memoria).
        const double age = now - e.lastSeen;
        float a = 1.0f;
        if (age > 4.0)
            a = clampf(1.0f - (float)((age - 4.0) / 4.0), 0.0f, 1.0f);
        a *= clampf((float)(age / 0.12), 0.0f, 1.0f); // entrada
        a *= alpha;
        if (a <= 0.002f)
            continue;

        for (const auto& l : e.lines)
            refs.push_back(Ref{&l, a});
    }

    if (refs.empty())
        return;

    int start = (int)refs.size() - maxLines_;
    if (start < 0)
        start = 0;

    const float visible = (float)((int)refs.size() - start);
    float y = io.DisplaySize.y - 12.0f - visible * lineH;
    const float x = 12.0f;
    ImDrawList* dl = ImGui::GetForegroundDrawList();

    for (int i = start; i < (int)refs.size(); ++i)
    {
        drawLine(dl, x, y, size, *refs[(size_t)i].line, refs[(size_t)i].alpha, shadow_);
        y += lineH;
    }
}

void CustomChat::renderPanel(float alpha)
{
    ImGuiIO& io = ImGui::GetIO();

    // ESC cierra solo el panel (el juego no lo ve: KeyGate esta armado).
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
    {
        closePanel();
        return;
    }

    const float size = fontSize_;
    const float lineH = size * 1.35f;
    const float pad = 10.0f;
    const float width = std::min(panelWidth_, io.DisplaySize.x - 24.0f);
    const float bodyH = std::clamp(io.DisplaySize.y * 0.40f, 140.0f, 520.0f);
    const float inputH = lineH + 8.0f;
    const float height = bodyH + inputH + pad * 2.0f + 4.0f;
    const float x0 = 12.0f;
    const float y0 = io.DisplaySize.y - height - 12.0f;

    ImGui::SetNextWindowPos(ImVec2(x0, y0));
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, pad));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoNav;

    if (ImGui::Begin("##customchat", nullptr, flags))
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        widgets::AcrylicPanel(dl, ImVec2(x0, y0), ImVec2(x0 + width, y0 + height), 8.0f,
                              alpha, io.DisplaySize.x, io.DisplaySize.y, 30.0f, 14.0f);

        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::BeginChild("##cc_lines", ImVec2(0.0f, bodyH), false,
                          ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse);
        {
            ImDrawList* cdl = ImGui::GetWindowDrawList();
            const ImVec2 origin = ImGui::GetCursorScreenPos();
            const float textW = ImGui::GetContentRegionAvail().x;
            const double now = ImGui::GetTime();
            float y = origin.y;

            if (history_.empty())
            {
                cdl->AddText(ImVec2(origin.x, y), IM_COL32(200, 205, 215, 130),
                             "No messages yet - press T to type");
                ImGui::Dummy(ImVec2(1.0f, lineH));
            }

            for (auto& e : history_)
            {
                ensureLines(e, textW, size);
                const float appear = clampf((float)((now - e.lastSeen) / 0.12), 0.0f, 1.0f);
                const float a = alpha * appear;
                for (const auto& l : e.lines)
                {
                    drawLine(cdl, origin.x, y, size, l, a, shadow_);
                    y += lineH;
                    ImGui::Dummy(ImVec2(1.0f, lineH));
                }
            }

            // Navegacion del historial: rueda y teclado. El child lleva
            // NoScrollWithMouse, asi que el delta lo aplica SOLO este bloque:
            // no depende del hover (el cursor puede quedar fuera del panel) y
            // no hay doble conteo con el built-in. Mientras el usuario no lo
            // mueva, el panel sigue el fondo igual que el chat nativo.
            const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
            const float maxScroll = ImGui::GetScrollMaxY();
            float scroll = ImGui::GetScrollY();
            bool manual = false;

            const float wheel = ImGui::GetIO().MouseWheel;
            if (wheel != 0.0f)
            {
                scroll -= wheel * lineH * 3.0f;
                manual = true;
            }
            if (ImGui::IsKeyPressed(ImGuiKey_PageUp, true))
            {
                scroll -= bodyH * 0.85f;
                manual = true;
            }
            if (ImGui::IsKeyPressed(ImGuiKey_PageDown, true))
            {
                scroll += bodyH * 0.85f;
                manual = true;
            }
            if (ImGui::IsKeyPressed(ImGuiKey_Home, false))
            {
                scroll = 0.0f;
                manual = true;
            }
            if (ImGui::IsKeyPressed(ImGuiKey_End, false))
            {
                scroll = maxScroll;
                manual = true;
            }

            if (manual)
                ImGui::SetScrollY(clampf(scroll, 0.0f, maxScroll));
            else if (scrollDirty_ || lastAtBottom_)
                ImGui::SetScrollY(maxScroll);

            lastAtBottom_ = (ImGui::GetScrollMaxY() - ImGui::GetScrollY()) <= 1.0f;
            scrollDirty_ = false;

            // Telemetria de las primeras tres ventanas del panel: distingue
            // "sin contenido" (maxY=0) de "contenido pero el wheel no llega".
            if (dbgFrames_ < 3)
            {
                ++dbgFrames_;
                MC_LOG("[CustomChat] dbg f=%d hist=%d maxY=%.0f y=%.0f hover=%d wheel=%.2f "
                       "mouse=(%.0f,%.0f)",
                       dbgFrames_, (int)history_.size(), maxScroll, ImGui::GetScrollY(),
                       hovered ? 1 : 0, wheel, ImGui::GetIO().MousePos.x,
                       ImGui::GetIO().MousePos.y);
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleColor(); // ChildBg

        ImGui::Dummy(ImVec2(1.0f, 2.0f));

        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(1.0f, 1.0f, 1.0f, 0.055f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(1.0f, 1.0f, 1.0f, 0.085f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(1.0f, 1.0f, 1.0f, 0.11f));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 5.0f));

        ImFont* font = dx11::gameFont();
        if (font)
            ImGui::PushFont(font, size);

        if (focusPending_)
        {
            ImGui::SetKeyboardFocusHere();
            focusPending_ = false;
        }

        ImGui::SetNextItemWidth(-FLT_MIN);
        const bool submitted = ImGui::InputText(
            "##cc_input", input_, sizeof(input_),
            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackCharFilter,
            &filterChar);

        if (font)
            ImGui::PopFont();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);

        if (submitted)
            sendCurrent();
    }
    ImGui::End();

    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------

void CustomChat::drawSettings()
{
    widgets::CSlider("Font Size##cc", &fontSize_, 12.0f, 30.0f, "%.0f");
    widgets::CSlider("Panel Width##cc", &panelWidth_, 260.0f, 900.0f, "%.0f");
    widgets::CSlider("Max Lines##cc", &maxLines_, 3, 25, "%d");
    widgets::CSlider("History##cc", &historySize_, 50, 1000, "%d");

    widgets::Checkbox("Animations##cc", &animations_);
    widgets::Checkbox("Text Shadow##cc", &shadow_);
    widgets::Checkbox("Hide Vanilla Chat##cc", &hideVanilla_);

    // Open Key: se captura la siguiente tecla pulsada (ESC = sin tecla). El
    // juego no se apropia de esta tecla: solo abre el panel propio.
    ImGui::Text("Open Key: %s", keyLabel(openKey_));
    ImGui::SameLine();
    if (ImGui::Button(pickKey_ ? "Press a key...##cc" : "Set##cc"))
        pickKey_ = true;
    if (pickKey_)
    {
        for (int k = 1; k < 256; ++k)
        {
            if (k == VK_LBUTTON || k == VK_RBUTTON || k == VK_MBUTTON ||
                k == VK_XBUTTON1 || k == VK_XBUTTON2 || k == VK_INSERT)
                continue;
            if ((GetAsyncKeyState(k) & 0x8000) == 0)
                continue;
            openKey_ = (k == VK_ESCAPE) ? 0 : k;
            pickKey_ = false;
            break;
        }
    }

    if (ImGui::Button("Clear History##cc"))
    {
        history_.clear();
        echoes_.clear();
        frameSeen_.clear();
    }
    ImGui::TextDisabled("Open Key opens the custom panel (vanilla T stays with the game).");
    ImGui::TextDisabled("Enter sends, / starts a command, ESC closes.");
    ImGui::TextDisabled("Messages are drained from the native ChatHelper.");
}

nlohmann::json CustomChat::saveSettings() const
{
    nlohmann::json j;
    j["fontSize"] = fontSize_;
    j["panelWidth"] = panelWidth_;
    j["maxLines"] = maxLines_;
    j["historySize"] = historySize_;
    j["animations"] = animations_;
    j["shadow"] = shadow_;
    j["hideVanilla"] = hideVanilla_;
    j["openKey"] = openKey_;
    return j;
}

void CustomChat::loadSettings(const nlohmann::json& j)
{
    fontSize_ = j.value("fontSize", fontSize_);
    panelWidth_ = j.value("panelWidth", panelWidth_);
    maxLines_ = j.value("maxLines", maxLines_);
    historySize_ = j.value("historySize", historySize_);
    animations_ = j.value("animations", animations_);
    shadow_ = j.value("shadow", shadow_);
    hideVanilla_ = j.value("hideVanilla", hideVanilla_);
    openKey_ = j.value("openKey", openKey_);

    fontSize_ = clampf(fontSize_, 10.0f, 34.0f);
    panelWidth_ = clampf(panelWidth_, 200.0f, 1000.0f);
    maxLines_ = std::max(1, std::min(maxLines_, 40));
    historySize_ = std::max(20, std::min(historySize_, 2000));
    openKey_ = (openKey_ > 0 && openKey_ < 256) ? openKey_ : 0;
}

MC_REGISTER_MODULE(CustomChat);

}
