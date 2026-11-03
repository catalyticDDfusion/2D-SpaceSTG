#pragma once
#include "ShipConfig.h"
#include "../system/armor/ArmorSystem.h"
#include "../system/weapon/Gun.h"
#include "../system/weapon/Ciws.h"
#include "../system/weapon/MissileMagazine.h"
#include "../system/weapon/MissileLauncher.h"
#include "../system/weapon/RailLauncher.h"
#include "../system/propulsion/RcsSystem.h"   // RcsSystem::Nozzle (姿控喷口实例)
#include "../cmd/ShipCapabilities.h"
#include "../contract/EngageMode.h"   // EngageMode / WeaponGroup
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
    std::vector<Gun>  guns;
    std::vector<Ciws> ciws;

    std::vector<MissileLauncher> launchers;

    // 倾斜发射架 + 其订单队列（1 发/单）。水平拦截队列是 interceptorQueue。
    std::vector<RailLauncher> railLaunchers;
    std::deque<LaunchCommand> railQueue;

    // 装配实例元数据：下标 = armor moduleId；对称对共享 pairId。
    //   sourceConfigIndex = cfg.modules 下标；mirrored = 是否为镜像实例。
    struct ModuleInstance {
        int  sourceConfigIndex = -1;
        int  pairId            = -1;
        bool mirrored          = false;
    };
    std::vector<ModuleInstance> moduleInstances;

    bool missileLaunchCapable() const {
        if (launchers.empty()) return true;
        for (const MissileLauncher& l : launchers)
            if (l.isAlive()) return true;
        return false;
    }

    // ── 弹药架（role==Magazine：弹种 + 战斗部）──
    // 弹架只回答"我装了什么弹"，不声明任务：任务归属是弹种的使用建议（MissileAmmoType::roles）。
    struct MagazineSlot {
        MissileMagazine mag;
        bool canBeamRiding = false;   // 弹架物理能力：能否驾束制导（与"弹能干什么"正交）
        int  moduleId = -1;
    };
    std::vector<MagazineSlot> magazines;

    std::deque<LaunchCommand> interceptorQueue;
    std::deque<LaunchCommand> asmQueue;

    // ── 流体储罐（role==Tank → 实体用于组装 FluidSystem）──
    // localPos = 罐心（装甲本地系）—— FluidSystem 用它做质量分布求和
    struct TankSlot { TankDef def; int moduleId = -1; sf::Vector2f localPos{0.f, 0.f}; };
    std::vector<TankSlot> tankSlots;

    // ── 姿控喷口 RCS（role==Rcs）──
    //   装配期把每个 Rcs 模块按 nozzleCount 展开成喷口项；实体转交 RcsSystem 调度点火。
    //   ★ hasRcs：装了 ⇒ 姿控由 RCS 担当；没装 ⇒ 退回动量轮（见 ShipEntity::attitudeTorqueMax）。
    std::vector<RcsSystem::Nozzle> rcsNozzles;
    bool hasRcs = false;

    EngineDef engine;
    bool hasEngine = false;
    int  engineModuleId = -1;

    int nozzleModuleId = -1;
    sf::Vector2f nozzleTailLocal{0.f, 0.f};  // 尾缘中心 (装甲局部坐标)
    sf::Vector2f nozzleTailAxis{0.f, 1.f};   // 尾缘外法向单位 (装甲局部坐标)
    float        nozzleTailHalfWidth = 0.f;  // 尾缘半宽 (几何宽度/2)
    // 矢量摆动枢轴 = 顶边中点（喉部铰点，非几何中心）：喷管绕它摆、尾缘甩出去。
    sf::Vector2f nozzlePivotLocal{0.f, 0.f};
    ShipCapabilities installedCaps;
    CombatDef        combat;

    static void Build(ShipHardware& out, ArmorSystem& armor,
                      const ShipConfig& cfg, int ownerType);

    // ── 装甲分辨率（★ 生成时常数，不进配置文件；与 Build 里的 collisionHealth 同类）──
    //   ★ 全船统一规格：玩家 / 敌舰 / 编辑器预览共用同一套
    //   （每片甲 100 块：1 m 段 / 0.01 m 块）。
    static constexpr float kSegLen_m = 1.f;
    static constexpr float kBlockW_m = 0.01f;

    static void BuildArmorGeometry(ArmorSystem& armor, const ShipConfig& cfg);

    // 储罐组展开后的下标映射：cfg 下标 mi → 展开区间 [start, start+count)（= 装甲模块 id 区间）。
    // ★ 与 BuildArmorGeometry / Build 的展开同序（规则唯一实现在 ShipHardware.cpp）；
    //   mi 越界 ⇒ start=0, count=1。编辑器按它高亮"一整排罐"。
    static void ExpandedModuleRange(const ShipConfig& cfg, int mi, int& start, int& count);

    // 展开表（储罐 rack × 对称 mirror）：out 与 cfg.modules 同序展开；
    // sourceIndex 非空时写回每个展开项对应的源 cfg 下标。
    // ★ 装甲几何、硬件装配、编辑器拾取共用这一份实现 —— 顺序/镜像规则不可分叉。
    static void ExpandModules(const std::vector<ShipModule>& in,
                              std::vector<ShipModule>& out,
                              std::vector<int>* sourceIndex = nullptr,
                              std::vector<int>* mirrorFlags = nullptr);

    // 模块半宽：atNegY=true 取 −y 端（Trap=hw），false 取 +y 端（Trap=bottomHW）；Rect/Oct 两端相同。
    // ★ 喷焰近端半宽 = 【喷流方向那一端】的半宽：主发喷流朝 +y（取 false）、RCS 朝 −y（取 true）。
    static float ModuleHalfWidthAt(const ModuleSpec& g, bool atNegY);

    // 导轨挂架点（模块局部、已随安装角旋转）：硬件装配与编辑器预览共用同一公式。
    static sf::Vector2f RailLocalRoot(const ModuleSpec& g);

    // 静态预览：按模块挂架点/安装角生成一条 BarrelRenderInfo（不含运行时跟踪角）。
    // 根/centered/长度/配色与 collectBarrels 一致；预览传旋转 0 的模块副本 → 炮口 +x。
    static bool BuildPreviewBarrel(const ShipModule& m, const ArmorSystem& armor,
                                   int moduleId, BarrelRenderInfo& out);

    static ShipCapabilities DeriveInstalled(const ShipConfig& cfg);

    static const EngineDef* FindEngine(const ShipConfig& cfg);

    // ── 查询 ──
    // 在所有弹架中按弹种 id 找"余量≥need"的槽（outMag 接收所在弹架，返回槽索引，-1 无）。
    // ★ 点名弹种时的唯一定位入口（玩家手动选型 / 显式指定）。
    int findSlotByMissileId(const char* missileId, int need, MissileMagazine** outMag);

    // ── 选弹：任务 → 弹槽（自动 / 手动 / 关闭 统一入口）──
    // 候选 = 所有【声明了该 Mission】的弹，按 priority 降序，同分按 弹架序×槽序。
    //   • Auto（默认）：从选中弹种起轮转，弹尽自动顺延 → 不会因选中的弹打完而死锁。
    //   • Manual：只用【点名的那枚】；未点名或已打空 → -1（不顺延）。
    //   • Off：该武器组完全不出弹 → -1。
    // 未声明该 Mission 的弹一律不入选（硬过滤）；全不可用 → -1。
    int pickSlot(Mission mission, int need, MissileMagazine** outMag);

    // 该任务"点名/推导"会打出去的那枚（HUD 大条真源）；无候选 → nullptr。
    // ★ 与模式无关：有点名 → 就显示点名那枚（哪怕已打空，手动模式下它仍是唯一对象）；
    //   无点名 → 显示优先级最高的候选（不看余量，避免大条在打空的瞬间跳走）。
    const MissileAmmoType* selectedAmmo(Mission mission) const;

    // 手动选型点名：把选中弹种切到 id（必须是该任务候选且有弹可发，否则忽略）。
    // id 指向注册表驻留字符串；内部改存该候选自身的 id 指针（不保存调用方指针）。
    void selectAsmAmmo(const char* id);           // 反舰弹
    void selectInterceptorAmmo(const char* id);   // 拦截弹

    EngageMode weaponModes[kWeaponGroupCount] = {
        EngageMode::Auto, EngageMode::Auto, EngageMode::Auto, EngageMode::Auto };
    EngageMode modeOf(WeaponGroup g) const { return weaponModes[weaponGroupIndex(g)]; }
    void setMode(WeaponGroup g, EngageMode m) { weaponModes[weaponGroupIndex(g)] = m; }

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

    void updateLaunchers(float dt, sf::Vector2f hostPos, sf::Vector2f hostVel,
                         std::list<Missile>& missiles);

    // 斜发：从 railQueue 拉自家订单；自家无单且水平不可用时帮水平队列。
    // 订单退回时回到来源队列队首。
    void updateRailLaunchers(float dt, sf::Vector2f hostPos, sf::Vector2f hostVel,
                             float shipWorldAngleRad, float tolRad,
                             std::list<Missile>& missiles);

    // 系统级可用性（冷却不算不可用）：
    //   水平 = 任一 MissileLauncher 存活；斜发 = 任一存活且不在装填。
    // 不可用 = 无存活发射管，或拦截弹打空（水平看弹架，斜发看本仓 + 重装余量）。
    bool horizontalUnavailable();
    bool railUnavailable() const;
    // 任一拦截系统还能出弹（水平有管有弹，或斜发有弹/还有重装次数）。
    bool interceptorSystemAvailable();

private:
    void selectAmmo(Mission mission, const char* id);

    // 手动选中的弹种 id（nullptr = 未点名）。指向注册表驻留字符串，进程级存活。
    // ★ 两个任务各一份：不能共用 —— 否则反舰的点名会串到拦截候选列表上。
    const char* m_asmSelectedId         = nullptr;   // 反舰
    const char* m_interceptorSelectedId = nullptr;   // 拦截
};
