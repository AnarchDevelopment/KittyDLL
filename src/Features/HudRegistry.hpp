#pragma once

#include <imgui.h>
#include <nlohmann/json.hpp>
#include <string>
#include <unordered_map>
#include <vector>
#include <fstream>

namespace mc::hud {

struct Element
{
    std::string id;
    ImVec2 pos = ImVec2(0, 0);
    ImVec2 size = ImVec2(0, 0);
    ImVec2 defaultPos = ImVec2(0, 0);
    bool visible = false;
    // Escala editable desde el HUD editor (handle de la esquina inferior
    // derecha). Solo los elementos que la respetan se marcan `resizable`.
    float scale = 1.0f;
    bool resizable = false;
};

class Registry
{
public:
    static Registry& get()
    {
        static Registry instance;
        return instance;
    }

    void setConfigPath(const std::string& path) { configPath_ = path; }

    // El modulo llama esto cada frame para reportar su rect y recibir la pos.
    // `resizable` habilita el handle de escala del HUD editor.
    ImVec2 report(const std::string& id, const ImVec2& defaultPos, const ImVec2& size,
                  bool resizable = false)
    {
        ensureLoaded();

        Element* e = find(id);
        if (!e)
        {
            Element ne;
            ne.id = id;
            ne.pos = defaultPos;
            ne.defaultPos = defaultPos;

            auto it = savedPos_.find(id);
            if (it != savedPos_.end())
                ne.pos = ImVec2(it->second.first, it->second.second);

            auto si = savedScale_.find(id);
            if (si != savedScale_.end())
                ne.scale = si->second;

            ne.size = size;
            ne.visible = true;
            ne.resizable = resizable;
            elements_.push_back(ne);
            return ne.pos;
        }

        e->size = size;
        e->visible = true;
        e->resizable = resizable;
        return e->pos;
    }

    // Escala del elemento (1.0 si nunca se toco). Los modulos multiplican sus
    // tamanos de fuente/padding por este valor.
    float scale(const std::string& id)
    {
        ensureLoaded();
        Element* e = find(id);
        if (e)
            return e->scale;
        auto it = savedScale_.find(id);
        return it != savedScale_.end() ? it->second : 1.0f;
    }

    Element* find(const std::string& id)
    {
        for (auto& e : elements_)
            if (e.id == id)
                return &e;
        return nullptr;
    }

    Element* hitTest(const ImVec2& mouse)
    {
        for (auto& e : elements_)
        {
            if (!e.visible || e.size.x <= 0)
                continue;
            if (mouse.x >= e.pos.x && mouse.x <= e.pos.x + e.size.x &&
                mouse.y >= e.pos.y && mouse.y <= e.pos.y + e.size.y)
                return &e;
        }
        return nullptr;
    }

    std::vector<Element>& all() { return elements_; }

    void save()
    {
        if (configPath_.empty())
            return;

        nlohmann::json j;
        for (auto& e : elements_)
        {
            if (e.id.empty())
                continue;
            j[e.id] = {{"x", e.pos.x}, {"y", e.pos.y}, {"scale", e.scale}};
        }

        // Tambien guardar elementos que ya no estan visibles pero tuvieron
        // posicion guardada (para que no se pierdan al cambiar de modo)
        for (auto& [id, pos] : savedPos_)
        {
            if (!j.contains(id))
                j[id] = {{"x", pos.first}, {"y", pos.second}, {"scale", scaleOf(id)}};
        }

        std::ofstream out(configPath_);
        if (out.is_open())
        {
            out << j.dump(4);
            out.close();
        }

        // La copia en memoria pasa a ser la referencia guardada.
        for (auto& e : elements_)
        {
            savedPos_[e.id] = {e.pos.x, e.pos.y};
            savedScale_[e.id] = e.scale;
        }
    }

    // Vuelve todo a la posicion inicial y escala 1 (boton "Reset positions").
    void reset()
    {
        for (auto& e : elements_)
        {
            e.pos = e.defaultPos;
            e.scale = 1.0f;
        }
        savedPos_.clear();
        savedScale_.clear();
        save();
    }

private:
    float scaleOf(const std::string& id)
    {
        Element* e = find(id);
        if (e)
            return e->scale;
        auto it = savedScale_.find(id);
        return it != savedScale_.end() ? it->second : 1.0f;
    }

    void ensureLoaded()
    {
        if (loaded_)
            return;
        loaded_ = true;

        if (configPath_.empty())
            return;

        std::ifstream in(configPath_);
        if (!in.is_open())
            return;
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        auto j = nlohmann::json::parse(text, nullptr, false);
        if (!j.is_object())
            return;

        for (auto it = j.begin(); it != j.end(); ++it)
        {
            try
            {
                float x = it.value().value("x", 0.0f);
                float y = it.value().value("y", 0.0f);
                float s = it.value().value("scale", 1.0f);
                savedPos_[it.key()] = {x, y};
                savedScale_[it.key()] = s < 0.2f ? 0.2f : (s > 5.0f ? 5.0f : s);
            }
            catch (...)
            {
            }
        }
    }

    std::string configPath_;
    std::vector<Element> elements_;
    std::unordered_map<std::string, std::pair<float, float>> savedPos_;
    std::unordered_map<std::string, float> savedScale_;
    bool loaded_ = false;
};

}
