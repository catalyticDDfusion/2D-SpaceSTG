#pragma once
#include "FusionEngine.h"          // FusionEngine + ExhaustState
#include "../fluid/FluidSystem.h"
#include "../armor/ModuleLink.h"   // ModuleLink (模块健康门控引擎)
#include <vector>

class BloomRenderer;

// ============================================================
// PropulsionSystem — 推进系统
// ============================================================
// 对实体暴露统一推进接口。
// 内部管理 FusionEngine 模块（其附属 JetExhaust 不对外暴露）。
// ★ 姿控喷口 RCS 不由本类管理 —— 它是同目录的 RcsSystem（实体直接持有）。
// ============================================================
class PropulsionSystem {
public:
    PropulsionSystem();

    void setThrottle(float t);
    void setAfterburner(float ab);
    float getAfterburner() const;

    EngineConsumption update(float dt, float totalMass,
                              FluidSystem& fluid,
                              bool wPressed, bool shiftHeld);

    float getThrust() const;
    const EngineTelemetry& getTelemetry() const;
    void  fillExhaustState(ExhaustState& s) const;

    void cmdStartup();
    void cmdStandby();
    void cmdCombat();
    void cmdShutdown();
    void cmdDepress();
    void cmdHotFlank();          // 关卡初始化热启（FLANK 稳态，见 FusionEngine::cmdHotFlank）
    EngineMode getMode() const;
    const char* getModeName() const;

    void setReactorEquilTemp(double keV) { engine.setEquilTemp(keV); }

    void init(float reactorVolume, float expansionRatio, float exitDiameter_m,
              float deutCapacity_kg, float h2oCapacity_kg);

    void bindModule(ArmorSystem* a, int moduleId) { m_module.bind(a, moduleId); }

    void setExhaustPosition(sf::Vector2f nozzlePos, sf::Vector2f direction);
    void setExhaustOccluders(const std::vector<ExhaustOccluder>* occluders) { engine.setExhaustOccluders(occluders); }
    void drawExhaust(sf::RenderTarget& target);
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
