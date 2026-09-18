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
// 多槽混装：每槽 = 一个弹种（MissileAmmoType 拷贝，warhead 运行时注入）+ 数量。
// 纯存储，无分配逻辑；发射侧按 LaunchCommand.missileId 精确扣槽。
// ============================================================
class MissileMagazine {
public:
    struct Slot {
        MissileAmmoType ammo;   // 弹种（含 warheadDef；warhead 由装配器注入）
        int count    = 0;       // 当前余量
        int capacity = 0;       // 装填量
    };

    MissileMagazine() = default;

    // 逐槽装填（Build 装配时调用）：弹种拷贝 + 装 n 枚
    // ★ 导引率/引信/炸距不随槽 —— 唯一来源是 ShipCommand::MissileTuning（cmd 层）。
    void addSlot(const MissileAmmoType& type, int n) {
        Slot s;
        s.ammo     = type;
        s.count    = n;
        s.capacity = n;
        m_slots.push_back(std::move(s));
    }

    // 该槽能否消耗 n 枚（弹架存活 && 槽余量足够）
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

    // 按弹种 id 找槽索引；找不到返回 -1
    int slotByMissileId(const char* id) const {
        if (!id) return -1;
        for (int i = 0; i < static_cast<int>(m_slots.size()); ++i)
            if (m_slots[i].ammo.id && std::strcmp(m_slots[i].ammo.id, id) == 0) return i;
        return -1;
    }

    // 第一个"余量足够消耗 n"的槽索引；无条件第一可发射槽则传 n=1。无则 -1
    int firstAvailableSlot(int n = 1) const {
        for (int i = 0; i < static_cast<int>(m_slots.size()); ++i)
            if (m_alive && m_slots[i].count >= n) return i;
        return -1;
    }

    // ── 查询 ──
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
    int  totalCount() const {   // Σ 各槽余量（旧 getCount 的替代）
        int t = 0; for (const auto& s : m_slots) t += s.count; return t;
    }
    bool isAlive() const { return m_alive && !m_module.destroyed(); }
    void setAlive(bool a) { m_alive = a; }

    // ── 模块绑定 (弹药库挂架: 健康) ──
    void bindModule(ArmorSystem* a, int moduleId) { m_module.bind(a, moduleId); }

private:
    std::vector<Slot> m_slots;
    bool     m_alive   = true;
    ModuleLink m_module;   // 弹药库所属模块
};
