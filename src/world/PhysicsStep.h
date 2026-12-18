#pragma once
#include "BattleWorld.h"
#include "SimpleExhaustRenderer.h"
#include "ExhaustImpingement.h"
#include "effects.h"
#include "HitFlash.h"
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
//   → 导弹制导/推力/计时 → 核弹手动引爆 → 尾焰。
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
    void step(BattleWorld& world,
              ParticleSystem& particles,
              HitFlashSystem& hitFlashes,
              SimpleExhaustRenderer& exhaust,
              ExhaustImpingement& impingement,
              float dt,
              bool playerInvincible);

    // 本帧尾焰遮挡表（每帧重建）。
    // ★ 交给玩家推进系统的是【本向量的地址】(JetExhaust 只存指针)，故它必须活到
    //   玩家析构 —— 这就是 PlayingState.h 里 m_physics 排在 m_world 之前的原因。
    std::vector<ExhaustOccluder>& exhaustOccluders() { return m_exhaustOccluders; }

private:
    void detonateBeamNukes(BattleWorld& world, solidImpact::World& sim);
    // 核弹批次连锁：本帧任一枚核弹起爆 → 同批其余核弹同一帧起爆（伤害按枚叠加）。
    void detonateNukeBatch(BattleWorld& world, solidImpact::World& sim);

    std::vector<ExhaustOccluder> m_exhaustOccluders;
};
