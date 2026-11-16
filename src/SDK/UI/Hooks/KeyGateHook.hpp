#pragma once

namespace mc::keygate {

// Neutraliza los mensajes de teclado en el pump del juego (Peek/GetMessage)
// mientras la GUI propia es duena del input. El texto del panel sigue llegando
// por los eventos del CoreWindow: solo se corta el camino que usa el juego.
bool install();
void uninstall();

// Armar al abrir el panel; al desarmar queda una gracia corta para que el
// KEYDOWN de salida no despierte la pausa del juego.
void setArmed(bool armed);

bool installed();

}
