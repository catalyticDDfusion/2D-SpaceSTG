#pragma once
#include "BattleWorld.h"
#include "Bloom.h"
#include "SimpleExhaustRenderer.h"
#include "ExhaustImpingement.h"
#include "effects.h"
#include "aimBox.h"
#include "../ui/Ui.h"
#include "../ui/LevelEndPanel.h"
#include "../ui/Widget.h"            // TextRender
#include <SFML/Graphics/ConvexShape.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/System/Clock.hpp>
#include <SFML/System/Vector2.hpp>
#include <vector>

class Camera;
namespace Levels { class LevelSession; }

// ============================================================
// RenderSystems — 绘制要用的外部系统（不归渲染器所有）
// ============================================================
// 这几个对象都由 PlayingState 持有，且【模拟侧也在用】：
//   particles / exhaust / impingement —— update 里推进或写入
//   ui / endPanel / stepText          —— update 与 handleEvent 都要碰
// 所以它们不能塞进 PlayingRenderer 私有，只能按帧借进去。
// 用引用成员而非指针：调用方保证生命周期覆盖本次绘制。
struct RenderSystems {
    BloomRenderer&         bloom;
    ParticleSystem&        particles;
    SimpleExhaustRenderer& exhaust;
    ExhaustImpingement&    impingement;
    GameUI&                ui;
    LevelEndPanel&         endPanel;
    TextRender&            stepText;
    const sf::Vector2f&    mouseWorld;   // 本帧鼠标世界坐标（瞄准框/准星用）
};

// ============================================================
// PlayingRenderer — 战斗场景的全部绘制
// ============================================================
// 世界层（ShipBody → ParticleGlow）与覆盖层（HUD → 关卡表现 → 准星 → 白屏）。
//
// ★ world 收【非 const 引用】是妥协，不是设计意图。本想用 const BattleWorld& 把
//   "渲染不改世界"钉成编译器保证，但够不到：ShipEntity::draw(sf::RenderWindow&)
//   非 const，AimBox::update(pos, vel, Body* owner) 也收非 const Body*（owner 存下来
//   给 hitTest 返回 Body*，再牵到 FireControl::lockShip）。要 const 化得改这两条链。
//   故这里仍是【约定】：除自有的瞄准框/准星/白幕外，本类不得写 world 的任何字段。
//
// 层序契约见 RenderLayer.h；两个坐标系的分界见 draw()。
//
// ★ 自带状态（瞄准框 / 准星 / 白幕矩形）只有绘制会碰，故归它私有。唯一的例外是
//   右键命中检测 —— 缓存由 drawWorldLayers 建立、必须由 handleEvent 消费，
//   故开一个 hitTest() 出口。

class PlayingRenderer {
public:
    // 绘制整帧：世界层（相机 view）→ 切 UI 视图 → 覆盖层（窗口像素）。
    // camera 收非 const：syncUiView 会在绘制 UI 前把 UI 视图同步到当前窗口尺寸。
    // ★ 世界视图的“对准”不在这里做 —— 它在物理阶段开头由 Camera::update 完成；
    //   全 tick 只有一个状态，故绘制只需 setView。
    void draw(sf::RenderWindow& window, Camera& camera,
              BattleWorld& world,
              const Levels::LevelSession& level,
              const RenderSystems& fx);

    // 右键锁定：命中上一帧 drawWorldLayers 建立的屏幕坐标缓存。
    // 返回 nullptr 表示没点中任何敌舰。
    Body* hitTest(sf::Vector2i screenPos) { return m_enemyAimBox.hitTest(screenPos); }

    /// 该像素是否落在【小地图圆内】—— 供"点小地图时不开火"判定用。
    /// ★ 与 hitTest 同法：几何缓存由绘制时建立（drawMinimap 填），输入时消费。
    ///   缺了它就会出现"点小地图顺手打出一串机炮"（左键开火是轮询的，UI 不消费输入）。
    bool capturesMinimap(const sf::Vector2i& pixel) const;

