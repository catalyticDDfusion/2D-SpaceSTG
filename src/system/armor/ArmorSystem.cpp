#include "ArmorSystem.h"
#include "../../shipyard/ModuleGeometry.h"  // ModuleLocalPolygon（编辑器共用）
#include "core/Constants.h"   // Const::PI
#include "ArmorCollision.h"  // LineSegmentIntersect
#include <cmath>
#include <algorithm>

// ============================================================
// 可调参数
// ============================================================
// 反射层（整船开关）对热辐射的【残余穿透率】：1% 进入甲片 = 99% 免疫。
//   0 = 完全免疫；1 = 完全无减伤。想调强弱改这一个数。
//   适用范围 = 所有走 AccumulateDamage 的热辐射伤害（核弹射线 / 尾焰射线）。
static constexpr float kReflectiveTransmit = 0.0f;   // 反射舰 = 100% 辐射免疫（原 1% 透过）

// 块级温度
static constexpr float kAmbientTemp      = 293.f;    // 环境温度 (K)
static constexpr float kAmbientTemp4     = kAmbientTemp * kAmbientTemp * kAmbientTemp * kAmbientTemp;
static constexpr float kStefanBoltzmann  = 5.67e-8f; // σ (W/(m²·K⁴))
static constexpr float kEmissivity       = 1.0f;     // 黑体

// 核爆 X 射线的半衰距离见 ArmorSystem.h：统一 4 g/cm²（面密度），
//   线性半衰厚度由材料密度换算，不再使用固定 20 mm。
// 气体→核爆超压途径的算力门：气体总冲 I_gas < 100 kN·s 时不累进
//   nukeOverpressureAcc（跳过核爆超压计算）；甲片/船体份额（0.1/0.5）不受此门影响。
static constexpr float kGasNukeOverpressureGate_NS = 100000.f;

void ArmorSystem::InitPlate(ArmorPlate& p, const Material* mat, float thickness) {
    p.material = mat;
    float dx = p.localB.x - p.localA.x, dy = p.localB.y - p.localA.y;
    p.length = std::sqrt(dx * dx + dy * dy);

    p.blockWidth_m = m_blockWidth;
    p.originalThickness_m = thickness;
    p.maxThickness_m = thickness;   // 只随核爆升华减小；子弹 crater 不写回
    int blockCount = static_cast<int>(std::ceil(p.length / m_blockWidth));
    if (blockCount < 1) blockCount = 1;
    p.blocks.resize(static_cast<size_t>(blockCount));
}

int ArmorSystem::AddLayer(const Material* mat, float thickness) {
    m_layers.push_back({mat, thickness});
    return static_cast<int>(m_layers.size()) - 1;
}

void ArmorSystem::AddHullPlate(int layerId, sf::Vector2f a, sf::Vector2f b) {
    if (layerId < 0 || layerId >= static_cast<int>(m_layers.size())) return;
    const auto& layer = m_layers[layerId];

    ArmorPlate p{a, b};
    p.layerId  = layerId;
    p.moduleId = -1;
    InitPlate(p, layer.defaultMaterial, layer.defaultThickness);
    m_plates.push_back(p);
    m_aabbDirty = true;   // 几何变了 → AABB 缓存失效
}

void ArmorSystem::BuildPlates(int layerId, const std::vector<HullPlateDef>& plates,
                              const std::vector<std::vector<sf::Vector2f>>* clipPolys) {
    // 一条存储甲片 → 若干等长运行期甲片（块数 = ceil(len / m_blockWidth)，与存储粒度解耦）。
    auto addSplit = [&](sf::Vector2f a, sf::Vector2f b) {
        const float dx = b.x - a.x, dy = b.y - a.y;
        const float len = std::sqrt(dx * dx + dy * dy);
        if (len <= 1e-6f) return;
        const int segs = std::max(1, static_cast<int>(std::ceil(len / m_segmentLen)));
        sf::Vector2f prev = a;
        for (int i = 1; i <= segs; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(segs);
            const sf::Vector2f p{a.x + dx * t, a.y + dy * t};
            AddHullPlate(layerId, prev, p);
            prev = p;
        }
    };

    // 模块占地内的部分整体剔除：只对可见段切分/建甲片。
    auto addVisible = [&](sf::Vector2f a, sf::Vector2f b) {
        if (!clipPolys || clipPolys->empty()) { addSplit(a, b); return; }
        const auto vis = VisibleSegmentIntervals(a, b, *clipPolys, kModuleClipMargin_m);
        const sf::Vector2f d = b - a;
        for (const auto& [t0, t1] : vis)
            addSplit(a + d * t0, a + d * t1);
    };

    for (const auto& p : plates) {
        addVisible(p.a, p.b);
        if (!p.mirror) continue;
        // 中线竖片镜像无意义；跨中线片镜像会自重叠 —— 两者都跳过（编辑器不产生）。
        const float ax = p.a.x, bx = p.b.x;
        if ((ax == 0.f && bx == 0.f) || ax * bx < 0.f) continue;
        // 端点反序：镜像片的 A→B 法向 = 原片法向关于 x=0 的反射，坑/崩落面朝向一致。
        addVisible({-p.b.x, p.b.y}, {-p.a.x, p.a.y});
    }
}

