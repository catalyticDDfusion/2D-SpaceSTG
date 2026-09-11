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
// 挂载键 = 定义里的 id（v7；全局唯一，也是定义文件名主干）。name 只是显示标签，
// 可自由改、允许重复 —— 改 name 不会动 id，因此舰船的 [mount] 引用不会断。
// 旧定义缺 id 时回填文件名主干；同 id 冲突时后者覆盖。
// 解析出的 ShipModule 内的 const char* 指向本表持有的定义文档（进程级存活），
// 因此 resolve() 把定义拷贝进舰船 cfg 后，舰船 cfg 的指针仍然有效。
// ============================================================

// ── 挂载实例数据（舰船文件 [mount] 解析中间态，resolve 后写入 ShipModule）──
struct ModuleMount {
    std::string defId;              // 挂载键（模块定义 id）
    ModuleRole  role = ModuleRole::Hull;  // 由定义查得（[mount.slot] 语义据此分发）

    // 通用实例参数
    float cx = 0.f, cy = 0.f, rotation_deg = 0.f;

    // 射界（Gun / Ciws；hasArc=false → 用定义值）
    bool  hasArc = false;
    float arcStart_deg = 0.f, arcEnd_deg = 0.f;

    // 储罐专属：实例长宽（容量由 TankCapacityKg 推导）
    bool  hasSize = false;
    float hw = 0.f, hh = 0.f;

    // Gun / Ciws：逐槽初始备弹（-1 = 满弹，取定义 capacity）
    std::vector<int> ammo;

    // Magazine：逐槽弹种 + 数量（槽级参数缺省 = 碰炸 / 2）
    struct MSlot {
        std::string missileId;
        int   count = 0;
        float navGain = 2.f;
        FuzeMode fuze = FuzeMode::Contact;
        float proxDist = 200.f;
        float contactStandoff = 10.f;
    };
    std::vector<MSlot> mslots;
};

class ModuleRegistry {
public:
    static ModuleRegistry& instance();

    // 按挂载键（定义 id）取定义（懒加载全部 data/modules/*.txt）；未知 id → nullptr
    static const ShipModule* get(const char* id);

    // 全部定义 id（升序，编辑器列表用）
    static const std::vector<std::string>& ids();

    // 第 idx 个定义的显示名（name 为空时回落 id）。
    // 返回定义文档池内指针 —— 与 get() 同寿命，reload() 后失效。
    static const char* displayName(size_t idx);

    // 强制重新扫描目录（模块库保存后刷新）
    static void reload();

    // 挂载解析：mounts[i] → doc.cfg.modules[i]（定义拷贝 + 实例覆盖）
    // mounts 与 cfg.modules 一一对应（[mount] 每节 push 一个）。失败 → err 描述。
    static bool resolve(ShipConfigIO::ShipDocument& doc,
                        const std::vector<ModuleMount>& mounts,
                        std::string* err);

    // 单个挂载解析（不依赖文档；挂载编辑器换定义 / 新增挂载时用）。
    // 输出的 const char* 指向定义文档或注册表池（进程级存活），可安全存入 cfg。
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
};