    /// 该像素是否点在小地图上的【敌方舰船】标记上。
    /// 返回该敌舰在 world.enemies 里的序号（-1 = 没命中）。
    /// ★ 返回序号而不是 Body*：drawMinimap 拿的是 const world，用序号可绕开
    ///   const_cast（调用方 PlayingState 持有非 const world，按序号取船即可）。
    /// ★ 只有敌方舰船入表 —— 炮弹/导弹/己方一律不可选（按指示）。
    int minimapHitTest(const sf::Vector2i& pixel) const;

private:
    void drawWorldLayers(sf::RenderWindow& window, Camera& camera,
                         BattleWorld& world,
                         const Levels::LevelSession& level,
                         const RenderSystems& fx);
    void drawOverlay(sf::RenderWindow& window, Camera& camera,
                     BattleWorld& world,
                     const Levels::LevelSession& level,
                     const RenderSystems& fx);
    // 正下方圆形小地图：三角标出敌我位置与朝向（常量见 layout/MinimapLayout.h）
    // ★ cameraZoom：小地图量程与主视图缩放同步（滚轮缩放全局）
    void drawMinimap(sf::RenderWindow& window, const BattleWorld& world, float cameraZoom);
    // 左下角：放大的己舰 + 右侧逐模块状态（常量见 layout/ShipStatusLayout）
    // ★ world 收非 const：内部要调 ShipEntity::draw（非 const）。
    //   本函数只读世界状态、不写任何字段 —— 与 drawWorldLayers 同一条约定。
    void drawShipStatus(sf::RenderWindow& window, BattleWorld& world);
    void drawLevelOverlay(sf::RenderWindow& window,
                          const Levels::LevelSession& level,
                          const RenderSystems& fx);

    // ── 渲染器自有状态 ──
    enemyAimBox        m_enemyAimBox;
    enemyMissileAimBox m_enemyMissileAimBox;
    playerMissileBox   m_playerMissileBox;
    playerBox          m_playerBox;
    debrisBox          m_debrisBox;          // 残骸(敌舰死后中立目标)
    levelTargetBox     m_levelTargetBox;     // 关卡目标空域(∟ 角标矩形 + ↓ 箭头)
    MouseCrosshair     m_mouseCrosshair;
    sf::RectangleShape m_flashRect;          // 核爆白屏：全屏白幕

    // ── 小地图（屏幕空间常驻资源，沿用 m_flashRect 的"自有状态"模式）──
    // 圆形 + 我方居中，故用 CircleShape 而非矩形框
    sf::CircleShape    m_minimapCircle;  // 圆缘
    sf::ConvexShape    m_minimapTri;     // 实体三角：本地形状每帧设一次，靠位姿变换复用
    // 敌方相对速度矢量：细线（线身）+ 三角（箭头）；箭头形状与 m_minimapTri 同法复用
    sf::RectangleShape m_minimapVelLine;
    sf::ConvexShape    m_minimapVelHead;
    // 弹药标记：炮弹=圆点、导弹=小长方形（形状区分类型，颜色区分归属）
    sf::CircleShape    m_minimapDot;
    sf::RectangleShape m_minimapRect;
    // 比例尺：圆顶上方的横线 + 两端端帽 + 动态数字（量程随滚轮变，故文字每帧重设）
    sf::RectangleShape m_minimapScaleBar;
    sf::RectangleShape m_minimapScaleCap;
    TextRender         m_minimapScale;

    // 小地图本帧几何（drawMinimap 填，capturesMinimap 读）—— 与 aimBox 的命中缓存同法
    sf::Vector2f m_minimapCenter{0.f, 0.f};
    float        m_minimapR = 0.f;
    // 小地图上的敌方舰船标记（供 minimapHitTest 拾取）；只装敌舰，按 enemies 序号对齐
    struct MinimapContact {
        int          enemyIndex = -1;
        sf::Vector2f screen;             // 标记中心的屏幕像素坐标
    };
    std::vector<MinimapContact> m_minimapContacts;
    TextRender m_minimapInfo;            // 已选目标的属性/详情（复用同一对象逐行画）

    // 左下角舰船状态面板（自有屏幕空间资源）
    sf::RectangleShape m_shipStatusFrame;   // 放大舰船的正方形外框
    sf::RectangleShape m_shipStatusSwatch;  // 逐模块的状态色块
    TextRender         m_shipStatusText;    // 逐行文字（名称/状态复用同一对象）
    sf::Clock          m_blinkClock;        // 失效文字闪烁的相位源（渲染器自持，无需外部 dt）

    // ★ 不叠色层：黄(None)/青(Intercepted)两组敌弹框各画一次到此 RT（max 混合），
    //   再整体贴回 —— 同色重叠不叠 alpha。尺寸随窗口，见 drawWorldLayers。
    sf::RenderTexture  m_aimTex;
};
