#pragma once
#include "../shipyard/ShipConfigIO.h"
#include <SFML/Graphics.hpp>
#include <algorithm>
#include <functional>
#include <utility>
#include <vector>

// ============================================================
// EditorCanvas — 预览区交互画布（相机 / 拾取 / 绘制 / 拖动 / 网格）
// ============================================================
// 数据：只操作 ShipConfigIO::ShipDocument（存储甲片 + 模块挂载），不碰运行期 ArmorSystem。
//   Armor 模式：链式画甲片、端点 Shift 拖动、点片身选中、X 删除、可选网格吸附。
//   Mount 模式：点选/拖动模块；Gun/Ciws/Launcher/RailLauncher/Rcs 自动旋转并把底部中心吸附到甲片。
// 刷新：所有几何写操作置 m_needsPreview，由 EditorSession 在事件尾部统一重建预览。
// 坐标：世界 = 舰船本地；屏幕↔世界由 camera(center, zoom) + 预览区矩形换算。
// ============================================================

// 交互常数（像素口径；随窗口/缩放不变）
namespace CanvasTuning {
inline constexpr float kPickPx       = 8.f;    // 端点/甲片拾取半径
inline constexpr float kHandlePx     = 3.f;    // 端点手柄半边长
inline constexpr float kModuleSnapPx = 24.f;   // 模块底部吸附半径
inline constexpr float kSnapClearance_m = 0.01f; // 自动吸附沿甲片法线外偏 1cm（避开浮点共线）
inline constexpr float kMinGridPx    = 8.f;    // 网格线最小屏幕间距
inline constexpr float kMaxGridPx    = 40.f;   // 网格线最大屏幕间距（高倍率下细化到 cm 级）
// m_zoom = 世界米/屏幕像素：越小放大越强。上下限都大幅放宽，便于 mm 级微操/大范围总览。
inline constexpr float kMinZoom      = 0.001f; // 1000 px/m
inline constexpr float kMaxZoom      = 200.f;  // 0.005 px/m
inline constexpr float kFitPad       = 1.12f;  // fit-to-view 边距系数
}  // namespace CanvasTuning

class EditorCanvas {
public:
    enum class Mode { Armor, Mount };

    void setDocument(ShipConfigIO::ShipDocument* doc);
    void setMode(Mode m);
    void setOnSelectModule(std::function<void(int)> cb) { m_onSelectModule = std::move(cb); }
    void setOnModuleEdited(std::function<void()> cb) { m_onModuleEdited = std::move(cb); }
    void setStatus(std::function<void(const std::string&)> cb) { m_setStatus = std::move(cb); }
    // 撤回钩子：任何会改文档的操作在写入前调用（会话保存单槽快照）。
    void setOnBeforeChange(std::function<void()> cb) { m_onBeforeChange = std::move(cb); }
    void setSelectedModule(int mi) { m_selModule = mi; }   // 面板导航后同步画布高亮

    bool consumeNeedsPreview();

    // 鼠标事件：会话只在“按压落在画布区”时转发 press；move/release 始终转发（拖拽可出区）。
    void handleMouse(const sf::Event& event, const sf::FloatRect& area, int activeLayer);
    void handleKey(const sf::Event& event, int activeLayer);   // 调用方保证输入框未聚焦
    void renderOverlay(sf::RenderWindow& window, const sf::FloatRect& area, int activeLayer) const;

    sf::View makeView(const sf::FloatRect& area, sf::Vector2u winSize) const;
    float pxPerMeter() const { return 1.f / std::max(m_zoom, 1e-6f); }   // 屏幕像素 / 世界米（比例尺用）
    void zoomAt(const sf::Vector2f& pixel, float delta, const sf::FloatRect& area);
    void fitToDocument(const sf::FloatRect& area);
    void resetCamera();

    bool  gridOn() const { return m_grid; }
    float gridStep() const;
    bool  busy() const { return m_drag != Drag::None || m_chainActive; }

private:
    enum class Drag { None, Endpoint, Module, Pan };
    struct EndpointRef { int layer = -1, plate = -1, end = -1; };
    struct EndpointHit { EndpointRef ref; sf::Vector2f p{}; float dist = 1e30f; };

