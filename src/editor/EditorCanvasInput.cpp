#include "EditorCanvas.h"
#include "../shipyard/ModuleGeometry.h"
#include "../shipyard/ShipHardware.h"   // ExpandModules（rack + 镜像，拾取与装配同源）
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

// ============================================================
// EditorCanvas — 输入 / 拾取 / 拖动（Armor 与 Mount 两套交互）
// ============================================================

namespace {

float distToSeg(sf::Vector2f p, sf::Vector2f a, sf::Vector2f b) {
    const sf::Vector2f ab = b - a;
    const float l2 = ab.x * ab.x + ab.y * ab.y;
    const float t = (l2 > 1e-12f)
                        ? std::clamp((p.x - a.x) * ab.x / l2 + (p.y - a.y) * ab.y / l2, 0.f, 1.f)
                        : 0.f;
    const sf::Vector2f q{a.x + ab.x * t, a.y + ab.y * t};
    return std::hypot(p.x - q.x, p.y - q.y);
}

bool pointInPoly(const std::vector<sf::Vector2f>& poly, sf::Vector2f p) {
    bool in = false;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const sf::Vector2f& a = poly[i];
        const sf::Vector2f& b = poly[j];
        if (((a.y > p.y) != (b.y > p.y)) &&
            (p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x))
            in = !in;
    }
    return in;
}

}  // namespace

void EditorCanvas::handleMouse(const sf::Event& event, const sf::FloatRect& area,
                               int activeLayer) {
    if (!m_doc) return;

    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        const sf::Vector2f p(static_cast<float>(mb->position.x),
                             static_cast<float>(mb->position.y));
        m_mouse = p;
        m_mouseInArea = area.contains(p);

        if (mb->button == sf::Mouse::Button::Middle) {
            if (m_mouseInArea) { m_drag = Drag::Pan; m_panLast = p; }
            return;
        }
        if (mb->button == sf::Mouse::Button::Right) {
            if (m_mouseInArea) endChain();
            return;
        }
        if (mb->button != sf::Mouse::Button::Left || !m_mouseInArea) return;

        const bool shift = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::LShift) ||
                           sf::Keyboard::isKeyPressed(sf::Keyboard::Key::RShift);
        const sf::Vector2f w = screenToWorld(p, area);
        if (m_mode == Mode::Armor) armorPress(w, activeLayer, shift);
        else                       modulePress(w);
        return;
    }

    if (const auto* mm = event.getIf<sf::Event::MouseMoved>()) {
        const sf::Vector2f p(static_cast<float>(mm->position.x),
                             static_cast<float>(mm->position.y));
        m_mouse = p;
        m_mouseInArea = area.contains(p);
        if (m_drag == Drag::Pan) {
            m_center -= (p - m_panLast) * m_zoom;
            m_panLast = p;
            return;
        }
        const sf::Vector2f w = screenToWorld(p, area);
        if (m_drag == Drag::Endpoint)      updateEndpointDrag(w);
        else if (m_drag == Drag::Module)   updateModuleDrag(w);
        return;
    }

    if (const auto* mb = event.getIf<sf::Event::MouseButtonReleased>()) {
        if (mb->button == sf::Mouse::Button::Middle && m_drag == Drag::Pan) {
            m_drag = Drag::None;
            return;
        }
        if (mb->button != sf::Mouse::Button::Left) return;
        if (m_drag == Drag::Endpoint) {
            m_drag = Drag::None;
            m_dragUndoPushed = false;
            m_group.clear();
            m_needsPreview = true;
        } else if (m_drag == Drag::Module) {
            const bool moved = m_moduleMoved;
            m_drag = Drag::None;
            m_dragModule = -1;
            m_dragMirrored = false;
            m_dragUndoPushed = false;
            m_moduleMoved = false;
            if (moved && m_onModuleEdited) m_onModuleEdited();
        }
    }
}

