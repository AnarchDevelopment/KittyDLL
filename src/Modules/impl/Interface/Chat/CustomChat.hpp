#pragma once

#include "Modules/Module.hpp"

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace mc {

// Chat propio: reemplaza el ChatScreen nativo por un panel ImGui.
//
// - La apertura es por HOTKEY propia (Open Key). El ChatOpenHook que interceptaba
//   T y / se retiro: devolver 0 desde OpenChatScreen deja al cliente en "modo UI
//   sin pantalla" (puntero del sistema visible, mouse y scroll muertos) y no hay
//   forma de revertirlo desde la DLL. El chat nativo sigue funcionando con T.
// - El input lo captura el pipeline global: KeyGateHook neutraliza el teclado
//   del juego y menu::uiOwnsInput() anula el raw input (mouse/teclado) igual que
//   con el menu INSERT. El NUNCA bloquea la rueda. El cursor de la UI es el
//   virtual de InputSystem (el puntero real del CoreWindow no se toca).
// - Los mensajes se drenan del ChatHelper (scrollback + HUD) en el mismo paso,
//   asi que el HUD nativo queda vacio y no se pierde ninguno.
class CustomChat : public Module
{
public:
    CustomChat();

    void onEnable() override;
    void onDisable() override;
    void onFrame(float dt) override;
    void onRender() override;
    void drawSettings() override;

    nlohmann::json saveSettings() const override;
    void loadSettings(const nlohmann::json& j) override;

    bool capturesText() const override { return open_; }

private:
    // Fragmento de texto con formato ya resuelto (codigos § aplicados).
    struct Run
    {
        std::string text;
        uint32_t color = 0;
        bool bold = false;
    };

    struct Entry
    {
        std::string source;
        std::string plain;            // texto sin codigos: dedupe y eco
        std::vector<Run> runs;        // prefijo + texto formateado
        bool self = false;
        int repeat = 1;
        double firstSeen = 0.0;
        double lastSeen = 0.0;

        // Cache del ajuste de linea (se invalida al cambiar ancho/tamano/repeat).
        std::vector<std::vector<Run>> lines;
        float wrapWidth = 0.0f;
        float wrapSize = 0.0f;
        int wrapRepeat = 0;
    };

    struct Echo
    {
        std::string text;
        double time = 0.0;
    };

    void openPanel(bool command);
    void closePanel();
    // Suelta la captura compartida aunque el panel ya figure cerrado. Es la
    // ruta idempotente que se usa al deshabilitar el modulo y en el watchdog
    // del frame: la captura es un recurso global y no puede quedar pegada.
    void releaseCapture();
    void sendCurrent();

    void drain();
    void drainList(uintptr_t helper, uintptr_t listOffset);

    void pushMessage(const std::string& source, const std::string& text, bool self);
    bool consumeEcho(const std::string& plain);

    void ensureLines(Entry& e, float width, float size);
    float drawLine(struct ImDrawList* dl, float x, float y, float size,
                   const std::vector<Run>& line, float alpha, bool shadow);
    void renderHud(float alpha);
    void renderPanel(float alpha);

    std::string localName();

    // ---- estado de captura ----
    bool open_ = false;
    bool command_ = false;
    bool focusPending_ = false;
    // La captura global la reclama ESTE modulo (no el HUD editor ni el menu).
    // El watchdog solo libera si el dueno fue el chat.
    bool captured_ = false;
    // Capturando la tecla nueva de apertura desde los ajustes.
    bool pickKey_ = false;
    float anim_ = 0.0f;
    char input_[256] = {};
    double openedAt_ = 0.0;

    // ---- historial ----
    std::deque<Entry> history_;
    std::vector<Echo> echoes_;
    std::vector<std::string> frameSeen_;
    std::deque<std::string> sentHistory_;
    int sentCursor_ = -1;

    // ---- scroll ----
    bool lastAtBottom_ = true;
    bool scrollDirty_ = true;

    // ---- diagnostico ----
    int dbgFrames_ = 0;

    // ---- settings (ingles: el esquema del cliente es fijo) ----
    float fontSize_ = 17.0f;
    float panelWidth_ = 560.0f;
    int maxLines_ = 9;
    int historySize_ = 400;
    bool animations_ = true;
    bool shadow_ = true;
    bool hideVanilla_ = true;
    // VK de apertura del panel. 0 = deshabilitado.
    int openKey_ = 'Y';
};

}