    // camera / grid
    sf::Vector2f screenToWorld(const sf::Vector2f& pixel, const sf::FloatRect& area) const;
    sf::Vector2f snapGrid(const sf::Vector2f& p) const;

    // picking
    EndpointHit nearestEndpoint(int layer, const sf::Vector2f& w,
                                const std::vector<EndpointRef>* exclude) const;
    int  pickPlate(int layer, const sf::Vector2f& w) const;
    struct ModulePick {
        int source = -1;       // 源 cfg.modules 下标
        bool mirrored = false; // 命中的是 x=0 镜像实例
        ModuleSpec geom;       // 命中实例的几何（rack 偏移/镜像已应用）
    };
    ModulePick pickModule(const sf::Vector2f& w) const;
    // 当前模块占地（展开 + 镜像 + 附带结构），用于船体甲片裁剪/隐藏/拾取过滤。
    std::vector<std::vector<sf::Vector2f>> moduleClip() const;
    // 甲片端点是否还在可见段内（按 0.1m 剔除余量判定，而不是只看是否落在模块多边形内）。
    bool plateEndpointVisible(int li, int pi, int e,
                              const std::vector<std::vector<sf::Vector2f>>& clip) const;
    bool nearestHullSegment(const sf::Vector2f& p, sf::Vector2f& q,
                            sf::Vector2f& tangent) const;
    sf::Vector2f snapPoint(int layer, const sf::Vector2f& w,
                           const std::vector<EndpointRef>* exclude) const;

    // armor
    void armorPress(const sf::Vector2f& w, int layer, bool shift);
    void addChainPoint(const sf::Vector2f& w);
    void startEndpointDrag(const EndpointHit& hit);
    void updateEndpointDrag(const sf::Vector2f& w);
    void deleteSelectedPlate(int activeLayer);
    void endChain();

    // module
    void modulePress(const sf::Vector2f& w);
    void updateModuleDrag(const sf::Vector2f& w);

    // draw
    void drawGrid(sf::RenderWindow& window, const sf::FloatRect& area) const;
    void drawArmor(sf::RenderWindow& window, const sf::FloatRect& area, int layer) const;
    void drawModule(sf::RenderWindow& window, const sf::FloatRect& area) const;

    ShipConfigIO::ShipDocument* m_doc = nullptr;
    Mode m_mode = Mode::Armor;
    std::function<void(int)> m_onSelectModule;
    std::function<void()> m_onModuleEdited;
    std::function<void(const std::string&)> m_setStatus;
    std::function<void()> m_onBeforeChange;
    bool  m_needsPreview = false;
    bool  m_grid = true;
    bool  m_newPlateMirror = true;   // 新画甲片默认镜像（M 在无选中时切换）

    sf::Vector2f m_center{0.f, 0.f};
    float m_zoom = 8.f;

    // armor state
    bool  m_chainActive = false;
    int   m_chainLayer  = -1;
    sf::Vector2f m_chainStart{};
    int   m_selPlate = -1;
    int   m_selPlateLayer = -1;
    int   m_lastLayer = -1;

    // module state
    int   m_selModule = -1;
    int   m_dragModule = -1;
    bool  m_dragMirrored = false;   // 从镜像实例起拖 → 位移/旋转按镜像映射回源
    sf::Vector2f m_grabOffset{};
    bool  m_moduleMoved = false;
    bool  m_moduleSnapped = false;
    bool  m_dragUndoPushed = false;   // 一次拖动只记一次“改动前”快照
    sf::Vector2f m_snapPoint{};
    sf::Vector2f m_snapTangent{};

    // drag / pan
    Drag m_drag = Drag::None;
    std::vector<EndpointRef> m_group;
    sf::Vector2f m_dragTarget{};
    sf::Vector2f m_panLast{};

    // mouse readout (for overlay)
    sf::Vector2f m_mouse{};
    bool  m_mouseInArea = false;
};