int ArmorSystem::AddModule(const char* name, sf::Color color, bool canCookoff,
                           ModuleType type) {
    m_modules.push_back({name, color, type, ModuleHealth::HEALTHY, canCookoff});
    return static_cast<int>(m_modules.size()) - 1;
}

void ArmorSystem::AddModulePlate(int moduleId, sf::Vector2f a, sf::Vector2f b,
                                  const Material* mat, float thickness, bool attachment) {
    ArmorPlate p{a, b};
    p.layerId    = (m_layers.empty() ? -1 : static_cast<int>(m_layers.size()) - 1);
    p.moduleId   = moduleId;
    p.attachment = attachment;
    InitPlate(p, mat, thickness);
    m_plates.push_back(p);
    m_aabbDirty = true;   // 几何变了 → AABB 缓存失效
}

void ArmorSystem::AddModulePlates(int moduleId, const std::vector<sf::Vector2f>& verts,
                                   const Material* mat, float thickness, bool attachment) {
    if (verts.size() < 2) return;
    for (size_t i = 0; i < verts.size(); ++i) {
        size_t j = (i + 1) % verts.size();
        AddModulePlate(moduleId, verts[i], verts[j], mat, thickness, attachment);
    }
}

void ArmorSystem::BuildModules(const std::vector<ModuleSpec>& specs) {
    for (const auto& m : specs) {
        int id = AddModule(m.name, m.color, false, m.type);
        const float cx = m.cx, cy = m.cy;   // 底部中心/锚点
        const float rotRad = m.rotation_deg * Const::PI / 180.f;
        const float cosR = std::cos(rotRad), sinR = std::sin(rotRad);

        // 锚点坐标系（底部中心为原点）→ 舰船本地坐标：绕锚点旋转后平移。
        auto toShip = [&](sf::Vector2f v) {
            const float dx = v.x, dy = v.y;
            return sf::Vector2f{cx + dx * cosR - dy * sinR,
                                cy + dx * sinR + dy * cosR};
        };
        std::vector<sf::Vector2f> verts = ModuleLocalPolygon(m);
        for (auto& v : verts) v = toShip(v);
        AddModulePlates(id, verts, m.material, m.thickness);

        // 附带结构：与本体同向、同锚点；独立材质/厚度，但仍属于同一模块 id。
        // 角色门控在模块编辑器行/定义数据层（只有炮塔/倾斜发射器提供该字段）。
        std::vector<sf::Vector2f> att = ModuleAttachmentLocalPolygon(m);
        if (!att.empty()) {
            for (auto& v : att) v = toShip(v);
            AddModulePlates(id, att, m.attachment.material, m.attachment.thickness_m, true);
        }
    }
}

// 就地覆写某模块甲片端点（顶点顺序 = 建片顺序：第 k 片 = (pts[k], pts[(k+1)%n])）。
void ArmorSystem::SetModulePlatePoints(int moduleId,
                                       const std::vector<sf::Vector2f>& pts) {
    const size_t n = pts.size();
    if (n == 0) return;

    size_t count = 0;
    for (const auto& p : m_plates)
        if (p.moduleId == moduleId) ++count;
    if (count != n) return;   // 顶点数必须与该模块甲片数一一对应，否则不动几何

    size_t k = 0;
    for (auto& p : m_plates) {
        if (p.moduleId != moduleId) continue;
        p.localA = pts[k];
        p.localB = pts[(k + 1) % n];
        ++k;
    }
    m_aabbDirty = true;
}

void ArmorSystem::DestroyModule(int moduleId) {
    if (moduleId < 0 || moduleId >= static_cast<int>(m_modules.size())) return;
    auto& mod = m_modules[moduleId];
    if (mod.health == ModuleHealth::DESTROYED) return;

    mod.health = ModuleHealth::DESTROYED;
    if (onModuleDisabled)
        onModuleDisabled(moduleId);
}

void ArmorSystem::OnPlateDestroyed(int plateId) {
    auto& plate = m_plates[plateId];
    if (plate.moduleId < 0) return;
    DestroyModule(plate.moduleId);
}

bool ArmorSystem::IsModuleDestroyed(int moduleId) const {
    if (moduleId < 0 || moduleId >= static_cast<int>(m_modules.size())) return true;
    return m_modules[moduleId].health == ModuleHealth::DESTROYED;
}

bool ArmorSystem::IsModuleDamaged(int moduleId) const {
    if (moduleId < 0 || moduleId >= static_cast<int>(m_modules.size())) return false;
    return m_modules[moduleId].health == ModuleHealth::DAMAGED;
}

const ModuleDef* ArmorSystem::GetModuleDef(int moduleId) const {
    if (moduleId < 0 || moduleId >= static_cast<int>(m_modules.size())) return nullptr;
    return &m_modules[moduleId];
}

