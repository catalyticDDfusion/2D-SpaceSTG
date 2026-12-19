#include "ConditionEval.h"
#include <cmath>

namespace Levels {

namespace {

// 在反馈通道里找一条 {actionId, result}。
// lastFeedbacks 每帧被 PlayingState 整个覆盖 → 只表示"本帧发生过"；
// 要不要记成"曾经发生过"由调用方（LevelDirector）决定。
bool hasFeedback(const TelemetrySnapshot& snap, const char* actionId, const char* result) {
    for (const TelemetrySnapshot::Feedback& f : snap.lastFeedbacks) {
        if (f.actionId == actionId && f.result == result) return true;
    }
    return false;
}

// 点是否落在以 center 为中心、size 为长宽的矩形内（size = 全宽/全高）。
bool inRect(sf::Vector2f pos, sf::Vector2f center, sf::Vector2f size) {
    const float halfW = size.x * 0.5f;
    const float halfH = size.y * 0.5f;
    return std::abs(pos.x - center.x) <= halfW
        && std::abs(pos.y - center.y) <= halfH;
}

}  // namespace

bool evalCondition(const Condition& c, const TelemetrySnapshot& snap) {
    switch (c.type) {
        case CondType::FireGun:       return hasFeedback(snap, "GUN",     "FIRED");
        case CondType::LaunchMissile: return hasFeedback(snap, "MISSILE", "LAUNCHED");

        case CondType::ReactorStart:
            return snap.reactorPressure_MPa >= kReactorStartPressure_MPa;

        case CondType::Annihilate:
            // ★ 注意：空场关（无敌人）aliveEnemies 恒为 0，此条件恒真。
            //   无敌人的关卡不要把它放进 endConds（否则一进关就结束）。
            return snap.aliveEnemies == 0;

        case CondType::MoveTo:
            return inRect(snap.position, c.point, c.size);

        case CondType::OutOfArea:
            return !inRect(snap.position, c.point, c.size);

        case CondType::LockTarget:
            return snap.hasLockTarget;

        case CondType::HoldTab:
            return snap.remoteScopeActive;

        case CondType::AssistAim:
            return snap.aimAssistActive;

        case CondType::CycleWeapon:
            return snap.weaponSwitched;
    }
    return false;
}

}  // namespace Levels
