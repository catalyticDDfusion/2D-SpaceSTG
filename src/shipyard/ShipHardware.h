#pragma once
#include "ShipConfig.h"
#include "../system/armor/ArmorSystem.h"
#include "../system/weapon/Gun.h"
#include "../system/weapon/Ciws.h"
#include "../system/weapon/MissileMagazine.h"
#include "../system/weapon/MissileLauncher.h"
#include "../system/weapon/RailLauncher.h"
#include "../system/weapon/VlsLauncher.h"
#include "../system/propulsion/RcsSystem.h"   // RcsSystem::Nozzle (姿控喷口实例)
#include "../cmd/ShipCapabilities.h"
#include "../contract/EngageMode.h"   // EngageMode / WeaponGroup
#include "../contract/RenderTypes.h"
#include <vector>
#include <list>
#include <deque>
#include <memory>

// ============================================================
// ShipHardware — 舰船运行时硬件（装配器输出）
// ============================================================
// 实体（ShipPlayer/ShipEnemy）持有它作为模块集合。
// ============================================================

class Missile;

struct ShipHardware {
    std::vector<Gun>  guns;
    std::vector<Ciws> ciws;

    std::vector<MissileLauncher> launchers;

    // 倾斜发射架 + 其订单队列（1 发/单；自带弹仓与装填）。
    std::vector<RailLauncher> railLaunchers;
    std::deque<LaunchCommand> railQueue;

    // 垂直发射器：坑位逐格装填（可混装多弹种）；订单走水平通道的待发架。
    std::vector<VlsLauncher> vlsLaunchers;

    // 装配实例元数据：下标 = armor moduleId；对称对共享 pairId。
    //   sourceConfigIndex = cfg.modules 下标；mirrored = 是否为镜像实例。
    struct ModuleInstance {
        int  sourceConfigIndex = -1;
        int  pairId            = -1;
        bool mirrored          = false;
    };
    std::vector<ModuleInstance> moduleInstances;

    bool missileLaunchCapable() const {
        if (launchers.empty() && vlsLaunchers.empty()) return true;
        for (const MissileLauncher& l : launchers)
            if (l.isAlive()) return true;
        for (const VlsLauncher& v : vlsLaunchers)
            if (v.isAlive() && v.totalRounds() > 0) return true;
        return false;
    }

    // ── 弹药架（role==Magazine：弹种 + 战斗部）──
    struct MagazineSlot {
        MissileMagazine mag;
        bool canBeamRiding = false;   // 弹架物理能力：能否驾束制导（与"弹能干什么"正交）
        int  moduleId = -1;
    };
    std::vector<MagazineSlot> magazines;

    // ── 流体储罐（role==Tank → 实体用于组装 FluidSystem）──
    // localPos = 罐心（装甲本地系）—— FluidSystem 用它做质量分布求和
    struct TankSlot { TankDef def; int moduleId = -1; sf::Vector2f localPos{0.f, 0.f}; };
    std::vector<TankSlot> tankSlots;

    // ── 姿控喷口 RCS（role==Rcs）──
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
    // 该弹种还能打几发（弹架槽按 ammoPerShot 折算；垂发坑位 1 发 = 1 枚）。
    int availableShots(const char* missileId) const;

    // 任一存活发射平台（水平管 / 垂发）能发射该弹种/任务。
    bool canLaunchType(const char* missileId, Mission mission) const;

    // 找一处能打出一发的槽（同弹种多槽时逐个尝试）；返回槽索引，outNeed = ammoPerShot。
    int findSlotForShot(const char* missileId, MissileMagazine** outMag, int* outNeed);

    // ── 选弹：任务 → 弹种（弹架槽 与 垂发坑位统一候选）──
    // 候选 = 所有【声明了该 Mission】的弹，按 priority 降序，同分按 弹架序×槽序、垂发在后。
    // 未声明该 Mission 的弹一律不入选（硬过滤）；全不可用 → false。
    struct AmmoPick {
        const MissileAmmoType* ammo = nullptr;
        int magIdx  = -1;   // ≥0 = magazines 下标；-1 = 来自垂发
        int magSlot = -1;
    };
    bool pickAmmo(Mission mission, int need, AmmoPick* out) const;