sf::Vector2f ArmorSystem::GetModuleWorldCenter(int moduleId) const {
    sf::Vector2f sum(0.f, 0.f);
    int count = 0;
    for (const auto& p : m_plates) {
        // 附带结构不参与“模块中心”：炮塔/CIWS 的挂架点仍是本体中心。
        if (p.moduleId == moduleId && !p.attachment) {
            sum += (p.localA + p.localB) * 0.5f;
            count++;
        }
    }
    if (count == 0) return m_pos;
    return LocalToWorld(sum / static_cast<float>(count));
}

sf::Transform ArmorSystem::getTransform() const {
    if (m_xfDirty) {
        sf::Transform t;
        t.translate(m_pos);
        t.rotate(sf::degrees(m_rot));
        m_xf      = t;
        m_xfInv   = t.getInverse();   // 一并算好，WorldToLocal 直接用
        m_xfDirty = false;
    }
    return m_xf;
}

sf::Transform ArmorSystem::getInverseTransform() const {
    if (m_xfDirty) getTransform();   // 重建正向时一并重建逆向
    return m_xfInv;
}

sf::Vector2f ArmorSystem::WorldToLocal(sf::Vector2f w) const {
    return getInverseTransform().transformPoint(w);
}

sf::Vector2f ArmorSystem::LocalToWorld(sf::Vector2f l) const {
    return getTransform().transformPoint(l);
}

sf::FloatRect ArmorSystem::GetAABB() const {
    // ★ 惰性缓存：本函数遍历全部甲片，却被碰撞粗筛按【弹数 × 甲目标数】调用
    //   （SolidImpact 每帧 7 趟）⇒ 位姿/几何不变时只算一次。
    if (!m_aabbDirty) return m_aabbCache;
    m_aabbDirty = false;

    if (m_plates.empty()) {
        m_aabbCache = sf::FloatRect();
        return m_aabbCache;
    }
    sf::Transform t = getTransform();
    sf::Vector2f first = t.transformPoint(m_plates[0].localA);
    float minX = first.x, minY = first.y, maxX = first.x, maxY = first.y;
    for (const auto& p : m_plates) {
        for (auto lp : {p.localA, p.localB}) {
            sf::Vector2f wp = t.transformPoint(lp);
            if (wp.x < minX) minX = wp.x; if (wp.y < minY) minY = wp.y;
            if (wp.x > maxX) maxX = wp.x; if (wp.y > maxY) maxY = wp.y;
        }
    }
    m_aabbCache = sf::FloatRect({minX, minY}, {maxX - minX, maxY - minY});
    return m_aabbCache;
}

void ArmorSystem::CrumplePlate(int plateIdx) {
    if (plateIdx < 0 || plateIdx >= static_cast<int>(m_plates.size())) return;
    auto& p = m_plates[plateIdx];
    for (auto& b : p.blocks) b.destroyed = true;   // >75% 块毁 → IsDestroyed() → 碰撞/渲染自动跳过
    p.destroyedBlocks = static_cast<int>(p.blocks.size());   // 同步 O(1) 计数器

    // ★ 塌板 → 模块判定（与子弹/热路径同语义）：整板毁 → 必超 ModuleBreachThreshold。
    if (p.moduleId >= 0 && IsPlateFatalToModule(plateIdx))
        DestroyModule(p.moduleId);
}

int ArmorSystem::ComputeOptimalRayCount(sf::Vector2f worldOrigin, float fanWidth) const {
    sf::FloatRect aabb = GetAABB();
    sf::Vector2f c(aabb.position.x + aabb.size.x * 0.5f,
                   aabb.position.y + aabb.size.y * 0.5f);
    float dist = std::sqrt(
        (c.x - worldOrigin.x) * (c.x - worldOrigin.x) +
        (c.y - worldOrigin.y) * (c.y - worldOrigin.y));
    if (dist < 1.f) dist = 1.f;

    // 角向跨度（由扇区弧宽换算；小角度下 ≈ fanWidth / dist）
    const float angularSpan = 2.f * std::atan2(fanWidth * 0.5f, dist);

    // 密度与核弹 ComputeRayFan 同源：弧间距 = 甲片标准长/8，按"最远甲片"定标
    //   ⇒ 最远那片正面朝射线时拿到 8 个采样点（平行于射线时自然不足 8，属预期）。
    //   ★ 与核弹的唯一差别是最远距离的取法：这里 dist + 半船长（O(1)，不遍历甲片）；
    //     核弹遍历甲片取"质心 → 最远端点"的真值。
    const float farDist = dist + 0.5f * std::max(aabb.size.x, aabb.size.y);
    const float dTheta  = (m_segmentLen * 0.125f) / farDist;   // 0.125 = 1/8
    if (!(dTheta > 0.f)) return 0;                             // 退化 ⇒ 调用方跳过

    const int count = static_cast<int>(std::ceil(angularSpan / dTheta));
    return (count > 0) ? count : 1;   // 无上限截断；至少 1（调用方要拿它当分母）
}

