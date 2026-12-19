#pragma once
#include "Material.h"   // Material, Materials
#include <cstring>      // std::strcmp（按名字查表）

// ============================================================
// WarheadDef — 弹头的全部数据（硬编码表项 = 运行时唯一真源）
// ============================================================
//   ★ 不变量：detonateWarhead() 不得读任何引信字段。
// ============================================================
struct WarheadDef {
    // ★ 数值只在下面的表里写；本结构一律零/空占位（防止被误读成"默认弹头"）。
    const char* name = nullptr;          // 引用键（文本里写这个名字；唯一、非空）

    enum class Kind { Kinetic, Nuclear, Fragmentation };
    Kind kind = Kind::Kinetic;           // 零占位 = 首枚举项

    float burstHeight_m = 0.f;

    // ── 弹头质量 (kg)：三种弹头共用一个数 —— 导弹干质量记账取它（见 Missile 构造），
    //    各弹头再按需反推：核 → 等离子体质量即本值（喂 ProcessNuke 冲量）；
    //    破片 → 单片质量 = 本值 / 片数。
    const Material* material = nullptr;   // 动能弹柱 / 破片片材
    float mass_kg = 0.f;

    float yield_J = 0.f;

    // ── Fragmentation：片数 + 均速/速度σ/扩散角σ
    //    （片重由 mass_kg/片数 反推；弹体自身质量/几何不参与）──
    int   fragmentCount           = 0;
    float fragmentSpeed_mps       = 0.f;
    float fragmentSpeedSigma_mps  = 0.f;
    float fragmentSpreadSigma_deg = 0.f;

    // 能否挂到【炮弹】弹种上（弹种下拉的候选）：动能弹头是导弹拦截弹专用（炮弹自己就会穿甲，
    // 再蜕皮成铁柱没意义）→ false。
    bool usableOnShell = true;
};

// ============================================================
// Warheads — 硬编码弹头表
// ============================================================
// ★ 名字 = 文本引用键，改名字等于改引用（弹种 txt 里写的就是它）。
namespace Warheads {

// 动能弹头（导弹 动能弹 / KEIV）：弹体蜕皮成等宽铁柱
inline const WarheadDef KINETIC_5KG = {
    .name = "5kg动能", .kind = WarheadDef::Kind::Kinetic,
    .burstHeight_m = 0.f,
    .material = &Materials::STEEL, .mass_kg = 5.f,
    .usableOnShell = false,
};

// 核弹头（导弹 核反舰弹 / NASV / 炮弹）：音效 + 白屏 + 面积杀伤
// ★ mass_kg = 弹头质量，同时充当等离子体质量（ProcessNuke 冲量 I=√(2Eηm)）。
inline const WarheadDef NUKE_0_5KT = {
    .name = "0.5kt核", .kind = WarheadDef::Kind::Nuclear,
    .burstHeight_m = 0.f,
    .mass_kg = 100.f, .yield_J = 2.092e12f,   // 0.5 kt TNT
};

inline const WarheadDef NUKE_10KT = {
    .name = "10kt核", .kind = WarheadDef::Kind::Nuclear,
    .burstHeight_m = 0.f,
    .mass_kg = 100.f, .yield_J = 4.184e13f,
};

inline const WarheadDef NUKE_100KT = {
    .name = "100kt核", .kind = WarheadDef::Kind::Nuclear,
    .burstHeight_m = 0.f,
    .mass_kg = 100.f, .yield_J = 4.184e14f,
};

// 轻破片弹头（炮弹）：撒 N 枚等宽高圆柱片
inline const WarheadDef FRAG_TUNGSTEN = {
    .name = "0.12kg*60破片", .kind = WarheadDef::Kind::Fragmentation,
    .burstHeight_m = 100.f,
    .material = &Materials::TUNGSTEN,
    .mass_kg = 0.12f,   // 总片重（单片 = 0.12 / 60 = 2 g）
    .fragmentCount = 60, .fragmentSpeed_mps = 1500.f,
    .fragmentSpeedSigma_mps = 250.f, .fragmentSpreadSigma_deg = 8.f,
};

// 重破片弹头（导弹 破片弹）：大质量慢速片（单片 2 kg）
inline const WarheadDef FRAG_HEAVY = {
    .name = "100kg*50破片", .kind = WarheadDef::Kind::Fragmentation,
    .burstHeight_m = 100.f,
    .material = &Materials::TUNGSTEN,
    .mass_kg = 100.f,   // 总片重（单片 = 100 / 50 = 2 kg）
    .fragmentCount = 50, .fragmentSpeed_mps = 2000.f,
    .fragmentSpeedSigma_mps = 250.f, .fragmentSpreadSigma_deg = 8.f,
};

// 全表（顺序 = 编辑器下拉顺序）
inline const WarheadDef* const kAll[] = {
    &NUKE_0_5KT, &NUKE_10KT, &NUKE_100KT, &FRAG_TUNGSTEN, &FRAG_HEAVY, &KINETIC_5KG
};

inline const WarheadDef* byName(const char* name) {
    if (!name || !*name) return nullptr;
    for (const WarheadDef* w : kAll)
        if (std::strcmp(w->name, name) == 0) return w;
    return nullptr;
}

inline int shellPickableCount() {
    int n = 0;
    for (const WarheadDef* w : kAll) if (w->usableOnShell) ++n;
    return n;
}
inline const WarheadDef* shellPickableAt(int idx) {
    int i = 0;
    for (const WarheadDef* w : kAll)
        if (w->usableOnShell) { if (i == idx) return w; ++i; }
    return nullptr;
}
inline int shellPickableIndex(const WarheadDef* w) {
    if (!w || !w->usableOnShell) return -1;
    int i = 0;
    for (const WarheadDef* x : kAll) {
        if (!x->usableOnShell) continue;
        if (x == w) return i;
        ++i;
    }
    return -1;
}

}  // namespace Warheads
