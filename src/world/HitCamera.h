#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>

class ArmorSystem;
struct BattleWorld;

// ============================================================
// HitCameraSystem — 命中观察摄像头（纯前端状态，不参与物理）
// ============================================================
// 当前目标命中刷新 1s；其他敌舰进入待看队列；到期切队列，队列空则关闭。
class HitCameraSystem {
public:
    static HitCameraSystem& getInstance();

    void update(float dt, const BattleWorld& world);
    void notifyHit(const ArmorSystem* armor);
    void clear();

    const ArmorSystem* target() const { return m_current; }

private:
    HitCameraSystem() = default;

    static constexpr float kLockSeconds = 1.f;   // 用户定的单目标锁定时长

    std::vector<const ArmorSystem*> m_enemyArmors;   // 本帧有效敌舰名册（过滤友军/导弹/残骸）
    std::vector<const ArmorSystem*> m_pending;       // 待看敌舰，去重；出队时重新给满 1s
    const ArmorSystem* m_current = nullptr;
    float m_timeLeft = 0.f;
};