void EditorCanvas::handleKey(const sf::Event& event, int activeLayer) {
    const auto* kp = event.getIf<sf::Event::KeyPressed>();
    if (!kp || !m_doc) return;
    switch (kp->code) {
    case sf::Keyboard::Key::X:
        deleteSelectedPlate(activeLayer);
        break;
    case sf::Keyboard::Key::Escape:
        endChain();
        m_selPlate = -1;
        m_selPlateLayer = -1;
        break;
    case sf::Keyboard::Key::G:
        m_grid = !m_grid;
        if (m_setStatus) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "Grid %s (step %.9g m)",
                          m_grid ? "on" : "off", gridStep());
            m_setStatus(buf);
        }
        break;
    case sf::Keyboard::Key::M:
        // 画链进行中 / 无选中甲片 → 切换“新画甲片默认镜像”；否则切换选中片镜像。
        if (m_mode != Mode::Armor) break;
        if (m_chainActive) {
            m_newPlateMirror = !m_newPlateMirror;
            if (m_setStatus) m_setStatus(m_newPlateMirror ? "New plates: mirror ON"
                                                          : "New plates: mirror OFF");
            break;
        }
        if (m_selPlateLayer == activeLayer && m_selPlateLayer >= 0 &&
            m_selPlateLayer < static_cast<int>(m_doc->cfg.layers.size())) {
            auto& plates = m_doc->cfg.layers[m_selPlateLayer].plates;
            if (m_selPlate >= 0 && m_selPlate < static_cast<int>(plates.size())) {
                HullPlateDef& p = plates[m_selPlate];
                if (!p.mirror && !HullPlateMirrorable(p)) {
                    if (m_setStatus) m_setStatus("Mirror not allowed across the centerline");
                } else {
                    if (m_onBeforeChange) m_onBeforeChange();
                    p.mirror = !p.mirror;
                    m_needsPreview = true;
                    if (m_setStatus) m_setStatus(p.mirror ? "Plate mirror ON" : "Plate mirror OFF");
                }
                break;
            }
        }
        m_newPlateMirror = !m_newPlateMirror;
        if (m_setStatus) m_setStatus(m_newPlateMirror ? "New plates: mirror ON"
                                                      : "New plates: mirror OFF");
        break;
    default:
        break;
    }
}

EditorCanvas::EndpointHit EditorCanvas::nearestEndpoint(
    int layer, const sf::Vector2f& w, const std::vector<EndpointRef>* exclude) const {
    EndpointHit best;
    if (!m_doc) return best;
    const auto clip = moduleClip();
    const auto& layers = m_doc->cfg.layers;
    for (int li = 0; li < static_cast<int>(layers.size()); ++li) {
        if (layer >= 0 && li != layer) continue;
        const auto& plates = layers[li].plates;
        for (int pi = 0; pi < static_cast<int>(plates.size()); ++pi) {
            const sf::Vector2f pts[2] = {plates[pi].a, plates[pi].b};
            for (int e = 0; e < 2; ++e) {
                bool skip = false;
                if (exclude) {
                    for (const auto& r : *exclude)
                        if (r.layer == li && r.plate == pi && r.end == e) { skip = true; break; }
                }
                if (skip) continue;
                if (!plateEndpointVisible(li, pi, e, clip)) continue;   // 被剔除段盖住的端点
                const float d = std::hypot(w.x - pts[e].x, w.y - pts[e].y);
                if (d < best.dist) {
                    best.ref = EndpointRef{li, pi, e};
                    best.p = pts[e];
                    best.dist = d;
                }
            }
        }
    }
    return best;
}

