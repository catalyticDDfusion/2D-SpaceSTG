#ifndef ARMOR_SYSTEM_H
#define ARMOR_SYSTEM_H

// ★ 此处不用 `#pragma once`：本头被 30+ 文件包含，而 MinGW 下 `#pragma once` 对
//   “刚被外部工具改写过”的头文件会偶发失效（同一 TU 内体被处理两次 → 重定义报错）。
//   经典 include guard 无此问题。
#include "../../contract/ArmorPlate.h"  // ArmorPlate, ModuleDef, ModuleSpec, HullPlateDef
#include <SFML/Graphics.hpp>
#include <cmath>
#include <vector>
#include <string>
#include <functional>

// ============================================================
// ArmorSystem — 一艘船的全部防护 (拍平存储, 统一坐标)
// ============================================================
class ArmorSystem {
public:
    struct LayerInfo {
        const Material*  defaultMaterial;
        float            defaultThickness;
    };

    int  AddLayer(const Material* mat, float thickness);
    void SetReflective(bool r) { m_reflective = r; }   // 整船反射开关（热辐射 99% 减免，船级）
    int  GetLayerCount() const { return static_cast<int>(m_layers.size()); }
    // 船体填充使用的外层（cfg.layers 下标）；-1 = 自动选择
    void SetOuterLayer(int layer) { m_outerLayer = layer; }
    int  GetOuterLayer() const { return m_outerLayer; }
    // 独立填充轮廓（编辑器节点组）。填充用它构造梯形，不再读被模块裁过的运行期甲片。
    void SetOuterOutline(HullOutline outline) { m_outerOutline = std::move(outline); }
    const HullOutline& GetOuterOutline() const { return m_outerOutline; }

    void AddHullPlate(int layerId, sf::Vector2f a, sf::Vector2f b);
    // 存储甲片 → 运行期甲片：按 m_segmentLen 等长切分；mirror 片额外生成 x=0 镜像。
    // clipPolys 非空时，线段落在这些凸多边形内的部分被剔除（不显示/不碰撞/不计质量）。
    void BuildPlates(int layerId, const std::vector<HullPlateDef>& plates,
                     const std::vector<std::vector<sf::Vector2f>>* clipPolys = nullptr);

    int  AddModule(const char* name, sf::Color color, bool canCookoff = false,
                   ModuleType type = ModuleType::Structure);
    void AddModulePlate(int moduleId, sf::Vector2f a, sf::Vector2f b,
                        const Material* mat, float thickness, bool attachment = false);
    void AddModulePlates(int moduleId, const std::vector<sf::Vector2f>& verts,
                         const Material* mat, float thickness, bool attachment = false);
    void BuildModules(const std::vector<ModuleSpec>& specs);
    // 就地覆写某模块全部甲片的端点（顺序 = AddModulePlates 的边顺序；顶点数不符则不动几何）。
    // ★ 仅限【保长变形】（刚体旋转）：length/blocks/destroyedBlocks 原地继续有效
    //   （损伤逐块保留），且不增删甲片 ⇒ m_plates 布局与所有 plateIdx 不变。
    void SetModulePlatePoints(int moduleId, const std::vector<sf::Vector2f>& pts);
    void DestroyModule(int moduleId);
    bool IsModuleDestroyed(int moduleId) const;
    bool IsModuleDamaged(int moduleId) const;
    // 单甲片击穿是否足以摧毁所属模块 (按模块类型阈值 ModuleBreachThreshold; 非模块甲片 → false)
    bool IsPlateFatalToModule(int plateIdx) const;
    const ModuleDef* GetModuleDef(int moduleId) const;
    sf::Vector2f GetModuleWorldCenter(int moduleId) const;
    int  GetModuleCount() const { return static_cast<int>(m_modules.size()); }

    void SetPosition(sf::Vector2f pos) { m_pos = pos; m_aabbDirty = true; m_xfDirty = true; }
    void SetRotation(float deg)       { m_rot = deg; m_aabbDirty = true; m_xfDirty = true; }
    void SetVelocity(sf::Vector2f vel){ m_vel = vel; }
    sf::Vector2f GetPosition() const  { return m_pos; }
    sf::Vector2f GetVelocity() const  { return m_vel; }
    sf::Vector2f WorldToLocal(sf::Vector2f world) const;
    sf::Vector2f LocalToWorld(sf::Vector2f local) const;
    // 惰性缓存的世界包围盒：遍历全部甲片算一次，位姿/几何不变则直接返回缓存
    // （失效点见 m_aabbDirty；本函数被碰撞粗筛按【弹数 × 甲目标数】调用）。
    sf::FloatRect GetAABB() const;

