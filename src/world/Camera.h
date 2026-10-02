#pragma once
#include <SFML/Graphics/View.hpp>
#include <SFML/System/Vector2.hpp>
#include <optional>

// ============================================================
// Camera — 世界视图 + UI 视图 + zoom + look-ahead 偏移的唯一持有者
// ============================================================
// 对准只有一套规则：每 tick 在物理阶段开头对准一次。
// ★ 偏移每 tick 只能推进一次。
// ★ 全 tick 只有一个状态（位姿推进在 tick 末尾，见 PlayingState::updateKinematics），
//   故不需要“物理后再对准 / 绘制前再对准”。
// ============================================================

class Camera {
public:
    Camera();

    // 每帧一次：按窗口/鼠标推进 look-ahead 偏移，并把世界视图对准 targetPos
    void update(sf::Vector2f targetPos, float dt,
                sf::Vector2u windowSize, sf::Vector2i mousePixel);

    // 窗口尺寸变化：世界视图尺寸 = 窗口 × zoom，顺带对齐 UI 视图
    void onWindowResized(sf::Vector2u windowSize);

    // 只对齐 UI 视图（UI 坐标 = 窗口像素，不缩放）；每帧绘制 UI 前调用
    void syncUiView(sf::Vector2u windowSize);

    void zoomBy(float factor);          // 滚轮：>1 缩小视野（限幅在实现内）
    void reset(sf::Vector2f targetPos); // 开局：zoom 归 1、偏移清零、中心归位
    /// CapsLock：运行时切换 look-ahead（屏幕锁定/非锁定）。★ 不读写 GameSettings
    void toggleLookAhead();

    float zoom() const { return m_zoom; }

    sf::View&       worldView()       { return m_worldView; }
    const sf::View& worldView() const { return m_worldView; }
    sf::View&       uiView()          { return m_uiView; }
    const sf::View& uiView()    const { return m_uiView; }

private:
    sf::View     m_worldView;
    sf::View     m_uiView;
    sf::Vector2f m_offset{0.f, 0.f};   // ★ 阻尼后的鼠标 look-ahead 偏移（相对目标，不是绝对中心）
                                       //   只阻尼偏移量：若改成阻尼绝对中心，一阶滞后会产生
                                       //   v·τ 的稳态偏移（方向 = 速度方向）→ 船朝世界速度方向漂。
    float        m_zoom = 1.0f;        // 视野倍率：世界视图尺寸 = 窗口像素 × zoom
    std::optional<bool> m_lookOverride;   // 空 = 跟随设置；有值 = CapsLock 的运行时覆盖
};
