#pragma once

namespace mc::chatopen {

enum class Request
{
    None = 0,
    Chat = 1,
    Command = 2,
};

// Arma/desarma la intercepcion. Con el modulo activo, las dos funciones de
// apertura del chat nativo devuelven 0 (no se crea el ChatScreen) y dejan una
// peticion pendiente para que el modulo abra su panel.
void setArmed(bool armed);
bool armed();

// Toma la peticion pendiente (la borra). Hilo de render.
Request consume();

bool install();
void uninstall();

}