    // ---- 质心 ----
    // ★ 装甲位姿的枢轴是【船体原点】(ShipEntity::syncVisuals 传 hullOrigin())，
    //   不是质心；两者差 Body::m_comLocal（随燃料消耗实时变化）。
    //   凡是"按距离衰减"的算法（核弹）必须用质心，用 GetPosition() 会算错距离。
    //   默认 {0,0} → 质心 = 装甲位姿（导弹这类无偏移体不必设置）。
    void         SetCenterOfMassLocal(sf::Vector2f com) { m_comLocal = com; }
    sf::Vector2f GetCenterOfMassWorld() const { return LocalToWorld(m_comLocal); }

    void  SetBlockWidth(float w) { m_blockWidth = w; }

    void  SetSegmentLen(float l) { m_segmentLen = l; }

    // ── 核爆 X 射线衰减（单一真源）──
    static constexpr float kNukeHalfMassThickness_kgpm2 = 60.f;
    // 透射率低于该值 → 按完全沉积处理，射线停止穿透。
    static constexpr float kNukePenetrationStopT = 0.2f;
    static float NukeTransmission(float thickness_m, float density_kgpm3) {
        if (!(thickness_m > 0.f) || !(density_kgpm3 > 0.f)) return 0.f;
        return std::exp2(-density_kgpm3 * thickness_m /
                         kNukeHalfMassThickness_kgpm2);
    }

    // ---- 范围伤害 (热辐射: 只剥蚀【受照面】那一侧甲块) ----
    //   worldIncomingDir = 辐射来向 (由辐射源指向甲片, 不要求归一化)。
    void AccumulateDamage(int plateIdx, float energy_J,
                          sf::Vector2f worldIncomingDir);
    void FlushFrameImpulse();

    // ---- 核爆气化冲量（X 射线烧蚀路径，与热剥蚀并列）----
    //   逐命中只累计能量/冲量；帧末 FlushNukeImpulse 统一结算气化/过热/削薄/断裂。
    //   rayDirWorld = 射线方向(世界单位向量)；用于取【受照面】法向（朝爆心）。
    //   ★ 反射舰(IsReflective)：不沉积能量（无气化），只吃自带冲量。
    //   energy_J   = 本片实际沉积能量（已扣透射）
    //   incident_J = 到达本片的入射能量（未扣透射；用于帧末气化深度）
    void DepositNuke(int plateIdx, float energy_J, float incident_J,
                     float impulse_Ns,
                     sf::Vector2f rayDirWorld, sf::Vector2f worldHitPoint);
    // 撞击：气化冲量(已算好) + 沉积热直接累计，不重算气化。
    //   impulse_Ns      = 甲片/船体拿到的份额（未穿透 0.5·I_gas，穿透 0.1·I_gas）
    //   fullImpulse_Ns  = 气体总冲 I_gas；只有 ≥100kN·s 才累进核爆超压途径
    void AddNukeImpulse(int plateIdx, float impulse_Ns, float fullImpulse_Ns, float heat_J,
                        sf::Vector2f rayDirWorld, sf::Vector2f worldHitPoint);
    void AddImpactHeat(int plateIdx, sf::Vector2f worldHitPoint, float heat_J);
    void UpdateThermal(float dt);
    void FlushNukeImpulse();
    bool IsReflective() const { return m_reflective; }

    void CrumplePlate(int plateIdx);

    void ApplyImpact(int plateIdx,
                     sf::Vector2f localHitPoint,
                     sf::Vector2f worldIncomingDir,
                     float holeRadius_m, float holeDepthNormal_m,
                     float sleeveOuterRadius_m,
                     float spallRadius_m, float spallDepth_m);

    // ---- 自适应射线数 (尾焰：锥角固定，只求条数) ----
    // 密度与核弹 ComputeRayFan 同源：弧间距 = 甲片标准长/8，按"最远甲片 = dist + 半船长"定标。
    // 无上限截断；返回 0 = 退化装甲（段长/距离非正），调用方应跳过。
    int ComputeOptimalRayCount(sf::Vector2f worldOrigin, float fanWidth) const;

    // ---- 射线扇区 (核弹：瞄准质心、覆盖整船) ----
    // 与 ComputeOptimalRayCount 的差别：那个只回答"这个锥角要几条射线"，
    // 扇区位置由调用方自己摆；这里连【朝向 + 角宽 + 角步 + 射线长】一起给全，
    // （密度规则两者同源 = 甲片标准长/8；R 取法不同：这里遍历甲片取真值，那边用 dist+半船长估）
    // 因为核爆是各向同性、没有天然朝向，唯一正确的中心线就是"指向质心"。
    struct RayFan {
        float baseAngle = 0.f;   // 扇区中心线 (指向质心)
        float span      = 0.f;   // 扇区总角宽 (rad) = 2R/d，上限 2π(内爆)
        float step      = 0.f;   // 相邻射线夹角 = span / nRays
        int   nRays     = 0;     // 0 = 退化装甲，调用方应跳过
        float maxDist   = 0.f;   // 射线最大长度 (原点 → 最远甲片)
    };
    RayFan ComputeRayFan(sf::Vector2f worldOrigin) const;

