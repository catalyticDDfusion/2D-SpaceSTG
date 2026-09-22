#pragma once
#include "ShipConfig.h"
#include "../system/armor/ArmorSystem.h"
#include "../system/weapon/Gun.h"
#include "../system/weapon/Ciws.h"
#include "../system/weapon/MissileMagazine.h"
#include "../system/weapon/MissileLauncher.h"
#include "../cmd/ShipCapabilities.h"
#include "../world/ShipRenderer.h"   // BarrelRenderInfo (炮管视觉描述)
#include <vector>
#include <list>
#include <deque>
#include <memory>

// ============================================================
// ShipHardware — 舰船运行时硬件（装配器输出）
// ============================================================
// ShipConfig → ShipHardware::Build() 生成全部子系统模块，
// 每个武器/储罐绑定到自身装甲模块（可摧毁，isAlive 自动生效）。
// 导弹系统：发射管与弹药架分离 —— 通用管（launchers）+ 任务弹架
// （magazines）+ 共享双优先级队列。任何存活管自取队列发射，
// 多管互为备份（任务不因单管被毁而瘫痪）。
// 实体（ShipPlayer/ShipEnemy）持有它作为模块集合。
// ============================================================

class Missile;

struct ShipHardware {
    // ── 武器模块（按装甲模块索引绑定）──
    std::vector<Gun>  guns;
    std::vector<Ciws> ciws;

    // ── 导弹：通用发射管（role==Launcher，无任务/无弹架绑定）──
    std::vector<MissileLauncher> launchers;

    // ── 弹药架（role==Magazine：弹种 + 战斗部 + 任务归属）──
    struct MagazineSlot {
        MissileMagazine mag;
        MagazineDef::Mission mission = MagazineDef::Mission::AntiShip;
        bool canBeamRiding = false;
        int  moduleId = -1;
    };
    std::vector<MagazineSlot> magazines;

    // ── 共享双优先级发射队列（每舰一份，所有管自取）──
    //   interceptorQueue 高优先（拦截请求，管先拉）
    //   asmQueue         低优先（对舰齐射 / 驾束核弹）
    std::deque<LaunchCommand> interceptorQueue;
    std::deque<LaunchCommand> asmQueue;

    // ── 流体储罐（role==Tank → 实体用于组装 FluidSystem）──
    // localPos = 罐心（装甲本地系）—— FluidSystem 用它做质量分布求和
    struct TankSlot { TankDef def; int moduleId = -1; sf::Vector2f localPos{0.f, 0.f}; };
    std::vector<TankSlot> tankSlots;

    // ── 引擎（role==Engine，≤1）──
    EngineDef engine;
    bool hasEngine = false;
    int  engineModuleId = -1;

    // ── 尾焰锚点（role==Nozzle）──
    // 装配期从模块几何推导尾缘锚点（静态）; 无 Nozzle 模块 → 实体回退船中心。
    int nozzleModuleId = -1;
    sf::Vector2f nozzleTailLocal{0.f, 0.f};  // 尾缘中心 (装甲局部坐标)
    sf::Vector2f nozzleTailAxis{0.f, 1.f};   // 尾缘外法向单位 (装甲局部坐标)
    float        nozzleTailHalfWidth = 0.f;  // 尾缘半宽 (几何宽度/2)

    // ── 已安装能力 + 交战规则 ──
    ShipCapabilities installedCaps;
    CombatDef        combat;

    // ════════════════════════════════════════════════════════
    // 装配器：就地填充 out（不移动）
    // ════════════════════════════════════════════════════════
    static void Build(ShipHardware& out, ArmorSystem& armor,
                      const ShipConfig& cfg, int ownerType);

    // 装甲几何装配（层 + 段 + 模块）——Build 的前半段。
    // 编辑器预览与 Build 共用，保证"所见 = 游戏所得"。
    static void BuildArmorGeometry(ArmorSystem& armor, const ShipConfig& cfg);

    // 能力推导（静态：已安装模块）
    static ShipCapabilities DeriveInstalled(const ShipConfig& cfg);

    // 引擎模块查找（敌舰 Rocket 基类初始化用）
    static const EngineDef* FindEngine(const ShipConfig& cfg);

    // ── 查询 ──
    // 在所有弹架中按弹种 id 找"余量≥need"的槽（outMag 接收所在弹架，返回槽索引，-1 无）。
    // 路由依据是弹种 id，不再按弹架 mission 过滤 → 通用载荷（一个弹架混装反舰/拦截）天然成立。
    int findSlotByMissileId(const char* missileId, int need, MissileMagazine** outMag);
    // 在所有弹架中按角色挑槽：反舰(true)优先核战斗部、拦截(false)优先动能战斗部。
    // 无角色匹配 → -1（下单方据此丢弃/跳过）。
    int findSlotByRole(bool antiShip, int need, MissileMagazine** outMag);
    const MissileMagazine* findBeamRidingMagazine() const;
    const Gun* primaryGun() const;

    // ── 炮管视觉组装（纯视觉，无碰撞）──
    // 从运行时 Gun/Ciws 收集渲染描述，追加到 out。
    //   主炮: 根 = 炮台挂架点 (mountPoint)，方向 = 船头角 + 炮台安装朝向 + 瞄准偏角
    //         (localBearing 由 trackTurret 步进; 未追瞄时 = 安装朝向)
    //   CIWS: 根 = CIWS 模块中心 (内部 Gun 未绑模块)，其余同上
    // ★ 单一映射真源: ShipEntity::draw(游戏内) 与 MainMenuPage(预览) 都走这里，
    //   任何字段语义变更只需改这一处，预览与游戏所见不会失配。
    // hullFallback: 未绑定模块时的回退挂架点 (游戏内传 hullOrigin(), 预览传 armor 位置)。
    // shipWorldAngle_deg: 船头世界角(度, 正值=屏幕顺时针)，与 armor 旋转同约定
    //   (= armor 旋转角 − 90, 见 ShipEntity::syncVisuals)。
    void collectBarrels(std::vector<BarrelRenderInfo>& out,
                        sf::Vector2f hullFallback, float shipWorldAngle_deg) const;

    // ── 发射管每帧驱动：各管自取双队列（先拦截后对舰）发射 ──
    void updateLaunchers(float dt, sf::Vector2f hostPos, sf::Vector2f hostVel,
                         std::list<Missile>& missiles);
};
