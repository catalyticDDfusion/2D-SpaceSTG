#pragma once
#include "../entity/ShipPlayer.h"
#include "../entity/ShipEnemy.h"
#include "../entities/Bullet.h"
#include "../entities/Missile.h"
#include "../shipyard/ShipConfigIO.h"
#include <list>
#include <vector>
#include <memory>
#include <random>

// ============================================================
// BattleWorld — 一局世界的实体容器（唯一持有者）
// ============================================================
// update（物理）/ render / updateKinematics（帧末推进）三个模块都只看它，入参就是 BattleWorld& ——
// 依赖写在签名上，不靠读实现去猜。
//
// ★ 成员声明顺序 = 析构逆序，这里是有意义的：
//   配置文档必须在实体【之前】声明（→ 实体先析构、文档后析构）。理由见下。
// ============================================================

struct BattleWorld {
    // ── 舰船配置文档（运行时持有）──
    // cfg 内的 const char*（层名 / 弹种名）指向 doc 的 strings 池，
    // Gun / Ciws / Magazine / ArmorSystem 都拷贝了这些指针。
    // ★ 文档比实体先死 = 悬空（A2）。靠上面那条声明顺序保证：实体先析构。
    // 敌舰每条一份 —— 不同 prefab 的字符串各归自己的 strings 池。
    // 元素先定容再 load，此后不再扩容，strings(deque) 元素地址稳定。
    ShipConfigIO::ShipDocument              playerCfgDoc;
    std::vector<ShipConfigIO::ShipDocument> enemyCfgDocs;

    // ── 实体 ──
    std::unique_ptr<ShipPlayer> player;
    std::list<ShipEnemy>        enemies;    // ★ 死舰转永久残骸，不 erase
    std::vector<Bullet>         bullets;
    std::vector<Bullet>         fragments;  // 破片（复用 Bullet，短寿命）
    std::list<Missile>          missiles;
    int                         bulletId = 0;
    std::mt19937                rng{42};    // 破片生成 RNG（固定种子可复现）
};
