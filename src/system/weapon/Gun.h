#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>
#include "../../contract/AmmoType.h"
#include "../armor/ModuleLink.h"   // ModuleLink (模块坐标+健康)
#include "core/Constants.h"          // Const::PI

class Bullet;

// ============================================================
// Gun — 火炮模块
// ============================================================
// 自带多槽弹药库（弹种 + 数量都在本模块内，不走舰船级弹药分配器）。
// 只管冷却计时 + 消耗自带弹药 + 生成子弹。
// 不判断"是否应该开火", 不判断"瞄准方向", 不播放音效。
// ============================================================
class Gun {
public:
    // cooldown: 冷却时间(s), ownerType: 0=player 1=enemy
    // 炮口偏移 = 炮管长度 barrel.length_m（弹丸从炮口尖端出膛）
    Gun(float cooldown, int ownerType);
    // 带弹药槽的构造：初始化时自动装填 slots
    Gun(float cooldown, int ownerType,
        const std::vector<AmmoSlot>& slots);

    // ── 弹药槽管理 ──
    int  addAmmoSlot(const AmmoType& type, int capacity);  // 返回 slot 索引
    void selectSlot(int slot);        // 切换当前槽位（HUD 备弹点名入口）
    // 当前槽打不出（弹尽 / 槽死）→ 按槽序【循环】切到下一个可发的槽；返回是否切换。
    // ★ "自动"模式用：主炮打空自动换弹种（顺序 = 槽声明序）。
    bool advanceToUsableSlot();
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
    // fuseTime_s: 定时引信装订时间 (s)，由火控现算（预瞄命中时间 / 炮口→鼠标点距离÷弹速）。
    //             只对带战斗部的弹种有效；无弹头弹种一律为空值。
    bool tryFire(float dt,
                 sf::Vector2f hostPos, sf::Vector2f hostVel,
                 sf::Vector2f aimDir,
                 std::vector<Bullet>& bullets, int& bulletId,
                 float fuseTime_s = 0.f);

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

    // ── 挂架世界坐标 (未绑定 → 回退 fallback) ──
    // 瞄准方向应从炮台原点计算，而不是舰船中心。
    sf::Vector2f mountPoint(sf::Vector2f fallback) const {
        return m_module.bound() ? m_module.center() : fallback;
    }
    int boundModuleId() const { return m_module.moduleId; }   // 炮管取模块配色

    // ── 炮塔/炮管（旋转机制；渲染由 ShipRenderer 从本状态组装）──
    struct BarrelDef {
        float mountRotation_deg = 0.f;   // 炮台安装朝向（模块 rotation_deg）；射界零点
        float rotSpeed_dps      = 0.f;   // 旋转速度 (度/秒); 0 = 固定炮（只随船转,不主动追）
        float length_m          = 0.f;   // 炮管长度 (m)
        float radius_m          = 0.f;   // 炮管半径/半宽 (m)
        float arcStart_deg      = 0.f;   // 射界起点 (相对炮台朝向, 度)
        float arcEnd_deg        = 0.f;   // 射界终点 (相对炮台朝向, 度)
    };
    void configureBarrel(const BarrelDef& b) { m_barrel = b; m_localBearing = 0.f; }

    // 每帧步进炮管朝向目标世界角，受旋转速度 + 射界约束；返回本帧是否对准(可开火)。
    // 射界 = 从 arcStart 顺时针扫到 arcEnd 的区域（扫过坐标实现，支持任意 start/end、>180°、跨 wrap）。
    // 合法性: 单调移动在扫过坐标空间内，两端都在可用弧 → 永不进入禁射区。
    // tolRad: 门控容差 ±rad (默认 ±15°)。炮塔始终单调收敛到目标, 容差只决定 m_aligned/开火阈值,
    //         不会在容差处停车——越严只越晚放行(开火门控属舰船层, 由调用方按舰传容差)。
    bool trackTurret(float dt, float shipWorldAngleRad, float targetWorldAngleRad,
                     float tolRad = 15.f * 0.0174532925199f);
    bool isAligned() const { return m_aligned; }
    float localBearing() const { return m_localBearing; }   // rad, 相对炮台朝向
    const BarrelDef& barrel() const { return m_barrel; }
    // 炮口实际世界指向 (单位向量) = shipWorldAngle + mountRotation + localBearing
    // 开火沿此方向 (与炮管视觉一致)。
    sf::Vector2f barrelWorldDir(float shipWorldAngleRad) const {
        const float rad = shipWorldAngleRad
                        + m_barrel.mountRotation_deg * Const::PI / 180.f
                        + m_localBearing;
        return sf::Vector2f(std::cos(rad), std::sin(rad));
    }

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
    int   ownerType;
    float timer = 0.f;

    // ── 炮塔状态 ──
    BarrelDef m_barrel;
    float m_localBearing = 0.f;   // rad, 相对炮台朝向; 每帧 clamp 到射界
    bool  m_aligned = false;      // 上帧 trackTurret 判定是否对准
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

inline bool Gun::advanceToUsableSlot() {
    const int n = static_cast<int>(m_slots.size());
    if (n <= 1) return false;
    auto usable = [&](int i) {
        const Slot& s = m_slots[static_cast<size_t>(i)];
        return s.isAlive && s.current >= s.ammoType.ammoPerShot;
    };
    if (usable(m_currentSlot)) return false;   // 当前槽还能打 → 不切
    for (int k = 1; k < n; ++k) {
        const int i = (m_currentSlot + k) % n;
        if (usable(i)) { m_currentSlot = i; return true; }
    }
    return false;   // 全部不可发 → 保持不动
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
