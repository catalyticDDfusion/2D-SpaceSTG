#pragma once
#include "../entities/Bullet.h"
#include "../entities/Missile.h"
#include "../system/armor/ArmorSystem.h"
#include "../system/weapon/warhead/Warhead.h"   // ProjectileSpec / IProjectileSink
#include <list>
#include <vector>
#include <random>

class HitFlashSystem;

// ============================================================
// SolidImpact — 弹道-甲片物理核（导弹碰炸/动能蜕皮 + 弹丸-甲片 + 破片生成）
// ============================================================
// ============================================================
namespace solidImpact {

// solidImpact::run 内部的分段耗时（供 F3 定位瓶颈，不参与物理）。
struct FrameProfile {
    float missileMs  = 0.f;   // 导弹近炸/碰炸 + 弹丸定时引信（子弹碰撞前）
    float bulletMs   = 0.f;   // 子弹碰撞 + 命中闪光 + 弹头碰炸 + 首轮破片生成
    float fragmentMs = 0.f;   // 破片级联碰撞 + 子破片生成
    float fragCollisionMs = 0.f;  // 破片碰撞扫描 + ArmorFrag::Compute + ApplyImpact
    float fragSpawnMs     = 0.f;  // 命中闪光 + 子破片生成
    float fragCalcMs      = 0.f;  // 其中 ArmorFrag::Compute
    float fragApplyMs     = 0.f;  // 其中 ArmorSystem::ApplyImpact
    int   fragRounds      = 0;    // 本帧同帧级联轮数
    int   fragHits        = 0;    // 本帧破片命中记录数
    int   fragSpawned     = 0;    // 本帧级联新生成的子破片数
};
const FrameProfile& lastFrameProfile();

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

void run(World& w, float dt, HitFlashSystem& hitFlashes);

// ============================================================
// BulletSink — 战斗部"生成弹丸"的输出端口（适配器）
// ============================================================
class BulletSink : public IProjectileSink {
public:
    BulletSink(std::vector<Bullet>& bullets, int& nextId)
        : m_bullets(bullets), m_nextId(nextId) {}

    void spawn(const ProjectileSpec& s) override {
        m_bullets.emplace_back(s.position, s.velocity, m_nextId++,
                               s.material, s.radius_m, s.length_m,
                               s.ownerType, s.color, s.ttl_s);
    }

private:
    std::vector<Bullet>& m_bullets;
    int&                 m_nextId;
};

// ============================================================
// ArmorTargets — 本帧的装甲目标集合
// ============================================================
// 分三路而非一锅：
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
    static ArmorTargets build(World& w);
};

}
