#include "ArmorSystem.h"
#include "../../world/ArmorCollision.h"  // LineSegmentIntersect
#include "ArmorMaterial.h"
#include <cmath>

// ============================================================
// 内部: 甲片物理参数初始化
// ============================================================
void ArmorSystem::InitPlate(ArmorPlate& p, const ArmorScheme* scheme, float thickness,
                             float depth) {
    p.scheme = scheme;
    float dx = p.localB.x - p.localA.x, dy = p.localB.y - p.localA.y;
    p.length = std::sqrt(dx * dx + dy * dy);

    float volume  = p.length * depth * thickness;
    float mass_kg = scheme->density * volume;
    p.maxEnergy   = scheme->eFail * mass_kg * 1e6f;
    p.maxImpulse  = scheme->vSpall * mass_kg;
    p.energy      = p.maxEnergy;
    p.toughness   = 1.0f;
}

// ============================================================
// 层管理
// ============================================================
int ArmorSystem::AddLayer(const char* name, const ArmorScheme* scheme, float thickness,
                           float depth) {  // 实现: 默认值仅在声明中
    m_layers.push_back({name, scheme, thickness, depth, false});
    return static_cast<int>(m_layers.size()) - 1;
}

void ArmorSystem::SetLayerReflective(int layerId, bool r) {
    if (layerId >= 0 && layerId < static_cast<int>(m_layers.size()))
        m_layers[layerId].reflective = r;
}

const ArmorSystem::LayerInfo& ArmorSystem::GetLayer(int id) const {
    static LayerInfo dummy{"", &ArmorSchemes::CC_COMPOSITE, 0.1f, 1.0f, false};
    if (id < 0 || id >= static_cast<int>(m_layers.size())) return dummy;
    return m_layers[id];
}

// ============================================================
// 外壳甲片
// ============================================================
void ArmorSystem::AddHullPlate(int layerId, sf::Vector2f a, sf::Vector2f b) {
    if (layerId < 0 || layerId >= static_cast<int>(m_layers.size())) return;
    const auto& layer = m_layers[layerId];

    ArmorPlate p{a, b};
    p.layerId  = layerId;
    p.moduleId = -1;
    InitPlate(p, layer.defaultScheme, layer.defaultThickness, layer.depth);
    m_plates.push_back(p);
}

void ArmorSystem::AddHullPlates(int layerId, const std::vector<sf::Vector2f>& verts) {
    if (verts.size() < 2) return;
    for (size_t i = 0; i < verts.size(); ++i) {
        size_t j = (i + 1) % verts.size();
        AddHullPlate(layerId, verts[i], verts[j]);
    }
}

void ArmorSystem::BuildHull(int layerId, const std::vector<HullSection>& sections) {
    auto sample = [](float y, float y0, float y1, float w0, float w1) -> float {
        if (y1 <= y0) return w0;
        float t = (y - y0) / (y1 - y0);
        return w0 + t * (w1 - w0);
    };

    for (const auto& s : sections) {
        for (int i = 0; i < s.segments; ++i) {
            float y0 = s.yStart + (s.yEnd - s.yStart) * i / s.segments;
            float y1 = s.yStart + (s.yEnd - s.yStart) * (i + 1) / s.segments;
            float w0 = sample(y0, s.yStart, s.yEnd, s.wStart, s.wEnd);
            float w1 = sample(y1, s.yStart, s.yEnd, s.wStart, s.wEnd);
            float hw0 = w0 * 0.5f, hw1 = w1 * 0.5f;

            AddHullPlate(layerId, {-hw0, y0}, {-hw1, y1});
            AddHullPlate(layerId, { hw1, y1}, { hw0, y0});
        }
    }
}

// ============================================================
// 模块管理
// ============================================================
int ArmorSystem::AddModule(const char* name, sf::Color color, bool canCookoff,
                           ModuleType type) {
    m_modules.push_back({name, color, type, false, canCookoff});
    return static_cast<int>(m_modules.size()) - 1;
}

void ArmorSystem::AddModulePlate(int moduleId, sf::Vector2f a, sf::Vector2f b,
                                  const ArmorScheme* scheme, float thickness) {
    ArmorPlate p{a, b};
    p.layerId  = (m_layers.empty() ? -1 : static_cast<int>(m_layers.size()) - 1);
    p.moduleId = moduleId;
    InitPlate(p, scheme, thickness);
    m_plates.push_back(p);
}

void ArmorSystem::AddModulePlates(int moduleId, const std::vector<sf::Vector2f>& verts,
                                   const ArmorScheme* scheme, float thickness) {
    if (verts.size() < 2) return;
    for (size_t i = 0; i < verts.size(); ++i) {
        size_t j = (i + 1) % verts.size();
        AddModulePlate(moduleId, verts[i], verts[j], scheme, thickness);
    }
}