    // 该任务"点名/推导"会打出去的那枚（HUD 大条真源）；无候选 → nullptr。
    const MissileAmmoType* selectedAmmo(Mission mission) const;

    // 手动选型点名：把选中弹种切到 id（必须是该任务候选且有弹可发，否则忽略）。
    // id 指向注册表驻留字符串；内部改存该候选自身的 id 指针（不保存调用方指针）。
    void selectAsmAmmo(const char* id);           // 反舰弹
    void selectInterceptorAmmo(const char* id);   // 拦截弹

    EngageMode weaponModes[kWeaponGroupCount] = {
        EngageMode::Auto, EngageMode::Auto, EngageMode::Auto, EngageMode::Auto };
    EngageMode modeOf(WeaponGroup g) const { return weaponModes[weaponGroupIndex(g)]; }
    void setMode(WeaponGroup g, EngageMode m) { weaponModes[weaponGroupIndex(g)] = m; }

    // ── 斜发分组（HUD 的组尾开关：一组 = 一个左右对称对 pairId）──
    //   enabled = false 的组不接火控订单（已接的单退回 railQueue）。
    struct RailGroup {
        int              pairId  = -1;
        const char*      name    = "";   // 模块名（Lifetime = ArmorSystem）
        bool             enabled = true;
        std::vector<int> launchers;      // railLaunchers 下标
    };
    std::vector<RailGroup> railGroups;
    std::vector<int>       railGroupOfLauncher;   // 与 railLaunchers 同序

    int  railGroupCount() const { return static_cast<int>(railGroups.size()); }
    bool railGroupEnabled(int group) const {
        return (group >= 0 && group < railGroupCount()) ? railGroups[static_cast<size_t>(group)].enabled
                                                        : true;
    }
    // 越界/非法组号 → false（不动）。
    bool setRailGroupEnabled(int group, bool enabled);

    // V 键驾束核弹用的弹种：弹架槽 → 垂发坑位里第一枚【核弹头】弹种；无 → nullptr。
    const MissileAmmoType* findNukeAmmo() const;
    const Gun* primaryGun() const;

    // ── 炮管视觉组装（纯视觉，无碰撞）──
    // 从运行时 Gun/Ciws 收集渲染描述，追加到 out。
    //   主炮: 根 = 炮台挂架点 (mountPoint)，方向 = 船头角 + 炮台安装朝向 + 瞄准偏角
    //         (localBearing 由 trackTurret 步进; 未追瞄时 = 安装朝向)
    //   CIWS: 根 = CIWS 模块中心 (内部 Gun 未绑模块)，其余同上
    // hullFallback: 未绑定模块时的回退挂架点 (游戏内传 hullOrigin(), 预览传 armor 位置)。
    // shipWorldAngle_deg: 船头世界角(度, 正值=屏幕顺时针)，与 armor 旋转同约定
    //   (= armor 旋转角 − 90, 见 ShipEntity::syncVisuals)。
    void collectBarrels(std::vector<BarrelRenderInfo>& out,
                        sf::Vector2f hullFallback, float shipWorldAngle_deg) const;

    // 水平管 + 垂发：按待发架顺序逐条扫描，发射第一条可发射的请求（消耗全局待发架一条）。
    void updateLaunchers(float dt, sf::Vector2f hostPos, sf::Vector2f hostVel,
                         std::list<Missile>& missiles,
                         std::deque<LaunchCommand>& rack);

    // 斜发：从 railQueue 拉订单，自带弹仓/装填；订单退回时回到队首。
    void updateRailLaunchers(float dt, sf::Vector2f hostPos, sf::Vector2f hostVel,
                             float shipWorldAngleRad, float tolRad,
                             std::list<Missile>& missiles);

    // 斜发不可用（无存活架、装填中、或弹仓已空）。
    bool railUnavailable() const;
    // 斜发是否还有可能出弹（存活架 + 弹仓/装填余量）；false = 永久报废。
    bool railCanEverFire() const;

private:
    void selectAmmo(Mission mission, const char* id);

    // 手动选中的弹种 id（nullptr = 未点名）。指向注册表驻留字符串，进程级存活。
    const char* m_asmSelectedId         = nullptr;   // 反舰
    const char* m_interceptorSelectedId = nullptr;   // 拦截
};
