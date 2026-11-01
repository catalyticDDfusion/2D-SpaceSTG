#pragma once
#include "ShipConfig.h"
#include "ShipConfigIO.h"
#include <deque>
#include <string>
#include <unordered_map>
#include <vector>

// ============================================================
// ModuleRegistry — 模块定义表（data/modules/*.txt）
// ============================================================
// 数据模型分两层：
//   * 模块定义（本表）—— 固有属性：几何/材质/角色/冷却/炮管/弹种表/候选弹种…
//   * 挂载实例（舰船文件 [mount]）—— 只有 位置/朝向/射界/初始备弹/长宽/弹种+数量
// 定义文件格式 = 单个 [module] 块（ShipConfig 文本格式子集，见 ModuleDefIO）。
// 挂载键 = 定义里的 id（全局唯一，也是定义文件名主干）。name 只是显示标签，
// 可自由改、允许重复 —— 改 name 不会动 id，因此舰船的 [mount] 引用不会断。
// 缺 id 的定义回填文件名主干；同 id 冲突时后者覆盖。
// 解析出的 ShipModule 内的 const char* 指向本表持有的定义文档（进程级存活），
// 因此 resolve() 把定义拷贝进舰船 cfg 后，舰船 cfg 的指针仍然有效。
// ============================================================

// ── 挂载实例数据（舰船文件 [mount] 解析中间态，resolve 后写入 ShipModule）──
struct ModuleMount {
    std::string defId;              // 挂载键（模块定义 id）
    ModuleRole  role = ModuleRole::Hull;  // 由定义查得（[mount.slot] 语义据此分发）

    // 通用实例参数（cx,cy = 模块底部中心/安装锚点）
    float cx = 0.f, cy = 0.f, rotation_deg = 0.f;
    bool  mirror = false;           // 对称：构建时额外生成 x=0 镜像实例

    // 射界（Gun / Ciws；hasArc=false → 用定义值）
    bool  hasArc = false;
    float arcStart_deg = 0.f, arcEnd_deg = 0.f;

    // 储罐专属：实例长宽（容量由 TankCapacityKg 推导）+ 并排个数
    //   长宽是【单个罐】的；rack>1 ⇒ 这一个 [mount] 展开成 rack 个独立罐（整排中心 = cx,cy）
    bool  hasSize = false;
    float hw = 0.f, hh = 0.f;
    int   rack = 1;

    // Gun / Ciws：逐槽初始备弹（-1 = 满弹，取定义 capacity）
    std::vector<int> ammo;

    // Magazine：逐槽弹种 + 数量
    struct MSlot {
        std::string missileId;
        int   count = 0;
    };
    std::vector<MSlot> mslots;
};

class ModuleRegistry {
public:
    static ModuleRegistry& instance();

    static const ShipModule* get(const char* id);

    static const std::vector<std::string>& ids();

    static const char* displayName(size_t idx);

    static void reload();

    static bool resolve(ShipConfigIO::ShipDocument& doc,
                        const std::vector<ModuleMount>& mounts,
                        std::string* err);

    static bool resolveOne(ShipModule& out, const ModuleMount& mt, std::string* err);

private:
    // 定义项：ShipModule 的 const char* 指向同项内 doc.strings（deque 地址稳定；
    // unordered_map 为节点容器，元素地址在 rehash 后仍然稳定）
    struct Def {
        ShipModule module;
        ShipConfigIO::ShipDocument doc;
    };

    int  ensureLoaded();

    bool m_loaded = false;
    std::unordered_map<std::string, Def> m_byId;
    std::vector<std::string> m_order;

    // reload 时保留旧定义：已 resolve 的 ShipModule 里存的是指向 Def::doc.strings 的
    // const char*，直接销毁会让编辑器里的已加载舰船文档悬空。
    std::vector<std::unordered_map<std::string, Def>> m_retired;
    std::vector<std::vector<std::string>> m_retiredOrders;
};
