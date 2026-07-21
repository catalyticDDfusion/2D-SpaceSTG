#pragma once
#include <SFML/Graphics/Color.hpp>
#include <vector>

// ============================================================
// AmmoType — 弹种定义 (纯数据, header-only)
// ============================================================
struct AmmoType {
    const char* name     = "AP";
    float bulletSpeed    = 20000.f;   // 初速 (m/s)
    float mass           = 1.f;      // 弹丸质量 (kg)
    int   penetrationLevel = 0;       // 穿甲等级 (0=碰第一层就停)
    sf::Color color      = sf::Color::Green;
    int   ammoPerShot    = 1;        // 每次开火消耗几发 (霰弹/连发预留)
};

// ============================================================
// AmmoSlot — 弹药槽描述 (弹种 + 容量)
// ============================================================
struct AmmoSlot {
    AmmoType ammo;
    int      capacity = 10000;
};
