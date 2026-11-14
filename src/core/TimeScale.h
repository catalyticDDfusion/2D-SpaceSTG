#pragma once

// ============================================================
// TimeScale — 全局运行时时间倍率（仅影响模拟，不影响渲染）
// ============================================================

class TimeScale {
public:
    static TimeScale& getInstance() {
        static TimeScale s;
        return s;
    }

    int steps() const { return m_steps; }

    void cycle() {
        m_steps = (m_steps >= kMaxSteps) ? 1 : m_steps * 2;
    }

    void reset() { m_steps = 1; }

private:
    TimeScale() = default;

    static constexpr int kMaxSteps = 8;
    int m_steps = 1;
};