// ============================================================
// 射线扇区 (核弹)
// ============================================================
// 目标：最远那片甲也拿到 ~8 个交点。为此：
//   1) 参考点取【物理质心】(m_comLocal)：距离衰减的基准
//   2) 保守半径 R = 质心到最远甲片端点的距离（≈半船长）
//   3) 角间距 Δθ = (dx/8)/(d+R)，dx = 甲片标准长度 (全船统一 1m)：
//      按最远甲片距离定弧间距，保证最远处也摊到 8 条射线（近处自然更密）。
//      甲片越平行于射线，交点自然不足 8，属预期，不补偿。
//   4) 扇区角宽 = 2R/d（小角度一阶近似），中心线指向质心；上限 2π（内爆时整圈）
//   5) 射线数 = span / Δθ
ArmorSystem::RayFan ArmorSystem::ComputeRayFan(sf::Vector2f worldOrigin) const {
    RayFan f;

    // 保守半径：质心到最远甲片端点（本地系算，与旋转无关；已毁甲片也算，宁大不小）
    float R2 = 0.f;
    for (const auto& p : m_plates) {
        const sf::Vector2f da = p.localA - m_comLocal;
        const sf::Vector2f db = p.localB - m_comLocal;
        const float la = da.x * da.x + da.y * da.y;
        const float lb = db.x * db.x + db.y * db.y;
        if (la > R2) R2 = la;
        if (lb > R2) R2 = lb;
    }
    const float R = std::sqrt(R2);

    const sf::Vector2f toCenter = GetCenterOfMassWorld() - worldOrigin;
    const float d = std::sqrt(toCenter.x * toCenter.x + toCenter.y * toCenter.y);

    // 射线夹角：以最远甲片距离为准
    const float dTheta = (m_segmentLen * 0.125f) / (d + R);   // 0.125 = 1/8
    if (!(dTheta > 0.f)) return f;                            // 段长/半径退化 → nRays=0，调用方跳过

    // 扇区角宽 = 2R/d；上限 2π（d→0 内爆时 2R/d→∞，被 2π 截住）
    const float span = 2.f * R / d;
    f.span = (span < Const::TWO_PI) ? span : Const::TWO_PI;
    if (!(f.span > 0.f)) return f;                            // 退化装甲(半径 0) → nRays=0

    f.nRays = static_cast<int>(std::ceil(f.span / dTheta));
    if (f.nRays <= 0) return f;
    f.baseAngle = std::atan2(toCenter.y, toCenter.x);
    f.step      = f.span / static_cast<float>(f.nRays);
    f.maxDist   = d + R;   // 三角形不等式：任何甲片端点都在 d+R 以内
    return f;
}

void ArmorSystem::AccumulateDamage(int idx, float energy_J,
                                   sf::Vector2f worldIncomingDir) {
    if (idx < 0 || idx >= static_cast<int>(m_plates.size())) return;
    auto& p = m_plates[idx];
    if (p.IsDestroyed()) return;

    if (!(energy_J > 0.f) || !std::isfinite(energy_J)) return;   // 拒绝 NaN/Inf

    // ★ 反射层（整船开关）：仍按 kReflectiveTransmit(1%) 打进甲片 —— 对反射舰
    //   是"慢速侵蚀"，不是 100% 免疫。
    if (m_reflective)
        energy_J *= kReflectiveTransmit;

    // ── 受照面判定：甲片不透明 → 只有朝向辐射源的那一面被烧蚀，背面照不到。
    //   法线取 (-edge.y, edge.x)，与 ApplyImpact 的入口面判定同一约定。
    const sf::Vector2f edge = p.localB - p.localA;
    sf::Vector2f n(-edge.y, edge.x);
    const float nl = std::sqrt(n.x * n.x + n.y * n.y);
    if (!(nl > 1e-9f)) return;            // 零长甲片 → 无面可谈
    n /= nl;
    const sf::Vector2f localDir = WorldToLocal(GetPosition() + worldIncomingDir)
                                - WorldToLocal(GetPosition());
    const bool toFront = (localDir.x * n.x + localDir.y * n.y) > 0.f;

    float energyPerMeter = p.material->eFail * p.material->density * p.length * 1e6f;
    if (energyPerMeter > 0.f) {
        float removed = energy_J / energyPerMeter;
        for (auto& blk : p.blocks) {
            if (blk.destroyed) continue;
            (toFront ? blk.frontErosion_m : blk.backErosion_m) += removed;
            // 总厚度 − 两侧 ≤ 0 → 甲块归零
            if (blk.remaining_m(p.originalThickness_m) <= 0.f) {
                blk.destroyed = true;
                ++p.destroyedBlocks;   // 同步 O(1) 计数器
            }
        }
    }
}

static float hitDistance(const ArmorPlate& plate, sf::Vector2f localHitPoint) {
    sf::Vector2f segDir = plate.localB - plate.localA;
    float segLen2 = segDir.x * segDir.x + segDir.y * segDir.y;
    if (segLen2 < 1e-12f) return -1.f;
    float tHit = ((localHitPoint.x - plate.localA.x) * segDir.x +
                  (localHitPoint.y - plate.localA.y) * segDir.y) / segLen2;
    return std::clamp(tHit, 0.f, 1.f) * plate.length;
}

