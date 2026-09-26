#pragma once
#include <SFML/Graphics.hpp>

// ============================================================
// 导航算法库
// ============================================================
// 保留：导弹制导(PP/PN)、炮/CIWS 预瞄(perpPropUnitVector / predictiveIntercept*)。
// ★ 旧"场导航"enemyAI（径向+旋场+阻尼，追玩家）已删除 —— 由
//   guidanceAccel + arbitrateAttitude 的"追阵位"体系取代。
// ============================================================

// ── 单舰 AI 持久状态（跨帧；EnemyCmd 单例多舰复用时防串扰）──
struct ShipAiState {
    float currentThrottle = 0.05f;   // 当前节流（速率限幅用）
    float asmBatchTimer   = 0.f;     // ASM 投送冷却计时
    bool  maneuvering     = false;   // 机动中（迟滞）：防"对准/对敌"在死区边界反复横跳

    // ── 调试（只读；每帧由 EnemyCmd 写入，供可视化）──
    sf::Vector2f dbgAimDir{1.f, 0.f};     // 对敌瞄准方向（指向目标）
    sf::Vector2f dbgThrustDir{1.f, 0.f};  // 目标速度/推力方向（期望加速度方向）
};

// ── 阵位：本舰期望到达的运动状态（世界系）──
struct Station {
    sf::Vector2f pos{0.f, 0.f};
    sf::Vector2f vel{0.f, 0.f};
    sf::Vector2f accel{0.f, 0.f};
    bool coast = false;   // 滑行/迎弹段：不推进（忽略 guidance），仅保持船头对敌

    // 前向锥约束（平行战用）：把期望加速度夹到 coneDir 周围 ±acos(coneCos) 内，
    // 禁止反向/明显横船。coneDir 通常 = 指向玩家。
    bool         forwardCone = false;
    sf::Vector2f coneDir{1.f, 0.f};

    // 开火许可（按意图阶段下发）：MissileRun 只在突击段置 true。
    bool weaponsFree = true;
};

// ── 制导/姿态调参（常数集中处）──
struct NavTuning {
    float Kp        = 1.0f;    // 位置→加速度 增益 (1/s²)
    float Kd        = 2.0f;    // 速度→加速度 增益 (1/s)；临界阻尼取 2·√Kp
    float aDead     = 0.05f;   // 死区加速度 (m/s²)
    float noseTolDeg= 20.f;    // 船头对准容差 (deg)：对准了才推进
    float vMax      = 0.f;     // 额外速度上限 (m/s)；0 = 不限，仅用制动距离限速
    float coneCos   = 0.7071f; // 前向锥半角余弦（0.7071 = 45°），见 Station::forwardCone
};

// ── 姿态/推力仲裁输出 ──
// noseDir: 船头目标【单位】方向（调用方加 position 得 aimDirection）
// gimbal : 喷管偏转指令 [-1,1]，+ = 使推力向 +角度偏
struct AttitudeOutput {
    sf::Vector2f noseDir{1.f, 0.f};
    float        gimbal = 0.f;
};

// ============================================================
// 函数声明
// ============================================================
//PP纯追逐
sf::Vector2f chaseUnitVector(sf::Vector2f fromP, sf::Vector2f toP);
// 朝世界坐标点追逐（无目标实体）
sf::Vector2f mouseChase(sf::Vector2f fromP, sf::Vector2f toP);
//PN纯比例导航
sf::Vector2f propUnitVector(sf::Vector2f fromP, sf::Vector2f fromV, sf::Vector2f toP, sf::Vector2f toV);

//导弹ai（PP+PN 混合）
sf::Vector2f missileAi(sf::Vector2f fromP, sf::Vector2f fromV, sf::Vector2f toP, sf::Vector2f toV, float nagvProp);

//预瞄狙击
sf::Vector2f perpPropUnitVector(sf::Vector2f fromP, sf::Vector2f fromV, sf::Vector2f toP, sf::Vector2f toV, float projV);
// 真实预测拦截向量 (fromP → 拦截点); 无正解 → (0,0)
sf::Vector2f predictiveInterceptVector(sf::Vector2f fromP, sf::Vector2f fromV,
                                       sf::Vector2f toP, sf::Vector2f toV, float projV);
// 真实预测命中点 (世界坐标); 无正解 → (0,0)
sf::Vector2f predictiveInterceptPoint(sf::Vector2f fromP, sf::Vector2f fromV,
                                      sf::Vector2f toP, sf::Vector2f toV, float projV);

// ── 新导航原语 ──
// 期望加速度（PD + 前导，按 aMax 限幅）：a = accel_g + Kp·(pos_g−p) + Kd·(vel_g−v)
sf::Vector2f guidanceAccel(sf::Vector2f p, sf::Vector2f v, const Station& g,
                           float aMax, const NavTuning& tune);
// 姿态仲裁：在"对敌(aimDir)"与"机动(期望加速度方向)"间平衡，用喷管偏转解耦。
AttitudeOutput arbitrateAttitude(sf::Vector2f aimDir, sf::Vector2f aDes,
                                 float gimbalLimitDeg, const NavTuning& tune);
// 角度归一化到 (-180, 180]
float wrapPiDeg(float deg);