    std::vector<ArmorPlate>&       GetPlates()       { return m_plates; }
    const std::vector<ArmorPlate>& GetPlates() const { return m_plates; }

    // 本地 → 世界变换。★ 渲染侧一次取用、交给 GPU 做 model-view 矩阵
    //   （逐顶点 LocalToWorld = 每顶点重建 Transform + sin/cos）。
    sf::Transform getTransform() const;

    void Reset();          // 损伤重置：只清甲块蚀损/摧毁 + 模块健康，保留几何
    void ClearGeometry();  // 清空全部几何（层/甲片/模块），重建前调用
    void Draw(sf::RenderWindow& window) const;

    std::function<void(int moduleId)> onModuleDisabled;

    // ---- 回调：核爆冲量传出 ----
    //   每 (tick × 甲片) 调用一次，传【原始】冲量（不 damp/buff）。
    //   impulseWorld 方向 = 背离爆心（气化反冲沿射线传播方向）；worldPoint = 命中点（角冲量力臂）。
    std::function<void(sf::Vector2f impulseWorld, sf::Vector2f worldPoint)> onImpulse;

private:
    sf::Transform getInverseTransform() const;
    sf::Color GetPlateColor(const ArmorPlate& plate) const;
    void OnPlateDestroyed(int plateId);
    sf::Vector2f NukeNormal(const ArmorPlate& p, sf::Vector2f rayDir) const;
    bool NukeOverThreshold(int plateIdx, float extraImpulse,
                           float thickness_m) const;
    // 帧末统一结算：气化深度、能量三分、过热、削薄、断裂。
    void SettleNukePlate(int plateIdx);

    void InitPlate(ArmorPlate& p, const Material* mat, float thickness);

    std::vector<ArmorPlate> m_plates;
    std::vector<ModuleDef>  m_modules;
    std::vector<LayerInfo>  m_layers;
    // ★ 这两个只是兜底值（导弹装甲就用它们）：真实值由装配器统一注入 ——
    //   ShipHardware::kBlockW_m / kSegLen_m（全船一致，含编辑器预览）。不再进舰船配置文件。
    float m_blockWidth = 0.1f;
    float m_segmentLen = 10.f;
    bool  m_reflective = false;  // 整船反射开关（热辐射 99% 减免；残余穿透率见 ArmorSystem.cpp 的 kReflectiveTransmit）
    int   m_outerLayer = -1;     // 船体填充外层；-1 = 自动
    HullOutline m_outerOutline;   // 独立填充轮廓（编辑器节点组）
    sf::Vector2f m_pos;
    float        m_rot = 0.f;
    sf::Vector2f m_vel;
    sf::Vector2f m_comLocal{0.f, 0.f};   // 质心相对装甲枢轴（= 船体原点）的偏移，装甲本地系

    // ── AABB 惰性缓存 ──
    // ★ GetAABB 要遍历全部甲片（O(甲片数)），而碰撞粗筛每帧按【弹数 × 甲目标数】调它
    //   （SolidImpact 一帧 7 趟）—— 位姿/几何不变时重算纯属浪费。
    //   失效点：SetPosition / SetRotation / AddHullPlate / AddModulePlate /
    //            SetModulePlatePoints / ClearGeometry。
    //   （Reset 只清损伤、不动几何 ⇒ 不需置脏；localA/localB 仅在构造时写入。）
    mutable sf::FloatRect m_aabbCache;
    mutable bool          m_aabbDirty = true;

    // ── 位姿变换惰性缓存（正向 + 逆向）──
    //   getTransform 每次都新建 sf::Transform 并做一次 sin/cos，getInverse 还要通用 3×3 求逆；
    //   而 WorldToLocal/LocalToWorld 在射线/碰撞热路径上每条射线要调 2~4 次，
    //   位姿在一次爆炸/一帧内不变 ⇒ 只在位姿变化时重建一次。
    //   失效点：SetPosition / SetRotation。
    mutable sf::Transform m_xf;
    mutable sf::Transform m_xfInv;
    mutable bool          m_xfDirty = true;
};

#endif  // ARMOR_SYSTEM_H
