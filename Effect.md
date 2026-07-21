# 效果系统索引 — Space STG

> 本文档仅作为索引。所有渲染/物理效果的详细文档见各专题文件。

## 文档索引

| 专题 | 文件 | 覆盖范围 |
|------|------|----------|
| 尾焰（玩家聚变引擎） | [ExhaustPlume.md](ExhaustPlume.md) | Reacter → FusionNozzle → JetExhaust → exhaust_plume.frag + glow.frag |
| 烧蚀（玩家尾焰对敌） | [ExhaustPlume.md](ExhaustPlume.md) §3-4 (ExhaustImpingement) | 能流→亮度、动压→长度、exhaust_impinge.frag |
| Bloom 泛光（通用） | [ExhaustPlume.md](ExhaustPlume.md) §5 | BloomRenderer、glow.frag、batch_blur.frag |
| 曳光弹 | CLAUDE.md §曳光弹拖尾 | Bullet::addBloom + BloomRenderer::drawBatched |
| 粒子系统 | CLAUDE.md §系统 | effects.cpp、全局粒子单例 |
| 溅射（尾焰锥内敌人） | [ExhaustPlume.md](ExhaustPlume.md) §溅射系统 | drawSplashes、能流密度→亮度/梯形 |

## Shader 清单 (2026-07-03 更新)

| 文件 | 用途 | 关键公式 |
|------|------|----------|
| `assets/exhaust_plume.frag` | 尾焰连续函数 | 三层各自 k_tan + 轴向 `1/(1+(z/L)²)` + 横向 `(1-(d/σ)²)²` + early exit |
| `assets/glow.frag` | 逐源光晕 | Cauchy `1/(1+d²/σ²)` 长尾, 白核 mix, d² 直代 length() |
| `assets/batch_blur.frag` | RT 批量模糊 | 3×3 Cauchy 核, invSigma2 预计算 |
| `assets/exhaust_impinge.frag` | 尾焰烧蚀 | 前半圆 (平方空间) + 尾锥 (线性轴向, 三角核) |

## 优化记录 (2026-07-03)

| Shader | 优化 | 效果 |
|--------|------|------|
| exhaust_plume.frag | `d >= R_e+z*kTanWidest` early exit | ~50% 四边形像素跳过全部计算 |
| exhaust_plume.frag | `z²` 复用 + `invL2` uniforms | 3 div → 3 rcp |
| exhaust_plume.frag | 紫色复用 `sigma_H` | 免 max(k_tan) |
| exhaust_plume.frag | `max(t,0)²` 替三元运算符 | 消 GPU 分支 |
| glow.frag | `dot(toPixel,toPixel)` 替 `length()` | 免 sqrt→平方 冗余, d² 直代 |
| batch_blur.frag | `d²*invSigma2` 替 `d²/σ²` | 9 div → 9 mul |
| exhaust_impinge.frag | 前半圆平方空间比较 | 免 `sqrt(z²+d²)` |

---

*最后更新: 2026-07-03*
