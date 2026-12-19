#pragma once
#include <SFML/System/Vector2.hpp>
#include <list>
#include <utility>
#include <vector>
#include "../../contract/MissileAmmoType.h"
#include "../../shipyard/VlsLayout.h"
#include "../armor/ModuleLink.h"

class Missile;
class Body;

// ============================================================
// VlsLauncher — 垂直发射器
// ============================================================
// 坑位逐格存 (弹种, 数量)；装配期按装填表重排，运行期坑位是权威。
// 发射面 = 模块锚点边（局部 y=0），出筒方向 = 发射面法线（局部 −y）。
// 坑位序号：先纵向后横向（idx = 横向 × cellsDeep + 纵向）；纵向在屏幕上只投影。
// ============================================================
class VlsLauncher {
public:
    struct Config {
        VlsDef def;                // 几何 + 弹射方式 + 冷却 + 装填表（装配期已重排）
        int    ownerType = 0;
        sf::Vector2f localRoot{0.f, 0.f};   // 发射面中心（锚点）在装甲局部系
        float  rotation_deg = 0.f;          // 模块安装朝向（绕锚点）
    };
    struct Cell {
        int loadIdx  = -1;         // 装填表下标（弹种对象留在 VlsDef::load，坑位不拷贝）
        int count    = 0;          // 当前余量
        int capacity = 0;          // 该弹种在本坑的满装量（并列 × 层）
    };

    VlsLauncher() = default;
    explicit VlsLauncher(const Config& cfg);

    void bindModule(ArmorSystem* a, int moduleId) { m_module.bind(a, moduleId); }

    bool isAlive() const { return m_module.alive(); }
    bool canTake(const char* missileId) const {
        return isAlive() && canFire() && hasAmmoFor(missileId);
    }
    // 只判断弹种/余量，不看冷却：首选垂发冷却时应等待，而不是改投备选。
    bool hasAmmoFor(const char* missileId) const {
        return findCell(missileId) >= 0;
    }
    // 发射面法向（单位向量，世界坐标）。
    sf::Vector2f launchDirectionWorld() const { return worldDir(); }

    int   cellsAcross() const { return m_cfg.cellsAcross; }
    int   cellsDeep()   const { return m_cfg.cellsDeep; }
    float cellWidth_m() const { return m_cfg.cellWidth_m; }
    int   cellCount()   const { return static_cast<int>(m_cells.size()); }
    const Cell& cell(int i) const {
        static const Cell empty{};
        return (i >= 0 && i < cellCount()) ? m_cells[static_cast<size_t>(i)] : empty;
    }
    // 坑位装填的弹种（指向 VlsDef::load 里的驻留对象；空坑 → nullptr）。
    const MissileAmmoType* cellAmmo(int i) const;

    int totalRounds() const;
    int totalOf(const char* missileId) const;     // 剩余总弹药数量（按弹种）
    int capacityOf(const char* missileId) const;  // 满装量（按弹种）

    void advance(float dt) { m_timer += dt; }
    bool canFire() const   { return m_timer >= m_cfg.cooldown_s; }
    void clampTimerIdle()  { if (m_timer > m_cfg.cooldown_s) m_timer = m_cfg.cooldown_s; }

    // 第一个装填该弹种且有余量的坑位（-1 = 无）。
    int findCell(const char* missileId) const;

    // 发射一发：从该坑位出筒（初速 = 母舰速度 + 法线 × 弹射初速），扣坑位与总数。
    bool fire(const LaunchCommand& cmd, Body* target, sf::Vector2f hostVel,
              std::list<Missile>& missiles);

private:
    sf::Vector2f localPoint(float lx, float ly) const;  // 模块局部 → 装甲局部
    sf::Vector2f mountPoint() const;             // 发射面中心（锚点）世界坐标
    sf::Vector2f worldDir() const;               // 发射面法线世界方向
    sf::Vector2f cellSpawn(int cellIdx) const;   // 坑口出生点（世界）

    VlsDef      m_cfg;
    std::vector<Cell> m_cells;
    std::vector<std::pair<const char*, int>> m_totals;   // 剩余总弹药数量（id → 发数）
    ModuleLink  m_module;
    int   m_ownerType = 0;
    sf::Vector2f m_localRoot{0.f, 0.f};
    float m_rotRad = 0.f;
    float m_timer = 0.f;
};
