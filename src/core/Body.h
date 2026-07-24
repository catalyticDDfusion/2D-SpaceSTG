#pragma once
#include <SFML/System/Vector2.hpp>
#include <SFML/Graphics/Rect.hpp>

class ArmorSystem;

// ============================================================
// 角运动模式
// ============================================================
enum class AngularMode {
    None = 0,   // 无角运动 (Missile)
    Direct,     // 直接设角度 (Enemy: AI 写角度)
    Simulated   // 角加速度→角速度→角度 (Player: 物理旋转)
};

// ============================================================
// Body — 纯运动学基类
// 只负责运动状态维护，不产生力、不消耗燃料、不渲染
// ============================================================
class Body {
public:
    // --- 构造 ---
    Body(sf::Vector2f pos = {0.f, 0.f}, sf::Vector2f vel = {0.f, 0.f},
         float dryMass = 1.f, float fuelMass = 0.f, float payloadMass = 0.f);

    // --- 线运动接口 ---
    // 帧内累加力（多个子系统可同时调用）
    void applyForce(sf::Vector2f force);
    // 瞬时冲量（碰撞等，直接改变速度）
    void applyImpulse(sf::Vector2f impulse);

    // --- 角运动接口 ---
    // 累加力矩 (N·m)，内部按 α = τ/I 转为角加速度，I = m_total × shapeFactor
    void applyTorque(float torque);
    // Direct 模式下直接设角度
    void setAngle(float degrees);
    // 设置角运动模式
    void setAngularMode(AngularMode mode);
    // 形状因子 (m²)，I = m_total × shapeFactor。1D均匀杆: L²/12
    void setShapeFactor(float sf) { m_shapeFactor = sf; }
    float getMomentOfInertia() const { return getTotalMass() * m_shapeFactor; }

    // --- 质量接口 ---
    void setFuelMass(float m);
    void setPayloadMass(float m);
    float getTotalMass() const;

    // --- 运动积分 ---
    // 加速度积分到速度/位置，角加速度积分到角速度/角度，然后清零累加器
    virtual void update(float deltaTime);

    // --- 状态查询 ---
    sf::Vector2f getPosition() const;
    sf::Vector2f getVelocity() const;
    sf::Vector2f getAcceleration() const;
    float getAngle() const;
    float getAngularVelocity() const;
    float getAngularAcceleration() const;
    AngularMode getAngularMode() const;
    float getDryMass() const;
    float getFuelMass() const;
    float getPayloadMass() const;

    // --- 存活状态 (子类重写) ---
    virtual bool isDead() const { return false; }

    // --- 碰撞边界 (子类重写) ---
    virtual sf::FloatRect getBounds() const { return sf::FloatRect(); }

    // --- 装甲系统 (子类重写，用于碰撞检测；无装甲返回 nullptr) ---
    virtual ArmorSystem* getArmorSystem() { return nullptr; }
    virtual const ArmorSystem* getArmorSystem() const { return nullptr; }

    // --- 直接访问（子类/友元可读写，避免大量 getter/setter 模板） ---
    // 这些是运动状态的核心变量，设置为 public 以简化子类操作
    // 外部应通过 applyForce/applyImpulse/applyTorque 接口操作力/力矩
    sf::Vector2f position;
    sf::Vector2f velocity;
    float angle;           // 度

protected:
    float dryMass;         // 结构质量 (不变)
    float fuelMass;        // 燃料质量 (Engine 每帧更新)
    float payloadMass;     // 载荷质量 (武器/乘员等)

    // 角运动
    AngularMode angularMode;
    float angularVelocity;     // 度/秒
    float angularAcc;          // 帧内累加器，update()后清零
    float m_shapeFactor = 1.f; // 形状因子 (m²)，I = m_total × shapeFactor

private:
    sf::Vector2f acc;         // 帧内累加器，update()后清零
    static constexpr float EPS = 1e-9f;
};
