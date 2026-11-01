#include "EditorCanvas.h"
#include "../shipyard/ModuleGeometry.h"
#include "../shipyard/ShipHardware.h"
#include "../world/ShipRenderer.h"
#include <algorithm>
#include <cmath>

// ============================================================
// EditorCanvas — 相机 / fit / 网格 / 叠加绘制
// ============================================================

namespace {

float next125(float s) {
    const float e = std::pow(10.f, std::floor(std::log10(s)));
    const float m = s / e;
    if (m < 1.5f) return 2.f * e;
    if (m < 3.5f) return 5.f * e;
    return 10.f * e;
}

// 1/2/5 阶梯向下一档：1 → 0.5 → 0.2 → 0.1 → 0.05…
float prev125(float s) {
    const float e = std::pow(10.f, std::floor(std::log10(s)));
    const float m = s / e;
    if (m > 3.5f) return 2.f * e;
    if (m > 1.5f) return 1.f * e;
    return 5.f * e * 0.1f;
}

void drawLine(sf::RenderTarget& t, sf::Vector2f a, sf::Vector2f b,
              float width, sf::Color c) {
    const sf::Vector2f d = b - a;
    const float len = std::hypot(d.x, d.y);
    if (len < 1e-6f) return;
    const sf::Vector2f n(-d.y / len * width * 0.5f, d.x / len * width * 0.5f);
    sf::VertexArray va(sf::PrimitiveType::TriangleStrip, 4);
    va[0] = sf::Vertex{a + n, c};
    va[1] = sf::Vertex{b + n, c};
    va[2] = sf::Vertex{a - n, c};
    va[3] = sf::Vertex{b - n, c};
    t.draw(va);
}

void drawDot(sf::RenderTarget& t, sf::Vector2f p, float r, sf::Color c) {
    sf::CircleShape s(r, 12);
    s.setOrigin({r, r});
    s.setPosition(p);
    s.setFillColor(c);
    t.draw(s);
}

}  // namespace

void EditorCanvas::setDocument(ShipConfigIO::ShipDocument* doc) {
    m_doc = doc;
    m_chainActive = false;
    m_chainLayer = -1;
    m_selPlate = -1;
    m_selPlateLayer = -1;
    m_selModule = -1;
    m_lastLayer = -1;
    m_drag = Drag::None;
    m_group.clear();
    m_dragModule = -1;
    m_moduleMoved = false;
    m_moduleSnapped = false;
    m_dragUndoPushed = false;
    m_needsPreview = false;
    m_newPlateMirror = true;
}

void EditorCanvas::setMode(Mode m) {
    if (m_mode == m) return;
    m_mode = m;
    m_chainActive = false;
    m_chainLayer = -1;
    m_selPlate = -1;
    m_selPlateLayer = -1;
    m_selModule = -1;
    m_drag = Drag::None;
    m_group.clear();
    m_dragModule = -1;
    m_dragUndoPushed = false;
}

bool EditorCanvas::consumeNeedsPreview() {
    const bool d = m_needsPreview;
    m_needsPreview = false;
    return d;
}

void EditorCanvas::resetCamera() {
    m_center = {0.f, 0.f};
    m_zoom = 8.f;
}

sf::View EditorCanvas::makeView(const sf::FloatRect& area, sf::Vector2u winSize) const {
    const float vw = std::max(1.f, static_cast<float>(winSize.x));
    const float vh = std::max(1.f, static_cast<float>(winSize.y));
    const sf::Vector2f size(area.size.x * m_zoom, area.size.y * m_zoom);
    sf::View v(sf::FloatRect({m_center.x - size.x * 0.5f, m_center.y - size.y * 0.5f}, size));
    v.setViewport(sf::FloatRect({area.position.x / vw, area.position.y / vh},
                                {area.size.x / vw, area.size.y / vh}));
    return v;
}

sf::Vector2f EditorCanvas::screenToWorld(const sf::Vector2f& pixel,
                                         const sf::FloatRect& area) const {
    const sf::Vector2f c(area.position.x + area.size.x * 0.5f,
                         area.position.y + area.size.y * 0.5f);
    return m_center + (pixel - c) * m_zoom;
}

