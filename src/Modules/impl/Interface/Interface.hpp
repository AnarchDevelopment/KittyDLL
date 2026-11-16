#pragma once
#include "Modules/Module.hpp"

namespace mc {

// El cliente tiene un unico estilo de GUI (el menu "Regular", ver
// GUI/MenuRegular.cpp). Este modulo solo expone ajustes visuales globales:
// acento, redondeo, espaciado y tipografia.
class InterfaceModule : public Module
{
public:
    InterfaceModule();
    void drawSettings() override;
    nlohmann::json saveSettings() const override;
    void loadSettings(const nlohmann::json& j) override;
};

}