void ArmorSystem::BuildModules(const std::vector<ModuleSpec>& specs) {
    for (const auto& m : specs) {
        int id = AddModule(m.name, m.color, false, m.type);
        float cx = m.cx, cy = m.cy, hw = m.hw, hh = m.hh;

        if (m.shape == ModuleShape::Rect) {
            AddModulePlates(id, {
                {cx - hw, cy - hh}, {cx + hw, cy - hh},
                {cx + hw, cy + hh}, {cx - hw, cy + hh}
            }, m.scheme, m.thickness);
        } else {
            float bhw = (m.bottomHW > 0) ? m.bottomHW : hw;
            AddModulePlates(id, {
                {cx - hw,  cy - hh}, {cx + hw,  cy - hh},
                {cx + bhw, cy + hh}, {cx - bhw, cy + hh}
            }, m.scheme, m.thickness);
        }
    }
}

void ArmorSystem::OnPlateDestroyed(int plateId) {
    auto& plate = m_plates[plateId];
    if (plate.moduleId < 0) return;
    if (plate.moduleId >= static_cast<int>(m_modules.size())) return;

    auto& mod = m_modules[plate.moduleId];
    if (mod.destroyed) return;  // 已经处理过

    if (mod.canCookoff) {
        // 殉爆: 连带摧毁所有同模块甲片
        for (auto& p : m_plates) {
            if (p.moduleId == plate.moduleId)
                p.energy = 0.f;
        }
    }

    mod.destroyed = true;
    if (onModuleDisabled)
        onModuleDisabled(plate.moduleId);
}

void ArmorSystem::DestroyModule(int moduleId) {
    if (moduleId < 0 || moduleId >= static_cast<int>(m_modules.size())) return;
    m_modules[moduleId].destroyed = true;
    for (auto& p : m_plates) {
        if (p.moduleId == moduleId) p.energy = 0.f;
    }
}

bool ArmorSystem::IsModuleDestroyed(int moduleId) const {
    if (moduleId < 0 || moduleId >= static_cast<int>(m_modules.size())) return true;
    return m_modules[moduleId].destroyed;
}

const ModuleDef* ArmorSystem::GetModuleDef(int moduleId) const {
    if (moduleId < 0 || moduleId >= static_cast<int>(m_modules.size())) return nullptr;
    return &m_modules[moduleId];
}

int ArmorSystem::FindModule(const char* name) const {
    for (int i = 0; i < static_cast<int>(m_modules.size()); ++i) {
        if (m_modules[i].name == name) return i;
    }
    return -1;
}

sf::Vector2f ArmorSystem::GetModuleWorldCenter(int moduleId) const {
    sf::Vector2f sum(0.f, 0.f);
    int count = 0;
    for (const auto& p : m_plates) {
        if (p.moduleId == moduleId) {
            sum += (p.localA + p.localB) * 0.5f;
            count++;
        }
    }
    if (count == 0) return m_pos;
    return LocalToWorld(sum / static_cast<float>(count));
}

// ============================================================
// 世界变换
// ============================================================
sf::Transform ArmorSystem::getTransform() const {
    sf::Transform t;
    t.translate(m_pos);
    t.rotate(sf::degrees(m_rot));
    return t;
}

sf::Transform ArmorSystem::getInverseTransform() const {
    return getTransform().getInverse();
}

sf::Vector2f ArmorSystem::WorldToLocal(sf::Vector2f w) const {
    return getInverseTransform().transformPoint(w);
}

sf::Vector2f ArmorSystem::LocalToWorld(sf::Vector2f l) const {
    return getTransform().transformPoint(l);
}

sf::FloatRect ArmorSystem::GetAABB() const {
    if (m_plates.empty()) return sf::FloatRect();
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
    return sf::FloatRect({minX, minY}, {maxX - minX, maxY - minY});
}

// ============================================================
// 射线求交
// ============================================================
std::vector<RayHit> ArmorSystem::IntersectRay(sf::Vector2f worldOrigin,
                                                sf::Vector2f worldVelocity) const {
    std::vector<RayHit> hits;

    sf::Vector2f lp  = WorldToLocal(worldOrigin);
    sf::Vector2f lp2 = WorldToLocal(worldOrigin + worldVelocity);
    sf::Vector2f lv  = lp2 - lp;

    for (int i = 0; i < static_cast<int>(m_plates.size()); ++i) {
        const auto& plate = m_plates[i];
        if (plate.IsDestroyed()) continue;

        HitResult hr = LineSegmentIntersect(lp, lv, plate.localA, plate.localB);
        if (!hr.hit) continue;

        RayHit rh;
        rh.t          = hr.time;
        rh.plateId    = i;
        rh.layerId    = plate.layerId;
        rh.moduleId   = plate.moduleId;
        rh.localPoint = hr.localPoint;
        rh.worldPoint = LocalToWorld(hr.localPoint);
        hits.push_back(rh);
    }

    // 按 t 排序
    std::sort(hits.begin(), hits.end(),
        [](const RayHit& a, const RayHit& b) { return a.t < b.t; });

    return hits;
}

