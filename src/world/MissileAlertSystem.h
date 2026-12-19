#pragma once

class BattleWorld;

// ============================================================
// MissileAlertSystem — 敌方来袭反舰弹的告警 beep 调度
// ============================================================
// 使用玩家火控当前威胁表；同时存在多枚时只按最高 ThreatMark 档位发声，
// 档位越高重复间隔越短、音量越大。不参与模拟与渲染。
class MissileAlertSystem {
public:
    void reset();
    void update(float deltaTime, const BattleWorld& world);

private:
    int   m_level = 0;      // 当前最高 ThreatMark（枚举整数值）
    float m_timer = 0.f;    // 距下一声 beep 的剩余秒数
};
