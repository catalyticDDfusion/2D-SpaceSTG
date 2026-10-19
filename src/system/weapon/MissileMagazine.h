#pragma once
#include "../../contract/MissileAmmoType.h"
#include "../armor/ModuleLink.h"   // ModuleLink (模块坐标+健康)
#include <vector>
#include <cstring>

// ============================================================
// MissileMagazine — 导弹储存舱模块
// ============================================================
// 船上物理实体：储存导弹，可被摧毁。
// 多个 MissileLauncher 可共享同一个 MissileMagazine。
// 多槽混装：每槽 = 一个弹种（MissileAmmoType 拷贝）+ 数量。
// 纯存储，无分配逻辑；发射侧按 LaunchCommand.missileId 精确扣槽。
// ============================================================
class MissileMagazine {
public:
    struct Slot {
        MissileAmmoType ammo;   // 弹种（含弹头名；表项由 Missile 发射时自取）
        int count    = 0;       // 当前余量
        int capacity = 0;       // 装填量
    };

    MissileMagazine() = default;

    // 逐槽装填（Build 装配时调用）：弹种拷贝 + 装 n 枚
    // ★ 弹种参数（导引率/引信/炸距/战斗部）全在弹种里，槽只持有弹种与数量。
    void addSlot(const MissileAmmoType& type, int n) {
        Slot s;
        s.ammo     = type;
        s.count    = n;
        s.capacity = n;
        m_slots.push_back(std::move(s));
    }

    bool canSpendAt(int slot, int n) const {
        return m_alive && slot >= 0 && slot < static_cast<int>(m_slots.size())
            && m_slots[slot].count >= n;
    }
    void spendAt(int slot, int n) {
        if (canSpendAt(slot, n)) m_slots[slot].count -= n;
    }
    void reloadAt(int slot, int n) {
        if (slot >= 0 && slot < static_cast<int>(m_slots.size())) {
            auto& s = m_slots[slot];
            s.count += n;
            if (s.count > s.capacity) s.count = s.capacity;
        }
    }

    int slotByMissileId(const char* id) const {
        if (!id) return -1;
        for (int i = 0; i < static_cast<int>(m_slots.size()); ++i)
            if (m_slots[i].ammo.id && std::strcmp(m_slots[i].ammo.id, id) == 0) return i;
        return -1;
    }

    int getSlotCount() const { return static_cast<int>(m_slots.size()); }
    const MissileAmmoType* getSlotAmmo(int slot) const {
        return (slot >= 0 && slot < static_cast<int>(m_slots.size())) ? &m_slots[slot].ammo : nullptr;
    }
    int getSlotCount(int slot) const {
        return (slot >= 0 && slot < static_cast<int>(m_slots.size())) ? m_slots[slot].count : 0;
    }
    int getSlotCapacity(int slot) const {   // 槽装填量
        return (slot >= 0 && slot < static_cast<int>(m_slots.size())) ? m_slots[slot].capacity : 0;
    }
    int  totalCount() const {   // Σ 各槽余量
        int t = 0; for (const auto& s : m_slots) t += s.count; return t;
    }
    bool isAlive() const { return m_alive && !m_module.destroyed(); }
    void setAlive(bool a) { m_alive = a; }

    void bindModule(ArmorSystem* a, int moduleId) { m_module.bind(a, moduleId); }

private:
    std::vector<Slot> m_slots;
    bool     m_alive   = true;
    ModuleLink m_module;   // 弹药库所属模块
};