// 孔在甲片上的水平投影：s≤R 全深，R<s≤R2 线性收到 0。
// ★ 每块取两端较深的一侧（用户口径："两侧取 max"），再从当前面累加。
static void applyHoleProfile(ArmorPlate& plate, float hitDist,
                             float radius_m, float outerRadius_m,
                             float depth_m, bool toFront) {
    if (plate.blocks.empty()) return;
    if (radius_m <= 0.f || depth_m <= 0.f) return;

    const float R2 = std::max(outerRadius_m, radius_m);
    const float W  = plate.blockWidth_m;
    const int nBlocks = static_cast<int>(plate.blocks.size());
    for (int i = 0; i < nBlocks; ++i) {
        const float s0 = static_cast<float>(i) * W;
        const float s1 = s0 + W;
        const float dist = (hitDist < s0) ? (s0 - hitDist)
                         : (hitDist > s1) ? (hitDist - s1) : 0.f;
        if (dist > R2) continue;

        float removal = depth_m;
        if (dist > radius_m) {
            removal = (R2 > radius_m)
                ? depth_m * (R2 - dist) / (R2 - radius_m)
                : 0.f;
        }
        if (removal <= 0.f) continue;

        auto& blk = plate.blocks[i];
        if (blk.destroyed) continue;
        float& erosion = toFront ? blk.frontErosion_m : blk.backErosion_m;
        erosion += removal;
        if (blk.remaining_m(plate.originalThickness_m) <= 0.f) {
            blk.destroyed = true;
            ++plate.destroyedBlocks;
        }
    }
}

static void applySpallProfile(ArmorPlate& plate, float hitDist,
                              float radius_m, float depth_m, bool toFront) {
    if (plate.blocks.empty()) return;
    if (radius_m <= 0.f || depth_m <= 0.f) return;

    const float W  = plate.blockWidth_m;
    const int nBlocks = static_cast<int>(plate.blocks.size());
    for (int i = 0; i < nBlocks; ++i) {
        const float s0 = static_cast<float>(i) * W;
        const float s1 = s0 + W;
        const float dist = (hitDist < s0) ? (s0 - hitDist)
                         : (hitDist > s1) ? (hitDist - s1) : 0.f;
        if (dist > radius_m) continue;

        const float removal = depth_m * (1.f - dist * dist / (radius_m * radius_m));
        if (removal <= 0.f) continue;

        auto& blk = plate.blocks[i];
        if (blk.destroyed) continue;
        float& erosion = toFront ? blk.frontErosion_m : blk.backErosion_m;
        erosion += removal;
        if (blk.remaining_m(plate.originalThickness_m) <= 0.f) {
            blk.destroyed = true;
            ++plate.destroyedBlocks;
        }
    }
}

void ArmorSystem::ApplyImpact(int plateIdx,
                              sf::Vector2f localHitPoint,
                              sf::Vector2f worldIncomingDir,
                              float holeRadius_m, float holeDepthNormal_m,
                              float sleeveOuterRadius_m,
                              float spallRadius_m, float spallDepth_m) {
    if (plateIdx < 0 || plateIdx >= static_cast<int>(m_plates.size())) return;
    auto& plate = m_plates[plateIdx];
    if (plate.IsDestroyed()) return;
    if (plate.blocks.empty()) return;
    if (plate.length <= 1e-6f) return;
    const float hitDist = hitDistance(plate, localHitPoint);
    if (hitDist < 0.f) return;

    sf::Vector2f n = plate.localB - plate.localA;
    n = sf::Vector2f(n.y, -n.x);
    float nLen = std::sqrt(n.x * n.x + n.y * n.y);
    if (nLen <= 1e-6f) return;
    n /= nLen;

    sf::Vector2f localDir = WorldToLocal(GetPosition() + worldIncomingDir)
                          - WorldToLocal(GetPosition());

    bool fromFront = (localDir.x * n.x + localDir.y * n.y) > 0.f;

    applyHoleProfile(plate, hitDist, holeRadius_m, sleeveOuterRadius_m,
                     holeDepthNormal_m, fromFront);
    applySpallProfile(plate, hitDist, spallRadius_m, spallDepth_m, !fromFront);
}

// 单甲片击穿是否足以摧毁所属模块 (按模块类型阈值 ModuleBreachThreshold; 非模块甲片 → false)
bool ArmorSystem::IsPlateFatalToModule(int plateIdx) const {
    if (plateIdx < 0 || plateIdx >= static_cast<int>(m_plates.size())) return false;
    const auto& plate = m_plates[plateIdx];
    if (plate.moduleId < 0 || plate.moduleId >= static_cast<int>(m_modules.size())
        || plate.blocks.empty()) return false;
    float thresh = ModuleBreachThreshold(m_modules[plate.moduleId].type);
    return plate.DestroyedRatio() > thresh;
}