void EditorCanvas::zoomAt(const sf::Vector2f& pixel, float delta,
                          const sf::FloatRect& area) {
    if (delta == 0.f) return;
    const sf::Vector2f before = screenToWorld(pixel, area);
    m_zoom = std::clamp(m_zoom * (delta > 0.f ? 0.9f : 1.1f),
                        CanvasTuning::kMinZoom, CanvasTuning::kMaxZoom);
    const sf::Vector2f after = screenToWorld(pixel, area);
    m_center += before - after;   // 保持光标下的世界点不动
}

void EditorCanvas::fitToDocument(const sf::FloatRect& area) {
    if (!m_doc || area.size.x < 10.f || area.size.y < 10.f) return;

    bool any = false;
    float minx = 1e30f, maxx = -1e30f, miny = 1e30f, maxy = -1e30f;
    auto add = [&](sf::Vector2f p) {
        minx = std::min(minx, p.x); maxx = std::max(maxx, p.x);
        miny = std::min(miny, p.y); maxy = std::max(maxy, p.y);
        any = true;
    };

    for (const auto& layer : m_doc->cfg.layers) {
        for (const auto& p : layer.plates) {
            add(p.a); add(p.b);
            if (HullPlateMirrorable(p)) { add({-p.a.x, p.a.y}); add({-p.b.x, p.b.y}); }
        }
    }
    for (const auto& m : m_doc->cfg.modules) {
        const std::vector<sf::Vector2f> poly = ModuleLocalPolygon(m.geom);
        for (const auto& v : poly) {
            const sf::Vector2f q = ModuleLocalToShip(m.geom, v);
            add(q);
            if (m.mirror) add({-q.x, q.y});
        }
        // 附带结构也参与相机 fit，避免镜头只框住本体把矩形裁掉。
        const std::vector<sf::Vector2f> att = ModuleAttachmentLocalPolygon(m.geom);
        for (const auto& v : att) {
            const sf::Vector2f q = ModuleLocalToShip(m.geom, v);
            add(q);
            if (m.mirror) add({-q.x, q.y});
        }
    }
    if (!any) { resetCamera(); return; }

    // view 的世界跨度 = area.size * zoom ⇒ 需要 zoom ≥ 世界尺寸/区域尺寸；
    // 两个方向取 max，保证整船落在预览区内。
    const float w = std::max(maxx - minx, 0.5f);
    const float h = std::max(maxy - miny, 0.5f);
    const float zx = (w * CanvasTuning::kFitPad) / area.size.x;
    const float zy = (h * CanvasTuning::kFitPad) / area.size.y;
    m_zoom = std::clamp(std::max(zx, zy),
                        CanvasTuning::kMinZoom, CanvasTuning::kMaxZoom);
    m_center = {(minx + maxx) * 0.5f, (miny + maxy) * 0.5f};
}

float EditorCanvas::gridStep() const {
    float s = 1.f;
    const float pxPerM = 1.f / m_zoom;
    // 太密 → 升档；太疏 → 降档（高倍率下可以到 0.5/0.2/0.1/0.05 m…）。
    for (int i = 0; i < 24 && s * pxPerM < CanvasTuning::kMinGridPx; ++i)
        s = next125(s);
    for (int i = 0; i < 24 && s * pxPerM > CanvasTuning::kMaxGridPx; ++i)
        s = prev125(s);
    return s;
}

sf::Vector2f EditorCanvas::snapGrid(const sf::Vector2f& p) const {
    const float s = gridStep();
    return {std::round(p.x / s) * s, std::round(p.y / s) * s};
}

void EditorCanvas::renderOverlay(sf::RenderWindow& window, const sf::FloatRect& area,
                                 int activeLayer) const {
    if (!m_doc) return;
    if (m_mode == Mode::Armor) {
        drawGrid(window, area);
        drawArmor(window, area, activeLayer);
    } else {
        drawModule(window, area);
    }
}