int EditorCanvas::pickPlate(int layer, const sf::Vector2f& w) const {
    if (!m_doc || layer < 0 || layer >= static_cast<int>(m_doc->cfg.layers.size())) return -1;
    const auto& plates = m_doc->cfg.layers[layer].plates;
    const auto clip = moduleClip();
    const auto segDist = [&](sf::Vector2f a, sf::Vector2f b) {
        const auto vis = VisibleSegmentIntervals(a, b, clip, kModuleClipMargin_m);
        const sf::Vector2f d = b - a;
        float best = 1e30f;
        for (const auto& [t0, t1] : vis)
            best = std::min(best, distToSeg(w, a + d * t0, a + d * t1));
        return best;
    };
    int best = -1;
    float bestD = CanvasTuning::kPickPx * m_zoom;
    for (int i = 0; i < static_cast<int>(plates.size()); ++i) {
        const HullPlateDef& p = plates[i];
        float d = segDist(p.a, p.b);
        if (p.mirror && HullPlateMirrorable(p))
            d = std::min(d, segDist({-p.b.x, p.b.y}, {-p.a.x, p.a.y}));
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}

EditorCanvas::ModulePick EditorCanvas::pickModule(const sf::Vector2f& w) const {
    ModulePick hit;
    if (!m_doc) return hit;
    // 与装配完全同源的展开表：rack 的每个罐、以及 x=0 镜像实例都可拾取，映射回源下标。
    std::vector<ShipModule> mods;
    std::vector<int> src, mir;
    ShipHardware::ExpandModules(m_doc->cfg.modules, mods, &src, &mir);
    for (int i = static_cast<int>(mods.size()) - 1; i >= 0; --i) {
        const ModuleSpec& g = mods[static_cast<size_t>(i)].geom;
        std::vector<sf::Vector2f> poly = ModuleLocalPolygon(g);
        for (auto& p : poly) p = ModuleLocalToShip(g, p);
        if (pointInPoly(poly, w)) {
            hit.source   = src[static_cast<size_t>(i)];
            hit.mirrored = (mir[static_cast<size_t>(i)] != 0);
            hit.geom     = g;
            return hit;
        }
    }
    return hit;
}

bool EditorCanvas::nearestHullSegment(const sf::Vector2f& p, sf::Vector2f& q,
                                      sf::Vector2f& tangent) const {
    if (!m_doc) return false;
    const auto clip = moduleClip();
    bool found = false;
    float best2 = 1e30f;
    auto test = [&](sf::Vector2f a, sf::Vector2f b) {
        const auto vis = VisibleSegmentIntervals(a, b, clip, kModuleClipMargin_m);
        const sf::Vector2f d0 = b - a;
        for (const auto& [t0, t1] : vis) {
            const sf::Vector2f aa = a + d0 * t0;
            const sf::Vector2f bb = a + d0 * t1;
            const sf::Vector2f ab = bb - aa;
            const float l2 = ab.x * ab.x + ab.y * ab.y;
            if (l2 < 1e-12f) continue;
            const float t = std::clamp(((p.x - aa.x) * ab.x + (p.y - aa.y) * ab.y) / l2,
                                       0.f, 1.f);
            const sf::Vector2f c{aa.x + ab.x * t, aa.y + ab.y * t};
            const float d2 = (p.x - c.x) * (p.x - c.x) + (p.y - c.y) * (p.y - c.y);
            if (d2 < best2) {
                best2 = d2;
                q = c;
                tangent = {ab.x / std::sqrt(l2), ab.y / std::sqrt(l2)};
                found = true;
            }
        }
    };
    for (const auto& layer : m_doc->cfg.layers) {
        for (const auto& pl : layer.plates) {
            test(pl.a, pl.b);
            if (pl.mirror && HullPlateMirrorable(pl))
                test({-pl.b.x, pl.b.y}, {-pl.a.x, pl.a.y});
        }
    }
    return found;
}

sf::Vector2f EditorCanvas::snapPoint(int layer, const sf::Vector2f& w,
                                     const std::vector<EndpointRef>* exclude) const {
    const EndpointHit h = nearestEndpoint(layer, w, exclude);
    if (h.ref.layer >= 0 && h.dist <= CanvasTuning::kPickPx * m_zoom) return h.p;
    if (m_grid) return snapGrid(w);
    return w;
}

void EditorCanvas::armorPress(const sf::Vector2f& w, int layer, bool shift) {
    if (!m_doc || layer < 0 || layer >= static_cast<int>(m_doc->cfg.layers.size())) return;

    if (m_lastLayer != layer) {
        m_chainActive = false;
        m_chainLayer = -1;
        m_selPlate = -1;
        m_selPlateLayer = -1;
        m_lastLayer = layer;
    }

    if (shift) {
        const EndpointHit h = nearestEndpoint(-1, w, nullptr);
        if (h.ref.layer >= 0 && h.dist <= CanvasTuning::kPickPx * m_zoom) startEndpointDrag(h);
        return;
    }

    if (m_chainActive) { addChainPoint(w); return; }

    const EndpointHit h = nearestEndpoint(layer, w, nullptr);
    if (h.ref.layer >= 0 && h.dist <= CanvasTuning::kPickPx * m_zoom) {
        m_chainActive = true;
        m_chainLayer = layer;
        m_chainStart = h.p;
        m_selPlate = -1;
        m_selPlateLayer = -1;
        if (m_setStatus) m_setStatus("Chain start (snapped); LMB adds, RMB ends");
        return;
    }

    const int pi = pickPlate(layer, w);
    if (pi >= 0) {
        m_selPlate = pi;
        m_selPlateLayer = layer;
        if (m_setStatus) m_setStatus("Plate selected; X delete, M mirror");
        return;
    }

    m_chainActive = true;
    m_chainLayer = layer;
    m_chainStart = snapPoint(layer, w, nullptr);
    m_selPlate = -1;
    m_selPlateLayer = -1;
    if (m_setStatus) m_setStatus("Chain start; LMB adds, RMB ends");
}

void EditorCanvas::addChainPoint(const sf::Vector2f& w) {
    if (!m_doc || m_chainLayer < 0 ||
        m_chainLayer >= static_cast<int>(m_doc->cfg.layers.size())) { endChain(); return; }
    auto& plates = m_doc->cfg.layers[m_chainLayer].plates;

    const sf::Vector2f target = snapPoint(m_chainLayer, w, nullptr);
    if (std::hypot(target.x - m_chainStart.x, target.y - m_chainStart.y) < 1e-4f) return;

    HullPlateDef p;
    p.a = m_chainStart;
    p.b = target;
    if (!m_newPlateMirror) {
        p.mirror = false;   // 非镜像模式：允许跨中线/任意位置
    } else if (p.a.x == 0.f && p.b.x == 0.f) {
        p.mirror = false;   // 中线竖片：镜像无意义
    } else if (p.a.x * p.b.x < 0.f) {
        if (m_setStatus) m_setStatus("Mirror: start at centerline (M off)");
        return;
    } else {
        p.mirror = true;
    }

    if (m_onBeforeChange) m_onBeforeChange();
    plates.push_back(p);
    m_selPlate = static_cast<int>(plates.size()) - 1;
    m_selPlateLayer = m_chainLayer;
    m_chainStart = target;
    m_needsPreview = true;
}

void EditorCanvas::startEndpointDrag(const EndpointHit& hit) {
    if (!m_doc) return;
    m_drag = Drag::Endpoint;
    m_dragUndoPushed = false;
    m_group.clear();
    m_dragTarget = hit.p;
    const auto clip = moduleClip();
    const auto& layers = m_doc->cfg.layers;
    for (int li = 0; li < static_cast<int>(layers.size()); ++li) {
        const auto& plates = layers[li].plates;
        for (int pi = 0; pi < static_cast<int>(plates.size()); ++pi) {
            const sf::Vector2f pts[2] = {plates[pi].a, plates[pi].b};
            for (int e = 0; e < 2; ++e) {
                if (!plateEndpointVisible(li, pi, e, clip)) continue;
                if (std::hypot(pts[e].x - hit.p.x, pts[e].y - hit.p.y) < 1e-4f)
                    m_group.push_back(EndpointRef{li, pi, e});
            }
        }
    }
    if (m_group.empty()) { m_drag = Drag::None; return; }
    if (m_setStatus) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "Endpoint drag (%d connected)", static_cast<int>(m_group.size()));
        m_setStatus(buf);
    }
}

