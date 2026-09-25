#pragma once
#include "BattleWorld.h"
#include "SimpleExhaustRenderer.h"
#include "ExhaustImpingement.h"
#include "effects.h"
#include "SolidImpact.h"                        // solidImpact::World（私有方法签名）
#include "../system/propulsion/JetExhaust.h"   // ExhaustOccluder

// ============================================================
// PhysicsStep — 一帧的物理阶段（弹道 → 碰撞 → 制导/寿命 → 核弹 → 尾焰）
// ============================================================
// ★ 时序契约（全局唯一基准）：本阶段与本帧的 render 读的是【同一份状态】——
//   位姿推进（Body::commitStep / 弹丸位置 / 粒子位置）在 render 之后由
//   PlayingState::updateKinematics 统一执行。⇒ 本阶段任何时刻读到的
//   getPosition()/armor/速度 都等于本帧画面上的那一份，不存在“半帧错位”。
// ★ 段内顺序仍是契约，不可重排：弹道-甲片物理（含导弹近炸/碰炸）→ 船-船冲量
//   → 导弹制导/推力/计时 → 核弹手动引爆 → 尾焰。逐条理由见 .cpp。
//
// ★ world 与三个系统都由调用方按帧借入，本类不持有世界。
//   唯一的自有成员是尾焰遮挡表 —— 它由本段生产、由玩家尾焰渲染器消费，
//   所有权归生产者。
//
// 本类不认识 PlayingState / Camera / 输入 / UI / 关卡，只吃 BattleWorld。

class PhysicsStep {
public:
    // 调用方须保证：玩家已存在，且本帧的 executeCommand/prepareStep/fireWeapons 已跑完
    //（即双方的意图与力都已落到刚体上，只差帧末的运动学推进）。
    // ★ playerInvincible=true → 玩家【装甲】不进任何伤害目标列表（弹丸/破片/导弹/核爆
    //   全靠这份列表），且船-船撞击对玩家只施冲量、不塌板。敌舰与该帧敌方弹丸的判定
    //   完全不受影响。纯运行时开关（PlayingState 的 F1），不进舰船定义。
    void step(BattleWorld& world,
              ParticleSystem& particles,
              SimpleExhaustRenderer& exhaust,
              ExhaustImpingement& impingement,
              float dt,
              bool playerInvincible);

    // 本帧尾焰遮挡表（每帧重建）。
    // ★ 交给玩家推进系统的是【本向量的地址】(JetExhaust 只存指针)，故它必须活到
    //   玩家析构 —— 这就是 PlayingState.h 里 m_physics 排在 m_world 之前的原因。
    std::vector<ExhaustOccluder>& exhaustOccluders() { return m_exhaustOccluders; }

private:
    // 空格：引爆己方驾束核弹（当前位置空爆）。
    // 收 sim 而非自己重建：调用点已在本帧装配好目标装甲，重建会与"哪些导弹还活着"
    // 不一致（见 .cpp）。
    void detonateBeamNukes(BattleWorld& world, solidImpact::World& sim);

    std::vector<ExhaustOccluder> m_exhaustOccluders;
};
