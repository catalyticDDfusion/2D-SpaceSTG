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

    // ── 弹药架（role==Magazine：弹种 + 战斗部）──
    // 弹架只回答"我装了什么弹"，不声明任务：任务归属是弹种的使用建议（MissileAmmoType::roles）。
    struct MagazineSlot {
        MissileMagazine mag;
        bool canBeamRiding = false;   // 弹架物理能力：能否驾束制导（与"弹能干什么"正交）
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

    // ── 姿控喷口 RCS（role==Rcs）──
    //   装配期把每个 Rcs 模块按 nozzleCount 展开成喷口项；实体按力矩需求调度点火。
    //   ★ localDir = 【喷流(排气)方向】单位向量（基准是模块局部 −y，与 Nozzle 的 +y 相反）
    //     ⇒ 施力 = 取反。
    //   ★ localPos = 喷流起点 = 对应【边的中点】（0°→−y 边 / −90°→−x 边 / +90°→+x 边），
    //     已随模块 rotation 绕模块中心旋转 —— 不是模块中心点。
    struct RcsNozzle {
        int          moduleId = -1;          // 所属装甲模块（可摧毁）
        sf::Vector2f localPos{0.f, 0.f};     // 喷流起点（装甲局部系）
        sf::Vector2f localDir{0.f, 1.f};     // 喷流方向（装甲局部系，单位）
        float        thrust_N = 0.f;         // 单口最大推力 (N)
        float        ve_mps   = 0.f;         // 排气速度 (m/s) → mdot = F/Ve
        float        exitHalfWidth = 0.f;    // 喷流那一端的半宽 (m)：尾焰近端宽度用
        FluidType    fluid    = FluidType::H2O;
    };
    std::vector<RcsNozzle> rcsNozzles;
    // ★ 本船是否装了 RCS：装了 ⇒ 姿控由 RCS 担当（动量轮退役）；没装 ⇒ 退回旧固定扭矩源。
    bool hasRcs = false;

    // ── 引擎（role==Engine，≤1）──
    EngineDef engine;
    bool hasEngine = false;
    int  engineModuleId = -1;

    // ── 喷管锚点（role==Nozzle，均为【安装朝向】静态值；矢量偏转由 ShipEntity 读取时叠加）──
    //    无 Nozzle 模块 → 实体回退船中心。装配期从模块几何推导。
    int nozzleModuleId = -1;
    sf::Vector2f nozzleTailLocal{0.f, 0.f};  // 尾缘中心 (装甲局部坐标)
    sf::Vector2f nozzleTailAxis{0.f, 1.f};   // 尾缘外法向单位 (装甲局部坐标)
    float        nozzleTailHalfWidth = 0.f;  // 尾缘半宽 (几何宽度/2)
    // 矢量摆动枢轴 = 顶边中点（喉部铰点，非几何中心）：喷管绕它摆、尾缘甩出去。
    sf::Vector2f nozzlePivotLocal{0.f, 0.f};
    // ── 已安装能力 + 交战规则 ──
    ShipCapabilities installedCaps;
    CombatDef        combat;

    // ════════════════════════════════════════════════════════
    // 装配器：就地填充 out（不移动）
    // ════════════════════════════════════════════════════════
    static void Build(ShipHardware& out, ArmorSystem& armor,
                      const ShipConfig& cfg, int ownerType);

    // ── 装甲分辨率（★ 生成时常数，不进配置文件；与 Build 里的 collisionHealth 同类）──
    //   ★ 2026-09-26：不再按阵营分档 —— 玩家 / 敌舰 / 编辑器预览全部共用同一规格
    //   （每片甲 100 块：1 m 段 / 0.01 m 块）。
    static constexpr float kSegLen_m = 1.f;
    static constexpr float kBlockW_m = 0.01f;

    // 装甲几何装配（层 + 段 + 模块）——Build 的前半段。
    // 编辑器预览与 Build 共用（形状所见即所得；分辨率固定取 kSegLen_m / kBlockW_m）。
    static void BuildArmorGeometry(ArmorSystem& armor, const ShipConfig& cfg);

    // 模块半宽：atNegY=true 取 −y 端（Trap=hw），false 取 +y 端（Trap=bottomHW）；Rect/Oct 两端相同。
    // ★ 喷焰近端半宽 = 【喷流方向那一端】的半宽：主发喷流朝 +y（取 false）、RCS 朝 −y（取 true）。
    static float ModuleHalfWidthAt(const ModuleSpec& g, bool atNegY);

    // 能力推导（静态：已安装模块）
    static ShipCapabilities DeriveInstalled(const ShipConfig& cfg);

    // 引擎模块查找（敌舰 Rocket 基类初始化用）
    static const EngineDef* FindEngine(const ShipConfig& cfg);

    // ── 查询 ──
    // 在所有弹架中按弹种 id 找"余量≥need"的槽（outMag 接收所在弹架，返回槽索引，-1 无）。
    // ★ 点名弹种时的唯一定位入口（玩家手动选型 / 显式指定）。
    int findSlotByMissileId(const char* missileId, int need, MissileMagazine** outMag);

    // ── 选弹：任务 → 弹槽（自动 / 手动统一入口）──
    // 候选 = 所有【声明了该 Mission】的弹，按 priority 降序，同分按 弹架序×槽序。
    //   • 自动（未手动选型）：从候选首位起，取第一个够打的槽。
    //   • 手动（玩家按过选型按钮）：从选中弹种起轮转，弹尽自动顺延 → 不会因选中的弹打完而死锁。
    // 未声明该 Mission 的弹一律不入选（硬过滤）；全不可用 → -1。
    int pickSlot(Mission mission, int need, MissileMagazine** outMag);

    // 当前对舰选型会打出去的那枚弹（HUD 显示用，与 pickSlot 同一套挑选逻辑）；无 → nullptr。
    const MissileAmmoType* selectedAsmAmmo() const;

    // 手动选型：在"反舰任务候选序"上前进到下一个有弹可发的弹种。
    // ★ 与 Gun::selectNextSlot 同口径（只表达"换一个"，不携带槽号）；一轮找不到 → 停在原处。
    void cycleAsmAmmo();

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

private:
    // 手动选型的锚点弹种 id（nullptr = 自动模式）。指向注册表驻留字符串，进程级存活。
    // ★ 语义 = "从这枚开始轮转"，不是"只能用这枚"：该弹打光会自动顺延（见 pickSlot）。
    const char* m_asmAnchorId = nullptr;
};