// ============================================================
// 自适应射线数
// ============================================================
int ArmorSystem::ComputeOptimalRayCount(sf::Vector2f worldOrigin, float fanWidth) const {
    sf::FloatRect aabb = GetAABB();
    sf::Vector2f c(aabb.position.x + aabb.size.x * 0.5f,
                   aabb.position.y + aabb.size.y * 0.5f);
    float dist = std::sqrt(
        (c.x - worldOrigin.x) * (c.x - worldOrigin.x) +
        (c.y - worldOrigin.y) * (c.y - worldOrigin.y));
    if (dist < 1.f) dist = 1.f;

    float shipLen  = std::max(aabb.size.x, aabb.size.y);
    float plateCnt = static_cast<float>(m_plates.size());
    if (plateCnt < 1.f) plateCnt = 1.f;
    float plateW    = shipLen / plateCnt;
    float raySpacing = plateW * 0.25f;

    float angularSpan = 2.f * std::atan2(fanWidth * 0.5f, dist);
    float angleStep   = raySpacing / dist;
    if (angleStep < 0.001f) angleStep = 0.001f;

    int count = static_cast<int>(std::ceil(angularSpan / angleStep));
    if (count < 8)  count = 8;
    if (count > 720) count = 720;
    return count;
}

// ============================================================
// 范围伤害
// ============================================================
void ArmorSystem::AccumulateDamage(int idx, float energy_J,
                                    float impulse_Ns, DamageType type) {
    if (idx < 0 || idx >= static_cast<int>(m_plates.size())) return;
    auto& p = m_plates[idx];
    if (p.IsDestroyed()) return;

    // 反射层跳过核弹热能
    bool skipEnergy = false;
    if (p.layerId >= 0 && p.layerId < static_cast<int>(m_layers.size()))
        skipEnergy = m_layers[p.layerId].reflective && type == DT_Nuke;

    if (!skipEnergy && energy_J > 0.f) {
        float eAbsorbed = energy_J;
        if (type != DT_Kinetic) {
            eAbsorbed = energy_J * (1.f - p.scheme->thermalResist);
            p.pendingImpulse_Ns += eAbsorbed * p.scheme->kConvert;
        }
        p.energy -= eAbsorbed;
        if (p.energy <= 0.f) {
            p.energy = 0.f;
            p.toughness = 0.f;
            p.pendingImpulse_Ns = 0.f;
            OnPlateDestroyed(idx);
            return;
        }
    }

    p.pendingImpulse_Ns += impulse_Ns;
}

void ArmorSystem::FlushFrameImpulse() {
    for (auto& p : m_plates) {
        if (p.pendingImpulse_Ns <= 0.f || p.energy <= 0.f) {
            p.pendingImpulse_Ns = 0.f;
            continue;
        }
        float I = p.pendingImpulse_Ns;
        float shatterHi = IMPULSE_SHATTER_THRESH * p.maxImpulse;
        float ignoreLo  = IMPULSE_IGNORE_THRESH  * p.maxImpulse;

        if (I > shatterHi) {
            p.energy = 0.f; p.toughness = 0.f;
        } else if (I > ignoreLo) {
            float ratio = (I - ignoreLo) / (shatterHi - ignoreLo);
            const float degradeRate = 0.3f;
            p.toughness -= ratio * degradeRate;
            if (p.toughness < 0.f) p.toughness = 0.f;
        }

        float hpRatio = p.energy / p.maxEnergy;
        if (hpRatio < p.toughness) p.toughness = hpRatio;

        p.pendingImpulse_Ns = 0.f;
    }

    // 冲量结算后检查模块状态
    for (int i = 0; i < static_cast<int>(m_plates.size()); ++i) {
        if (m_plates[i].IsDestroyed() && m_plates[i].moduleId >= 0)
            OnPlateDestroyed(i);
    }
}

// ============================================================
// 渲染
// ============================================================
sf::Color ArmorSystem::GetPlateColor(const ArmorPlate& plate) const {
    if (plate.IsDestroyed()) return sf::Color(30, 30, 30);
    float ratio = plate.energy / plate.maxEnergy;
    if (plate.moduleId >= 0 && plate.moduleId < static_cast<int>(m_modules.size())) {
        const sf::Color& base = m_modules[plate.moduleId].color;
        float f = 0.35f + 0.65f * ratio;
        return sf::Color(
            static_cast<uint8_t>(base.r * f),
            static_cast<uint8_t>(base.g * f),
            static_cast<uint8_t>(base.b * f), base.a);
    }
    if (ratio > 0.66f)      return sf::Color::Green;
    else if (ratio > 0.33f) return sf::Color::Yellow;
    else                    return sf::Color::Red;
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

// ============================================================
// 状态
// ============================================================
void ArmorSystem::Reset() {
    for (auto& p : m_plates) {
        p.energy    = p.maxEnergy;
        p.toughness = 1.0f;
    }
    for (auto& m : m_modules) m.destroyed = false;
}
