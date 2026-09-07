#pragma once
#include "../entities/Bullet.h"
#include "../entities/Missile.h"
#include "../system/armor/ArmorSystem.h"
#include <list>
#include <vector>
#include <random>

// ============================================================
// SolidImpact — 弹道-甲片物理核（导弹碰炸/动能蜕皮 + 弹丸-甲片 + 破片生成）
// ============================================================
// 概念契约（与用户敲定）：
//   • 导弹不是"弹射物"。近炸 = 导弹自决（Missile::resolveProximityFuse，见 Missile.h）。
//   • 碰炸 = 导弹委托本模块做板级求交判定；动能弹命中即蜕皮成铁柱 → 直接进
//     w.bullets 的"投射物/弹射物"管线（与玩家/敌子弹同一条），此后与导弹无关。
//   • 核爆/区域伤害面(allTargets 扫场)留在 Warhead 内部，本模块只传容器。
// PlayingState 不写这些碰撞物理，只填 World 引用后调 run()（编排）。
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

}
