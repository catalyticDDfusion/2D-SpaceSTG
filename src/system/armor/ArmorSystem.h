#pragma once
#include "../../contract/ArmorPlate.h"  // ArmorPlate, ModuleDef, ModuleSpec, HullSection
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

    // ---- 质心 ----
    // ★ 装甲位姿的枢轴是【船体原点】(ShipEntity::syncVisuals 传 hullOrigin())，
    //   不是质心；两者差 Body::m_comLocal（随燃料消耗实时变化）。
    //   凡是"按距离衰减"的算法（核弹）必须用质心，用 GetPosition() 会算错距离。
    //   默认 {0,0} → 质心 = 装甲位姿（导弹这类无偏移体不必设置）。
    void         SetCenterOfMassLocal(sf::Vector2f com) { m_comLocal = com; }
    sf::Vector2f GetCenterOfMassLocal() const { return m_comLocal; }
    sf::Vector2f GetCenterOfMassWorld() const { return LocalToWorld(m_comLocal); }

    // ---- 射线求交 (统一入口) ----
    std::vector<RayHit> IntersectRay(sf::Vector2f worldOrigin,
                                      sf::Vector2f worldVelocity) const;

    // ---- 甲块宽度 (阵营设定：Player 0.01m, Enemy 0.1m) ----
    void  SetBlockWidth(float w) { m_blockWidth = w; }
    float GetBlockWidth() const   { return m_blockWidth; }

    // ---- 船壳段长 (玩家 1m / 敌人 10m)：BuildHull 按段长把段切片成多边形边数 ----
    void  SetSegmentLen(float l) { m_segmentLen = l; }
    float GetSegmentLen() const  { return m_segmentLen; }

    // ---- 范围伤害 (热辐射: 只剥蚀【受照面】那一侧甲块) ----
    //   worldIncomingDir = 辐射来向 (由辐射源指向甲片, 不要求归一化)。
    void AccumulateDamage(int plateIdx, float energy_J,
                          sf::Vector2f worldIncomingDir);
    // 本帧甲片损伤结算（模块失能判定）；名字里的 impulse 是历史遗留（冲量通道已移除）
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

    // ---- 自适应射线数 (尾焰：锥角固定，只求条数) ----
    int ComputeOptimalRayCount(sf::Vector2f worldOrigin, float fanWidth) const;

    // ---- 射线扇区 (核弹：瞄准质心、覆盖整船) ----
    // 与 ComputeOptimalRayCount 的差别：那个只回答"这个锥角要几条射线"，
    // 扇区位置由调用方自己摆；这里连【朝向 + 角宽 + 角步 + 射线长】一起给全，
    // 因为核爆是各向同性、没有天然朝向，唯一正确的中心线就是"指向质心"。
    struct RayFan {
        float baseAngle = 0.f;   // 扇区中心线 (指向质心)
        float span      = 0.f;   // 扇区总角宽 (rad) = 2R/d，上限 2π(内爆)
        float step      = 0.f;   // 相邻射线夹角 = span / nRays
        int   nRays     = 0;     // 0 = 退化装甲，调用方应跳过
        float maxDist   = 0.f;   // 射线最大长度 (原点 → 最远甲片)
    };
    RayFan ComputeRayFan(sf::Vector2f worldOrigin) const;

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
    sf::Vector2f m_comLocal{0.f, 0.f};   // 质心相对装甲枢轴（= 船体原点）的偏移，装甲本地系
};
