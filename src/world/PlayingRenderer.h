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
#include "../ui/CrosshairReadout.h"  // 准心左下角快捷武器读数
#include "../ui/layout/DefaultLayout.h"   // ReadoutLayout（右侧遥测读数的行数 / 标签 / 配色）
#include "../levels/LevelDef.h"           // Levels::Condition（关卡目标字的排版缓存）
#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/ConvexShape.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <SFML/System/Clock.hpp>
#include <SFML/System/Vector2.hpp>
#include <cmath>
#include <cstdint>
#include <vector>

class Camera;
class HitFlashSystem;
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
    HitFlashSystem&         hitFlashes;
    bool                    remoteScopeActive = false;
    sf::Vector2f            remoteScopeAimPixel{};   // 遥感瞄准的等效主窗像素
};

// ============================================================
// PlayingRenderer — 战斗场景的全部绘制
// ============================================================
// 世界层（ShipBody → ParticleGlow）与覆盖层（HUD → 关卡表现 → 准星 → 白屏）。
//
// ★ 自带状态（瞄准框 / 准星 / 白幕矩形）只有绘制会碰，故归它私有。

class PlayingRenderer {
public:
    // 绘制整帧：世界层（相机 view）→ 切 UI 视图 → 覆盖层（窗口像素）。
    // ★ 世界视图的“对准”不在这里做 —— 它在物理阶段开头由 Camera::update 完成；
    //   全 tick 只有一个状态，故绘制只需 setView。
    // ★ F2 关 UI（showUi=false）：覆盖层整块不画，只留帧率 —— 对比 UI 绘制开销用同一个读数。
    void draw(sf::RenderWindow& window, Camera& camera,
              BattleWorld& world,
              const Levels::LevelSession& level,
              const RenderSystems& fx, bool showUi = true);

    Body* hitTest(sf::Vector2i screenPos) { return m_enemyAimBox.hitTest(screenPos); }
    bool toggleReadout(sf::Vector2i screenPos);

    static constexpr float kRemoteScopeBaseMagnification = 15.f;   // zoom=1 时的遥感倍率
    // 非线性倍率：主视野拉远 4× → 遥感世界视野只拉远 2×，倍率按 √zoom 增长。
    static float remoteScopeMagnification(float cameraZoom) {
        return kRemoteScopeBaseMagnification * std::sqrt(cameraZoom);
    }
    static float remoteScopeMouseGain(float cameraZoom) {          // 遥感相对鼠标灵敏度
        return 4.f / remoteScopeMagnification(cameraZoom);
    }
    // 遥感画面是填满小地图方框的正方形：边长按主视图宽度 ÷ 倍率取，不再按窗口宽高比拉长。
    static sf::Vector2f remoteScopeWorldSize(const sf::Vector2f& mainViewSize, float cameraZoom) {
        const float side = mainViewSize.x / remoteScopeMagnification(cameraZoom);
        return {side, side};
    }

    bool capturesMinimap(const sf::Vector2i& pixel) const;
    int minimapHitTest(const sf::Vector2i& pixel) const;

    bool minimapClick(const sf::Vector2i& pixel);

