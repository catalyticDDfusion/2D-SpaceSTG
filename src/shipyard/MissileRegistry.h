#pragma once
#include "../system/weapon/MissileAmmoType.h"
#include <string>
#include <unordered_map>
#include <deque>
#include <vector>

// ============================================================
// MissileRegistry — 全局导弹类型表（data/missiles/*.txt）
// ============================================================
// 导弹类型定义独立于舰船文件：每型弹有全局唯一 id，被任意弹架引用复用。
// 注册表懒加载（首次 get 触发），进程级存活（strings 池承载 const char*）。
// ============================================================

class MissileRegistry {
public:
    // 按 id 取弹种定义（懒加载全部 data/missiles/*.txt）；未知名返回 nullptr。
    static const MissileAmmoType* get(const char* id);

    // 强制（重新）加载全部文件；返回加载到的弹种数。getIdSet 见下。
    static int ensureLoaded();

    // 调试/编辑器：已注册 id 清单
    static const std::vector<std::string>& ids();

private:
    static MissileRegistry& instance();
    MissileRegistry() = default;

    // 驻留字符串到池 → 稳定 const char*
    const char* intern(const std::string& s);

    std::unordered_map<std::string, MissileAmmoType> m_byId;
    std::deque<std::string> m_strings;      // 承载 name/id 的 const char*
    std::vector<std::string> m_idOrder;
    bool m_loaded = false;
};