void EditorCanvas::updateEndpointDrag(const sf::Vector2f& w) {
    if (!m_doc || m_group.empty()) return;
    const sf::Vector2f target = snapPoint(-1, w, &m_group);
    auto& layers = m_doc->cfg.layers;

    bool changed = false;
    for (const auto& r : m_group) {
        if (r.layer < 0 || r.layer >= static_cast<int>(layers.size())) continue;
        const auto& plates = layers[r.layer].plates;
        if (r.plate < 0 || r.plate >= static_cast<int>(plates.size())) continue;
        const sf::Vector2f& cur = (r.end == 0) ? plates[r.plate].a : plates[r.plate].b;
        if (std::abs(cur.x - target.x) > 1e-6f || std::abs(cur.y - target.y) > 1e-6f) {
            changed = true;
            break;
        }
    }
    m_dragTarget = target;
    if (!changed) return;

    if (!m_dragUndoPushed) {
        if (m_onBeforeChange) m_onBeforeChange();
        m_dragUndoPushed = true;
    }
    for (const auto& r : m_group) {
        if (r.layer < 0 || r.layer >= static_cast<int>(layers.size())) continue;
        auto& plates = layers[r.layer].plates;
        if (r.plate < 0 || r.plate >= static_cast<int>(plates.size())) continue;
        (r.end == 0 ? plates[r.plate].a : plates[r.plate].b) = target;
    }
    m_needsPreview = true;
}