    // 诊断：世界层各段（本体 / 分组框 / 拖尾+屏外标记 / 尾焰 / 子弹泛光 / 命中闪光）与覆盖层各段耗时 (ms)
    static constexpr int kOverlayParts = 6;
    static constexpr int kWorldParts   = 6;
    const float* overlayMs() const { return m_overlayMs; }
    const float* worldMs()   const { return m_worldMs; }

private:
    float m_overlayMs[kOverlayParts] = {};
    float m_worldMs[kWorldParts]     = {};
    sf::VertexArray m_missileBodyVerts{sf::PrimitiveType::Triangles};  // 导弹本体批次（复用，避免每帧分配）
    void drawWorldLayers(sf::RenderWindow& window, Camera& camera,
                         BattleWorld& world,
                         const Levels::LevelSession& level,
                         const RenderSystems& fx);
    void drawOverlay(sf::RenderWindow& window, Camera& camera,
                     BattleWorld& world,
                     const Levels::LevelSession& level,
                     const RenderSystems& fx);
    // 右上角方形小地图：我方恒在中心，按相对位置/相对速度标记舰船与导弹。
    // ★ cameraZoom：小地图量程与主视图缩放同步（滚轮缩放是全局的）。
    void drawMinimap(sf::RenderWindow& window, const BattleWorld& world, float cameraZoom);
    // 小地图左侧的命中观察摄像头（有锁定目标时绘制；独立第二镜头，不影响主视图）。
    void drawHitCamera(sf::RenderWindow& window, const BattleWorld& world,
                       const RenderSystems& fx);
    // 按住 Tab 时，用右上角小地图的方形卡片显示跟随鼠标的遥感画面。
    void drawRemoteScope(sf::RenderWindow& window, const Camera& camera,
                         const BattleWorld& world, const RenderSystems& fx);
    // 观察窗固定 OSD（取景括号、中心十字、距离与比例尺）：命中镜头和遥感共用。
    void drawViewfinderOsd(sf::RenderWindow& window, const sf::FloatRect& feed,
                           float viewExtent, const sf::Vector2f& measuredCenter,
                           const BattleWorld& world);
    void drawViewfinderScene(sf::RenderTarget& target, const BattleWorld& world,
                             const RenderSystems& fx, const sf::FloatRect& visible);
    float        minimapRadius() const;                            // 当前显示半边长
    sf::Vector2f minimapCenter(const sf::Vector2f& winSize) const; // 当前中心（右上角，放大时向左下扩）
    // 右上角 TELEMETRY 卡片（贴在小地图下方）：本舰加速度/引擎功率 + 锁定目标的运动学（连线正交分解）。
    // ★ 点标题行折叠/展开；卡片宽度与小地图卡片一致。
    void drawReadout(sf::RenderWindow& window, const BattleWorld& world,
                     const TelemetrySnapshot& snap);
    // 右下角 HULL 卡片：换 ShipRenderStyle::DamageSchematic 重画玩家舰船。
    // ★ 损坏模块卡片在左侧、底边与 HULL 卡片对齐；没有损坏模块就不出现。
    // ★ 画完会留下【预览视图】——调用方随后自行还原 uiView。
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
    std::vector<MissileGroup> m_missileGroups;   // 反舰弹分组（只用于组框；敌拦截弹不入组）
    float m_lastGroupZoom = -1.f;   // 上次分组时的 zoom：拉远(zoom 变大) → 清空重建

    enemyAimBox        m_enemyAimBox;
    enemyMissileAimBox m_enemyMissileAimBox;
    missileGroupBox    m_missileGroupBox;   // ★ 分组：组框（中性色矩形 + 组中心箭头）
    sf::VertexArray m_missileTrails{sf::PrimitiveType::Lines};  // 我方导弹拖尾批次（1px，一次 draw）
    playerBox          m_playerBox;
    debrisBox          m_debrisBox;          // 残骸(敌舰死后中立目标)
    levelTargetBox     m_levelTargetBox;     // 关卡目标空域(∟ 角标矩形 + ↓ 箭头)
    MouseCrosshair     m_mouseCrosshair;
    sf::RectangleShape m_flashRect;          // 核爆白屏：全屏白幕

    // 右下角损伤预览：装甲/模块较上一帧出现新损失才重新计时。
    sf::Clock          m_damagePreviewClock;
    sf::Clock          m_damageTimelineClock;  // 全程不重置：记录每块甲片最近一次受损时刻
    bool               m_damagePreviewActive = false;
    bool               m_damagePreviewHovered = false;
    bool               m_damageBaselineReady = false;
    std::vector<float> m_plateDamagePrev;     // 按装甲板下标的累计损伤采样
    std::vector<float> m_plateFlashStart;      // 按装甲板下标的闪烁起始时刻（秒）
    int                m_moduleDamagePrev = 0; // 模块健康退化累计

