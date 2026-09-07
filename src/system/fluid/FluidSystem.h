#pragma once
#include "Tank.h"
#include <vector>
#include <cstdint>

// ============================================================
// FluidSystem — 全舰流体分配总管
// ============================================================
// 所有子系统通过 FluidSystem 获取/补充流体。
// 不直接操作 Tank。
// ============================================================
class FluidSystem {
public:
    // ---- 储罐注册 ----
    int  addTank(FluidType type, float capacity_kg,
                 int priority = 0, float reserveFraction = 0.1f);
    void setTankAlive(int id, bool alive);
    // 绑定储罐到模块: 模块被摧毁 → 罐停用 (active() 归零)
    void bindTankModule(int id, ArmorSystem* armor, int moduleId);
    int  getTankCount() const { return static_cast<int>(m_tanks.size()); }

    // ---- 抽取（消费者唯一需要关心的接口）----
    // 返回实际抽到的量 (kg)
    float draw(FluidType type, float amount_kg);

    // ---- 补给 ----
    // 返回实际补充的量 (kg)
    float reload(FluidType type, float amount_kg);
    void  reloadAll();  // 所有罐补满

    // ---- 查询 ----
    float getTotal(FluidType type)     const;  // 存活罐总剩余量 (含 reserve; 被毁罐不计——燃料泄空)
    float getAvailable(FluidType type) const;  // 存活罐可用量 (不含 reserve)
    float getCapacity(FluidType type)  const;  // 存活罐总容量 (被毁罐容量消失)
    bool  isLow(FluidType type)        const;  // 所有存活罐都只剩 reserve

    // ---- 直接访问特定罐 (供 HUD / 遥测) ----
    float getTankCurrent(int id)  const;
    float getTankCapacity(int id) const;
    const Tank* getTank(int id)   const;

    // ---- 重置 ----
    void reset();

private:
    std::vector<Tank> m_tanks;

    // 排序谓词: priority 升序, 同 priority 按 fillRatio 降序
    static bool compareForDraw(const Tank& a, const Tank& b) {
        if (a.priority != b.priority)
            return a.priority < b.priority;
        return a.fillRatio() > b.fillRatio();
    }

    // 补给排序: priority 降序, 空罐优先
    static bool compareForReload(const Tank& a, const Tank& b) {
        if (a.priority != b.priority)
            return a.priority > b.priority;
        return a.fillRatio() < b.fillRatio();
    }
};