void EditorCanvas::deleteSelectedPlate(int activeLayer) {
    if (!m_doc || m_selPlateLayer != activeLayer) return;
    if (m_selPlateLayer < 0 || m_selPlateLayer >= static_cast<int>(m_doc->cfg.layers.size())) return;
    auto& plates = m_doc->cfg.layers[m_selPlateLayer].plates;
    if (m_selPlate < 0 || m_selPlate >= static_cast<int>(plates.size())) return;
    if (m_onBeforeChange) m_onBeforeChange();
    plates.erase(plates.begin() + m_selPlate);
    m_selPlate = -1;
    m_selPlateLayer = -1;
    m_needsPreview = true;
    if (m_setStatus) m_setStatus("Plate deleted");
}

void EditorCanvas::endChain() {
    m_chainActive = false;
    m_chainLayer = -1;
    if (m_setStatus) m_setStatus("");
}

void EditorCanvas::modulePress(const sf::Vector2f& w) {
    if (!m_doc) return;
    const ModulePick hit = pickModule(w);
    if (hit.source < 0) return;   // 点空：保留上一次选中，避免面板/预览高亮不同步

    m_selModule = hit.source;
    if (m_onSelectModule) m_onSelectModule(hit.source);

    const ModuleSpec& src = m_doc->cfg.modules[hit.source].geom;
    m_drag = Drag::Module;
    m_dragModule = hit.source;
    m_dragMirrored = hit.mirrored;
    m_dragUndoPushed = false;
    // 以“命中侧”的锚点为抓取参考：源实例=源锚点；镜像实例=镜像锚点。
    // rack 命中时用整排中心，保证拖动任一罐都是整排平移。
    const sf::Vector2f ref = hit.mirrored ? sf::Vector2f{-src.cx, src.cy}
                                          : sf::Vector2f{src.cx, src.cy};
    m_grabOffset = {ref.x - w.x, ref.y - w.y};
    m_moduleMoved = false;
    m_moduleSnapped = false;
}