void EditorCanvas::drawGrid(sf::RenderWindow& window, const sf::FloatRect& area) const {
    if (!m_grid) return;
    const float step = gridStep();
    const float halfW = area.size.x * 0.5f * m_zoom;
    const float halfH = area.size.y * 0.5f * m_zoom;
    const float x0 = m_center.x - halfW, x1 = m_center.x + halfW;
    const float y0 = m_center.y - halfH, y1 = m_center.y + halfH;

    const sf::Color gridCol(255, 255, 255, 14);
    const sf::Color axisCol(255, 255, 255, 40);
    sf::VertexArray va(sf::PrimitiveType::Lines);

    int guard = 0;
    for (float x = std::ceil(x0 / step) * step; x <= x1 && guard < 512; x += step, ++guard) {
        va.append(sf::Vertex{{x, y0}, gridCol});
        va.append(sf::Vertex{{x, y1}, gridCol});
    }
    guard = 0;
    for (float y = std::ceil(y0 / step) * step; y <= y1 && guard < 512; y += step, ++guard) {
        va.append(sf::Vertex{{x0, y}, gridCol});
        va.append(sf::Vertex{{x1, y}, gridCol});
    }
    if (x0 <= 0.f && 0.f <= x1) {
        va.append(sf::Vertex{{0.f, y0}, axisCol});
        va.append(sf::Vertex{{0.f, y1}, axisCol});
    }
    if (y0 <= 0.f && 0.f <= y1) {
        va.append(sf::Vertex{{x0, 0.f}, axisCol});
        va.append(sf::Vertex{{x1, 0.f}, axisCol});
    }
    window.draw(va);
}

std::vector<std::vector<sf::Vector2f>> EditorCanvas::moduleClip() const {
    std::vector<std::vector<sf::Vector2f>> out;
    if (!m_doc) return out;
    std::vector<ShipModule> mods;
    ShipHardware::ExpandModules(m_doc->cfg.modules, mods);
    for (const auto& m : mods) {
        auto fps = ModuleFootprints(m.geom);
        for (auto& f : fps) out.push_back(std::move(f));
    }
    return out;
}

bool EditorCanvas::plateEndpointVisible(
    int li, int pi, int e, const std::vector<std::vector<sf::Vector2f>>& clip) const {
    if (!m_doc || li < 0 || li >= static_cast<int>(m_doc->cfg.layers.size())) return false;
    const auto& plates = m_doc->cfg.layers[li].plates;
    if (pi < 0 || pi >= static_cast<int>(plates.size())) return false;
    const HullPlateDef& p = plates[pi];
    const auto vis = VisibleSegmentIntervals(p.a, p.b, clip, kModuleClipMargin_m);
    const float t = (e == 0) ? 0.f : 1.f;
    for (const auto& [s, en] : vis)
        if (t >= s - 1e-5f && t <= en + 1e-5f) return true;
    return false;
}

void EditorCanvas::drawArmor(sf::RenderWindow& window, const sf::FloatRect& area,
                             int layer) const {
    if (!m_doc) return;
    const auto& layers = m_doc->cfg.layers;
    const sf::Color hi = ShipRenderer::highlightColor();
    const float handle = CanvasTuning::kHandlePx * m_zoom;
    const sf::Vector2f mw = screenToWorld(m_mouse, area);   // 鼠标像素 → 世界
    const auto clip = moduleClip();

    auto visiblePoint = [&](const sf::Vector2f& p) {
        return !PointInFootprints(p, clip);
    };
    // 线段落在模块占地内的部分不画（与运行时裁剪同一套判定）。
    auto drawVisible = [&](sf::Vector2f a, sf::Vector2f b, float width, sf::Color c) {
        const auto vis = VisibleSegmentIntervals(a, b, clip, kModuleClipMargin_m);
        const sf::Vector2f d = b - a;
        for (const auto& [t0, t1] : vis)
            drawLine(window, a + d * t0, a + d * t1, width, c);
    };

    // 端点手柄：活动层亮、其它层暗（Shift 穿透拖动会跨层）
    for (int li = 0; li < static_cast<int>(layers.size()); ++li) {
        const bool active = (li == layer);
        const sf::Color col = active ? sf::Color(237, 239, 242, 210)
                                     : sf::Color(237, 239, 242, 58);
        const float r = active ? handle : handle * 0.65f;
        for (int pi = 0; pi < static_cast<int>(layers[li].plates.size()); ++pi) {
            const auto& p = layers[li].plates[pi];
            if (plateEndpointVisible(li, pi, 0, clip)) drawDot(window, p.a, r, col);
            if (plateEndpointVisible(li, pi, 1, clip)) drawDot(window, p.b, r, col);
        }
    }

    // 选中甲片（只画活动层，切层即隐藏；X 也按活动层门控）
    if (m_selPlateLayer == layer && m_selPlateLayer >= 0 &&
        m_selPlateLayer < static_cast<int>(layers.size())) {
        const auto& plates = layers[m_selPlateLayer].plates;
        if (m_selPlate >= 0 && m_selPlate < static_cast<int>(plates.size())) {
            const auto& p = plates[m_selPlate];
            drawVisible(p.a, p.b, 3.f * m_zoom, hi);
            if (plateEndpointVisible(m_selPlateLayer, m_selPlate, 0, clip))
                drawDot(window, p.a, handle * 1.6f, hi);
            if (plateEndpointVisible(m_selPlateLayer, m_selPlate, 1, clip))
                drawDot(window, p.b, handle * 1.6f, hi);
        }
    }

    // 悬停端点
    if (m_mouseInArea && layer >= 0) {
        const EndpointHit h = nearestEndpoint(layer, mw, nullptr);
        if (h.ref.layer >= 0 && h.dist <= CanvasTuning::kPickPx * m_zoom &&
            visiblePoint(h.p))
            drawDot(window, h.p, handle * 1.8f, hi);
    }

    // 正在画的链：起点 → 当前吸附点（同样跳过模块占地）
    if (m_chainActive && m_chainLayer >= 0 &&
        m_chainLayer < static_cast<int>(layers.size())) {
        const sf::Vector2f target = m_mouseInArea
                                        ? snapPoint(m_chainLayer, mw, nullptr)
                                        : m_chainStart;
        const bool crossing = m_chainStart.x * target.x < 0.f;
        const sf::Color lineCol = crossing ? sf::Color(255, 90, 78, 230) : hi;
        drawVisible(m_chainStart, target, 2.f * m_zoom, lineCol);
        if (visiblePoint(m_chainStart))
            drawDot(window, m_chainStart, handle * 1.6f, sf::Color(255, 145, 135, 230));
        if (m_mouseInArea && visiblePoint(target))
            drawDot(window, target, handle * 1.2f, lineCol);
    }
}

