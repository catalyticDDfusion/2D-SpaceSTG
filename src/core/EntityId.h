#pragma once
#include <cstdint>

// ============================================================
// EntityId — 实体唯一标识符
// ============================================================
// 用于替代裸指针引用实体（如 Missile 追踪目标）。
// 0 = 无效 / 无目标。
// 实体销毁时，Game 通过查找表清理引用，避免悬空指针。
// ============================================================

using EntityId = uint32_t;

constexpr EntityId INVALID_ENTITY = 0;

enum class EntityType : uint8_t {
    Player,
    Enemy,
    Missile,
    Bullet,
};
