#pragma once
#include "../../contract/MissileAmmoType.h"
#include "../armor/ModuleLink.h"   // ModuleLink (模块坐标+健康)
#include <vector>
#include <cstring>

// ============================================================
// MissileMagazine — 导弹储存舱模块
// ============================================================
class MissileMagazine {
public:
    struct Slot {
        MissileAmmoType ammo;   // 弹种（含弹头名；表项由 Missile 发射时自取）
        int count    = 0;       // 当前余量
        int capacity = 0;       // 装填量
    };

    MissileMagazine() = default;

    void addSlot(const MissileAmmoType& type, int n) {
        Slot s;
        s.ammo     = type;
        s.count    = n;
        s.capacity = n;
        m_slots.push_back(std::move(s));
    }

    bool canSpendAt(int slot, int n) const {
        return isAlive() && slot >= 0 && slot < static_cast<int>(m_slots.size())
            && m_slots[slot].count >= n;
    }
    void spendAt(int slot, int n) {
        if (canSpendAt(slot, n)) m_slots[slot].count -= n;
    }

    int getSlotCount() const { return static_cast<int>(m_slots.size()); }
    const MissileAmmoType* getSlotAmmo(int slot) const {
        return (slot >= 0 && slot < static_cast<int>(m_slots.size())) ? &m_slots[slot].ammo : nullptr;
    }
    int getSlotCount(int slot) const {
        return (slot >= 0 && slot < static_cast<int>(m_slots.size())) ? m_slots[slot].count : 0;
    }
    int getSlotCapacity(int slot) const {
        return (slot >= 0 && slot < static_cast<int>(m_slots.size())) ? m_slots[slot].capacity : 0;
    }
    int  totalCount() const {
        int t = 0; for (const auto& s : m_slots) t += s.count; return t;
    }
    bool isAlive() const { return m_alive && !m_module.destroyed(); }

    void bindModule(ArmorSystem* a, int moduleId) { m_module.bind(a, moduleId); }

private:
    std::vector<Slot> m_slots;
    bool     m_alive   = true;
    ModuleLink m_module;   // 弹药库所属模块
};
