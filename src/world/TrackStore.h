#pragma once
#include "SensorTrack.h"
#include <list>
#include <vector>

class Missile;

// ============================================================
// TrackStore — 航迹存储器（每舰一个实例）
// ============================================================
// 当前阶段：直接从全局 Missile 列表全量读取（透明战场）。
// 未来阶段：换为 Sensor 子系统增量填充。
// 使用 std::list 存储，频繁增删不使迭代器失效。
// ============================================================

class TrackStore {
public:
    // 从全局导弹列表刷新 — 保留正在接近的敌方导弹
    void refresh(const std::list<Missile>& allMissiles,
                 int selfOwnerType,
                 sf::Vector2f hostPos, sf::Vector2f hostVel);

    // 按 timeToImpact 升序排列（最紧迫的在前）
    std::vector<SensorTrack*> threatsByTTI();

    // 通过 EntityId 查找航迹
    SensorTrack* find(EntityId id);

    // 标记拦截分配
    void markCIWS(EntityId id);
    void markKinetic(EntityId id, int count);

    const std::list<SensorTrack>& allTracks() const { return m_tracks; }
    int size() const { return static_cast<int>(m_tracks.size()); }

private:
    std::list<SensorTrack> m_tracks;
    int m_selfOwnerType = 0;
};
