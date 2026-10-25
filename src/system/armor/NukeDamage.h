#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>

class ArmorSystem;

// ============================================================
// NukeDamage — 射线式装甲面积杀伤（核爆 / 任何"由一点向外打射线"的伤害）
// ============================================================
// ★ 纯 sim：不认识 ParticleSystem，也不认识 world。ApplyRay 只【报告】哪片甲
//   吸收了多少能量（outEvents），发不发粒子是调用方的事。
// ============================================================

namespace NukeDamage {

/// 单条射线
struct Ray {
    sf::Vector2f origin;
    sf::Vector2f dir;         // 单位向量
    float maxDist   = 0.f;
    float energy0   = 0.f;    // 射线携带能量 (J)，未计传播衰减
    float impulse0  = 0.f;    // 原点处冲量 (N·s)；随射线注入，经 DepositNuke 累计后由 FlushNukeImpulse 施加
    // 传播衰减系数：命中距离 r 处的能量 = energy0 × propK / r。
    //   核弹填 0.5 → 1/(2r)；与"射线含能 = E×Δθ/2π 且 Δθ ∝ 1/r"两次衰减合起来，
    //   正好是全向 1/r² 能流 E/(4πr²)。
    //   尾焰填 0（其角向/距离衰减已由调用方按锥内权重结算）→ 不衰减。
    float propK     = 0.f;
    // tag：true = 热射线（尾焰，走升华热剥蚀）；false = 核爆（走气化冲量路径）。
    bool  thermal   = false;
};

/// ApplyRay 单次调用最多记录几片甲的吸收 —— 等于其内部命中缓冲容量。
/// 调用方提供的 AbsorbEvent 数组至少要这么大，否则多出的吸收会被丢弃。
constexpr int kMaxRayHits = 64;

/// 一片甲吸收能量的记录。ApplyRay 填充，调用方消费。
struct AbsorbEvent {
    sf::Vector2f worldCenter;              // 该甲片的世界中心（视效发射点）
    float        absorbed_J    = 0.f;      // 本次吸收的能量 (J)
    float        plateLength_m = 0.f;      // 甲片长度（0 = 退化甲片，调用方自行决定是否用）
};

/// 单条射线处理：命中甲片即结算能量。
/// @param armor      目标装甲
/// @param ray        射线
/// @param cand       候选甲片索引（角区间扫描的结果）；nullptr = 全扫描
/// @param nCand      cand 的长度
/// @param outEvents  吸收事件输出缓冲（可为 nullptr = 不记录），容量须 ≥ kMaxRayHits
/// @return 写入 outEvents 的条数（仅统计 absorbed_J > 1 的片）
int ApplyRay(ArmorSystem& armor, const Ray& ray,
             const int* cand, int nCand,
             AbsorbEvent* outEvents);

/// 核弹爆炸 (各向同性, 真空核爆)
/// @param origin          爆心世界坐标
/// @param yield_J         核弹头总当量 (J), 10 kt TNT ≈ 4.184e13 J
/// @param warheadMass_kg  弹头质量 (kg), 影响等离子冲量
/// @param eta_kinetic     动能占比 (0~1), 默认 0.05, 不同弹头手动插值
/// @param targets         范围内所有船的 Armor 指针
void ProcessNuke(sf::Vector2f origin, float yield_J,
                 float warheadMass_kg, float eta_kinetic,
                 const std::vector<ArmorSystem*>& targets);

}  // namespace NukeDamage
