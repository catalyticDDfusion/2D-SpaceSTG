#include "LevelResult.h"

namespace Levels {

namespace {

// 一门炮的全部槽：Σ(装填量 − 当前余量) = 该炮累计消耗发数。
// 含主炮与 CIWS —— 两者内部都是 Gun，共用这一段。
void addGunConsumption(const Gun& gun, SideStats& s) {
    for (int i = 0; i < gun.getSlotCount(); ++i) {
        const int used = gun.getAmmoCapacity(i) - gun.getAmmoCount(i);
        if (used > 0) s.roundsFired += used;
    }
}

}  // namespace

int ModuleStats::totalAll() const {
    int n = 0;
    for (int v : total) n += v;
    return n;
}

int ModuleStats::aliveAll() const {
    int n = 0;
    for (int v : alive) n += v;
    return n;
}

// ============================================================
// sampleSide — 一艘船采一次（终局那一帧调用）
// ============================================================

SideStats sampleSide(const ArmorSystem& armor, const ShipHardware& hw) {
    SideStats s;

    // ── 外壳甲片：跳过模块甲片（它们归 ModuleStats）──
    for (const ArmorPlate& p : armor.GetPlates()) {
        if (p.moduleId >= 0) continue;
        ++s.plates.total;
        if (!p.IsDestroyed()) ++s.plates.alive;
    }

    // ── 模块：按 ModuleType 分档 ──
    for (int i = 0; i < armor.GetModuleCount(); ++i) {
        const ModuleDef* def = armor.GetModuleDef(i);
        if (!def) continue;   // 越界返回 nullptr（API 契约），此处不 deref
        const int t = static_cast<int>(def->type);
        if (t < 0 || t >= kModuleTypeCount) continue;   // 越界丢弃，不静默塞进第 0 档
        ++s.modules.total[t];
        if (!armor.IsModuleDestroyed(i)) ++s.modules.alive[t];
    }

    // ── 弹药投送量 ──
    for (const Gun& g : hw.guns) addGunConsumption(g, s);
    for (const Ciws& c : hw.ciws) addGunConsumption(c.getGun(), s);
    for (const ShipHardware::MagazineSlot& slot : hw.magazines) {
        const MissileMagazine& mag = slot.mag;
        // 注意重载：getSlotCount() 无参 = 槽数，getSlotCount(i) = 第 i 槽余量
        for (int i = 0; i < mag.getSlotCount(); ++i) {
            const int used = mag.getSlotCapacity(i) - mag.getSlotCount(i);
            if (used > 0) s.missilesLaunched += used;
        }
    }

    return s;
}

// ============================================================
// accumulate — 多艘舰 → 一方合计
// ============================================================

void accumulate(SideStats& acc, const SideStats& src) {
    acc.plates.total += src.plates.total;
    acc.plates.alive += src.plates.alive;
    for (int i = 0; i < kModuleTypeCount; ++i) {
        acc.modules.total[i] += src.modules.total[i];
        acc.modules.alive[i] += src.modules.alive[i];
    }
    acc.roundsFired      += src.roundsFired;
    acc.missilesLaunched += src.missilesLaunched;
}

}  // namespace Levels