    sf::RectangleShape m_minimapSquare;    // 方形底（只填底色；外框由网格线画）
    sf::RectangleShape m_minimapGridLine;  // 网格线（同一条复用：横/竖重设尺寸）
    sf::RectangleShape m_minimapCross;     // 中心十字（同一条复用：水平原样、垂直转 90°）
    TextRender         m_minimapScaleText; // 比例尺数值（只标第一条网格线）
    sf::ConvexShape    m_minimapDiamond;   // 实心菱形：只画"自己"（在导弹批次之上）
    // 小地图标记批次（每帧重建，顶点色）：速度线段 / 菱形 / 导弹三角，各一次 draw。
    // ★ 枚数上千时"逐枚一个 Shape + draw"是渲染瓶颈，这里全部合批提交。
    sf::VertexArray    m_mmVelLines{sf::PrimitiveType::Triangles};
    sf::VertexArray    m_mmDiamonds{sf::PrimitiveType::Triangles};
    sf::VertexArray    m_mmMissiles{sf::PrimitiveType::Triangles};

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
    TextRender m_minimapTitle;            // 卡片标题（NAV）
    sf::RenderTexture m_hitCamRT;         // 观察镜头离屏画面，复用
    sf::RenderTexture m_remoteScopeRT;    // 遥感瞄准镜离屏画面（方形）
    BloomRenderer m_hitCamBloom;          // 观察镜头独立曳光批次（不消费主视图的 bloom）
    TextRender m_hitCamTitle;             // 卡片标题（HIT CAM）
    TextRender m_hitCamScaleText;         // 观察镜头动态比例尺文字
    TextRender m_hitCamDistanceText;      // 观察镜头画面中心到玩家的距离
    std::uint32_t m_hitCamFxFrame = 0;    // 强光花屏/抖动的逐帧随机序列

    // ── TELEMETRY 卡片的读数（每行一对 TextRender）──
    struct ReadoutRow {
        TextRender label;
        TextRender value;
        bool       init = false;   // 字号/颜色/静态标签是否已写过
    };
    ReadoutRow m_readout[ReadoutLayout::ROW_COUNT];
    TextRender m_readoutTitle;            // 卡片标题（TELEMETRY）

    CrosshairReadout m_crosshairReadout;   // 准心左下角：主炮/反舰/拦截 快捷读数

    // 读数标题行的折叠指示（三角形）；高度区就是点击命中区。
    sf::ConvexShape    m_readoutTri;
    sf::FloatRect      m_readoutHitRect;    // 命中缓存 = 标题行（drawReadout 每帧建立）
    bool               m_readoutOpen = true;   // 点击标题行折叠；默认展开

    // 损坏模块列表：模块名每行各一个对象（同一个模块每帧内容不变 ⇒ 命中内容缓存）；
    // "损坏"是常量，共用一个对象即可。★ 旧写法两个对象轮流画所有行，缓存 100% 失效。
    std::vector<TextRender> m_dmgNames;
    TextRender m_dmgState;   // 状态词（右对齐）
    TextRender m_hullTitle;  // 损伤图卡片标题（HULL）
    TextRender m_dmgTitle;   // 损坏列表卡片标题（DAMAGE）

    // ── 关卡教学提示（无框、底部居中、紧贴 PROPULSION 卡片上方）──
    // ★ 文字 / 字号 / 字距 / 颜色都是常量：只在【步骤变了 / 窗口尺寸变了】时排一次版，
    //   之后每帧只绘制；getLocalBounds 会强制重排整段文字，放在变化分支里避免每帧重排。
    const Levels::Condition* m_stepShown = nullptr;   // 已排版的步骤（nullptr = 还没排）
    float                    m_stepCx    = -1.f;      // 已排版的中心 x（-1 = 未排）
    float                    m_stepWinH  = -1.f;      // 已排版的窗口高（底部锚定需要）
};
