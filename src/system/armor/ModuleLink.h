#pragma once
#include "ArmorSystem.h"

// ============================================================
// ModuleLink — 硬件 → 所属模块的物理接口
// ============================================================
// 硬件持有一个 ModuleLink，向模块查询两样东西：
//   1. 世界坐标  (GetModuleWorldCenter) — 开火/喷射/抽取的挂架点
//   2. 健康状态  (IsModuleDestroyed / IsModuleDamaged)
// 未绑定 (armor==nullptr) 时硬件保持独立行为 (hostPos 参数 / 自带 alive)，
// 这样敌人或未配模块的船不受影响。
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

    // 挂架世界坐标 (未绑定时返回原点, 调用方应回退到 hostPos)
    sf::Vector2f center() const {
        return bound() ? armor->GetModuleWorldCenter(moduleId) : sf::Vector2f{};
    }
};
