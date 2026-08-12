#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>
#include "AmmoType.h"
#include "../armor/ModuleLink.h"   // ModuleLink (模块坐标+健康)

class Bullet;

// ============================================================
// Gun — 火炮模块
// ============================================================
// 自带多槽弹药库，不依赖外部 Magazine/AmmoDistributor。
// 只管冷却计时 + 消耗自带弹药 + 生成子弹。
// 不判断"是否应该开火", 不判断"瞄准方向", 不播放音效。
// ============================================================
class Gun {
public:
    // cooldown: 冷却时间(s), muzzleDist: 炮口偏移(m), ownerType: 0=player 1=enemy
    Gun(float cooldown, float muzzleDist, int ownerType);
    // 带弹药槽的构造：初始化时自动装填 slots
    Gun(float cooldown, float muzzleDist, int ownerType,
        const std::vector<AmmoSlot>& slots);

    // ── 弹药槽管理 ──
    int  addAmmoSlot(const AmmoType& type, int capacity);  // 返回 slot 索引
    void selectSlot(int slot);        // 切换当前槽位
    int  currentSlot() const { return m_currentSlot; }
    int  getSlotCount() const { return static_cast<int>(m_slots.size()); }

    const AmmoType& getAmmoType(int slot) const;
    int  getAmmoCount(int slot)    const;
    int  getAmmoCapacity(int slot) const;
    bool isSlotAlive(int slot)     const;
    void setSlotAlive(int slot, bool alive);
    void reload(int slot, int n);

    // ── 尝试开火（使用当前选中槽位）──
    // aimDir: 单位向量。返回 true = 本帧成功开火。
    bool tryFire(float dt,
                 sf::Vector2f hostPos, sf::Vector2f hostVel,
                 sf::Vector2f aimDir,
                 std::vector<Bullet>& bullets, int& bulletId);

    // ── 当前槽位查询 ──
    float getBulletSpeed()  const;
    const AmmoType* getAmmoTypePtr() const;
    int   getAmmoCount()    const;
    int   getAmmoCapacity() const;
    float getTimer()        const { return timer; }
    float getCooldown()     const { return cooldown; }

    // ── 模块存活 ──
    // 绑定模块后存活 = 自带开关 && 模块未摧毁 (模块是单一事实源)
    bool isAlive() const { return m_alive && !m_module.destroyed(); }
    void setAlive(bool a) { m_alive = a; }

    // ── 模块绑定 (所属挂架: 坐标 + 健康) ──
    void bindModule(ArmorSystem* a, int moduleId) { m_module.bind(a, moduleId); }
    bool isModuleBound() const { return m_module.bound(); }

private:
    struct Slot {
        AmmoType ammoType;
        int current  = 0;
        int capacity = 0;
        bool isAlive = true;
    };
    std::vector<Slot> m_slots;
    int   m_currentSlot = 0;
    bool  m_alive = true;
    ModuleLink m_module;   // 所属模块挂架 (未绑定 = 独立行为)
    float cooldown;
    float muzzleDist;
    int   ownerType;
    float timer = 0.f;
};

// ============================================================
// 内联实现 — 弹药槽管理 (轻量逻辑)
// ============================================================

inline int Gun::addAmmoSlot(const AmmoType& type, int capacity) {
    Slot s;
    s.ammoType = type;
    s.current  = capacity;
    s.capacity = capacity;
    m_slots.push_back(s);
    return static_cast<int>(m_slots.size()) - 1;
}

inline void Gun::selectSlot(int slot) {
    if (slot >= 0 && slot < static_cast<int>(m_slots.size()))
        m_currentSlot = slot;
}

inline const AmmoType& Gun::getAmmoType(int slot) const {
    static AmmoType dummy;
    if (slot < 0 || slot >= static_cast<int>(m_slots.size())) return dummy;
    return m_slots[slot].ammoType;
}

inline int Gun::getAmmoCount(int slot) const {
    if (slot < 0 || slot >= static_cast<int>(m_slots.size())) return 0;
    return m_slots[slot].current;
}

inline int Gun::getAmmoCapacity(int slot) const {
    if (slot < 0 || slot >= static_cast<int>(m_slots.size())) return 0;
    return m_slots[slot].capacity;
}

inline bool Gun::isSlotAlive(int slot) const {
    if (slot < 0 || slot >= static_cast<int>(m_slots.size())) return false;
    return m_slots[slot].isAlive;
}

inline void Gun::setSlotAlive(int slot, bool alive) {
    if (slot < 0 || slot >= static_cast<int>(m_slots.size())) return;
    m_slots[slot].isAlive = alive;
}

inline void Gun::reload(int slot, int n) {
    if (slot < 0 || slot >= static_cast<int>(m_slots.size())) return;
    m_slots[slot].current += n;
    if (m_slots[slot].current > m_slots[slot].capacity)
        m_slots[slot].current = m_slots[slot].capacity;
}

inline int Gun::getAmmoCount() const {
    if (m_currentSlot < 0 || m_currentSlot >= static_cast<int>(m_slots.size())) return 0;
    if (!m_slots[m_currentSlot].isAlive) return 0;
    return m_slots[m_currentSlot].current;
}

inline int Gun::getAmmoCapacity() const {
    if (m_currentSlot < 0 || m_currentSlot >= static_cast<int>(m_slots.size())) return 0;
    return m_slots[m_currentSlot].capacity;
}
