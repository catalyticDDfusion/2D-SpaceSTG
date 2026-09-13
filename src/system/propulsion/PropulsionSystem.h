#pragma once
#include "FusionEngine.h"          // FusionEngine + ExhaustState + EnemySplashInfo
#include "../fluid/FluidSystem.h"
#include "../armor/ModuleLink.h"   // ModuleLink (模块健康门控引擎)
#include <vector>

class BloomRenderer;

// ============================================================
// PropulsionSystem — 推进系统
// ============================================================
// 对实体暴露统一推进接口。
// 内部管理 FusionEngine 模块（其附属 JetExhaust 不对外暴露）。
// 未来扩展 RCS 等推进模块时，这里做控制分配。
// ============================================================
class PropulsionSystem {
public:
    PropulsionSystem();

    // ---- 控制输入 ----
    void setThrottle(float t);
    void setAfterburner(float ab);
    float getAfterburner() const;

    // ---- 主更新 ----
    // 返回推力 (N)。内部处理燃料查询+消耗。
    EngineConsumption update(float dt, float totalMass,
                              FluidSystem& fluid,
                              bool wPressed, bool shiftHeld);

    // ---- 查询 ----
    float getThrust() const;
    const EngineTelemetry& getTelemetry() const;
    void  fillExhaustState(ExhaustState& s) const;
    bool  isStartupDone() const;

    // ---- 模式控制 ----
    void cmdStartup();
    void cmdStandby();
    void cmdCombat();
    void cmdShutdown();
    void cmdDepress();
    void cmdHotFlank();          // 关卡初始化热启（FLANK 稳态，见 FusionEngine::cmdHotFlank）
    EngineMode getMode() const;
    const char* getModeName() const;

    // ---- 引擎初始化 ----
    // exitDiameter_m: 喷口出口直径, 来自 Nozzle 模块的装配期几何推导
    void init(float reactorVolume, float expansionRatio, float exitDiameter_m,
              float deutCapacity_kg, float h2oCapacity_kg);

    // ---- 模块绑定 (所属反应堆: 被摧毁 → 引擎失去动力) ----
    void bindModule(ArmorSystem* a, int moduleId) { m_module.bind(a, moduleId); }
    bool isModuleAlive() const { return m_module.alive(); }
    bool isReactorDead() const { return m_reactorDead; }

    // ---- 尾焰渲染（转发到引擎内部 JetExhaust）----
    void setExhaustPosition(sf::Vector2f nozzlePos, sf::Vector2f direction);
    // 尾焰遮挡(阴影): 转发到引擎内部 JetExhaust
    void setExhaustOccluders(const std::vector<ExhaustOccluder>* occluders) { engine.setExhaustOccluders(occluders); }
    void drawExhaust(sf::RenderTarget& target);
    void drawSplashes(sf::RenderTarget& target,
                      const std::vector<EnemySplashInfo>& enemies) const;
    void setBloom(BloomRenderer* b);
    float getTanO() const;
    float getTanH() const;

private:
    FusionEngine engine;   // 主推进模块（含 JetExhaust 附属）
    ModuleLink   m_module; // 所属反应堆模块 (未绑定 = 常开)

    // 反应堆被摧毁时引擎失能: 遥测镜像清零, 推力/加力/尾焰全关
    EngineTelemetry m_telemetry;   // 镜像引擎遥测 (死堆时清零)
    bool m_reactorDead = false;
};
