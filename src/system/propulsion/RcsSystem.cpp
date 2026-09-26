#include "RcsSystem.h"
#include "../armor/ArmorSystem.h"
#include "../fluid/FluidSystem.h"
#include <algorithm>
#include <cmath>

namespace {

// 力臂下限 (m)：低于它视为力线穿过质心 —— 力矩≈0，但照样烧工质、还添净力，故不点火。
constexpr float kArmMin_m = 1.f;

// 尾焰起点半宽 = 模块半宽 × 1/2（不作目视放大；主发喷管直接取模块半宽）。
constexpr float kPlumeNearFrac = 0.5f;

// 喷口力矩系数：τ = coeff × F，coeff = −cross(r, dir)，dir = 喷流(排气)方向（负号不能丢）。
float armCoeff(const RcsSystem::Nozzle& n, sf::Vector2f com) {
    const sf::Vector2f r = n.localPos - com;
    return -(r.x * n.localDir.y - r.y * n.localDir.x);
}

}  // namespace

void RcsSystem::init(const std::vector<Nozzle>* nozzles, FluidSystem* fluid, ArmorSystem* armor) {
    m_nozzles = nozzles;
    m_fluid   = fluid;
    m_armor   = armor;
}

float RcsSystem::torqueMax(float sign, sf::Vector2f com) const {
    if (!m_nozzles) return 0.f;
    float sum = 0.f;
    for (const auto& n : *m_nozzles) {
        if (n.moduleId < 0 || m_armor->IsModuleDestroyed(n.moduleId)) continue;
        const float c = armCoeff(n, com);
        if (c * sign > 0.f && std::abs(c) >= kArmMin_m) sum += c * sign * n.thrust_N;
    }
    return sum;
}

RcsSystem::Result RcsSystem::apply(float tauReq_Nm, float dt, sf::Vector2f com) {
    Result out;
    m_plumes.clear();

    // 指令为 0 ⇒ 关阀。★ 勿改设绝对门槛（α·dt 之类）：那个量随权限线性缩小会把重舰整个挡死，
    //   且门槛 = 常数/dt 会随帧率漂移。「该不该修正」由控制器判，本层只认 0/非 0。
    if (tauReq_Nm == 0.f || dt <= 0.f) return out;

    const float sign   = (tauReq_Nm > 0.f) ? 1.f : -1.f;
    const float tauMax = torqueMax(sign, com);
    if (tauMax <= 0.f) return out;                                  // 该方向无可用喷口（全毁/力臂不达标）
    const float k = std::min(1.f, std::abs(tauReq_Nm) / tauMax);    // 连续节流：远离目标 → 1

    for (const auto& n : *m_nozzles) {
        if (n.moduleId < 0 || m_armor->IsModuleDestroyed(n.moduleId)) continue;
        if (n.thrust_N <= 0.f || n.ve_mps <= 0.f) continue;
        const float c = armCoeff(n, com);
        if (c * sign <= 0.f) continue;                             // 这口产生的力矩方向不对
        if (std::abs(c) < kArmMin_m) continue;                     // 力臂太短

        // 抽多少算多少（与主发 applyThrustFromFluid 同构）：耗尽 → 平滑衰减，不是二元开关
        const float drawn = m_fluid->draw(n.fluid, n.thrust_N * k / n.ve_mps * dt);
        if (drawn <= 0.f) continue;
        const float thrust = (drawn / dt) * n.ve_mps;

        // 喷流起点/方向：装甲本地 → 世界；方向取反 = 推力方向
        const sf::Vector2f posW = m_armor->LocalToWorld(n.localPos);
        sf::Vector2f dirW = m_armor->LocalToWorld(n.localPos + n.localDir) - posW;
        const float len = std::hypot(dirW.x, dirW.y);
        if (len < 1e-4f) continue;
        dirW /= len;

        out.netForce  += -dirW * thrust;
        out.torque_Nm += c * thrust;      // 本地系叉乘 = 世界系（纯旋转），符号不变
        if (n.exitHalfWidth > 0.f)
            m_plumes.push_back({ posW, dirW, n.exitHalfWidth * kPlumeNearFrac });
    }
    return out;
}
