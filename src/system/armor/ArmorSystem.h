#pragma once
#include "ArmorPlate.h"  // ArmorPlate, ModuleDef, ModuleSpec, HullSection
#include <SFML/Graphics.hpp>
#include <vector>
#include <string>
#include <functional>

// ============================================================
// RayHit — 射线求交返回
// ============================================================
struct RayHit {
    float        t = 0.f;         // 线段参数 (t<0 穿透, t>0 前方)
    int          plateId  = -1;   // m_plates 索引
    int          layerId  = -1;
    int          moduleId = -1;
    sf::Vector2f localPoint;
    sf::Vector2f worldPoint;      // 已预计算，世界空间命中点
};

// ============================================================
// ArmorSystem — 一艘船的全部防护 (拍平存储, 统一坐标)
// ============================================================
class ArmorSystem {
public:
    struct LayerInfo {
        const char*        name;
        const ArmorScheme* defaultScheme;
        float              defaultThickness;
        float              depth      = 1.0f;  // Z轴宽度 (m)，舰船1.0，导弹0.2
        bool               reflective = false;
    };

    // ---- 层管理 ----
    int  AddLayer(const char* name, const ArmorScheme* scheme, float thickness,
                  float depth = 1.0f);
    void SetLayerReflective(int layerId, bool r);
    const LayerInfo& GetLayer(int id) const;
    int  GetLayerCount() const { return static_cast<int>(m_layers.size()); }

    // ---- 外壳甲片 (layerId 指定层) ----
    void AddHullPlate(int layerId, sf::Vector2f a, sf::Vector2f b);
    void AddHullPlates(int layerId, const std::vector<sf::Vector2f>& verts);
    void BuildHull(int layerId, const std::vector<HullSection>& sections);

    // ---- 模块管理 ----
    int  AddModule(const char* name, sf::Color color, bool canCookoff = false,
                   ModuleType type = ModuleType::Structure);
    void AddModulePlate(int moduleId, sf::Vector2f a, sf::Vector2f b,
                        const ArmorScheme* scheme, float thickness);
    void AddModulePlates(int moduleId, const std::vector<sf::Vector2f>& verts,
                         const ArmorScheme* scheme, float thickness);
    void BuildModules(const std::vector<ModuleSpec>& specs);
    void DestroyModule(int moduleId);
    bool IsModuleDestroyed(int moduleId) const;
    const ModuleDef* GetModuleDef(int moduleId) const;
    int  FindModule(const char* name) const;
    sf::Vector2f GetModuleWorldCenter(int moduleId) const;
    int  GetModuleCount() const { return static_cast<int>(m_modules.size()); }

    // ---- 世界变换 ----
    void SetPosition(sf::Vector2f pos) { m_pos = pos; }
    void SetRotation(float deg)       { m_rot = deg; }
    void SetVelocity(sf::Vector2f vel){ m_vel = vel; }
    void Move(sf::Vector2f delta)     { m_pos += delta; }
    sf::Vector2f GetPosition() const  { return m_pos; }
    float        GetRotation() const  { return m_rot; }
    sf::Vector2f GetVelocity() const  { return m_vel; }
    sf::Vector2f WorldToLocal(sf::Vector2f world) const;
    sf::Vector2f LocalToWorld(sf::Vector2f local) const;
    sf::FloatRect GetAABB() const;

    // ---- 射线求交 (统一入口, 替代 CollisionSystem 多 armor 手动遍历) ----
    std::vector<RayHit> IntersectRay(sf::Vector2f worldOrigin,
                                      sf::Vector2f worldVelocity) const;

    // ---- 范围伤害 ----
    void AccumulateDamage(int plateIdx, float energy_J,
                          float impulse_Ns, DamageType type);
    void FlushFrameImpulse();

    // ---- 自适应射线数 ----
    int ComputeOptimalRayCount(sf::Vector2f worldOrigin, float fanWidth) const;

    // ---- 访问 ----
    std::vector<ArmorPlate>&       GetPlates()       { return m_plates; }
    const std::vector<ArmorPlate>& GetPlates() const { return m_plates; }
    int  GetPlateCount() const { return static_cast<int>(m_plates.size()); }

    // ---- 状态 ----
    void Reset();
    void Draw(sf::RenderWindow& window) const;

    // ---- 回调：模块失能通知 ----
    std::function<void(int moduleId)> onModuleDisabled;

private:
    sf::Transform getTransform() const;
    sf::Transform getInverseTransform() const;
    sf::Color GetPlateColor(const ArmorPlate& plate) const;
    void OnPlateDestroyed(int plateId);

    // 通用: 构造甲片物理参数
    void InitPlate(ArmorPlate& p, const ArmorScheme* scheme, float thickness,
                   float depth = 1.0f);

    std::vector<ArmorPlate> m_plates;
    std::vector<ModuleDef>  m_modules;
    std::vector<LayerInfo>  m_layers;
    sf::Vector2f m_pos;
    float        m_rot = 0.f;
    sf::Vector2f m_vel;
};
