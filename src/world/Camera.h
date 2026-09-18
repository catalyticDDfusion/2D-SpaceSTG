#pragma once
#include <SFML/Graphics/View.hpp>
#include <SFML/System/Vector2.hpp>

// ============================================================
// Camera — 世界视图 + UI 视图的唯一持有者
// ============================================================
// 之前这两个 view、zoom、look-ahead 偏移都散在 PlayingState 里，而"把相机对准
// 玩家"这件事被抄了三份（update 前 / update 后 / render 前）。三份必须永远保持
// 一致 —— 任何一份走偏，表现就是"炮口追不上鼠标"或"高速下画面抖动"。
// 合成一处后，对准规则只有一套。
//
// 时序约定（★ 两个对准方法必须分开，不能合并）：
//   update()  每帧调一次 —— 推进 look-ahead 阻尼偏移，然后对准
//   snapTo()  物理积分后 / 绘制前调 —— 只对准，不再推进偏移
//   ★ 偏移每帧只能推进一次。合并成一个方法就会一帧推进三次阻尼，手感当场变。
// ============================================================

class Camera {
public:
    Camera();

    // 每帧一次：按窗口/鼠标推进 look-ahead 偏移，并把世界视图对准 targetPos
    void update(sf::Vector2f targetPos, float dt,
                sf::Vector2u windowSize, sf::Vector2i mousePixel);

    // 物理积分后 / 绘制前：只对准（吸收本帧位移），不推进偏移
    void snapTo(sf::Vector2f targetPos);

    // 窗口尺寸变化：世界视图尺寸 = 窗口 × zoom，顺带对齐 UI 视图
    void onWindowResized(sf::Vector2u windowSize);

    // 只对齐 UI 视图（UI 坐标 = 窗口像素，不缩放）；每帧绘制 UI 前调用
    void syncUiView(sf::Vector2u windowSize);

    void zoomBy(float factor);          // 滚轮：>1 缩小视野（限幅在实现内）
    void reset(sf::Vector2f targetPos); // 开局：zoom 归 1、偏移清零、中心归位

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
};