void ArmorSystem::FlushFrameImpulse() {
    for (int i = 0; i < static_cast<int>(m_plates.size()); ++i) {
        if (m_plates[i].moduleId >= 0 && IsPlateFatalToModule(i))
            OnPlateDestroyed(i);
    }
}

// ============================================================
// 核爆气化冲量（X 射线烧蚀路径）
// ============================================================
// 每射线命中一次调用：只累计入射/沉积能量与冲量，不在命中时结算。
//   气化深度、过热、削薄、断裂统一在帧末 FlushNukeImpulse → SettleNukePlate。
void ArmorSystem::DepositNuke(int plateIdx, float energy_J, float incident_J,
                              float impulse_Ns,
                              sf::Vector2f rayDirWorld, sf::Vector2f worldHitPoint) {
    if (plateIdx < 0 || plateIdx >= static_cast<int>(m_plates.size())) return;
    auto& p = m_plates[plateIdx];
    if (p.IsDestroyed() || p.blocks.empty()) return;

    // 冲量方向/力臂只由首次命中写入；后续穿透片 impulse=0，不覆盖。
    if (impulse_Ns > 0.f) {
        p.nukeNormal   = NukeNormal(p, rayDirWorld);
        p.nukeHitPoint = worldHitPoint;
    }
    if (!m_reflective) {   // 反射舰 100% 辐射免疫
        p.nukeIncidentAcc_J += std::max(0.f, incident_J);
        p.nukeEnergyAcc_J   += std::max(0.f, energy_J);
    }
    p.nukeImpulseAcc_Ns += impulse_Ns;
    p.nukeOverpressureAcc_Ns += impulse_Ns;   // 核爆自身冲量：全额进超压途径，无 100k 门
}

// ============================================================
// 核爆帧末结算：气化深度 / 能量三分 / 过热 / 削薄 / 断裂
// ============================================================
// 只在本 tick 全部射线累计完后调用一次，避免同一批能量被逐次气化。
void ArmorSystem::SettleNukePlate(int plateIdx) {
    if (plateIdx < 0 || plateIdx >= static_cast<int>(m_plates.size())) return;
    auto& p = m_plates[plateIdx];
    if (p.IsDestroyed() || p.blocks.empty()) return;

    const float E_inc = p.nukeIncidentAcc_J;
    const float E_acc = p.nukeEnergyAcc_J;
    if (!(E_inc > 0.f) || !(E_acc > 0.f)) {
        // 纯冲量命中（反射舰 / 无沉积能量）：仍按当前厚度判定冲量碎板。
        if (p.nukeOverpressureAcc_Ns > 0.f &&
            NukeOverThreshold(plateIdx, 0.f, p.maxThickness_m))
            CrumplePlate(plateIdx);
        return;
    }

    const Material* s = p.material;
    if (!s || !(s->density > 0.f)) return;

    const float A = std::max(p.length * 1.f, 1e-6f);
    const float t = p.maxThickness_m;
    if (!(t > 0.f)) { CrumplePlate(plateIdx); return; }

    const float rho = s->density;
    const float eV  = (s->eVapor > 0.f) ? s->eVapor : 1.f;
    const float ln2 = std::log(2.f);
    const float L   = kNukeHalfMassThickness_kgpm2 / rho;

    const float T     = NukeTransmission(t, rho);
    const float T_use = (T < kNukePenetrationStopT) ? 0.f : T;

    // 入射面能流 → 升华阈值深度；x 以当前最大厚度为上限。
    const float Phi = E_inc / A;
    const float arg = Phi * ln2 / (eV * kNukeHalfMassThickness_kgpm2);
    float x = (arg > 1.f) ? L * std::log2(arg) : 0.f;
    x = std::clamp(x, 0.f, t);

    // 能量三分：潜热 / 低于阈值的显热 / 高于阈值的多余动能。
    const float E_lat = rho * A * x * eV;
    float E_heat = 0.f;
    if (x < t)
        E_heat = A * Phi * (std::exp2(-x / L) - T_use);
    E_heat = std::max(0.f, E_heat);
    float E_kin = E_acc - E_lat - E_heat;
    if (E_kin < 0.f) E_kin = 0.f;

    const float m     = rho * A * x;
    const float v     = (m > 1e-9f && E_kin > 0.f)
                        ? std::sqrt(2.f * E_kin / m) : 0.f;
    const float I_vap = m * v;

    // 过热：低于升华阈值的能量按结算前最大厚度（原始质量口径）平均。
    const float c     = (s->specificHeat > 0.f) ? s->specificHeat : 450.f;
    const float meltT = (s->meltTemp > 0.f) ? s->meltTemp : 0.f;
    float T0 = kAmbientTemp;
    for (const auto& b : p.blocks)
        if (!b.destroyed && b.temperature > T0) T0 = b.temperature;
    const float dT = E_heat / (rho * A * t * c);

    const float tRem = std::max(0.f, t - x);
    const bool breakFull    = (tRem <= 0.f);
    const bool breakImpulse = NukeOverThreshold(plateIdx, I_vap, tRem);
    const bool breakHeat    = (meltT > 0.f && (T0 + dT) > meltT);

    if (breakFull || breakImpulse || breakHeat) {
        CrumplePlate(plateIdx);
        return;
    }

    p.maxThickness_m = tRem;
    if (dT > 0.f) {
        for (auto& b : p.blocks)
            if (!b.destroyed) b.temperature += dT;
        p.maxTemperature = std::max(p.maxTemperature, T0 + dT);
    }
}

