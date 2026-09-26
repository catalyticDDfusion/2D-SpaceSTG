#pragma once
#include <SFML/System/Vector2.hpp>
#include <SFML/Graphics/Rect.hpp>

class ArmorSystem;

// ============================================================
// 角运动模式
// ============================================================
enum class AngularMode {
    None = 0,   // 不积分角运动（导弹：朝向由制导直接写入 angle 成员）
    Simulated   // 角加速度→角速度→角度（舰船：物理旋转）
};

// ============================================================
// Body — 纯运动学基类
// 只负责运动状态维护，不产生力、不消耗燃料、不渲染
// ============================================================
class Body {
public:
    // --- 构造 ---
    Body(sf::Vector2f pos = {0.f, 0.f}, sf::Vector2f vel = {0.f, 0.f},
         float dryMass = 1.f, float fuelMass = 0.f);

    // --- 线运动接口 ---
    // 累加力（多个子系统可同时调用）。
    // ★ 累加器跨帧存活，直到 commitStep() 消费并清零 —— 力在【施加它的那一 tick 的末尾】生效。
    void applyForce(sf::Vector2f force);
    // 在作用点施力：产生线加速度 + 由力臂产生的力矩（刚体力学核心）
    // 力臂 = (worldPoint − position)，τ_z = r.x·F.y − r.y·F.x（position 即质心）
    void applyForceAt(sf::Vector2f force, sf::Vector2f worldPoint);
    // 瞬时冲量施加在作用点：线冲量 + 角冲量（Δω = (r×J)/I）。碰撞力矩机制核心。
    void applyImpulseAt(sf::Vector2f impulse, sf::Vector2f worldPoint);

    // --- 角运动接口 ---
    // 累加力矩 (N·m)：内部按 α = τ/I 换算成 deg/s²。★ 与 applyForceAt / applyImpulseAt 同口径
    //   （都收真 N·m / N·m·s），弧度换算已在各自内部，调用方不得再乘 180/π。
    // ★ AngularMode::None 的刚体（导弹）会【静默丢弃】力矩 —— 给它加力矩不会有任何
    //   反应也不报错；要让它转必须先切 Simulated。
    void applyTorque(float torque);
    // 设置角运动模式（切换时清零角速度/角加速度累积）
    void setAngularMode(AngularMode mode);
    // 质心相对船体原点偏移（本地坐标，在装甲本地系，船头=-y）。★ position 即质心（世界坐标），
    // 船体原点（渲染/装甲枢轴）= position + rotate(−m_comLocal, angle+90)。由质量模型喂入。
    void setComLocal(sf::Vector2f com) { m_comLocal = com; }
    // 读出质心偏移（本地系），供装甲等"需要知道质心在哪"的子系统同步
    sf::Vector2f getComLocal() const { return m_comLocal; }
    // 船体原点（渲染/装甲/武器挂架枢轴）世界坐标；当调用方需要"船体"而非"质心"时用此。
    sf::Vector2f hullOrigin() const;
    // 绕质心的转动惯量 (kg·m²)，由质量模型喂入（随燃料消耗变化）
    void setMomentOfInertia(float I)   { m_inertia = (I > 1e-9f) ? I : 1.0f; }
    float getMomentOfInertia() const   { return m_inertia; }

    // --- 质量接口 ---
    void setFuelMass(float m);
    float getTotalMass() const;

    // --- 运动学推进（★ 每 tick 末唯一写点）---
    // 加速度积分到速度/位置，角加速度积分到角速度/角度，然后清零累加器。
    // ★ 非虚：已无子类重写（原 Missile::update 是唯一重写者，已拆成“制导 + 本函数”）。
    void commitStep(float deltaTime);

    // --- 状态查询 ---
    sf::Vector2f getPosition() const;
    sf::Vector2f getVelocity() const;
    float getAngle() const;
    float getAngularVelocity() const { return angularVelocity; }  // 度/秒（碰撞接触点速度 ω×r 用）

    // --- 存活状态 (子类重写) ---
    virtual bool isDead() const { return false; }

    // --- 碰撞边界 (子类重写) ---
    virtual sf::FloatRect getBounds() const { return sf::FloatRect(); }

    // --- 装甲系统 (子类重写，用于碰撞检测；无装甲返回 nullptr) ---
    virtual ArmorSystem* getArmorSystem() { return nullptr; }
    virtual const ArmorSystem* getArmorSystem() const { return nullptr; }

    // --- 碰撞阵营 (船-船) ---
    // 返回阵营标识，碰撞层以 == 判同阵营跳过（PlayingState.cpp 逐对比较）。
    // ShipEntity 用 m_ownerType: 0=玩家 / 1=敌 / -1=残骸(停活动但保留碰撞)。无装甲体(默认)=0。子类重写。
    virtual int getCollisionType() const { return 0; }

    // --- 直接访问（子类/友元可读写，避免大量 getter/setter 模板） ---
    // 这些是运动状态的核心变量，设置为 public 以简化子类操作
    // 外部应通过 applyForce/applyImpulse/applyTorque 接口操作力/力矩
    sf::Vector2f position;
    sf::Vector2f velocity;
    float angle;           // 度

protected:
    float dryMass;         // 结构质量 (不变)
    float fuelMass;        // 燃料质量 (Engine 每帧更新)

    // 角运动
    AngularMode angularMode;
    float angularVelocity;     // 度/秒
    float angularAcc;          // 累加器：跨帧存活，commitStep() 后清零；单位 度/秒²
    float m_inertia = 1.f;     // 绕质心转动惯量 (kg·m²)，由质量模型喂入
    sf::Vector2f m_comLocal{0.f, 0.f};  // 质心相对原点偏移（本地坐标）

private:
    sf::Vector2f acc;         // 累加器：跨帧存活，commitStep() 后清零
    static constexpr float EPS = 1e-9f;
};
