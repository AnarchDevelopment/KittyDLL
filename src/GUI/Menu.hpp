#pragma once

struct ImDrawList;
struct ImVec2;

namespace mc::menu {

void handleInput();
void render();
bool visible();
float animationAlpha();
void requestClose();

// Rect de la ventana del menu (pixeles de pantalla). Actualizado por render().
void windowRect(ImVec2& outMin, ImVec2& outMax);

// Radio de esquina actual del panel glass (lo usa el composite Glass Fluent
// del BlurHelper para que el frost redondeado coincida con el borde ImGui).
float glassRadius();

// Cuerpo del menu Regular (GUI/MenuRegular.cpp). Lo llama render().
void renderRegular(float t);

// HUD Editor mode (boton center-bottom, no es un modulo)
void renderHudChrome();
bool hudEditing();
void setHudEditing(bool v);

// Captura de input compartida: cualquier panel propio (chat, etc.) la
// enciende mientras esta abierto. uiOwnsInput() es el OR de todas las
// fuentes y es lo que consultan el gate de raw input, el cursor y las
// teclas de texto. Nunca reemplaza a visible()/hudEditing(): se suma.
void setUiCapture(bool on);
bool uiCapture();
bool uiOwnsInput();

namespace detail {

float easeExpoOut(float t);

// Superficie glass del panel (sombra + scrim + strokes Fluent). El vidrio en
// si lo compone el BlurHelper en el backbuffer.
void glassSurface(ImDrawList* d, const ImVec2& mn, const ImVec2& mx, float rounding,
                  float alpha, const ImVec2& disp);

}

}