void ArmorSystem::AddNukeImpulse(int plateIdx, float impulse_Ns, float fullImpulse_Ns,
                                 float heat_J,
                                 sf::Vector2f rayDirWorld, sf::Vector2f worldHitPoint) {
    if (plateIdx < 0 || plateIdx >= static_cast<int>(m_plates.size())) return;
    auto& p = m_plates[plateIdx];
    if (p.IsDestroyed() || p.blocks.empty()) return;

    p.nukeNormal   = NukeNormal(p, rayDirWorld);
    p.nukeHitPoint = worldHitPoint;
    p.nukeImpulseAcc_Ns += impulse_Ns;   // 甲片/船体份额：永远施加

    // 气体全额只在 ≥100 kN·s 时进核爆超压途径（省算力）；份额不受影响
    if (fullImpulse_Ns >= kGasNukeOverpressureGate_NS)
        p.nukeOverpressureAcc_Ns += fullImpulse_Ns;

    AddImpactHeat(plateIdx, worldHitPoint, heat_J);

    if (NukeOverThreshold(plateIdx, 0.f, p.maxThickness_m)) CrumplePlate(plateIdx);
}

void ArmorSystem::AddImpactHeat(int plateIdx, sf::Vector2f worldHitPoint, float heat_J) {
    if (heat_J <= 0.f || plateIdx < 0 || plateIdx >= static_cast<int>(m_plates.size())) return;
    auto& p = m_plates[plateIdx];
    if (p.blocks.empty()) return;
    const Material* s = p.material;
    if (!s || s->density <= 0.f) return;
    int bi = p.GetBlockIndexAt(WorldToLocal(worldHitPoint));
    if (bi < 0 || bi >= static_cast<int>(p.blocks.size())) return;
    if (!(p.maxThickness_m > 0.f)) return;
    auto& blk = p.blocks[bi];
    if (blk.destroyed) return;
    float c = (s->specificHeat > 0.f) ? s->specificHeat : 450.f;
    float mBlk = s->density * (p.blockWidth_m * 1.f) * p.maxThickness_m;
    blk.temperature += heat_J / (mBlk * c);
}

sf::Vector2f ArmorSystem::NukeNormal(const ArmorPlate& p, sf::Vector2f rayDir) const {
    sf::Vector2f edge = p.localB - p.localA;
    sf::Vector2f nl(edge.y, -edge.x);
    float len = std::sqrt(nl.x * nl.x + nl.y * nl.y);
    if (!(len > 1e-6f)) return -rayDir;
    nl /= len;
    sf::Vector2f wn = LocalToWorld(nl) - LocalToWorld(sf::Vector2f(0.f, 0.f));
    if (wn.x * rayDir.x + wn.y * rayDir.y < 0.f) wn = -wn;
    return wn;
}

bool ArmorSystem::NukeOverThreshold(int plateIdx, float extraImpulse,
                                    float thickness_m) const {
    const auto& p = m_plates[plateIdx];
    if (p.IsDestroyed()) return false;
    const Material* s = p.material;
    if (!s || s->overpressureQ <= 0.f) return false;
    if (thickness_m <= 0.f) return true;

    // 预设超压：q = 单位体积冲量 (N·s/m³)，手动填。
    // 阈值 = 板长 × 1m × 当前厚度 × q；超过即整板碎裂。
    const float A = std::max(p.length * 1.f, 1e-6f);
    const float threshold = A * thickness_m * s->overpressureQ;
    const float impulse   = p.nukeOverpressureAcc_Ns + extraImpulse;
    return impulse >= threshold;
}

void ArmorSystem::FlushNukeImpulse() {
    for (int i = 0; i < static_cast<int>(m_plates.size()); ++i) {
        auto& p = m_plates[i];

        // 先结算气化/过热/削薄/断裂，再施加本 tick 冲量。
        SettleNukePlate(i);

        if (p.nukeImpulseAcc_Ns > 0.f && onImpulse)
            onImpulse(p.nukeNormal * p.nukeImpulseAcc_Ns, p.nukeHitPoint);
        p.nukeIncidentAcc_J = 0.f;
        p.nukeEnergyAcc_J   = 0.f;
        p.nukeImpulseAcc_Ns = 0.f;
        p.nukeOverpressureAcc_Ns = 0.f;
    }
}

