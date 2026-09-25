#pragma once
#include "SensorTrack.h"
#include <list>
#include <vector>

class Missile;
class Body;

// ============================================================
// TrackStore — 航迹存储器（每舰一个实例）
// ============================================================
// 以 Missile* 为 key 增量维护：每帧清理死亡导弹 + 更新存量 + 追加新威胁。
// 威胁判定：sinTheta < phi（theta ≈ relPos 与 relVel 夹角）。
// ============================================================

class TrackStore {
public:
    // 增量刷新：清理死亡 → 更新存量 → 追加新威胁
    void refresh(const std::list<Missile>& allMissiles,
                 int selfOwnerType,
                 sf::Vector2f hostPos, sf::Vector2f hostVel,
                 float phi);

    // 按 timeToClosest 升序排列（最紧迫的在前）
    // ★ 返回成员复用缓冲的 const 引用：避免每舰每帧堆分配
    const std::vector<SensorTrack*>& threatsByTTI();

    // 只读遍历（渲染侧 FireControl::trackFor 用）。
    // ★ 与 threatsByTTI 的区别：不排序、不碰复用缓冲、不做任何写入 ——
    //   后者非 const（要清并重填 m_threatBuf），不能给渲染用。
    const std::list<SensorTrack>& tracks() const { return m_tracks; }

    // 移除指定航迹（导弹死亡时由 FireControl 调用）
    void removeDead();

private:
    std::list<SensorTrack> m_tracks;
    int m_selfOwnerType = 0;
    std::vector<SensorTrack*> m_threatBuf;  // 复用输出缓冲
};
