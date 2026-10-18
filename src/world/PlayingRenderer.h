#pragma once
#include "BattleWorld.h"
#include "Bloom.h"
#include "SimpleExhaustRenderer.h"
#include "ExhaustImpingement.h"
#include "effects.h"
#include "aimBox.h"
#include "../contract/TelemetrySnapshot.h"   // RenderSystems::snap（预测刹车位置指针）
#include "../ui/Ui.h"
#include "../ui/LevelEndPanel.h"
#include "../ui/Widget.h"            // TextRender
#include "../ui/layout/DefaultLayout.h"   // ReadoutLayout（右侧遥测读数的行数 / 标签 / 配色）
#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/ConvexShape.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/System/Vector2.hpp>
#include <unordered_map>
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
    // 本帧遥测快照（PlayingState 每帧缓存一份）：玩家准星的预测刹车指针读 angle / angularVelocity / brakeDist_deg。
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
    /// 左键点读数区（与悬浮范围同一块）→ 切换常驻展开/关闭。返回 true = 命中（已消费）。
    bool toggleReadout(sf::Vector2i screenPos);

    /// 像素是否落在小地图圆内（缓存由 drawMinimap 建立）
    bool capturesMinimap(const sf::Vector2i& pixel) const;

    /// 像素是否点在小地图上的敌舰标记上 → 返回 world.enemies 序号（-1 = 无）
    int minimapHitTest(const sf::Vector2i& pixel) const;

    /// 左键点在小地图圆内 → 处理并返回 true（单击切模式 / 双击放大，见 .cpp）
    bool minimapClick(const sf::Vector2i& pixel);

