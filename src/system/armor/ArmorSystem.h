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
        const Material*  defaultMaterial;
        float            defaultThickness;
    };

    // ---- 层管理 ----
    int  AddLayer(const Material* mat, float thickness);
    void SetReflective(bool r) { m_reflective = r; }   // 整船反射开关（热辐射 99% 减免，船级）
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
                        const Material* mat, float thickness);
    void AddModulePlates(int moduleId, const std::vector<sf::Vector2f>& verts,
                         const Material* mat, float thickness);
    void BuildModules(const std::vector<ModuleSpec>& specs);
    void DestroyModule(int moduleId);
    bool IsModuleDestroyed(int moduleId) const;
    bool IsModuleDamaged(int moduleId) const;
    // 单甲片击穿是否足以摧毁所属模块 (按模块类型阈值 ModuleBreachThreshold; 非模块甲片 → false)
    bool IsPlateFatalToModule(int plateIdx) const;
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

    // ---- 射线求交 (统一入口) ----
    std::vector<RayHit> IntersectRay(sf::Vector2f worldOrigin,
                                      sf::Vector2f worldVelocity) const;

    // ---- 甲块宽度 (阵营设定：Player 0.01m, Enemy 0.1m) ----
    void  SetBlockWidth(float w) { m_blockWidth = w; }
    float GetBlockWidth() const   { return m_blockWidth; }

    // ---- 船壳段长 (玩家 1m / 敌人 10m)：BuildHull 按段长把段切片成多边形边数 ----
    void  SetSegmentLen(float l) { m_segmentLen = l; }
    float GetSegmentLen() const  { return m_segmentLen; }

    // ---- 范围伤害 (热辐射均匀剥蚀甲块) ----
    void AccumulateDamage(int plateIdx, float energy_J);
    void FlushFrameImpulse();

    // ---- 船-船撞击塌板: 碰撞韧性耗尽 → 整板塌(毁所有块) → 从碰撞/渲染移除 ----
    void CrumplePlate(int plateIdx);

    // ---- 单次弹丸命中 (crater/spall 参数由 ArmorFrag::Compute 提供) ----
    // 依据弹丸来向(worldIncomingDir)区分入口/出口面:
    //   入口面累加 crater(挖坑), 出口面累加 spall(崩落)。
    void ApplyImpact(int plateIdx,
                     sf::Vector2f localHitPoint,
                     sf::Vector2f worldIncomingDir,
                     float craterRadius_m, float craterDepth_m,
                     float spallRadius_m, float spallDepth_m);

    // ---- 自适应射线数 ----
    int ComputeOptimalRayCount(sf::Vector2f worldOrigin, float fanWidth) const;

    // ---- 访问 ----
    std::vector<ArmorPlate>&       GetPlates()       { return m_plates; }
    const std::vector<ArmorPlate>& GetPlates() const { return m_plates; }
    int  GetPlateCount() const { return static_cast<int>(m_plates.size()); }

    // ---- 状态 ----
    void Reset();          // 损伤重置：只清甲块蚀损/摧毁 + 模块健康，保留几何
    void ClearGeometry();  // 清空全部几何（层/甲片/模块），重建前调用
    void Draw(sf::RenderWindow& window) const;

    // ---- 回调：模块失能通知 ----
    std::function<void(int moduleId)> onModuleDisabled;

private:
    sf::Transform getTransform() const;
    sf::Transform getInverseTransform() const;
    sf::Color GetPlateColor(const ArmorPlate& plate) const;
    void OnPlateDestroyed(int plateId);

    // 通用: 构造甲片物理参数
    void InitPlate(ArmorPlate& p, const Material* mat, float thickness);

    std::vector<ArmorPlate> m_plates;
    std::vector<ModuleDef>  m_modules;
    std::vector<LayerInfo>  m_layers;
    float m_blockWidth = 0.1f;   // 默认 0.1m (Enemy), Player 覆盖为 0.01m
    float m_segmentLen = 10.f;   // 默认 10m (Enemy), Player 覆盖为 1m
    bool  m_reflective = false;  // 整船反射开关（热辐射 99% 减免；残余穿透率见 ArmorSystem.cpp 的 kReflectiveTransmit）
    sf::Vector2f m_pos;
    float        m_rot = 0.f;
    sf::Vector2f m_vel;
};
