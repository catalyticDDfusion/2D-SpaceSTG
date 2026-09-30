#pragma once
#include <SFML/Graphics.hpp>

class ShipEntity;
class Body;

// ============================================================
// ThreatMark — 敌方来袭弹的「处置状态」（★ 临时任务，未来会重写）
// ============================================================
// 数据源 = 【玩家火控】的只读查询（FireControl::trackFor / interceptorCount），
// 由 PlayingRenderer 每帧查出后喂给 enemyMissileAimBox —— aimBox 只认这个枚举，
// 不认识 FireControl / SensorTrack，保持「只画不管」。
// 优先级：CiwsTarget > Intercepted > CiwsCandidate > Tracked > None
//         （前两者可以同时成立，取前者）。
enum class ThreatMark {
    None,          // 不在玩家威胁名单里（含敌方拦截弹）→ 维持现状配色
    Tracked,       // 在威胁名单里，但没被任何系统处理
    CiwsCandidate, // 通过近防炮门限（进了射程/航线），但不是当前分配目标
    Intercepted,   // 已派拦截弹（interceptorCount > 0）
    CiwsTarget,    // 近防炮当前的分配目标
};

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

    // 每帧 render 前清空缓存
    void beginHitFrame() { m_hitCache.clear(); }

    // render 循环中逐个喂入（screenPos = window.mapCoordsToPixel(enemy.pos)）
    void feedHitTarget(sf::Vector2f screenPos) {
        if (m_owner)
            m_hitCache.push_back({m_owner, screenPos});
    }

    // 屏幕空间命中检测：遍历帧内缓存的全部目标，距离 < 30px 即命中
    Body* hitTest(sf::Vector2i screenPos) const;

    virtual void draw(sf::RenderTarget& target, float zoom,
                       const ShipEntity& ship,
                       sf::Vector2f mouseWorldPos = {}) = 0;
};

class enemyAimBox : public AimBox {
public:
    void draw(sf::RenderTarget& target, float zoom,
              const ShipEntity& ship, sf::Vector2f = {}) override;

    // 锁定标记（在 draw 后调用，若此敌舰是锁定目标则绘制）
    void drawLockMarker(sf::RenderTarget& target, float zoom) const;
};

class enemyMissileAimBox : public AimBox {
public:
    // ★ 临时任务：每帧设目标前先喂处置状态（渲染侧查表得到），仅供配色。
    void setThreatMark(ThreatMark m) { m_threatMark = m; }

    // 不叠色开关：置 true → 本框用「max 混合」绘制。配合离屏 RT（黄/青两组各走一次，
    //   见 PlayingRenderer），使同色框重叠时不叠 alpha。
    void setNoStackBlend(bool on) { m_noStack = on; }

    // ★ 分组：组内成员(≥2 发)不再逐个画相对速度箭头 —— 箭头改由组框在组中心画一次。
    void setShowRelVelArrow(bool on) { m_showRelVelArrow = on; }

    void draw(sf::RenderTarget& target, float zoom,
              const ShipEntity& ship, sf::Vector2f = {}) override;

private:
    ThreatMark m_threatMark = ThreatMark::None;
    bool       m_noStack    = false;
    bool       m_showRelVelArrow = true;
};

// ============================================================
// missileGroupBox — 导弹分组框（★ 分组：一组的包围矩形）
// ============================================================
// 中性色空心矩形（= 组内 xy 范围 ×1.1） + 组中心一次相对速度箭头。
//   单发组不画框（仍由 enemyMissileAimBox 照常画箭头）；组中心屏外不画。
// 数据由 PlayingRenderer 每帧从聚类结果喂入（setHalfSize + update）。
class missileGroupBox : public AimBox {
public:
    // halfSize = 矩形半长宽（世界单位）
    void setHalfSize(sf::Vector2f halfSize) { m_halfSize = halfSize; }

    void draw(sf::RenderTarget& target, float zoom,
              const ShipEntity& ship, sf::Vector2f = {}) override;

private:
    sf::Vector2f m_halfSize{0.f, 0.f};
};

class playerMissileBox : public AimBox {
public:
    void draw(sf::RenderTarget& target, float zoom,
              const ShipEntity& ship, sf::Vector2f = {}) override;
};

// 残骸（中立目标, ownerType −1, 敌舰死亡后永久保留）：空心白色正方形
class debrisBox : public AimBox {
public:
    void draw(sf::RenderTarget& target, float zoom,
              const ShipEntity& ship, sf::Vector2f = {}) override;
};

class playerBox : public AimBox {
public:
    // ★ 预测刹车（数据由渲染侧从 snapshot 算出 —— brakeDist_deg 在 TelemetrySnapshot 上、
    //   不在 ShipEntity 上，故用 setter 喂入）：
    //   sweepDegSigned = 有符号扇形张开角(度) = ±min(|ω| × 1s, brakeDist)（符号 = ω 方向）；
    //   brakeAngleDeg  = 绝对刹车角(度，不归一化)（仅画终点棒时用得上）；
    //   showEndLine    = 是否画终点棒。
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
// AimBox 家族的一员，但目标不是实体：没有 owner、没有速度、不参与点击命中。
// 数据来自 Levels::Condition（point + radius），即"飞到这块空域去"的目标区。
//
// ★ 两套尺寸单位，别混：
//   - 矩形本身是【世界尺寸】——长宽直接取自条件的 size。缩放时它跟地形一起
//     变大变小，因为它标的是真实空域，不是界面装饰。
//   - 角标笔画与箭头是【固定屏幕尺寸】——世界尺寸 × zoom = 屏幕常数（同本文件
//     其余框的算法），不管缩放到哪一级，线都等粗、箭头都等大。
// ============================================================
class levelTargetBox : public AimBox {
public:
    // 设定目标空域：center = 矩形中心（世界坐标），size = 长宽（全宽/全高，世界单位）。
    // 不走 AimBox::update —— 它要 vel/owner，此处两者皆无意义。
    void setRegion(sf::Vector2f center, sf::Vector2f size);

    // 目标空域整体在屏外时退回 AimBox 家族通用的边缘标记（否则玩家完全看不到目标）。
    void draw(sf::RenderTarget& target, float zoom,
              const ShipEntity& ship, sf::Vector2f = {}) override;

private:
    sf::Vector2f m_halfSize;   // 半长宽（世界单位）—— 绘制用，由 size × 0.5 预折算
};

// 鼠标十字指示器 — 非 AimBox 语义，独立方法
class MouseCrosshair {
public:
    void drawAt(sf::RenderWindow& window, float scale = 1.f);
};
