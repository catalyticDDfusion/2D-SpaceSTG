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
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/System/Vector2.hpp>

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

private:
    void drawWorldLayers(sf::RenderWindow& window, Camera& camera,
                         BattleWorld& world,
                         const Levels::LevelSession& level,
                         const RenderSystems& fx);
    void drawOverlay(sf::RenderWindow& window, Camera& camera,
                     const Levels::LevelSession& level,
                     const RenderSystems& fx);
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

    // ★ 不叠色层：黄(None)/青(Intercepted)两组敌弹框各画一次到此 RT（max 混合），
    //   再整体贴回 —— 同色重叠不叠 alpha。尺寸随窗口，见 drawWorldLayers。
    sf::RenderTexture  m_aimTex;
};
