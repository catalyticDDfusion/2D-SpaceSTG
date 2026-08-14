#pragma once
#include "ShipConfig.h"
#include <string>
#include <deque>

// ============================================================
// ShipConfigIO — 舰船配置的文本读写 (data/ships/*.txt)
// ============================================================
// ShipConfig 是纯数据 → 序列化只是加一层文本边界，物理算法零改动。
// 格式：分节文本（见 ShipConfigIO.cpp 顶部注释）。
// 枚举 / 材料按名字存储，加载时查表映射回值 / 指针。
// 设计决策：
//   - txt 是舰船配置唯一数据源（PrefabShips 已清空）。
//   - save() 输出确定性：写出的文件 100% 能读回（往返零丢失）。
//   - 字符串字段（const char*）由 ShipDocument.strings 承载生命周期，
//     cfg 使用期间 doc 必须保持存活。
// ============================================================

namespace ShipConfigIO {

    // ── 从文件加载的舰船文档 ──
    // cfg 内所有 const char* 字段指向 strings 中的存储；
    // strings 用 deque 保证元素地址稳定（push 不失效 c_str()）。
    struct ShipDocument {
        ShipConfig cfg;
        std::deque<std::string> strings;
    };

    // 保存 cfg → path（确定性输出）。失败返回 false 并写 err。
    bool save(const ShipConfig& cfg, const std::string& path, std::string* err = nullptr);

    // 从 path 加载 → out（先填默认值再覆盖；未知字段/枚举报错带行号）。
    bool load(ShipDocument& out, const std::string& path, std::string* err = nullptr);

    // 按 prefabId 在候选目录中查找 "<id>.txt"，找不到返回空串。
    std::string findShipFile(const char* prefabId);
    // 返回第一个存在的舰船目录（编辑器用；与 findShipFile 同搜索序）
    std::string findShipDir();

    // 材料名 → 指针（未知名返回 nullptr）。
    const Material* materialByName(const char* name);

    // 导出器：重建两艘标准舰（种子/回归用）并写入 <dir>/<prefabId>.txt。
    // 非运行时路径——仅用于生成初始 txt 或工厂重置。
    bool exportPrefabs(const std::string& dir, std::string* err = nullptr);

    // ════════════════════════════════════════════════════════════
    // 编辑器扩展：枚举/材料选项表 + 字符串驻留 + 深拷贝
    // ════════════════════════════════════════════════════════════

    // 枚举选项表：name ↔ enum 值（下拉菜单用）。
    using OptionList = std::vector<std::pair<std::string, int>>;

    OptionList baseClassOptions();    // Body/Rocket
    OptionList moduleRoleOptions();   // Hull/Gun/...
    OptionList moduleShapeOptions();  // Rect/Trap
    OptionList moduleTypeOptions();   // Structure/Attack/...
    OptionList engineTypeOptions();   // None/Fusion/Chemical
    OptionList warheadKindOptions();  // Kinetic/Nuclear
    OptionList fuzeOptions();         // Proximity/Contact
    OptionList fluidOptions();        // Deut/H2O
    OptionList missionOptions();      // AntiShip/Interceptor

    // 材料名列表（Steel/Tungsten/Aluminum/Titanium）。
    std::vector<std::string> materialOptions();

    // 字符串驻留：把 s 加入 doc 的字符串池，返回稳定指针。
    // 编辑器写入任何 const char* 字段都必须经此（否则 cfg 悬空）。
    const char* intern(ShipDocument& doc, const std::string& s);

    // 深拷贝：重新序列化+解析一份 ShipConfig，全部字符串重驻留到新 doc。
    // 用于"从标准舰克隆"等需要独立于源 doc 的场景。
    ShipDocument cloneShip(const ShipConfig& cfg);

}  // namespace ShipConfigIO
