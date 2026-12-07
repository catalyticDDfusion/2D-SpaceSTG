#include "VlsLauncher.h"
#include "../../entities/Missile.h"
#include "core/audio/music.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

// 坑口出生点沿发射面外偏 1cm：避开与自身装甲共面（与编辑器吸附外偏同值）。
constexpr float kVlsSpawnClearance_m = 0.01f;

}  // namespace

VlsLauncher::VlsLauncher(const Config& cfg)
    : m_cfg(cfg.def)
    , m_ownerType(cfg.ownerType)
    , m_localRoot(cfg.localRoot)
    , m_rotRad(cfg.rotation_deg * 3.14159265358979f / 180.f)
    , m_timer(std::max(0.001f, cfg.def.cooldown_s))
{
    m_cfg.cellsAcross = std::max(1, m_cfg.cellsAcross);
    m_cfg.cellsDeep   = std::max(1, m_cfg.cellsDeep);
    m_cfg.cellWidth_m = std::max(0.01f, m_cfg.cellWidth_m);
    m_cfg.cellDepth_m = std::max(0.01f, m_cfg.cellDepth_m);
    m_cfg.cooldown_s  = std::max(0.001f, m_cfg.cooldown_s);

    // 装配期重排坑位布局（布局只由几何 + 装填表决定，不入存档）。
    std::vector<VlsLayout::CellSpec> layout;
    VlsLayout::Repack(m_cfg, &layout);
    m_cells.resize(layout.size());
    for (size_t i = 0; i < layout.size(); ++i) {
        const int li = layout[i].loadIdx;   // 装填表下标（-1 = 空坑）
        m_cells[i].loadIdx  = li;
        m_cells[i].count    = layout[i].count;
        m_cells[i].capacity = 0;
        if (li >= 0 && li < static_cast<int>(m_cfg.load.size()) && layout[i].count > 0)
            m_cells[i].capacity = VlsLayout::CellCapacity(
                m_cfg, m_cfg.load[static_cast<size_t>(li)].ammo);

        const MissileAmmoType* ammo = cellAmmo(static_cast<int>(i));
        if (!ammo || !ammo->id || layout[i].count <= 0) continue;

        // 剩余总弹药数量（按弹种）：发射时与坑位一起扣。
        auto it = std::find_if(m_totals.begin(), m_totals.end(),
                               [&](const std::pair<const char*, int>& t) {
                                   return t.first && std::strcmp(t.first, ammo->id) == 0;
                               });
        if (it == m_totals.end()) m_totals.emplace_back(ammo->id, layout[i].count);
        else                      it->second += layout[i].count;
    }
}

int VlsLauncher::totalRounds() const {
    int sum = 0;
    for (const auto& t : m_totals) sum += t.second;
    return sum;
}

int VlsLauncher::totalOf(const char* missileId) const {
    if (!missileId) return 0;
    for (const auto& t : m_totals)
        if (t.first && std::strcmp(t.first, missileId) == 0) return t.second;
    return 0;
}

const MissileAmmoType* VlsLauncher::cellAmmo(int i) const {
    if (i < 0 || i >= cellCount()) return nullptr;
    const int li = m_cells[static_cast<size_t>(i)].loadIdx;
    return (li >= 0 && li < static_cast<int>(m_cfg.load.size()))
               ? &m_cfg.load[static_cast<size_t>(li)].ammo : nullptr;
}

int VlsLauncher::capacityOf(const char* missileId) const {
    if (!missileId) return 0;
    int sum = 0;
    for (int i = 0; i < cellCount(); ++i) {
        const MissileAmmoType* a = cellAmmo(i);
        if (a && a->id && std::strcmp(a->id, missileId) == 0)
            sum += m_cells[static_cast<size_t>(i)].capacity;
    }
    return sum;
}

int VlsLauncher::findCell(const char* missileId) const {
    if (!missileId) return -1;
    for (int i = 0; i < cellCount(); ++i) {
        const MissileAmmoType* a = cellAmmo(i);
        if (m_cells[static_cast<size_t>(i)].count > 0 && a && a->id
            && std::strcmp(a->id, missileId) == 0)
            return i;
    }
    return -1;
}

bool VlsLauncher::canTake(const char* missileId) const {
    if (!isAlive() || !canFire()) return false;
    return totalOf(missileId) > 0 && findCell(missileId) >= 0;
}

sf::Vector2f VlsLauncher::localPoint(float lx, float ly) const {
    const float c = std::cos(m_rotRad), s = std::sin(m_rotRad);
    return sf::Vector2f{m_localRoot.x + lx * c - ly * s,
                        m_localRoot.y + lx * s + ly * c};
}

sf::Vector2f VlsLauncher::mountPoint() const {
    const sf::Vector2f p = localPoint(0.f, 0.f);
    return m_module.bound() ? m_module.armor->LocalToWorld(p) : p;
}

sf::Vector2f VlsLauncher::worldDir() const {
    // 发射面法线 = 模块局部 −y（本体朝 +y 穿入船体，故出口朝 −y）。
    const sf::Vector2f o = mountPoint();
    const sf::Vector2f e = m_module.bound() ? m_module.armor->LocalToWorld(localPoint(0.f, -1.f))
                                            : (o + sf::Vector2f{0.f, -1.f});
    const sf::Vector2f d = e - o;
    const float len = std::hypot(d.x, d.y);
    return (len > 1e-6f) ? sf::Vector2f{d.x / len, d.y / len} : sf::Vector2f{0.f, -1.f};
}

sf::Vector2f VlsLauncher::cellSpawn(int cellIdx) const {
    // 横向槽在屏幕内展开；纵向槽是第三维，投影到同一屏幕位置。
    const int across = cellIdx / m_cfg.cellsDeep;
    const float x = (static_cast<float>(across) - 0.5f * static_cast<float>(m_cfg.cellsAcross - 1))
                  * m_cfg.cellWidth_m;
    const sf::Vector2f p = localPoint(x, -kVlsSpawnClearance_m);
    return m_module.bound() ? m_module.armor->LocalToWorld(p) : p;
}

bool VlsLauncher::fire(const LaunchCommand& cmd, Body* target, sf::Vector2f hostVel,
                       std::list<Missile>& missiles) {
    const int idx = findCell(cmd.missileId);
    if (idx < 0) return false;
    const MissileAmmoType* ammo = cellAmmo(idx);
    if (!ammo) return false;

    Cell& c = m_cells[static_cast<size_t>(idx)];
    const sf::Vector2f dir  = worldDir();
    const sf::Vector2f pos  = cellSpawn(idx);
    const float ejectSpeed  = VlsLayout::EjectSpeed_mps(m_cfg.mode);

    missiles.emplace_back(pos, hostVel + dir * ejectSpeed, m_ownerType, target, *ammo, cmd);

    if (m_ownerType == 0)
        SoundEffectPlayer::getInstance().play("launch", 120.f, 1.f);

    --c.count;
    // 剩余总弹药数量同口径扣减
    for (auto& t : m_totals)
        if (t.first && ammo->id && std::strcmp(t.first, ammo->id) == 0) { --t.second; break; }

    m_timer = 0.f;
    return true;
}
