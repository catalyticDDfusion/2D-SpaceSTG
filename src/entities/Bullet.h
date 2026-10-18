#pragma once
#include "../contract/Material.h"
#include "../contract/WarheadDef.h"   // WarheadDef（弹头表项，可为空）
#include <SFML/Graphics.hpp>

class BloomRenderer;

class Bullet {
public:
    // 曳光半宽由弹丸半径推导（见 .cpp 构造）
    // warhead：nullptr = 纯动能弹（破片/蜕皮产物/穿甲弹）。非空时 burstHeight/fuseTime 才有效。
    // burstHeight_m：★ 发射时从弹头装订进来的值（载具自持，引爆侧不回读弹头）。
    Bullet(sf::Vector2f pos, sf::Vector2f vel, int id,
           const Material* projMat, float radius_m, float length_m,
           int ownerType, sf::Color color = sf::Color::Yellow,
           float lifetime = 6.f,
           const WarheadDef* warhead = nullptr,
           float burstHeight_m = 0.f, float fuseTime_s = 0.f);

    // 帧末运动学推进：曳光历史 + 位置 + 寿命（本类唯一的位姿写点）
    void updateKinematics(float deltaTime);

    // 曳光参考原点 = 观察者（玩家）位姿：曳光是相机曝光效果，不是弹丸的世界系划痕。
    // 每 tick 由世界层同步一次；本帧的 Kill / render / updateKinematics 共用同一原点。
    void setTrailOrigin(sf::Vector2f ref);

    // --- 光晕 ---
    // viewRect = 相机世界视口；整条曳光的包围盒全在视口外则直接跳过（视锥剔除）。
    void addBloom(BloomRenderer& bloom, const sf::FloatRect& viewRect) const;

    // --- 碰撞系统接口 ---
    sf::Vector2f   GetPosition()         const { return position; }
    sf::Vector2f   GetVelocity()         const { return velocity; }
    bool           IsAlive()             const { return active && !m_dying; }

    // 命中即定格：把弹体钉在命中点上（曳光延伸到命中点）并标记退休。
    // ★ 位置写入发生在【这里 = 物理阶段】，不是帧末的运动学推进 ⇒ 命中帧的画面
    //   已经在命中点上；下一 tick 的回收再把它删掉。
    void Kill(sf::Vector2f deathWorldPos);

    // --- 投射物几何 (供碰撞系统 crater 计算) ---
    // ★ 每米质量构造时定一次（材料/半径不变，穿透只改长度）→ 命中结算不再重算 ρ·π·r²。
    float GetMass()        const { return m_massPerLength * m_length; }
    float GetDensity()     const { return m_material->density; }
    float GetLength()      const { return m_length; }
    float GetRadius()      const { return m_radius; }
    const Material* GetMaterial() const { return m_material; }

    // --- 穿透后缩短弹芯 ---
    // exitLength_m: 弹丸残余长度 (装甲材料等效)
    // plateDensity: 被穿透甲板的材料密度
    // newSpeed_mps: 冲塞弹性碰撞后的残余速度（<=0 = 停住）
    //   ★ 这是碰撞结果，不是"魔法改速度"；本类没有受力积分，穿透结算只能在这里落一次。
    void ApplyPenetration(float exitLength_m, float plateDensity, float newSpeed_mps);

    int   getId()        const { return Id; }
    int   getOwnerType() const { return ownerType; }

    // ── 战斗部 / 引信（nullptr = 纯动能弹 ⇒ 下面两个引信量都是死值）──
    bool  hasWarhead()  const { return m_warhead != nullptr; }
    const WarheadDef* warhead() const { return m_warhead; }
    float burstHeight() const { return m_burstHeight; }   // 碰炸后退量 (m)，0 = 碰炸
    // 定时引信剩余秒数：物理阶段（SolidImpact）每 tick 递减一次，归零即引爆。
    // ★ 只在物理阶段减 —— 同 tick 同一颗弹会被多路碰撞判定调用，放那里会重复扣。
    float fuseTimer()  const { return m_fuseTimer; }
    void  setFuseTimer(float t) { m_fuseTimer = t; }

    bool active = true;

private:
    // 把 p 压进历史头部(past[0]=最新), 整体后移、最旧顶出。
    // ★ 存的是【相对 m_trailRef】的偏移 —— 曳光钉在观察者参考系里, 不是世界划痕。
    void pushPast(sf::Vector2f p) {
        for (int i = 3; i > 0; --i) past[i] = past[i - 1];
        past[0] = p - m_trailRef;
    }

    sf::Vector2f position;
    sf::Vector2f past[4];            // 近 4 格历史【相对 m_trailRef 的偏移】(past[0]最近), 曳光用
    sf::Vector2f m_trailRef{0.f, 0.f};   // 曳光参考原点（观察者=玩家位姿, 世界系）
    bool         m_trailInit = false;    // past 是否已由世界坐标转成相对坐标（首次同步后置真）
    sf::Vector2f velocity;
    sf::Color  m_color;              // 弹体颜色 (曳光用)
    const Material* m_material;
    float m_length;                  // 弹芯长度 (m), 穿透后缩短
    float m_radius;                  // 弹芯半径 (m), 不变
    float m_massPerLength;           // 每米质量 ρ·π·r² (kg/m), 构造时定; GetMass = 本值 × m_length
    float m_tracerWidth;             // 曳光半宽 (世界单位)
    int   Id;
    int   ownerType;
    float mTime = 6.f;

    // ── 战斗部 / 引信（发射时从弹种 + 火控快照，此后不再变）──
    const WarheadDef* m_warhead     = nullptr;   // 指向硬编码表项 Warheads（进程级稳定）
    float             m_burstHeight = 0.f;       // 炸高 (m)，仅碰炸引信读
    float             m_fuseTimer   = 0.f;       // 定时引信剩余秒数，0 = 无定时引信

    // ── 命中定格 ──
    // m_dying：已定格（不再参与碰撞）；本 tick 末的运动学更新把它置 active=false，
    // 下一 tick 的物理阶段回收。
    bool m_dying = false;
};
