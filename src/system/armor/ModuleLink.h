#pragma once
#include "ArmorSystem.h"

// ============================================================
// ModuleLink — 硬件 → 所属模块的物理接口
// ============================================================
struct ModuleLink {
    ArmorSystem* armor    = nullptr;
    int          moduleId = -1;

    void bind(ArmorSystem* a, int id) { armor = a; moduleId = id; }
    void unbind() { armor = nullptr; moduleId = -1; }

    bool bound()    const { return armor && moduleId >= 0; }
    bool destroyed() const { return bound() && armor->IsModuleDestroyed(moduleId); }
    bool damaged()   const { return bound() && armor->IsModuleDamaged(moduleId); }
    bool alive()     const { return bound() ? !destroyed() : true; }

    sf::Vector2f center() const {
        return bound() ? armor->GetModuleWorldCenter(moduleId) : sf::Vector2f{};
    }
};
