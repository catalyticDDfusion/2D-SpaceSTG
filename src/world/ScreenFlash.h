#pragma once
#include <SFML/Graphics.hpp>
#include <cstdint>

// ============================================================
// ScreenFlash — 核爆白屏（全屏致盲）
// ============================================================
// 单例（与 SoundEffectPlayer / MusicPlayer 同一套做法）：引爆点在
// NuclearWarhead::detonate，那里拿不到相机/玩家，所以用「注册观察点 + 触发」两段式：
//   · PlayingState 每帧 setObserver(玩家位置)（initWorld 也先设一次）
//   · 核弹引爆处 trigger(nukePos) —— 用【引爆瞬间】的观察点距离算峰值
//
// 峰值 = 一次反比 falloff（夹到 [0,255]）：
//     alpha_peak(d) = clamp(128 × 1000m / d, 0, 255)
//   ⇒ d = 1 km → 128；d → 0 → 255（夹断）；d = 2 km → 64。
//   只与距离有关，不含当量与视线遮挡（要加另说）。
//
// 时间包络：即时到峰，kFlashSeconds(0.5s) 内 (1 − u)² 平滑归零。
//
// ★ 时间轴走【墙上时钟】而非帧 dt：暂停 / 结算定格 / 掉帧时白幕都能正常散尽，
//   因此 alpha() 可以在任意状态直接调用，不需要 update()。
// ============================================================
class ScreenFlash {
public:
    static ScreenFlash& getInstance();

    // 观察点 = 承受闪光的那个点（本作 = 玩家舰船位置）。每帧设一次即可。
    void setObserver(sf::Vector2f p) { m_observer = p; }

    // 核弹引爆：位置用于算距离峰值；连续爆炸取更亮者并重新计时。
    void trigger(sf::Vector2f nukePos);

    // 当前应叠加的白幕 alpha（0 = 不画）。
    float alpha() const;

private:
    ScreenFlash() = default;

    sf::Vector2f m_observer{0.f, 0.f};
    float        m_peak = 0.f;   // 本次白幕的峰值 alpha
    std::int64_t m_t0Us = 0;     // 触发时刻（微秒，单调时钟）
    sf::Clock    m_clock;
};