void EditorCanvas::updateModuleDrag(const sf::Vector2f& w) {
    if (!m_doc || m_dragModule < 0 ||
        m_dragModule >= static_cast<int>(m_doc->cfg.modules.size())) return;
    ShipModule& M = m_doc->cfg.modules[m_dragModule];
    const sf::Vector2f anchor = w + m_grabOffset;   // 命中侧锚点

    // 当前“命中侧”姿态：源实例直接取；镜像实例取 mx=-cx, rot=-rot。
    const sf::Vector2f refAnchor = m_dragMirrored ? sf::Vector2f{-M.geom.cx, M.geom.cy}
                                                  : sf::Vector2f{M.geom.cx, M.geom.cy};
    const float refRot = m_dragMirrored ? -M.geom.rotation_deg : M.geom.rotation_deg;

    const bool snapRole = (M.role == ModuleRole::Gun ||
                           M.role == ModuleRole::Ciws ||
                           M.role == ModuleRole::Launcher ||       // 水平发射器
                           M.role == ModuleRole::RailLauncher ||   // 倾斜发射器
                           M.role == ModuleRole::Rcs);             // 姿控喷口
    m_moduleSnapped = false;

    float newCx = M.geom.cx, newCy = M.geom.cy, newRot = M.geom.rotation_deg;

    if (snapRole) {
        // 以模块底边中心（吸附锚点）到甲片的距离触发，而不是鼠标：
        // 水平发射器这类长模块从中间拖动时，鼠标离甲片可能远超 24px，用鼠标永远吸不上。
        sf::Vector2f q, t;
        if (nearestHullSegment(anchor, q, t) &&
            std::hypot(anchor.x - q.x, anchor.y - q.y) <= CanvasTuning::kModuleSnapPx * m_zoom) {
            // 底部贴合甲片：局部 +x 沿切线；两种 180° 取与“当前本体中心”同侧的一侧。
            const float th = std::atan2(t.y, t.x);
            const float hh = M.geom.hh;
            const float r0 = refRot * Const::PI / 180.f;
            const sf::Vector2f curCenter{refAnchor.x + std::sin(r0) * hh,
                                         refAnchor.y - std::cos(r0) * hh};
            const sf::Vector2f cA = q + sf::Vector2f(std::sin(th) * hh, -std::cos(th) * hh);
            const float th2 = th + Const::PI;
            const sf::Vector2f cB = q + sf::Vector2f(std::sin(th2) * hh, -std::cos(th2) * hh);
            const float dA = (cA.x - curCenter.x) * (cA.x - curCenter.x) +
                             (cA.y - curCenter.y) * (cA.y - curCenter.y);
            const float dB = (cB.x - curCenter.x) * (cB.x - curCenter.x) +
                             (cB.y - curCenter.y) * (cB.y - curCenter.y);
            const float use = (dA <= dB) ? th : th2;

            // 吸附落点沿甲片法线向外偏 1cm：避免模块底边与甲片严格共线时的浮点歧义。
            // 外 = 中线垂直向外（右舷 +x / 左舷 -x）；法线与外垂直时取上方（舰首 -y）为外。
            sf::Vector2f out = (q.x > 1e-6f) ? sf::Vector2f{1.f, 0.f}
                             : (q.x < -1e-6f) ? sf::Vector2f{-1.f, 0.f}
                                              : sf::Vector2f{0.f, -1.f};
            sf::Vector2f n(-t.y, t.x);
            float d = n.x * out.x + n.y * out.y;
            if (std::abs(d) < 1e-6f) {
                out = {0.f, -1.f};                 // 上方/舰首为外
                d = n.x * out.x + n.y * out.y;
                if (std::abs(d) < 1e-6f) {         // 中线竖片：无横向外，用模块当前侧兜底
                    const float side = (M.geom.cx != q.x) ? (M.geom.cx - q.x) : 1.f;
                    out = {side >= 0.f ? 1.f : -1.f, 0.f};
                    d = n.x * out.x + n.y * out.y;
                }
            }
            if (d < 0.f) n = -n;
            const sf::Vector2f qo = q + n * CanvasTuning::kSnapClearance_m;

            if (m_dragMirrored) {
                newCx = -qo.x;
                newCy = qo.y;
                newRot = -use * 180.f / Const::PI;
            } else {
                newCx = qo.x;
                newCy = qo.y;
                newRot = use * 180.f / Const::PI;
            }
            m_snapPoint = qo;
            m_snapTangent = t;
            m_moduleSnapped = true;
        } else if (m_dragMirrored) {
            newCx = -anchor.x;
            newCy = anchor.y;
        } else {
            newCx = anchor.x;
            newCy = anchor.y;
        }
    } else if (m_dragMirrored) {
        newCx = -anchor.x;
        newCy = anchor.y;
    } else {
        newCx = anchor.x;
        newCy = anchor.y;
    }

    // 姿态没变化：不写入、不占撤回快照
    if (newCx == M.geom.cx && newCy == M.geom.cy && newRot == M.geom.rotation_deg) return;
    if (!m_dragUndoPushed) {
        if (m_onBeforeChange) m_onBeforeChange();
        m_dragUndoPushed = true;
    }
    M.geom.cx = newCx;
    M.geom.cy = newCy;
    M.geom.rotation_deg = newRot;
    m_moduleMoved = true;
    m_needsPreview = true;
}
