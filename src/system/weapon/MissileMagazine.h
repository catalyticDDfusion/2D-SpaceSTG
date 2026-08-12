#pragma once
#include "MissileAmmoType.h"
#include "../armor/ModuleLink.h"   // ModuleLink (模块坐标+健康)

// ============================================================
// MissileMagazine — 导弹储存舱模块
// ============================================================
// 船上物理实体：储存导弹，可被摧毁。
// 多个 MissileLauncher 可共享同一个 MissileMagazine。
// 单弹种，纯存储，无分配逻辑。
// ============================================================
class MissileMagazine {
public:
    MissileMagazine() = default;

    void init(const MissileAmmoType& type, int capacity) {
        m_ammoType = type;
        m_count    = capacity;
        m_capacity = capacity;
    }

    bool canSpend(int n) const { return m_alive && m_count >= n; }
    void spend(int n) { if (canSpend(n)) m_count -= n; }
    void reload(int n) {
        m_count += n;
        if (m_count > m_capacity) m_count = m_capacity;
    }

    const MissileAmmoType& getAmmoType() const { return m_ammoType; }
    int  getCount()    const { return m_count; }
    int  getCapacity() const { return m_capacity; }
    bool isAlive()     const { return m_alive && !m_module.destroyed(); }
    void setAlive(bool a)    { m_alive = a; }

    // ── 模块绑定 (弹药库挂架: 健康) ──
    void bindModule(ArmorSystem* a, int moduleId) { m_module.bind(a, moduleId); }

private:
    MissileAmmoType m_ammoType;
    int m_count    = 0;
    int m_capacity = 0;
    bool m_alive   = true;
    ModuleLink m_module;   // 弹药库所属模块
};
