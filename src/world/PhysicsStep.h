#pragma once
#include "BattleWorld.h"
#include "SimpleExhaustRenderer.h"
#include "ExhaustImpingement.h"
#include "effects.h"
#include "SolidImpact.h"                        // solidImpact::World（私有方法签名）
#include "../system/propulsion/JetExhaust.h"   // ExhaustOccluder

// ============================================================
// PhysicsStep — 一帧的物理推进（弹道 → 碰撞 → 积分 → 尾焰）
// ============================================================
// 段内顺序是契约，不可重排：弹道-甲片物理 → 船-船撞击 → 弹丸/破片/导弹/粒子积分
// → 核弹手动引爆 → 尾焰。要害是第一条必须早于弹丸 update（射线从 pre-move 位置
// 出发），以及船-船冲量必须晚于积分（下一帧才生效的反冲）。逐条理由见 .cpp。
//
// ★ world 与三个系统都由调用方按帧借入，本类不持有世界。
//   唯一的自有成员是尾焰遮挡表 —— 它由本段生产、由玩家尾焰渲染器消费，
//   所有权归生产者。
//
// 本类不认识 PlayingState / Camera / 输入 / UI / 关卡，只吃 BattleWorld。

class PhysicsStep {
public:
    // 调用方须保证：玩家已存在，且本帧的 executeCommand/fireWeapons 已跑完
    //（即双方都推进到"待物理积分"的态）。
    void step(BattleWorld& world,
              ParticleSystem& particles,
              SimpleExhaustRenderer& exhaust,
              ExhaustImpingement& impingement,
              float dt);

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