void ArmorSystem::UpdateThermal(float dt) {
    if (dt <= 0.f) return;
    for (int pi = 0; pi < static_cast<int>(m_plates.size()); ++pi) {
        auto& p = m_plates[pi];
        if (p.blocks.empty()) continue;
        const Material* s = p.material;
        if (!s || s->density <= 0.f) continue;
        if (!(p.maxThickness_m > 0.f)) continue;
        const float c     = (s->specificHeat > 0.f) ? s->specificHeat : 450.f;
        const float meltT = (s->meltTemp > 0.f) ? s->meltTemp : 1e9f;
        const float mBlk  = s->density * (p.blockWidth_m * 1.f) * p.maxThickness_m;
        const float A     = p.blockWidth_m * 1.f;   // 单面散热面积

        float maxT = kAmbientTemp;
        bool  melted = false;
        for (auto& blk : p.blocks) {
            if (blk.destroyed) continue;
            if (blk.temperature > kAmbientTemp) {
                float T2 = blk.temperature * blk.temperature;
                float T4 = T2 * T2;
                blk.temperature -= kEmissivity * kStefanBoltzmann * (T4 - kAmbientTemp4)
                                 * A * dt / (mBlk * c);
                if (blk.temperature < kAmbientTemp) blk.temperature = kAmbientTemp;
            } else {
                blk.temperature = kAmbientTemp;
            }
            if (blk.temperature >= meltT) {
                blk.destroyed = true;
                ++p.destroyedBlocks;
                melted = true;
            }
            if (blk.temperature > maxT) maxT = blk.temperature;
        }
        p.maxTemperature = maxT;
        if (melted && p.moduleId >= 0 && IsPlateFatalToModule(pi))
            OnPlateDestroyed(pi);
    }
}

sf::Color ArmorSystem::GetPlateColor(const ArmorPlate& plate) const {
    if (plate.IsDestroyed()) return sf::Color(0, 0, 0, 0);   // ★ 甲片整体摧毁(>75%块) → 透明 (alpha=0)

    sf::Color base = sf::Color(200, 200, 200);
    if (plate.moduleId >= 0 && plate.moduleId < static_cast<int>(m_modules.size()))
        base = m_modules[plate.moduleId].color;

    float blockRatio = plate.DestroyedRatio();
    float f = 1.0f - 0.65f * blockRatio;

    sf::Color c;
    if (blockRatio > 0.5f) {
        c = sf::Color(static_cast<uint8_t>(255.f * f),
                      static_cast<uint8_t>(60.f * f),
                      static_cast<uint8_t>(60.f * f));
    } else if (blockRatio > 0.f) {
        c = sf::Color(static_cast<uint8_t>(255.f * f),
                      static_cast<uint8_t>(220.f * f),
                      static_cast<uint8_t>(60.f * f));
    } else if (plate.moduleId >= 0) {
        c = sf::Color(static_cast<uint8_t>(base.r * f),
                      static_cast<uint8_t>(base.g * f),
                      static_cast<uint8_t>(base.b * f), base.a);
    } else {
        c = sf::Color(200, 200, 200);
    }

    float a = std::clamp(plate.maxTemperature / 15.f, 0.f, 255.f) / 255.f;
    if (a > 0.f) {
        float ht  = std::clamp((plate.maxTemperature - 700.f) / 1100.f, 0.f, 1.f);
        float bbG = 255.f * ht;
        float bbB = 255.f * std::max(0.f, ht - 0.5f) * 2.f;
        c.r = static_cast<uint8_t>(c.r * (1.f - a) + 255.f * a);
        c.g = static_cast<uint8_t>(c.g * (1.f - a) + bbG * a);
        c.b = static_cast<uint8_t>(c.b * (1.f - a) + bbB * a);
    }
    return c;
}

void ArmorSystem::Draw(sf::RenderWindow& window) const {
    sf::Transform t = getTransform();
    for (const auto& p : m_plates) {
        sf::Vertex line[2];
        line[0].position = t.transformPoint(p.localA);
        line[0].color    = GetPlateColor(p);
        line[1].position = t.transformPoint(p.localB);
        line[1].color    = GetPlateColor(p);
        window.draw(line, 2, sf::PrimitiveType::Lines);
    }
}

void ArmorSystem::Reset() {
    for (auto& p : m_plates) {
        for (auto& b : p.blocks) {
            b.frontErosion_m = 0.f;
            b.backErosion_m  = 0.f;
            b.destroyed      = false;
            b.temperature    = kAmbientTemp;
        }
        p.destroyedBlocks = 0;   // 同步 O(1) 计数器
        p.collisionHealth = p.collisionHealthMax;
        p.maxThickness_m = p.originalThickness_m;   // 升华削薄复位
        p.nukeIncidentAcc_J = 0.f;
        p.nukeEnergyAcc_J = 0.f;
        p.nukeImpulseAcc_Ns = 0.f;
        p.nukeOverpressureAcc_Ns = 0.f;
        p.nukeNormal = {1.f, 0.f};
        p.nukeHitPoint = {};
        p.maxTemperature = kAmbientTemp;
    }
    for (auto& m : m_modules) m.health = ModuleHealth::HEALTHY;
}

void ArmorSystem::ClearGeometry() {
    m_plates.clear();
    m_modules.clear();
    m_layers.clear();
    m_reflective = false;
    m_aabbDirty  = true;   // 几何变了 → AABB 缓存失效
}
