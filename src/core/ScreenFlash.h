#pragma once
#include <SFML/Graphics.hpp>
#include <cstdint>

// ============================================================
// ScreenFlash — 核爆白屏（全屏致盲）
// ============================================================
// 峰值 = 参考 alpha × 亮度倍率 × 距离反比 × 当量平方根，夹到 [0,255]：
//     alpha_peak(d,Y) = clamp(128 × 5 × 1000m / d × √(Y / Y_10kt), 0, 255)
//
// 时间包络：即时到峰，先保持一段峰值模拟过曝留存，再在 kFlashSeconds(0.4s) 内 (1 − u)² 归零。
//
// ★ 时间轴走【墙上时钟】而非帧 dt：暂停 / 结算定格 / 掉帧时白幕都能正常散尽，
//   因此 alpha() 可以在任意状态直接调用，不需要 update()。
// ============================================================
class ScreenFlash {
public:
    static ScreenFlash& getInstance();

    void setObserver(sf::Vector2f p) { m_observer = p; }

    void trigger(sf::Vector2f nukePos, float yield_J);

    float alpha() const;

private:
    ScreenFlash() = default;

    sf::Vector2f m_observer{0.f, 0.f};
    float        m_peak = 0.f;   // 本次白幕的峰值 alpha
    std::int64_t m_t0Us = 0;     // 触发时刻（微秒，单调时钟）
    sf::Clock    m_clock;
};
