#pragma once
#include "BattleWorld.h"
#include "Bloom.h"
#include "SimpleExhaustRenderer.h"
#include "ExhaustImpingement.h"
#include "effects.h"
#include "aimBox.h"
#include "../contract/TelemetrySnapshot.h"   // RenderSystems::snap（小地图圆缘角度盘）
#include "../ui/Ui.h"
#include "../ui/LevelEndPanel.h"
#include "../ui/Widget.h"            // TextRender
#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/ConvexShape.hpp>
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
    // 本帧遥测快照（PlayingState 每帧缓存一份）：小地图圆缘角度盘读 angle /
    //   angularVelocity / brakeDist_deg。★ 只读 —— 本结构里的都是"借进来"的外部对象。
    const TelemetrySnapshot& snap;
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
                     BattleWorld& world,
                     const Levels::LevelSession& level,
                     const RenderSystems& fx);
    // 正下方圆形小地图：我方恒在圆心，按相对位置/相对速度标记舰船与导弹，
    // 并在圆缘用两节指针标出【当前指向】与【预测刹车位置】。
    // ★ world 收 const：只读实体状态（getPosition/getVelocity/isWreck），不写任何字段。
    // ★ snap 只用于圆缘角度盘（angle / angularVelocity / brakeDist_deg），触点读数仍走 world。
    // ★ cameraZoom：小地图量程与主视图缩放同步（滚轮缩放是全局的）。
    void drawMinimap(sf::RenderWindow& window, const TelemetrySnapshot& snap,
                     const BattleWorld& world, float cameraZoom);
    // 右下角护甲/模块损伤示意图：换 ShipRenderStyle::DamageSchematic 重画玩家舰船。
    // ★ world 收 const：只读装甲状态（GetPlates / LocalToWorld），不写任何字段。
    // ★ 无背板/边框，直接叠在场景上。画完会留下【预览视图】——调用方随后自行还原 uiView。
    void drawDamagePreview(sf::RenderWindow& window, const BattleWorld& world);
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

    // ── 小地图（屏幕空间常驻资源，沿准星/白幕那条"自有状态"线）──
    //   符号对齐 aimBox：舰船/自己/残骸 = 实心菱形，导弹 = 实心三角，
    //   相对速度 = 无箭头线段。形状每帧重设（顶点随尺寸），靠位置+颜色复用。
    sf::CircleShape    m_minimapCircle;    // 圆缘（只描边，不填充）
    sf::ConvexShape    m_minimapDiamond;   // 实心菱形：舰船 / 自己 / 残骸
    sf::ConvexShape    m_minimapTriangle;  // 实心三角：导弹
    sf::RectangleShape m_minimapVelLine;   // 相对速度线段（无箭头）
    sf::RectangleShape m_minimapNeedle;    // 圆缘指针（只画圆外那一节）

    // ── 右下角损伤列表（每行两个对齐端，位置随行数变 ⇒ 不能用局部对象）──
    TextRender m_dmgName;    // 模块名（左对齐）
    TextRender m_dmgState;   // 状态词（右对齐）

    // ★ 不叠色层：黄(None)/青(Intercepted)两组敌弹框各画一次到此 RT（max 混合），
    //   再整体贴回 —— 同色重叠不叠 alpha。尺寸随窗口，见 drawWorldLayers。
    sf::RenderTexture  m_aimTex;
};
