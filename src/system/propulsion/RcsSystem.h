#pragma once
#include "../../contract/FluidType.h"
#include <SFML/System/Vector2.hpp>
#include <vector>

class ArmorSystem;
class FluidSystem;

// ============================================================
// RcsSystem — 姿控喷口（RCS）执行层
// ============================================================
// 只当阀门：指令为 0 就关，非 0 就按力矩符号选组点火、抽工质、算实际推力。
// 「该不该修正」是控制器的事（舰船层），本系统不自判。
// 产出交给舰船层两样东西：刚体效应（合力 + 力矩）、尾焰描述。
// ============================================================
class RcsSystem {
public:
    // 单个喷口：装配期由 ShipHardware::Build 按 nozzleCount 从 Rcs 模块展开。
    struct Nozzle {
        int          moduleId = -1;          // 所属装甲模块（可摧毁）
        sf::Vector2f localPos{0.f, 0.f};     // 喷流起点 = 对应边的中点（装甲本地系）
        sf::Vector2f localDir{0.f, 1.f};     // 喷流(排气)方向（本地系单位向量）⇒ 施力取反
        float        thrust_N = 0.f;         // 单口最大推力 (N)
        float        ve_mps   = 0.f;         // 排气速度 (m/s) → mdot = F/Ve
        float        exitHalfWidth = 0.f;    // 尾焰起点半宽 (m)
        FluidType    fluid    = FluidType::H2O;
    };

    // 本帧刚体效应（舰船层施加给 Body）
    struct Result {
        sf::Vector2f netForce{0.f, 0.f};   // 世界系合力 (N)
        float        torque_Nm = 0.f;      // 绕 z 力矩 (N·m)
    };
    // 本帧尾焰（舰船层提交给批量尾焰渲染器）
    struct Plume { sf::Vector2f pos; sf::Vector2f dir; float halfWidth = 0.f; };

    // 装配期绑定一次；三个指针都取自本船成员，与本对象同寿。
    void init(const std::vector<Nozzle>* nozzles, FluidSystem* fluid, ArmorSystem* armor);

    // 该方向可用力矩上限 (N·m)：只统计存活 + 力臂达标的喷口（与点火同口径）。
    float torqueMax(float sign, sf::Vector2f com) const;

    // 执行一帧。tauReq_Nm = 0 ⇒ 关阀（控制器已判完，本层不再自判）。
    Result apply(float tauReq_Nm, float dt, sf::Vector2f com);
    const std::vector<Plume>& plumes() const { return m_plumes; }

private:
    const std::vector<Nozzle>* m_nozzles = nullptr;
    FluidSystem* m_fluid = nullptr;
    ArmorSystem* m_armor = nullptr;
    std::vector<Plume> m_plumes;   // 每帧覆写（容量稳态后不重建）
};
