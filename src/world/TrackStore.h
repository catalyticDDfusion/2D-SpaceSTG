#pragma once
#include "SensorTrack.h"
#include <SFML/System/Vector2.hpp>
#include <list>
#include <unordered_set>
#include <vector>

class Missile;
class Body;

// ============================================================
// TrackStore — 航迹存储器（每舰一个实例）
// ============================================================

class TrackStore {
public:
    void refresh(const std::list<Missile>& allMissiles,
                 int selfOwnerType,
                 sf::Vector2f hostPos, sf::Vector2f hostVel,
                 float phi, float dt);

    // 按 timeToClosest 升序排列（最紧迫的在前）
    // ★ 返回成员复用缓冲的 const 引用：避免每舰每帧堆分配
    const std::vector<SensorTrack*>& threatsByTTI();

    // 只读遍历（渲染侧 FireControl::trackFor 用）。
    const std::list<SensorTrack>& tracks() const { return m_tracks; }

    void removeDead();

private:
    std::list<SensorTrack> m_tracks;
    std::vector<SensorTrack*> m_threatBuf;  // 复用输出缓冲
    // 本帧已在册的弹指针集合（refresh 内重建）：新增判定 O(1)，替代逐弹扫航迹表。
    std::unordered_set<const Missile*> m_tracked;
};