private:
    void drawWorldLayers(sf::RenderWindow& window, Camera& camera,
                         BattleWorld& world,
                         const Levels::LevelSession& level,
                         const RenderSystems& fx);
    void drawOverlay(sf::RenderWindow& window, Camera& camera,
                     BattleWorld& world,
                     const Levels::LevelSession& level,
                     const RenderSystems& fx);
    // 正下方圆形小地图：我方恒在圆心，按相对位置/相对速度标记舰船与导弹。
    // ★ world 收 const：只读实体状态（getPosition/getVelocity/isWreck），不写任何字段。
    // ★ cameraZoom：小地图量程与主视图缩放同步（滚轮缩放是全局的）。
    void drawMinimap(sf::RenderWindow& window, const BattleWorld& world, float cameraZoom);
    float        minimapRadius() const;                            // 当前显示半径
    sf::Vector2f minimapCenter(const sf::Vector2f& winSize) const; // 当前圆心（放大时向右扩）
    // 小地图【右侧】的遥测读数：本舰加速度/引擎功率 + 锁定目标的运动学（连线正交分解）。
    // ★ 与小地图不是同一个模块：单独取数（快照 + 火控锁定目标）、单独绘制，只是坐标挨着。
    // ★ 【底边】对齐小地图圆【下缘】，行序自下而上（原列表上下倒置）；
    //   展开两种方式并行（无动画）：【悬浮】临时展开、【点击】底部三角形常驻切换；
    //   三角形按当前实际是否展开画：展开 = 尖端朝上 Δ，关闭 = 尖端朝下 ▽。
    // ★ |加速度| > FORCE_ACCEL_MPS2 时强制显示「加速度」行。
    void drawReadout(sf::RenderWindow& window, const BattleWorld& world,
                     const TelemetrySnapshot& snap);
    // 右下角护甲/模块损伤示意图：换 ShipRenderStyle::DamageSchematic 重画玩家舰船。
    // ★ 损坏模块列表在面板【左侧】、底边与面板下缘对齐（向上生长）。
    // ★ world 收 const：只读装甲状态（GetPlates / LocalToWorld），不写任何字段。
    // ★ 无背板/边框，直接叠在场景上。画完会留下【预览视图】——调用方随后自行还原 uiView。
    void drawDamagePreview(sf::RenderWindow& window, const BattleWorld& world);
    void drawLevelOverlay(sf::RenderWindow& window,
                          const Levels::LevelSession& level,
                          const RenderSystems& fx);

    // ── 反舰弹分组（4D: x y vx vy 聚类）──（算法与取舍见 cpp 的 updateMissileGroups）
    // 只决定渲染层的「组框 / 箭头」取舍，不写世界；★ 成员一律存 id（防悬空）。
    struct MissileGroup {
        double sumX = 0, sumY = 0, sumVX = 0, sumVY = 0;   // 成员和（均值 = sum/count）
        int    count = 0;
        float  minX = 0, maxX = 0, minY = 0, maxY = 0;     // xy 包围范围（画框用）
        std::vector<unsigned long long> ids;
    };
    void updateMissileGroups(const std::list<Missile>& missiles, float zoom);
    std::vector<MissileGroup> m_missileGroups;
    std::unordered_map<unsigned long long, int> m_missileGroupOf;  // id → 组下标
    float m_lastGroupZoom = -1.f;   // 上次分组时的 zoom：拉远(zoom 变大) → 清空重建

    // ── 渲染器自有状态 ──
    enemyAimBox        m_enemyAimBox;
    enemyMissileAimBox m_enemyMissileAimBox;
    missileGroupBox    m_missileGroupBox;   // ★ 分组：组框（中性色矩形 + 组中心箭头）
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
    sf::CircleShape    m_minimapRing;      // 比例尺同心环（只描边；逐环重设半径）
    sf::RectangleShape m_minimapCross;     // 十字准线（同一条复用：水平原样、垂直转 90°）
    TextRender         m_minimapScaleText; // 比例尺数值（只标最内环，方位东偏南）
    sf::ConvexShape    m_minimapDiamond;   // 实心菱形：舰船 / 自己 / 残骸
    sf::ConvexShape    m_minimapTriangle;  // 实心三角：导弹
    sf::RectangleShape m_minimapVelLine;   // 相对速度线段（无箭头）

    // 小地图命中缓存（drawMinimap 填，capturesMinimap / minimapHitTest 读）
    sf::Vector2f m_minimapCenter{0.f, 0.f};
    float        m_minimapR = 0.f;              // <= 0 = 尚未画过
    struct MinimapContact {
        int          enemyIndex = -1;   // world.enemies 序号
        sf::Vector2f screen;            // 标记中心屏幕像素
    };
    std::vector<MinimapContact> m_minimapContacts;   // 只装敌舰

    // 小地图模式 / 缩放（左键单击切模式、双击放大；判定见 minimapClick）
    bool  m_minimapAuto      = true;      // 量程模式：自动兜住敌舰 / 手动跟随相机
    bool  m_minimapZoom      = false;     // 双击放大（显示尺寸 ×ZOOM_SCALE）
    float m_minimapRangeM    = 0.f;       // 当前量程（指数平滑逼近目标）
    float m_minimapLastClickS = -1.f;     // 挂起的单击时刻（-1 = 无；超时结算为切模式）
    sf::Clock  m_minimapClickClock;       // 单击 / 双击计时
    TextRender m_minimapModeText;         // “自动 / 手动”标签

    // ── 小地图右侧的遥测读数（每行一对 TextRender）──
    // ★ 每行【各自持有】label / value：文案与字号恒定 ⇒ 只首帧写一次，
    //   之后每帧只重写会变的值。★ 同一个 TextRender 反复 setCharacterSize 会把整串字形
    //   标记为待重整形（哪怕字号没变），8 行就是白烧 8 次 —— 这正是性能事故的成因，故按行拆分。
    struct ReadoutRow {
        TextRender label;
        TextRender value;
        bool       init = false;   // 字号/颜色/静态标签是否已写过
    };
    ReadoutRow m_readout[ReadoutLayout::ROW_COUNT];

    // 读数底部三角形（展开/关闭指示 + 点击目标）；SFML 图形，非文字。
    sf::ConvexShape    m_readoutTri;
    sf::RectangleShape m_readoutUnderline;  // 锁定（常驻展开）时三角形下方的横线
    sf::FloatRect      m_readoutHitRect;    // 命中缓存 = 整个悬浮区（drawReadout 每帧建立）
    bool               m_readoutOpen = true;   // 常驻展开（点击可折叠；默认开 → HUD 一进来就有遥测）

    // ── 右下角损伤列表（每行两个对齐端，位置随行数变 ⇒ 不能用局部对象）──
    TextRender m_dmgName;    // 模块名（左对齐）
    TextRender m_dmgState;   // 状态词（右对齐）
    // ★ 不叠色层：黄(None)/青(Intercepted)两组敌弹框各画一次到此 RT（max 混合），
    //   再整体贴回 —— 同色重叠不叠 alpha。尺寸随窗口，见 drawWorldLayers。
    sf::RenderTexture  m_aimTex;
};
