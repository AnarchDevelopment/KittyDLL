#pragma once

namespace mc::splash {

// Marca el instante en el que el DLL empieza a bootear (Bootstrap). El splash
// usa esa marca para mostrar "DLL Injected in Xms".
void markInjection();

// Fondo del splash: 0 = aleatorio (BG1/BG2), 1 = Kitty-bg1, 2 = Kitty-bg2.
// Se configura desde el modulo Interface y se persiste en su config.
void setBackground(int choice);
int background();

// Arranca el splash de carga. Se llama una sola vez, en el primer Present
// despues de inyectar (cuando ya hay device DX11 y contexto de ImGui).
void begin();

// true mientras el splash sigue ocupando la pantalla.
bool active();

// Avanza la linea de tiempo y dibuja el overlay. Pensado para llamarse en
// cada Present, justo despues de menu::render().
void frame();

}
