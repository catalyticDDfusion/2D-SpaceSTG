#pragma once

// ============================================================
// TimeScale — 全局运行时时间倍率（仅影响模拟，不影响渲染）
// ============================================================
// 用途：游戏内时间加速（快进）。实现方式 = Game::run 每帧跑 N 次子步
// （每次仍用【真实帧 dt】，故物理稳定；渲染仍每帧一次）。
// 单例，模式同 ScreenFlash / MusicPlayer：运行时状态，不存盘。
//
// 倍率序列：1 → 2 → 4 → 8 → 1（cycle()）。
// ============================================================

class TimeScale {
public:
    static TimeScale& getInstance() {
        static TimeScale s;
        return s;
    }

    // 本帧模拟子步数（= 倍率）。1 = 正常速度。
    int steps() const { return m_steps; }

    // 依次 1→2→4→8→1
    void cycle() {
        m_steps = (m_steps >= kMaxSteps) ? 1 : m_steps * 2;
    }

    void reset() { m_steps = 1; }

private:
    TimeScale() = default;

    static constexpr int kMaxSteps = 8;
    int m_steps = 1;
};
