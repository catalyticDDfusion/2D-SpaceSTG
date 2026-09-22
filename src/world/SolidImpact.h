#pragma once
#include "../entities/Bullet.h"
#include "../entities/Missile.h"
#include "../system/armor/ArmorSystem.h"
#include "../system/weapon/warhead/Warhead.h"   // ProjectileSpec / IProjectileSink
#include <list>
#include <vector>
#include <random>

// ============================================================
// SolidImpact — 弹道-甲片物理核（导弹碰炸/动能蜕皮 + 弹丸-甲片 + 破片生成）
// ============================================================
// 概念契约：
//   • 导弹不是"弹射物"。近炸 = 导弹自决（Missile::resolveProximityFuse）。
//   • 碰炸 = 本模块只做板级求交判定，命中后统一调 Missile::detonate()；
//     核爆还是蜕皮成铁柱由【战斗部】决定，本模块不分支。
// PlayingState 不写这些碰撞物理：编排在调用方 PhysicsStep::step（只填 World 引用后调 run）。
namespace solidImpact {

// 世界视图：每帧由 PlayingState 填引用/容器后调 run —— 只作搬运，不写物理。
// 引用成员绑定 PlayingState 持有的实体容器；ship 装甲列表为值拷贝（舰船遍历在 state）。
struct World {
    std::vector<Bullet>&      bullets;          // 弹丸（含动能弹蜕皮产物）——可在本帧改写
    std::vector<Bullet>&      fragments;        // 破片
    std::list<Missile>&       missiles;         // 导弹（近炸自决 + 碰炸判定）
    std::vector<ArmorSystem*> enemyShipArmors;  // 敌侧舰船装甲（存活）；模块并入敌导弹装甲
    std::vector<ArmorSystem*> playerShipArmors; // 玩家侧舰船装甲（存活）；模块并入己方导弹装甲
    std::vector<ArmorSystem*> wreckShipArmors;  // 残骸装甲（owner −1，中性目标）：双方弹丸/破片/核弹皆可命中
    int&                      bulletId;         // 全局弹丸 id 计数器
    std::mt19937&             rng;              // 破片随机源
};

// 一帧的弹道-甲片物理：导弹近炸/碰炸/动能蜕皮 → 弹丸-甲片 → 破片生成 → 破片-甲片。
void run(World& w, float dt);

// ============================================================
// BulletSink — 战斗部"生成弹丸"的输出端口（适配器）
// ============================================================
// 唯一同时认识 ProjectileSpec 与 Bullet 的地方，故放世界层。
class BulletSink : public IProjectileSink {
public:
    BulletSink(std::vector<Bullet>& bullets, int& nextId)
        : m_bullets(bullets), m_nextId(nextId) {}

    void spawn(const ProjectileSpec& s) override {
        m_bullets.emplace_back(s.position, s.velocity, m_nextId++,
                               s.material, s.radius_m, s.length_m,
                               s.ownerType, s.color, s.angleDeg, s.ttl_s);
    }

private:
    std::vector<Bullet>& m_bullets;
    int&                 m_nextId;
};

// ============================================================
// ArmorTargets — 本帧的装甲目标集合
// ============================================================
// ★ 存在的理由：装配只有这一处 —— 弹头自决引爆与空格手动引爆共用同一份口径，
//   避免两份平行列表各自维护、改一边漏一边（漏掉 = 少炸一条船且不报错）。
//
// 分三路而非一锅，是因为弹丸-甲片判定要区分阵营：
//   enemy / player  存活舰船装甲 + 各自阵营的导弹装甲（导弹按 ownerType 并入）
//   wreck           残骸装甲（owner 中立）——★ 绝不并入存活侧，否则 all 会重复计数
//   all             三路并集，顺序 = enemy + player + wreck，供核爆扫场用
// ProcessNuke 逐目标独立结算（无遮挡/无提前退出），故只对【重复】敏感，对顺序不敏感。

struct ArmorTargets {
    std::vector<ArmorSystem*> enemy;
    std::vector<ArmorSystem*> player;
    std::vector<ArmorSystem*> wreck;
    std::vector<ArmorSystem*> all;

    // 从世界视图装配。导弹只并入还活着的（死弹不参与爆炸伤害）。
    // ★ 收 World&（非 const）：World 的成员全是非 const 引用（它就是"本帧世界的
    //   可变视图"），且导弹装甲要走非 const 的 getArmor() 才能拿到 ArmorSystem*。
    static ArmorTargets build(World& w);
};

}
