#pragma once
#include "../contract/Material.h"
#include "../contract/WarheadDef.h"
#include <SFML/Graphics.hpp>

class BloomRenderer;

class Bullet {
public:
    // warhead：nullptr = 纯动能弹（破片/蜕皮产物/穿甲弹）。非空时 burstHeight/fuseTime 才有效。
    // burstHeight_m：发射时从弹头装订进来的值（载具自持，引爆侧不回读弹头）。
    Bullet(sf::Vector2f pos, sf::Vector2f vel, int id,
           const Material* projMat, float radius_m, float length_m,
           int ownerType, sf::Color color = sf::Color::Yellow,
           float lifetime = 6.f,
           const WarheadDef* warhead = nullptr,
           float burstHeight_m = 0.f, float fuseTime_s = 0.f);

    void updateKinematics(float deltaTime);

    void setTrailOrigin(sf::Vector2f ref, sf::Vector2f refVel);

    void addBloom(BloomRenderer& bloom, const sf::FloatRect& viewRect) const;

    sf::Vector2f   GetPosition()         const { return position; }
    sf::Vector2f   GetVelocity()         const { return velocity; }
    sf::Vector2f   getTrailTail()        const { return m_prevPos + m_trailRef; }
    bool           IsAlive()             const { return active && !m_dying; }

    // ── 系统识别轨迹（纯视觉）：初始化时冻结玩家相对位置/速度，之后只累计弹龄 ──
    bool           hasSystemTrail()      const { return m_systemTrailReady; }
    sf::Vector2f   systemTrailStart()    const { return m_systemTrailStart; }
    sf::Vector2f   systemTrailRelVel()   const { return m_systemTrailRelVel; }
    float          systemTrailAge()      const { return m_systemTrailAge; }

    // 命中即定格：把弹体钉在命中点上（曳光延伸到命中点）并标记退休。
    void Kill(sf::Vector2f deathWorldPos);

    // --- 投射物几何 (供碰撞系统 crater 计算) ---
    float GetMass()        const { return m_massPerLength * m_length; }
    float GetDensity()     const { return m_material->density; }
    float GetLength()      const { return m_length; }
    float GetRadius()      const { return m_radius; }
    const Material* GetMaterial() const { return m_material; }

    // --- 穿透后缩短弹芯 ---
    // exitLength_m: 弹丸残余长度 (装甲材料等效)
    // plateDensity: 被穿透甲板的材料密度
    // newSpeed_mps: 冲塞弹性碰撞后的残余速度（<=0 = 停住）
    void ApplyPenetration(float exitLength_m, float plateDensity, float newSpeed_mps);

    int   getId()        const { return Id; }
    int   getOwnerType() const { return ownerType; }

    bool  hasWarhead()  const { return m_warhead != nullptr; }
    const WarheadDef* warhead() const { return m_warhead; }
    float burstHeight() const { return m_burstHeight; }   // 碰炸后退量 (m)，0 = 碰炸
    // 定时引信剩余秒数：物理阶段（SolidImpact）每 tick 递减一次，归零即引爆。
    float fuseTimer()  const { return m_fuseTimer; }
    void  setFuseTimer(float t) { m_fuseTimer = t; }

    bool active = true;

private:
    // 尾点相对 m_trailRef 存储：曳光钉在观察者参考系，不是世界划痕。
    void pushPrevPos(sf::Vector2f p) { m_prevPos = p - m_trailRef; }

    sf::Vector2f position;
    sf::Vector2f m_prevPos;              // 上一 tick 位置（相对 m_trailRef），曳光尾点
    sf::Vector2f m_trailRef{0.f, 0.f};   // 观察者原点（玩家位姿，世界系）
    bool         m_trailInit = false;    // m_prevPos 是否已从世界坐标转成相对坐标
    // 系统识别轨迹：只保存生成时的玩家参考系快照，弹龄由运动学推进。
    sf::Vector2f m_systemTrailStart;
    sf::Vector2f m_systemTrailRelVel;
    float        m_systemTrailAge = 0.f;
    bool         m_systemTrailReady = false;
    sf::Vector2f velocity;
    sf::Color  m_color;
    const Material* m_material;
    float m_length;                  // 弹芯长度 (m), 穿透后缩短
    float m_radius;                  // 弹芯半径 (m)；曳光半宽也用它
    float m_massPerLength;           // ρ·π·r² (kg/m); GetMass = 本值 × m_length
    int   Id;
    int   ownerType;
    float mTime = 6.f;

    const WarheadDef* m_warhead     = nullptr;   // 指向硬编码表项 Warheads（进程级稳定）
    float             m_burstHeight = 0.f;       // 炸高 (m)，仅碰炸引信读
    float             m_fuseTimer   = 0.f;       // 定时引信剩余秒数，0 = 无定时引信

    // ── 命中定格 ──
    // m_dying：已定格（不再参与碰撞）；本 tick 末的运动学更新把它置 active=false，
    // 下一 tick 的物理阶段回收。
    bool m_dying = false;
};
