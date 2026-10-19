#pragma once
#include "LevelDef.h"
#include "LevelResult.h"
#include "LevelDirector.h"
#include "../contract/TelemetrySnapshot.h"

// ============================================================
// LevelSession — 一局的生命周期（用时 / 余韵 / 定格 / 结算数据）
// ============================================================
// 与 LevelDirector 的分工：
//   LevelDirector  只回答"关卡条件判成没判成"（两条轨 + 锁存）
//   LevelSession   管"这一局本身"：跑了多久、结束了没、还要演多久、定格没、
//                  结算数字是多少。内含一个 Director，对外不再暴露它。
//
// ★ 本类不认识任何实体，也不认识窗口：
//   结算采样要读舰船装甲（PlayingState 才有），面板要窗口尺寸 ——
//   两者都由调用方按 tick() 的返回值去做，本类只负责"什么时候该做"。
//
// 一局的时间轴：
//   推进中 ──(条件达成 或 玩家阵亡)──> 已结束 ──(余韵 kEndFreezeDelay_s)──> 定格
//                                         ↑ 结算在此刻采样，之后冻结          ↑ 面板在此刻弹出
// ============================================================

namespace Levels {

class LevelSession {
public:
    void begin(const LevelDef& level);

    // 每帧推进一次。返回值 = 本帧该做的事（一局内各只出现一次）。
    struct Tick {
        bool justFinished = false;  // 本帧刚判定结束 → 调用方此刻采样结算数据
        bool justFroze    = false;  // 余韵走完 → 调用方此刻弹出结算面板
    };
    Tick tick(float dt, const TelemetrySnapshot& snap, bool playerDown);

    void finish(int levelId, const SideStats& player, const SideStats& enemy);

    bool  frozen()     const { return m_frozen; }        // 已定格：世界停摆，只走 render
    bool  playerLost() const { return m_playerLost; }    // 阵亡即败，与关卡条件无关
    const LevelResult& result() const { return m_result; }

    const Condition* currentStep() const { return m_director.currentStep(); }

private:
    LevelDirector m_director;
    LevelResult   m_result;

    float m_elapsed_s    = 0.f;   // 模拟时间累计（暂停期间本类不被 tick → 不计）
    float m_endDelay_s   = 0.f;   // 距定格的剩余秒数，>0 表示还在余韵里
    bool  m_frozen       = false; // 已定格：世界不再推进
    bool  m_endTriggered = false; // 结束已触发（防重复采数 / 重起倒计时）
    bool  m_playerLost   = false; // 触发时玩家已阵亡 → 任务失败（互毁也算败）
};

}  // namespace Levels
