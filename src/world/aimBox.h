#pragma once
#include <SFML/Graphics.hpp>

class ShipEntity;
class Body;
class Missile;
class FireControl;

// ============================================================
// ThreatMark — 敌方来袭弹的「处置状态」
// ============================================================
// 优先级：CiwsTarget > Intercepted > CiwsCandidate > Tracked > None
enum class ThreatMark {
    None,          // 不在玩家威胁名单里（含敌方拦截弹）→ 维持现状配色
    Tracked,       // 在威胁名单里，但没被任何系统处理
    CiwsCandidate, // 通过近防炮门限（进了射程/航线），但不是当前分配目标
    Intercepted,   // 已派拦截弹（interceptorCount > 0）
    CiwsTarget,    // 近防炮当前的分配目标
};

// 渲染与来袭告警共用的敌方导弹威胁档位（按火控当前分配状态）。
ThreatMark enemyMissileMark(const FireControl& fc, const Missile& m);

class AimBox {
protected:
    sf::Vector2f targetPos;
    sf::Vector2f targetVel;
    float transparency = 0.5f;
    Body* m_owner = nullptr;
    bool getOffScreenEdge(const sf::View& view, sf::Vector2f& edgePos, sf::Vector2f& dir, float paddingTarget) const;

    // 命中检测缓存：每帧 render 时重建，hitTest 遍历
    std::vector<std::pair<Body*, sf::Vector2f>> m_hitCache;

public:
    AimBox() {}
    virtual ~AimBox() = default;

    virtual void update(sf::Vector2f pos, sf::Vector2f vel, Body* owner = nullptr) {
        targetPos = pos;
        targetVel = vel;
        m_owner   = owner;
    }

    void beginHitFrame() { m_hitCache.clear(); }

    void feedHitTarget(sf::Vector2f screenPos) {
        if (m_owner)
            m_hitCache.push_back({m_owner, screenPos});
    }

    Body* hitTest(sf::Vector2i screenPos) const;

    // 是否在屏幕外（调用方据此改用"边缘标记"而不是本体的标记形式）
    bool isOffScreen(const sf::View& view, float zoom) const;

    virtual void draw(sf::RenderTarget& target, float zoom,
                       const ShipEntity& ship,
                       sf::Vector2f mouseWorldPos = {}) = 0;
};

// 敌方来袭弹的威胁配色（框 / 拖尾 / 边缘标记共用同一套）
sf::Color threatMarkColor(ThreatMark mark);

class enemyAimBox : public AimBox {
public:
    void draw(sf::RenderTarget& target, float zoom,
              const ShipEntity& ship, sf::Vector2f = {}) override;
    // 按显式目标绘制同一套角标（只读世界可直接调用，不经过 m_owner）。
    void drawFor(sf::RenderTarget& target, float zoom, const ShipEntity& player,
                 const Body& shipTarget, sf::Vector2f mouseWorldPos = {},
                 bool forceInView = false) const;

private:
    void drawTarget(sf::RenderTarget& target, float zoom, const ShipEntity& player,
                    sf::Vector2f targetPos, sf::Vector2f targetVel, const Body* targetBody,
                    sf::Vector2f mouseWorldPos, bool forceInView) const;
};

class enemyMissileAimBox : public AimBox {
public:
    void setThreatMark(ThreatMark m) { m_threatMark = m; }

    // 屏幕外边缘标记的用色（屏内已改拖尾，本框现在只负责屏外标记）。
    void setEdgeColor(sf::Color c) { m_edgeColor = c; m_edgeColorSet = true; }

    void draw(sf::RenderTarget& target, float zoom,
              const ShipEntity& ship, sf::Vector2f = {}) override;

private:
    ThreatMark m_threatMark = ThreatMark::None;
    sf::Color  m_edgeColor;
    bool       m_edgeColorSet = false;
};

// ============================================================
// missileGroupBox — 导弹分组框（★ 分组：一组的包围矩形）
// ============================================================
class missileGroupBox : public AimBox {
public:
    void setHalfSize(sf::Vector2f halfSize) { m_halfSize = halfSize; }

    void draw(sf::RenderTarget& target, float zoom,
              const ShipEntity& ship, sf::Vector2f = {}) override;

private:
    sf::Vector2f m_halfSize{0.f, 0.f};
};

// 导弹的标记：拖尾（敌我通用）。颜色由调用方给：我方固定蓝，敌方按威胁状态。
// 拦截弹走 1px 线批次；反舰弹走带世界半宽的三角带批次。
// ★ 不再逐枚 draw —— 所有导弹的拖尾追加进同一个顶点数组，整批一次提交。
// ★ 顶点是【玩家相对坐标】（调用方须用"中心减去玩家位置"的视图绘制），数值小、精度好。
class missileTrailMark {
public:
    static void appendTrail(const Missile& m, sf::VertexArray& va,
                            sf::Color color, sf::Vector2f playerPos);
    static void appendWideTrail(const Missile& m, sf::VertexArray& va,
                                sf::Color color, sf::Vector2f playerPos, float halfWidth);
};

// 残骸（中立目标, ownerType −1, 敌舰死亡后永久保留）：空心白色正方形
class debrisBox : public AimBox {
public:
    void draw(sf::RenderTarget& target, float zoom,
              const ShipEntity& ship, sf::Vector2f = {}) override;
};

class playerBox : public AimBox {
public:
    void setBrake(float sweepDegSigned, float brakeAngleDeg, bool showEndLine) {
        m_brakeSweepDeg = sweepDegSigned;
        m_brakeAngleDeg = brakeAngleDeg;
        m_showEndLine   = showEndLine;
    }

    void draw(sf::RenderTarget& target, float zoom,
              const ShipEntity& ship, sf::Vector2f mouseWorldPos = {}) override;

private:
    float m_brakeAngleDeg = 0.f;
    float m_brakeSweepDeg = 0.f;   // ★ 有符号：符号 = ω 方向
    bool  m_showEndLine   = false;
};

// ============================================================
// levelTargetBox — 关卡目标空域
// ============================================================
// ★ 两套尺寸单位，别混：
//   - 矩形本身是【世界尺寸】——长宽直接取自条件的 size。缩放时它跟地形一起
//     变大变小，因为它标的是真实空域，不是界面装饰。
//   - 角标笔画与箭头是【固定屏幕尺寸】——世界尺寸 × zoom = 屏幕常数（同本文件
//     其余框的算法），不管缩放到哪一级，线都等粗、箭头都等大。
// ============================================================
class levelTargetBox : public AimBox {
public:
    void setRegion(sf::Vector2f center, sf::Vector2f size);

    void draw(sf::RenderTarget& target, float zoom,
              const ShipEntity& ship, sf::Vector2f = {}) override;

private:
    sf::Vector2f m_halfSize;   // 半长宽（世界单位）—— 绘制用，由 size × 0.5 预折算
};

// 鼠标十字指示器 — 非 AimBox 语义，独立方法
class MouseCrosshair {
public:
    void drawAt(sf::RenderWindow& window, float scale = 1.f);
    void drawAtPixel(sf::RenderWindow& window, sf::Vector2f p, float scale = 1.f);
};
