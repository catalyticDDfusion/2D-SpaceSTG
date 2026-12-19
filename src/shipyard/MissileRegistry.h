#pragma once
#include "../contract/MissileAmmoType.h"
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
    static const MissileAmmoType* get(const char* id);

    static int ensureLoaded();

    static const std::vector<std::string>& ids();
    static void reload();

private:
    static MissileRegistry& instance();
    MissileRegistry() = default;

    const char* intern(const std::string& s);

    std::unordered_map<std::string, MissileAmmoType> m_byId;
    std::deque<std::string> m_strings;      // 承载 name/id 的 const char*
    std::vector<std::string> m_idOrder;
    std::vector<std::vector<std::string>> m_retiredOrders;  // 旧顺序表保活：候选列表存有 c_str()
    bool m_loaded = false;
};
