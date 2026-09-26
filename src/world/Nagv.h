#pragma once
#include <SFML/Graphics.hpp>

// ============================================================
// 导航参数 & 输出结构
// ============================================================

struct EnemyNavParams {
    float optimalDistance;      // 推荐距离
    float radialFactor;         // 径向强度系数 (即 k)
    float tangentialFactor;     // 旋场强度系数
    float orbitDirection;       // 旋场方向，1.0f 或 -1.0f
    float linearDamping;        // 线性阻尼系数 (对应阻力项)

    // ★ 跨帧节流状态（每舰持久）：多敌舰共用 EnemyCmd 时防止状态串扰
    sf::Vector2f lastThrustDir{1.f, 0.f};   // 推力方向维持
    float        currentThrottle = 0.05f;   // 当前节流（限幅用）

    // ★ ASM 投送冷却计时（每舰持久）：同因——EnemyCmd 单例不能存计时器
    float        asmBatchTimer = 0.f;
};

struct NagvOutput {
    sf::Vector2f direction;       // 归一化机动方向，零 = 方向维持
    float positionError = 0.f;    // |r - r_opt| (m)，用于 urgency
    float velocityError = 0.f;    // |v_rel| (m/s)，用于 urgency
};

// ============================================================
// 新导航原语（替代场导航 enemyAI）
// ============================================================
// 分层：舰队层把意图折成【时变阵位 Station】；单舰层跟踪自己的 Station。
// 单舰层不认玩家、不认 orbit/flythrough —— 那些都在舰队层的轨迹里。

// 阵位：本舰期望到达的运动状态（世界系）。
struct Station {
    sf::Vector2f pos{0.f, 0.f};     // 期望位置
    sf::Vector2f vel{0.f, 0.f};     // 期望速度（前导）
    sf::Vector2f accel{0.f, 0.f};   // 期望加速度（前导，可 0）
};

// 制导/姿态调参（常数集中于此，便于调）。
struct NavTuning {
    float Kp        = 1.0f;    // 位置→加速度 增益 (1/s²)
    float Kd        = 2.0f;    // 速度→加速度 增益 (1/s)；临界阻尼取 2·√Kp
    float aDead     = 0.05f;   // 死区加速度 (m/s²)：小于此不推进
    float noseTolDeg= 15.f;    // 船头对准容差 (deg)：对准了才推进
};

// 单舰姿态/推力仲裁输出。
// noseDir: 船头目标【单位】方向（调用方自行加 position 得到 aimDirection）。
// gimbal : 喷管偏转指令 [-1,1]，+ = 使推力向 +角度偏。
struct AttitudeOutput {
    sf::Vector2f noseDir{1.f, 0.f};
    float        gimbal = 0.f;
};

// ============================================================
// 函数声明
// ============================================================
//PP纯追逐
sf::Vector2f chaseUnitVector(sf::Vector2f fromP, sf::Vector2f toP);
// 朝世界坐标点追逐（无目标实体，持续加速）
sf::Vector2f mouseChase(sf::Vector2f fromP, sf::Vector2f toP);
//VP纯速度匹配
sf::Vector2f coSpeedUnitVector(sf::Vector2f fromV, sf::Vector2f toV);
//PN纯比例导航
sf::Vector2f propUnitVector(sf::Vector2f fromP, sf::Vector2f fromV, sf::Vector2f toP, sf::Vector2f toV);

// 导弹ai
sf::Vector2f missileAi(sf::Vector2f fromP, sf::Vector2f fromV, sf::Vector2f toP, sf::Vector2f toV, float nagvProp);

//敌舰船ai
NagvOutput enemyAI(sf::Vector2f playerP, sf::Vector2f playerV, sf::Vector2f enemyP, sf::Vector2f enemyV, const EnemyNavParams& params);

// ── 新导航原语 ──
// 期望加速度（PD + 前导，按 aMax 限幅）：a = accel_g + Kp·(pos_g−p) + Kd·(vel_g−v)
sf::Vector2f guidanceAccel(sf::Vector2f p, sf::Vector2f v, const Station& g,
                           float aMax, const NavTuning& tune);

// 姿态仲裁：在"对敌(aimDir)"与"机动(期望加速度方向)"之间平衡，用喷管偏转解耦。
// gimbalLimitDeg = 引擎喷管半角上限；aDes = 期望加速度向量（零/小 → 纯对敌）。
AttitudeOutput arbitrateAttitude(sf::Vector2f aimDir, sf::Vector2f aDes,
                                 float gimbalLimitDeg, const NavTuning& tune);

// 整数度数归一化到 (-180, 180]
float wrapPiDeg(float deg);

//自机狙
sf::Vector2f propUnitVector(sf::Vector2f fromP, sf::Vector2f toP);
//预瞄狙击
sf::Vector2f perpPropUnitVector(sf::Vector2f fromP, sf::Vector2f fromV, sf::Vector2f toP, sf::Vector2f toV, float projV);
// 真实预测拦截向量 (fromP → 拦截点); 无正解 → (0,0)
sf::Vector2f predictiveInterceptVector(sf::Vector2f fromP, sf::Vector2f fromV,
                                       sf::Vector2f toP, sf::Vector2f toV, float projV);
// 真实预测命中点 (世界坐标); 无正解 → (0,0)
sf::Vector2f predictiveInterceptPoint(sf::Vector2f fromP, sf::Vector2f fromV,
                                      sf::Vector2f toP, sf::Vector2f toV, float projV);
