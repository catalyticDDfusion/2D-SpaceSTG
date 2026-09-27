#pragma once
#include "Body.h"
#include "../system/armor/ArmorSystem.h"
#include "../system/fluid/FluidSystem.h"
#include "../system/propulsion/RcsSystem.h"
#include "../world/FireControl.h"
#include "../cmd/ShipCommand.h"
#include "../contract/TelemetrySnapshot.h"
#include "../shipyard/ShipConfig.h"
#include "../shipyard/ShipHardware.h"
#include "../shipyard/ShipMassModel.h"
#include "../world/ShipRenderer.h"   // ShipRenderStyle（渲染意图）
#include <SFML/Graphics.hpp>
#include <vector>
#include <list>

class Bullet;
class Missile;
class SimpleExhaustRenderer;
class ParticleSystem;

// ============================================================
// ShipEntity — 舰船公共基类 (执行层)
// ============================================================
// 承载体(ShipPlayer/ShipEnemy)的全部共性：子系统状态、构造装配、
// 运动学推进(质心/惯量实时重算 + 运动积分 + 装甲同步)、渲染(draw)、
// 喷口几何与共享查询。
//
// I/O 接口统一、控制核各留子类：
//   executeCommand / prepareStep / snapshot 声明为【纯虚】
//   统一输入(ShipCommand)与输出(Feedback 列表 / TelemetrySnapshot)签名，
//   但两舰的算法差异(玩家:推进/反应堆; 敌:化学推力/bang-bang/快照内容)过大，
//   各自在子类实现，不强行模板化。
//   fireWeapons 两舰【完全一致】→ 基类共享实现(见其声明注释)。
//   draw / updateKinematics（运动学推进）/ prepareStep 共性 / 喷口锚点 逐字共享 → 落到本基类实现。
//
// 构造差异唯一驱动源: ownerType (玩家 0 / 敌 1)。ShipHardware::Build 据此决定碰撞韧性；
// FireControl 亦按 ownerType 建阵营。（装甲 block 宽 / 分段长已全船统一，不再按阵营分档）
// 本基类不硬编码阵营判断。
// ============================================================
class ShipEntity : public Body {
public:
    // ── 统一的输入/输出接口（控制核在子类实现）──
    virtual std::vector<TelemetrySnapshot::Feedback>
        executeCommand(const ShipCommand& cmd, float dt) = 0;
    virtual void prepareStep(float dt) = 0;
    virtual TelemetrySnapshot snapshot() const = 0;

    // ── fireWeapons：两舰统一共享实现（物理阶段调用）。帧序无阵营分支 ──
    //    开火门控容差 = cfg.combat.gunAlignTolerance_deg (玩家 15° / 敌 5°)；
    //    开火音仅玩家(ownerType 0)播, 敌舰静默(真空不传声)。
    //    子类不再 override（差异只是配置/能力差异, 见子类 ctor 驱动）。
    std::vector<TelemetrySnapshot::Feedback>
        fireWeapons(const ShipCommand& cmd, float dt,
                    std::vector<Bullet>& bullets,
                    std::list<Missile>& missiles,
                    int& bulletId);

    // ── 运动学推进（每 tick 末由 PlayingState::updateKinematics 逐舰调用）──
    // 三步不拆：燃料→质心/惯量重算 → Body::commitStep → 装甲世界态同步。
    // ★ 舰船位姿的唯一写点：本 tick 在此之前的所有读者（物理/绘制）都看推进前的状态。
    void updateKinematics(float dt);

    // ── 渲染（逐字共享：炮管几何 + 船体）──
    // style：渲染意图。Realistic = 主视图；DamageSchematic = 右下角损伤示意图
    //   （全套换色 绿-黄-红 / 不压暗，见 ShipRenderStyle）。
    void draw(sf::RenderWindow& window,
              ShipRenderStyle style = ShipRenderStyle::Realistic);

    // ── 查询（共享）──
    sf::FloatRect getBounds() const override { return armor.GetAABB(); }
    ArmorSystem*  getArmorSystem() override { return &armor; }
    const ArmorSystem* getArmorSystem() const override { return &armor; }
    ShipCapabilities getCapabilities() const { return m_hardware.installedCaps; }
    float getBulletSpeed() const;

    // ── 阵营 / 残骸 ──
    // ownerType: 0=玩家 / 1=敌 / -1=残骸。船-船碰撞按此等值判断(同类不相撞)。
    int  getCollisionType() const override { return m_ownerType; }
    void becomeWreck() { m_ownerType = -1; }      // 死亡→残骸：停活动(不再执行), 保留渲染+碰撞
    bool isWreck()     const { return m_ownerType == -1; }
    // 喷口尾缘世界锚点(原点+外法向)——供外部 exhaust 模块定位伤害；无 Nozzle → false
    bool plumeNozzle(sf::Vector2f& outPos, sf::Vector2f& outDir) const { return computeNozzleAnchor(outPos, outDir); }

    // ── 出生定向（关卡生成用）──
    // 设置初始朝向并同步装甲世界位姿。单位度: 0 = 船头朝 +x(屏幕右), 正值 = 屏幕顺时针。
    // ★ 仅限出生时（构造后、首次运动学推进前）调用 —— 运行中改朝向必须走力矩协议，
    //   不得绕过刚体动力学。写 Body::angle 的合法路径只有本函数。
    void setSpawnAngle(float deg);

