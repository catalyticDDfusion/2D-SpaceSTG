#pragma once
#include <SFML/System/Vector2.hpp>
#include <list>
#include "Gun.h"
#include "../armor/ModuleLink.h"
#include "../../contract/MissileAmmoType.h"

class Missile;

// ============================================================
// RailLauncher — 倾斜发射架
// ============================================================
// 炮塔式发射架：瞄向目标（不预判）后沿导轨发射 1 枚导弹。
// 根部 = 基座上顶中心下移上顶半长；导轨矩形以根部为几何中心，前后各 railLength/2；弹从矩形前端出。
// 自带弹仓（tubesAcross × rows），管位横向循环；打空后计时装填、整体补满。
// 订单由 ShipHardware 从两个队列分配；本类只负责：能否接单 → 转向 → 开火 / 退回。
// ============================================================
class RailLauncher {
public:
    struct Config {
        const MissileAmmoType* ammo = nullptr;
        float cooldown_s      = 0.5f;
        float launchSpeed_mps = 0.f;
        float reloadTime_s    = 10.f;
        int   reloads         = 0;     // 允许的重装次数（不含初始一仓）
        int   tubesAcross     = 1;
        int   rows            = 1;
        float railLength_m    = 1.f;   // 矩形全长（以根部为几何中心）
        float railHalfWidth_m = 1.f;
        sf::Vector2f localRoot;        // 基座上顶中心下移上顶半长（模块局部、已随安装角旋转）
        Gun::BarrelDef mount;   // 安装朝向 / 转速 / 射界 / 导轨矩形
    };

    enum class Result { Idle, Served, Returned, Discarded };

    RailLauncher(const Config& cfg, int ownerType);

    void bindModule(ArmorSystem* a, int moduleId) { m_module.bind(a, moduleId); }

    bool isAlive()     const { return m_module.alive(); }
    bool isReloading() const { return m_reloading; }
    bool hasOrder()    const { return m_hasOrder; }
    void clearOrder()        { m_hasOrder = false; }
    bool orderFromOwnQueue() const { return m_orderOwn; }
    const LaunchCommand& order() const { return m_order; }
    int  rounds()      const { return m_rounds; }
    int  capacity()    const { return m_capacity; }
    int  reloadsLeft() const { return m_reloads; }
    int  reloadsMax()  const { return (m_cfg.reloads > 0) ? m_cfg.reloads : 0; }
    int  tubesAcross() const { return m_cfg.tubesAcross; }   // UI 网格列数
    int  rows()        const { return m_cfg.rows; }          // UI 网格行数
    int  boundModuleId() const { return m_module.moduleId; }

    // 换弹进度 0..1（仅 UI 滑动条用；不参与发射逻辑）
    float reloadProgress01() const {
        if (!m_reloading) return 0.f;
        const float total = (m_cfg.reloadTime_s > 0.f) ? m_cfg.reloadTime_s : 1.f;
        const float p = m_reloadTimer / total;
        return (p < 0.f) ? 0.f : (p > 1.f ? 1.f : p);
    }

    sf::Vector2f mountPoint(sf::Vector2f fallback) const {
        return m_module.bound() ? m_module.armor->LocalToWorld(m_cfg.localRoot) : fallback;
    }
    sf::Vector2f railWorldDir(float shipWorldAngleRad) const {
        return m_aim.barrelWorldDir(shipWorldAngleRad);
    }
    float railLength_m()    const { return m_cfg.railLength_m; }
    float railHalfWidth_m() const { return m_cfg.railHalfWidth_m; }

    bool canTake(const LaunchCommand& cmd, float shipWorldAngleRad,
                 const std::list<Missile>& missiles) const;
    void takeOrder(const LaunchCommand& cmd, bool ownQueue) {
        m_order = cmd; m_hasOrder = true; m_orderOwn = ownQueue;
    }

    Result update(float dt, sf::Vector2f hostPos, sf::Vector2f hostVel,
                  float shipWorldAngleRad, float tolRad,
                  std::list<Missile>& missiles);

private:
    const Missile* findTarget(const std::list<Missile>& missiles) const;
    float railSpread_m() const;

    Config         m_cfg;
    MissileAmmoType m_ammo;
    Gun            m_aim;
    ModuleLink     m_module;
    int   m_ownerType;
    int   m_capacity = 0;
    int   m_rounds   = 0;
    int   m_reloads  = 0;      // 剩余重装次数
    int   m_nextTube = 0;
    float m_timer = 0.f;
    float m_reloadTimer = 0.f;
    bool  m_reloading = false;

    bool          m_hasOrder = false;
    bool          m_orderOwn = true;
    LaunchCommand m_order;
};