void EditorCanvas::drawModule(sf::RenderWindow& window, const sf::FloatRect& area) const {
    if (!m_doc) return;
    const auto& mods = m_doc->cfg.modules;
    const sf::Color hi = ShipRenderer::highlightColor();
    const float handle = CanvasTuning::kHandlePx * m_zoom;
    const sf::Vector2f mw = screenToWorld(m_mouse, area);

    // 悬停：命中哪个实例（含 rack 罐 / 镜像 ghost）就只提亮哪个实例。
    if (m_mouseInArea) {
        const ModulePick hp = pickModule(mw);
        if (hp.source >= 0) {
            const std::vector<sf::Vector2f> poly = ModuleLocalPolygon(hp.geom);
            sf::ConvexShape sh(poly.size());
            for (size_t i = 0; i < poly.size(); ++i)
                sh.setPoint(i, ModuleLocalToShip(hp.geom, poly[i]));
            sh.setFillColor(sf::Color(255, 145, 135, 20));
            sh.setOutlineColor(sf::Color(255, 145, 135, 90));
            sh.setOutlineThickness(1.f * m_zoom);
            window.draw(sh);
        }
    }

    for (int i = 0; i < static_cast<int>(mods.size()); ++i) {
        const ModuleSpec& g = mods[i].geom;
        const bool sel = (i == m_selModule);
        drawDot(window, {g.cx, g.cy}, sel ? handle * 1.6f : handle,
                sel ? hi : sf::Color(237, 239, 242, 100));
    }

    if (m_selModule >= 0 && m_selModule < static_cast<int>(mods.size())) {
        const ModuleSpec& g = mods[m_selModule].geom;
        const std::vector<sf::Vector2f> poly = ModuleLocalPolygon(g);
        for (size_t i = 0; i < poly.size(); ++i) {
            const sf::Vector2f a = ModuleLocalToShip(g, poly[i]);
            const sf::Vector2f b = ModuleLocalToShip(g, poly[(i + 1) % poly.size()]);
            drawLine(window, a, b, 2.f * m_zoom, hi);
        }
    }

    // 吸附指示：底边贴合甲片切向
    if (m_drag == Drag::Module && m_moduleSnapped && m_dragModule >= 0 &&
        m_dragModule < static_cast<int>(mods.size())) {
        const float hw = mods[m_dragModule].geom.hw;
        const sf::Vector2f t = m_snapTangent;
        drawLine(window, m_snapPoint - t * hw, m_snapPoint + t * hw,
                 3.f * m_zoom, sf::Color(237, 239, 242, 210));
        drawDot(window, m_snapPoint, handle * 1.6f, sf::Color(237, 239, 242, 220));
    }
}