    // ── 公开子系统 ──
    ArmorSystem armor;
    FluidSystem m_fluid;    // 全舰流体：推进反应质量(H2O)从储罐抽取

    // ── 火控 / 粒子 / 硬件 访问器 ──
    FireControl& fireControl() { return m_fireControl; }
    ShipHardware&       hardware()       { return m_hardware; }
    const ShipHardware& hardware() const { return m_hardware; }

    // ── 尾焰批量渲染器（SimpleExhaustRenderer）：主发 + RCS 尾焰都由实体自提交 ──
    //   由 PlayingState 注入；nullptr = 不画。
    void setExhaustRenderer(SimpleExhaustRenderer* r) { m_exhaustFx = r; }

protected:
    // ── 构造：子类传 ownerType (0 玩家 / 1 敌)。本基类完成 FireControl 阵营初始化 ──
    ShipEntity(const ShipConfig& cfg, sf::Vector2f pos, sf::Vector2f vel, int ownerType);

    // ── 构造装配助手（子类 ctor 按序调用）──
    void buildHardware(const ShipConfig& cfg, int ownerType);  // ShipHardware::Build
    void assembleFluidTanks();                                  // 储罐 → m_fluid + 绑定模块
    void initMassModel(const ShipConfig& cfg, float wheelDefaultNm); // 刚体: 质心/惯量/动量轮

    // ── 喷管尾缘世界锚点（原点+外法向, 装甲局部→世界）；无 Nozzle 模块 → false ──
    //    ★ 全项目唯一锚点，已含矢量偏转：尾焰/伤害锥/遮挡/推力全走它，勿另算。不可改成恒真。
    bool computeNozzleAnchor(sf::Vector2f& outPos, sf::Vector2f& outDir) const;

    // ── 尾焰/施力点锚点：无 Nozzle 模块时回退到船体原点 + 船尾向（恒给出有效锚点）──
    //    渲染喂料与"在喷口施力"共用；与 computeNozzleAnchor 的差别只在回退。
    void exhaustAnchor(sf::Vector2f& outPos, sf::Vector2f& outDir) const;
    // ── 姿控"阀门"精度门 (deg/s)：无转向需求且 |ω| 低于它 → 不再发指令。
    //    ★ 只在控制器层判（执行层 applyAttitudeTorque 不自判）；玩家/敌舰共用。
    static constexpr float kRotValveDeadband_dps = 0.1f;

    // ── 姿控力矩（玩家/敌舰共用）──
    //   给 α_deg → 换算 N·m 后转交 RcsSystem 选组点火；没装 RCS 退回 m_wheelTorque。
    //   dt 只用于工质抽取量（mdot·dt）。
    void applyAttitudeTorque(float alphaDeg, float dt);
    // 该方向可用姿控力矩上限 (N·m)：sign>0 = 角度增大方向。无 RCS 船 = m_wheelTorque。
    float attitudeTorqueMax(float sign) const;

    // ── 主发矢量（喷管绕顶边中点摆动；真几何：就地重建甲片）──
    void initNozzleGimbal();                                // 采集甲片顶点（相对枢轴）；buildHardware 末尾调用
    void updateNozzleGimbal(float turnRequest, float dt);   // 向 (−turnRequest)×半角 限速逼近；0 → 回中

    // ── 硬件（装配器输出：武器/储罐/引擎/能力/交战规则）──
    ShipHardware m_hardware;

    // ── 姿控喷口执行层（绑定 m_hardware.rcsNozzles / m_fluid / armor）──
    RcsSystem m_rcs;

    // ── 尾焰批量渲染器（PlayingState 注入）──
    SimpleExhaustRenderer* m_exhaustFx = nullptr;

    // ── 火控（ownerType 决定阵营；供子类开火逻辑直接使用）──
    FireControl m_fireControl;

    // ── 角运动参数（从 ShipConfig 读取）──
    float m_maxAngVel   = 180.f;
    float m_maxAngAccel = 240.f;
    // ── 姿控上限 (N·m) ──
    // ★ 仅【未装 RCS】的船使用（旧固定扭矩源）；装了 RCS 的船由喷口表 + 存活状态决定上限。
    float m_wheelTorque = 0.f;

    // ── 主发矢量状态 ──
    sf::Vector2f              m_nozzlePivotLocal{0.f, 0.f};  // 枢轴（装甲本地系，顶边中点）
    std::vector<sf::Vector2f> m_nozzleRelVerts;             // 甲片顶点相对枢轴（顺序 = 建片顺序）
    float m_gimbalAngleDeg  = 0.f;   // 当前偏转角（相对安装朝向）
    float m_gimbalBuiltDeg  = 0.f;   // 已写回甲片的角（相同则跳过重建）

    // ── 阵营 / 主炮开火门控容差 ──
    int   m_ownerType    = 0;    // 0 玩家 / 1 敌 / -1 残骸 (ctor 注入 0/1; becomeWreck→-1)
    float m_fireAlignDeg = 15.f; // 门控容差 ±deg (cfg.combat.gunAlignTolerance_deg: 玩家 15 / 敌 5)

    // ── 质量模型：结构属性 + 存活燃料聚合 → 质心/惯量 ──
    ShipMassModel m_mass;

protected:
    void syncVisuals();   // armor 世界态 = hullOrigin/velocity/angle+90
private:
    void recomputeMassFromFuel();  // fuelMass ← 存活罐质量 → 实时质心/惯量
};
