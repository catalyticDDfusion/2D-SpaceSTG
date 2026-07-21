# ExhaustPlume.md — 聚变引擎喷流：物理机制与视觉渲染

> **审查级文档**。以代码为准。仅覆盖 Player 聚变引擎尾焰的完整链路：从聚变堆→喷管→排气物理→JetExhaust 着色器→Bloom 光晕。
> Enemy/Missile 尾焰、曳光弹、溅射、面积杀伤等不在本文范围（均未完成修正）。

---

## 0. 管线总览

```
┌──────────────────────────────────────────────────────────────────────┐
│                       物理层 (每帧 dt≤100ms)                         │
├──────────────────────────────────────────────────────────────────────┤
│                                                                      │
│  ┌──────────┐    ┌───────────────┐    ┌──────────────┐               │
│  │ Reacter  │───▶│ FusionNozzle  │───▶│ FusionEngine │               │
│  │ 0D D-D   │    │ Kn桥接+注水   │    │ 模式+燃料    │               │
│  │ BoschHale│    │ P_avail→v_ex  │    │ fillExhaust  │               │
│  │ PI双回路 │    │ m_dot→D/H/O   │    │ State()      │               │
│  └──────────┘    └───────────────┘    └──────┬───────┘               │
│                                              │                       │
│                   ┌──────────────────────────┘                       │
│                   ▼                                                  │
│           ┌──────────────┐                                           │
│           │ ExhaustState │ ← 数据桥                                  │
│           │ ve           │   排气速度 (m/s)                          │
│           │ frozenness   │   0=连续流, 1=冻结流                      │
│           │ plasmaFlow   │   氘质量流率 (kg/s)                        │
│           │ waterFlow    │   注水质量流率 (kg/s)                      │
│           │ R_exit       │   喷口半径 (m)                             │
│           │ T_mix_K      │   混合气滞止温度 (K)                       │
│           │ nozzlePos    │   喷口世界坐标 (由 Player 填入)            │
│           │ direction    │   喷流单位方向 (由 Player 填入)            │
│           └──────┬───────┘                                           │
│                  │                                                    │
├──────────────────┼────────────────────────────────────────────────────┤
│                      视觉渲染层                                       │
├──────────────────┼────────────────────────────────────────────────────┤
│                  ▼                                                    │
│  ┌──────────────────────────────────────────────────────────────┐    │
│  │                   JetExhaust::draw()                          │    │
│  │                                                               │    │
│  │  Step 1: 摩尔流量归一化 (质量流率→原子数流率)                  │    │
│  │  Step 2: 电子密度 n_e = n_H + Z_O × n_O                       │    │
│  │  Step 3: 发散角 (v_th/v_ex + frozenness 桥接)                 │    │
│  │  Step 4: 喷口亮度 I₀ (H/O/Br 三层)                           │    │
│  │  Step 5: 可见长度 L = (R_e/k_tan)×((I₀/I_min)^(1/p)−1)      │    │
│  │  Step 6: I₀ → alpha 映射 α = kAlpha×log₁₀(1+I₀)             │    │
│  │  Step 7: 紫色辉光补光 (非物理)                                 │    │
│  │  Step 8: exhaust_plume.frag 连续函数着色器                     │    │
│  │  Step 9: Bloom 泛光 (glow.frag, 逐源 Cauchy)                  │    │
│  └──────────────────────────────────────────────────────────────┘    │
│                                                                      │
│  着色器:                                                             │
│  ┌─────────────────────────┐  ┌─────────────────────────┐            │
│  │ exhaust_plume.frag      │  │ glow.frag               │            │
│  │ 三层混色(Br/O/H)        │  │ Cauchy 长尾光晕          │            │
│  │ 横向 profile (1-r²)²    │  │ 白核 + 淡紫边缘          │            │
│  │ 紫色辉光补光            │  │ alpha×0.3                │            │
│  └─────────────────────────┘  └─────────────────────────┘            │
└──────────────────────────────────────────────────────────────────────┘
```

---

# 第一部分：物理层

## 1. 聚变反应堆 (Reacter)

**文件**: `addon/fusion/fusion.hpp:55-153`, `fusion.cpp:57-`

### 1.1 物理模型

**0D 粒子平衡 + 能量平衡 ODE**。燃烧 D-D 聚变，两个分支均计算：

| 反应 | 能量 (MeV) | 产物 |
|------|-----------|------|
| D + D → T + p | 4.03 | 氚 + 质子 |
| D + D → ³He + n | 3.27 | 氦-3 + 中子 |

DT 和 DHe3 反应率函数在代码中存在但 `reacterForward` 中仅调用 DD 分支——当前只燃氘，不涉及 T/³He 二次燃烧。

### 1.2 反应率

使用 **Bosch-Hale 1992** 参数化公式 (`fusion.cpp:21-33`)：

```
θ = T / (1 − num/den)                     num,den = 7参数有理函数
ξ = (B_G² / 4θ)^(1/3)                     B_G = Gamow 能量
⟨σv⟩ = 1e-6 × C1 × θ × √(ξ/(m_rc²×T³)) × exp(−3ξ)   [m³/s]
```

两个 D-D 分支分别求值后求和（约 50% 概率各走一支）。

### 1.3 状态变量 (全部 SI 单位)

```
T_keV    — 等离子体温度 (keV), 初始 5 keV, 目标 20 keV
P        — 总压强 (Pa), 初始 ~10 MPa, 目标 sqrt(throttle)×100 MPa
V        — 体积 (m³), 固定 1000 m³
nD, nT, nHe3, nHe4, np, nn, ne — 各组分密度 (m⁻³)
```

初始为纯 D 等离子体，密度由 `nD = P/(2×k_B×T_K)` 确定（准中性：n_e = nD）。

### 1.4 双回路 PI 控制器

```
温度环: 控制注入率 a = a0 × f_inj,   Kp_T=1.5, Ki_T=3.0
压强环: 控制逃逸比 b = f_esc,         Kp_P=1.5, Ki_P=3.0
Setpoint filter: τ_T=1.0s, τ_P=1.5s  (一阶低通平滑目标值)
```

目标值由 `FusionEngine` 设定：`target_T = 20 keV`, `target_P = √(throttle) × 100 MPa`。

### 1.5 运行模式

| 模式 | a (注入) | b (逃逸) | 说明 |
|------|---------|---------|------|
| SHUTDOWN | 0 | 0 | 冷堆 |
| STARTUP | 0 | 0 | 闭口自持爬升，聚变自加热 |
| STEADY | PI 控制 | PI 控制 | 正常运行 |
| DEPRESS | 0 | ~50×a0 | 紧急泄压 |

STARTUP→STEADY 自动切换条件：`T_keV` 和 `P` 同时进入目标死区 (0.1%)。

### 1.6 喷管耦合

逃逸质量分数按 **1/√m 加权**——越轻的粒子越容易从磁约束中逃逸：

```
f_i  ∝ n_i / √m_i                         逃逸概率 (与 reacterForward 一致)
w_i  = (f_i × m_i) / Σ(f_j × m_j)         逃逸质量分数
```

输出给喷管的核心量：`P_esc` (逃逸热功率), `mass_flow_esc` (逃逸质量流率), `T_keV`, 各组分 `n_i`。

###  简化说明

1. **仅 D-D 燃烧** — T 和 ³He 的二次燃烧未建模。DD 产额小 (~10⁻⁴ kg/s)，不影响排气组分主体。
2. **辐射损失未接入** — 轫致辐射 `P_rad` 存在计算函数但未接入主循环。在 20keV 纯 D 等离子体中轫致损失占比 < 5%，简化可接受。
3. **体积固定 1000 m³** — 0D 模型，无空间分布，无约束场几何。
4. **中子能量包含在 P_fus 中** — D-D 中子带走部分能量 (~40%)，当前全部归入等离子体热功率。这是刻意的游戏设计。

---

## 2. 聚变喷管 (FusionNozzle)


### 2.1 构造参数

```cpp
FusionNozzle(exit_diameter = 8.0 m, nozzle_efficiency = 0.85)
// → A_exit = π × 4² = 50.27 m²
```

### 2.2 计算流程 (5 步, 每帧执行)

#### Step 1: 逃逸质量分数 (`computeEscapeFractions`, `nozzle.cpp:63-95`)

从 Reacter 快照读取各组分 `n_i`，按 1/√m 加权计算质量分数 `w_D, w_T, w_He3, w_He4, w_p, w_n`。与反应堆逃逸率公式完全一致。

输入：反应堆时刻的 `nD_, nT_, nHe3_, nHe4_, np_, nn_`（6 种粒子数密度）。

#### Step 2: 水处理能耗 (`computeWaterProcessing`, `nozzle.cpp:100-114`)

```cpp
注水量:  m_dot_water = afterburner² × w
         其中 w = P_esc / E_process_H2O       // "平衡点"注水率
              = P_esc / 1.115e10               // H₂O 完全处理能耗 (J/kg)

解离能耗: P_water_dissociate = m_dot_water × 5.15e7  // H₂O → 2H + O (J/kg)
```

仅算解离。水的汽化和加热能耗设为 0——相对排气动能 (~1.25e9 J/kg) 差两个量级，可忽略。电离在 Step 3 用调和分区处理。

**物理常数来源** (`nozzle.hpp:16-23`):

```
E_process_H2O = 1.115e10 J/kg   H₂O → 2H⁺ + O⁸⁺ + 10e⁻ (完全电离总能耗)
E_diss_H2O    = 5.15e7  J/kg    H₂O → 2H + O (仅解离, ~9.6 eV/分子)
E_ion_strip   = 1.11e10 J/kg    解离原子 → 完全电离
```

以上数值由键能/电离能逐级求和计算：解离 ~9.6eV + 2H 电离 ~27.2eV + O→O⁸⁺ ~2044eV ≈ 2071eV/分子 = 1.11e10 J/kg。

#### Step 3: 混合气参数 (`computeMixture`, `nozzle.cpp:119-185`)

**调和分区电离模型**（处理水注入时电离度不完全的情况）:

```
P_net = P_plasma_in − P_water_dissociate    // 扣解离后的净功率

// 电离功率: 理想需求与可用上限的调和平均
P_loss_ideal = m_dot_water × E_ion_strip             // 100%电离需功率
P_loss_max   = η_ion × P_net                         // 可用上限 (η_ion=0.3)
P_ion_loss   = (P_loss_ideal × P_loss_max)
             / (P_loss_ideal + P_loss_max)            // 调和平均

α = P_ion_loss / P_loss_ideal                        // 等效电离度 ∈ [0,1]

P_avail = η_nozzle × (P_net − P_ion_loss)            // 可用于推进的净功率
```

**调和平均的含义**: 当等离子体功率充裕时 (`P_loss_max ≫ P_loss_ideal`)，α→1 (完全电离)；功率不足时 (`P_loss_ideal ≫ P_loss_max`)，`P_ion_loss → P_loss_max`，α < 1 (部分电离)。

**混合气平均分子量**:

```
等离子体侧粒子流率: N_dot_D, N_dot_T, … 各组分 m_dot_i / m_i
等离子体电子:       N_dot_e_plasma = N_dot_D + N_dot_T + 2N_dot_He3
                                    + 2N_dot_He4 + N_dot_p

水侧: 每 H₂O → 3 解离粒子 (2H+O) + 10α 自由电子
      N_pH2O = 3 + 10α
      N_dot_water = (m_dot_water / m_H2O) × N_pH2O

总粒子流率: N_dot_total = 等离子体全部 + 电子 + 水侧

m_avg = m_dot_total / N_dot_total            // 平均粒子质量 (kg)
```

**质量分数** (出口组分):

```
mf_D = (m_dot_D + m_dot_T + m_dot_He3 + m_dot_He4 + m_dot_p + m_dot_n)
     / m_dot_total
mf_H = (2m_H/m_H2O) × m_dot_water / m_dot_total       // 仅水中的 H
mf_O = (m_O/m_H2O) × m_dot_water / m_dot_total         // 仅水中的 O
```

⚠️ 聚变产物 (T, ³He, ⁴He, p, n) 归入 D 的质量分数——DD 聚变产额极小，此近似影响可忽略。

**混合气滞止温度**:

```
T_mix = 0.4 × (P_avail / m_dot_total) × (m_avg / k_B)    [K]
```

系数 0.4 来源于 `(γ−1)/γ = 2/5` (单原子气体 γ=5/3) 和能量均分 `E = (f/2)NkT` 的组合——考虑转动+振动自由度参与能量分配后的等效值 (`nozzle.cpp:184`)。

#### Step 4: 两极限速度 + Knudsen 桥接 (`computeVelocity`, `nozzle.cpp:190-214`)

**连续流极限**: 所有滞止焓 → 轴向动能

```
v_cont = √(2 × P_avail / m_dot_total)
```

**冻结流极限**: 喉部冻结，出口速度 = 喉部声速

```
T*     = T_mix × 2/(γ+1) = 0.75 × T_mix      // 喉部静温 (γ=5/3)
v_frozen = √(γ × k_B × T* / m_avg)
```

**Knudsen 数** (基于连续流假设估算):

```
ρ_cont     = m_dot_total / (A_exit × v_cont)      // 连续流密度
n_cont     = ρ_cont / m_avg
λ_cont     = 1 / (n_cont × σ_collision)           // σ_collision = 1e-18 m²
Kn_cont    = λ_cont / D_exit                       // D_exit = 8 m
```

**跨区桥函数**:

```
v_ex = v_frozen + (v_cont − v_frozen) / (1 + Kn_cont / Kn_crit)
       其中 Kn_crit = 0.1
```

物理含义：`Kn → 0` (连续流) → `v_ex → v_cont`; `Kn → ∞` (自由分子流) → `v_ex → v_frozen`。桥接使排气速度在两种流态间平滑过渡。

⚠️ **Kn_cont 不自洽**: 基于连续流密度估算的 Kn 用于桥接非连续流——如果真实流态是过渡流/自由分子流，连续流密度高估 → Kn_cont 偏小 → v_ex 偏高。正确做法需迭代求解，但在玩家引擎典型工况 (Kn ≪ 0.1) 下影响不大。

⚠️ **`σ_collision = 1e-18 m²`**: 硬编码 Coulomb 碰撞截面近似值 (对应 ~100eV 等离子体)。实际截面随温度变化 (∝T⁻²)，对混合气/H₂O 蒸汽更复杂。

#### Step 5: 出口平面 (`computeExitPlane`, `nozzle.cpp:219-249`)

```
推力:      F  = m_dot_total × v_ex
比冲:      Isp = v_ex / g0
出口密度:  ρ_exit = m_dot_total / (A_exit × v_ex)     [连续性方程]
数密度:    n_exit = ρ_exit / m_avg
出口温度:  T_exit = T_mix − (m_avg/5k_B) × v_ex²     [能量守恒, 5自由度]
声速:      c_s  = √(γ × k_B × T_exit / m_avg)
马赫数:    M    = v_ex / c_s
自由程:    λ    = 1 / (n_exit × σ_collision)
Kn_exit:   Kn   = λ / D_exit
```

**冻结度** (传给渲染器):

```cpp
frozenness = Kn_exit / (Kn_exit + Kn_crit)
// Kn→0 → 0 (连续流), Kn→∞ → 1 (冻结流)
```

### ⚠️ 已知简化

| # | 问题 | 严重程度 |
|---|------|---------|
| 1 | `σ_collision = 1e-18 m²` 硬编码，不随 T/物种变化 | ★ 中 |
| 2 | Kn_cont 基于连续流密度估算，不自洽 | ★ 中 |
| 3 | `Kn_crit = 0.1` 是单原子气体经验值，混合气未必适用 | ☆ 低 |
| 4 | T_mix 系数 0.4 半经验 | ★ 中 |
| 5 | 电离度 α 用调和平均而非动力学速率 | ★ 中 |
| 6 | 聚变产物归入 D 质量分数 | ☆ 低 |
| 7 | 水汽化/加热能耗 = 0 | ☆ 低 |

---

## 3. 引擎封装 (FusionEngine)

**文件**: `src/entities/FusionEngine.h/cpp`

### 3.1 模式机

```
SHUTDOWN → STARTUP → STANDBY ⇄ COMBAT
                        ↓
                     DEPRESS
```

- **STARTUP**: 反应堆 `ctrlTrigger(1)`, a=b=0 闭口自持爬升。反应堆到达 STEADY 后自动切 STANDBY。
- **STANDBY**: goal_P = 10 MPa 固定。
- **COMBAT**: goal_P = `√(throttle) × 100 MPa`, throttle ∈ [0.25, 4.0]。
- **SHUTDOWN / DEPRESS**: `fillExhaustState()` 设 `active=false`，不渲染尾焰。

### 3.2 注水加力

```cpp
waterFlow = afterburner² × (P_esc / E_process_H2O)
// afterburner ∈ [0, 1], 由 LShift/LCtrl 调节
// 仅 W 键按下时实际注水
```

`afterburner²` 而非线性的原因：注水量对推力影响非线性，平方律使得低加力段调控更精细。

### 3.3 反应堆子步

```cpp
steps = clamp(ceil(dt / 0.002), 1, 50);   // 2ms 固定步长
// dt cap 0.1s → 最多 50 步, 匹配 PI τ≈1ms
```

### 3.4 fillExhaustState — 物理→渲染数据桥

```cpp
void FusionEngine::fillExhaustState(ExhaustState& s) const {
    s.ve         = nozzle->getExhaustVelocity();
    s.frozenness = nozzle->getFrozenness();         // 0=连续, 1=冻结
    s.plasmaFlow = nozzle->getMassFlowPlasma();     // 氘逃逸 (kg/s)
    s.waterFlow  = nozzle->getMassFlowWater();      // 注水 (kg/s)
    s.R_exit     = nozzle->getExitRadius();         // 4.0 m
    s.T_mix_K    = nozzle->getMixtureTemperature(); // 混合气滞止温度 (K)
    s.active     = (cachedThrust > 0.01f);
}
```

**nozzlePos 和 direction 不在此填充**。它们由 `Player::update()` 在运动更新后填入 (`Player.cpp:259-263`)：

```cpp
// nozzlePos = 装甲模块 "Nozzle" 的世界坐标
int nid = armor.FindModule("Nozzle");
m_pendingExhaust.nozzlePos = armor.GetModuleWorldCenter(nid);

// direction = 船体后方 (无矢量推力/喷管摆动)
float rad = angle × π / 180;
m_pendingExhaust.direction = sf::Vector2f(-cos(rad), -sin(rad));
```

### 3.5 过载保护

当加速度 > 10g (98 m/s²):
- LShift 按住 → 成员组持续受伤: `crew_dmg = (accel − 98) × dt`
- LShift 未按 → afterburner 自动衰减: `ab *= 0.98` 每帧

---

# 第二部分：视觉渲染层

## 4. JetExhaust — 引擎尾焰渲染器

**文件**: `src/systems/JetExhaust.h/cpp`

### 4.1 公开参数 (全部可实时调整)

| 参数 | 默认值 | 物理/美术含义 |
|------|--------|-------------|
| `Z_O` | 2.0 | 氧对电子密度的贡献权重 (非真实电荷, 见 4.2 Step 2) |
| `Theta_Frozen` | 0.035 | 冻结流几何发散角 tan (≈2°) |
| `densityNorm` | 1e7 | 密度量级桥接系数 (见 4.2 Step 2 详细分析) |
| `C_H` | 2.0 | 氢 Balmer 线亮度系数 |
| `C_O` | 5.0 | 氧离子线亮度系数 |
| `C_Br` | 0.5 | 轫致辐射亮度系数 |
| `p_H, p_O, p_Br` | 3.0 | 轴向衰减指数 (统一值, 美学选择) |
| `I_min` | 0.001 | 最小可见亮度阈值 |
| `kAlpha` | 0.1 | I₀ → alpha 对数映射系数 |
| `L_min, L_max` | 2, 20000 | 尾焰可见长度 clamp (世界单位 m) |
| `bloomScale` | 4.0 | 光晕亮度倍率 |

> **coneAngleScale 已移除** (2026-07-03)。以前三层共用一个 k_tan（O 层窄锥版 × 0.5），现在每层用自己的发散角 (`k_tan_Br/k_tan_O/k_tan_H`)，配合二次反比轴向衰减实现自然过渡，不再需要人工收窄。

### 4.2 draw() 内部计算 (9 步, 每帧)

#### Step 1: 摩尔流量归一化 (`JetExhaust.cpp:133-135`)

```cpp
Flow_D   = m_D / 2.0;              // D 原子量≈2, 归一化为"摩尔"流率
Flow_W_H = (m_W / 18.0) × 2.0;    // H₂O→2H, 归一化
Flow_W_O = m_W / 18.0;             // H₂O→1O, 归一化
```

使用整数原子量 (D=2, H₂O=18) 而非精确值。目的是得到各元素原子数流率的相对比例——精度足够 (精确值偏差 < 0.7%)。

#### Step 2: 相对密度 + 电子密度 (`JetExhaust.cpp:140-146`)

```cpp
Base_Area = R_e² × v_ex;                          // 体积流率基准 (m³/s)
n_H_raw   = (Flow_D + Flow_W_H) / Base_Area;      // H 核 "浓度"
n_O_raw   = Flow_W_O / Base_Area;                 // O 核 "浓度"
n_H       = n_H_raw × densityNorm;                // densityNorm = 1e7
n_O       = n_O_raw × densityNorm;
n_e       = n_H + Z_O × n_O;                       // 电子"密度", Z_O=2
```

**这是整个渲染管线中最不物理的一步**，需要诚实说明：

- `Base_Area = R_e² × v_ex` — `R_e²` 不是面积 (面积 = `πR_e²`)，漏了 π 因子。分母量纲为 m³/s (体积流率)。
- 分子为质量流率除以原子量 → 不是粒子数流率。
- 商 `n_H_raw` 的量纲为 `(kg/s) / (m³/s) = kg/m³`，是质量浓度而非数密度 (m⁻³)。
- `densityNorm = 1e7` 负责将所有量级桥接到 I₀ 公式可用的数值范围。

**但实际上这不是 bug——这是有意为之的简化**。因为 I₀ 公式中的 `C_H/C_O/C_Br` 系数本身就是自由参数，`densityNorm` 只是将维度错误的中间量缩放到合理数值范围。真正的数密度计算需要：
- 正确的出口面积 `πR_e²`
- 正确的粒子数流率 `m_dot_i / m_i`
- 所有粒子的累加

当前简化的净效果等于把所有这些因子打包进 `densityNorm × C_X` 乘积中。`densityNorm` 是一个**调参旋钮**。

#### Step 3: 发散角 (`JetExhaust.cpp:149-167`)

```cpp
// 最概然热速率 = √(2kT/m)
v_th_H  = √(2 × k_B × T_mix / m_H)      // m_H  = 1.6736e-27 kg
v_th_O  = √(2 × k_B × T_mix / m_O)      // m_O  = 2.6560e-26 kg
v_th_D  = √(2 × k_B × T_mix / m_D)      // m_D  = 3.3436e-27 kg

// 连续流发散角: 横向热扩散 / 轴向排气速度
tan_cont_H  = v_th_H  / v_ex
tan_cont_O  = v_th_O  / v_ex
tan_cont_Br = v_th_D  / v_ex

// 不得小于几何最小值 (喷口物理约束)
tan_cont = max(tan_cont, Theta_Frozen)    // Theta_Frozen = 0.035 (≈2°)

// frozenness 桥接: f=0 → 宽锥角 (连续流), f=1 → 窄锥角 (冻结流)
k_tan = Theta_Frozen + (tan_cont − Theta_Frozen) × (1 − f)
```

**为什么 Brem 层用 D 的热速度？**

轫致辐射本身不"扩散"——它是电子-离子碰撞产生的连续谱辐射。但 Brem 辐射强度 ∝ `n_e × Σ(Z²n_i)`，而等离子体密度的横向分布由热扩散决定。用 D 的热速度 (作为离子热速度的代表) 近似 Brem 可见光区的横向亮度轮廓。电子热速度远大于离子 (因子 √(m_i/m_e) ≈ 60)，但电子被离子束缚在德拜球内，宏观扩散由离子决定。

**三种粒子热速度差异的物理意义**:

```
v_th ∝ 1/√m
→ v_th(H)  ≈ 4 × v_th(O)      (m_O/m_H ≈ 16)
→ v_th(D)  ≈ 1.4 × v_th(O)    (m_O/m_D ≈ 8)
→ v_th(H)  ≈ 2.8 × v_th(D)    (m_D/m_H ≈ 2)
```

H 层热速度最大 → 连续流下发散角最宽；O 层最窄。frozenness 桥接使三者同时从各自的宽角收缩到共同的窄角 `Theta_Frozen`。

#### Step 4: 喷口亮度 I₀ (`JetExhaust.cpp:171-175`)

```cpp
z2 = Z_O × Z_O;    // = 4 (Z_O=2)

I₀_H  = C_H  × n_e × n_H      × R_e       // H Balmer 线
I₀_O  = C_O  × n_e × n_O × z2 × R_e       // O 离子线
I₀_Br = C_Br × n_e × (n_H + z2 × n_O) × R_e // 轫致辐射
```

**各公式的物理来源**:

| 辐射类型 | 物理公式 | 代码近似 |
|---------|---------|---------|
| **H 线辐射** | `I ∝ n_e × n_H × ε_H(T_e) × ℓ` | `C_H × n_e × n_H × R_e` |
| **O 线辐射** | `I ∝ n_e × n_O × Z⁴ × ε_O(T_e) × ℓ` | `C_O × n_e × n_O × Z² × R_e` |
| **轫致辐射** | `j_br ∝ n_e × Σ(Z²n_i) × √T_e` | `C_Br × n_e × (n_H + Z²×n_O) × R_e` |

其中：
- `ε(T_e)` 为激发率系数 (强烈依赖温度)，被 `C_H/C_O` 吸收
- 特征路径长度取 `R_e` (喷口半径) 作为量级近似——实际光路应沿视线方向积分，但喷口附近的特征尺度确为 `R_e`
- O 线辐射理论上 ∝ Z⁴ (碰撞激发截面 × 辐射功率)，代码中用 Z²——`Z_O` 本身已不是真实电荷，Z² 与 Z⁴ 的差异被 `C_O` 吸收

**Z_O = 2 不是氧的真实电离态**。引擎典型 T_mix 在 10⁵–10⁷ K (约 10–1000 eV)，在此温度下氧的真实平均电荷态 〈Z〉 ≫ 2。`Z_O` 在此的作用是**调节注水后氧层相对于氢层的亮度暴增倍率**——注释写"加水后亮度暴增倍率"，它是一个调参权重。

#### Step 5: 可见长度 (`JetExhaust.cpp:108-114, 180-182`)

```cpp
L = (R_e / k_tan) × ((I₀ / I_min)^(1/p) − 1)
// clamp 到 [L_min=2m, L_max=20000m]
```

**推导**: 假设沿轴强度依几何稀释衰减：

```
I(z) = I₀ / (1 + z × k_tan / R_e)^p
```

令 `I(L) = I_min`，解出 L。其中:
- `(1 + z × k_tan / R_e)` = 在距离 z 处喷流半径相对于喷口的倍数
- `p = 3`: 体积稀释——截面积 ∝ r² ∝ z²，加上沿轴方向的密度下降 ∝ 1/z，综合 ∝ 1/z³

为什么 p=3 统一用于三层？注释说明: "统一消除层纹"。如果要物理精确，H 层和 O 层的衰减指数应不同（线辐射 vs 连续谱的空间分布不同），但 p=3 使三层边界平滑过渡，避免出现分层的视觉割裂。**这是美学选择**。

#### Step 6: I₀ → alpha 映射 (`JetExhaust.cpp:187-189`)

```cpp
α = clamp(kAlpha × log₁₀(1 + I₀), 0, 1)
// kAlpha = 0.1
```

对数压缩：I₀ 动态范围可达 10⁶+ 倍 (从怠速到全加力)，线性映射会导致尾焰要么不可见、要么全白。`log₁₀` 将跨数量级的物理亮度压缩到感知均匀的 alpha 空间。

`kAlpha = 0.1` 意味着 I₀ = 10¹⁰ 时 α = 1；I₀ = 10⁵ 时 α = 0.5；I₀ < 0.026 时 α ≈ 0 (实际还受 I_min clamp 限制)。

#### Step 7: 紫色辉光补光 (`JetExhaust.cpp:193-198`)

```cpp
if (totalA = α_Br + α_H + α_O < 0.05 && v_ex > 1000 m/s) {
    purpleAlpha = purpleAlphaMax = 0.04;   // 很小的固定 α
}
```

**显式标注为非物理** (`JetExhaust.h:81`: "非物理, 三层都暗时补光")。

物理背景：当引擎低功率运转 (低 throttle、无加力) 时，排气速度仍可达数百 km/s，但质量流率极低 → n_e 极低 → I₀ 极低 → 三层几乎全暗。然而引擎确实在喷射高温等离子体——可见光辐射弱只是因为密度太低。从游戏可读性角度，需要一个微弱的光底提示"引擎开着"。

颜色选紫色 (180, 60, 255) 的原因：它是 H 粉 + Brem 蓝的混合色，在三层都暗时作为它们的视觉代理。紫色补光的范围/亮度用 Brem 层的长度 (L_Br_n) 作为参考——跟随 Brem 层最长的可见范围。

#### Step 8: 连续函数着色器 (`exhaust_plume.frag`, `JetExhaust.cpp:204-306`)

**Quad 可见范围** (`JetExhaust.cpp:211-222`):

轴向截断判定——尾焰 alpha 衰减到 1/256（8-bit 精度下限）以下即不可见：

```cpp
// z_max = L_char × √(max(256 × alpha − 1, 0))
z_Br = L_Br × √(256 × α_Br − 1);  // 若 α ≤ 1/256 → z = 0 (该层不可见)
z_O  = L_O  × √(256 × α_O  − 1);
z_H  = L_H  × √(256 × α_H  − 1);

kTanWidest  = max(k_tan_H, k_tan_O, k_tan_Br);
localMaxL   = max(z_Br, z_O, z_H) + R_e + 80;
localMaxHalf = localMaxL × kTanWidest + R_e + 60;
```

**Shader 逻辑** (`assets/exhaust_plume.frag`):

```glsl
// ① 像素 → 本地坐标
z = dot(worldPos − nozzlePos, exhaustDir);  // 沿喷流距离
d = abs(dot(worldPos − nozzlePos, perp));   // 离轴距离

// ② early exit: 连最宽的 H 层锥都够不着 → 直接返回
if (d >= R_e + z × kTanWidest) discard;

// ③ 每层独立计算: 轴向二次反比 + 横向 (1−r²)² + 用自己的 k_tan
for each layer X ∈ {Br, O, H}:
    axial_X  = 1.0 / (1.0 + z² × invL2_X);     // 二次反比: 1/(1+(z/L)²)
    sigma_X  = R_e + z × k_tan_X;               // 每层独立发散角
    ratio_X  = d / sigma_X;
    lateral_X = max(1.0 − ratio², 0.0)²;        // (1−r²)² compact kernel
    contrib_X = alpha_X × axial_X × lateral_X;
    final_rgb   += contrib_X × core_X.rgb;       // 先成形后混色
    final_alpha += contrib_X;

// ④ 紫色补光 (复用 H 层 sigma——H 永远是热速度最快的最宽层)
if (purpleAlpha > 0.0 && final_alpha < purpleThresh) {
    pContrib = purpleAlpha × (1 − final_alpha/purpleThresh)
             × 1/(1+z²/L_purple²) × (1−(d/σ_H)²)²;
    final_rgb += mix(purpleCore, purpleTip, z/L_purple) × pContrib;
}

gl_FragColor = vec4(final_rgb, clamp(final_alpha, 0, 1));
```

**与旧版的区别**:

| 特性 | 旧版 (≤2026-07-02) | 新版 (2026-07-03) |
|------|---------------------|---------------------|
| 轴向衰减 | `(1−z/L)` 线性, z≥L 硬截断 | `1/(1+(z/L)²)` 二次反比, 渐进趋零 |
| 发散角 | 三层共用 `kO_n = k_tan_O × 0.5` | 三层各自 `k_tan_Br/k_tan_O/k_tan_H` |
| 混色顺序 | 先混色 → 再成形 (一次 profile) | 先成形 → 再混色 (每层独立 profile) |
| 截断 | L_char = 硬边界 | z_max = L×√(256α−1), 1/256 以下不可见 |
| 优化 | — | early exit (最宽锥外像素跳过), invL2 预计算, max() 无分支 |

#### Step 9: Bloom 泛光 (`JetExhaust.cpp:296-317`)

```cpp
bloomSum   = I₀_H + I₀_O + I₀_Br;                  // 总辐射量
plumeAlpha = (α_Br + α_O + α_H) / 3;                // 尾焰平均可见度

brightness = bloomScale × √(log₁₀(1 + bloomSum)) × plumeAlpha;
radius     = bloomRadiusBase + bloomRadiusPerUnit × log₁₀(1 + bloomSum);
tint       = sf::Color(180, 130, 255);               // 淡紫
```

**关键设计**: `brightness` 中乘了 `plumeAlpha`。当 tail flame 三层都极暗时 (低功率、无加力)，`plumeAlpha ≈ 0` → 光晕自动消失。这防止了"看不见尾焰但有个紫光球飘在船后面"的 bug。

光晕通过 `BloomRenderer::add()` → `draw()` 逐源渲染，使用 `glow.frag` (Cauchy 光晕，详见第 5 节)。

`√log₁₀` 进一步压缩动态范围：`log₁₀` 将数量级差异转为线性差异，`√` 使感知亮度 (Stevens 幂律, ~0.5) 匹配物理量。

---

## 5. BloomRenderer 逐源光晕 — `glow.frag`

**文件**: `src/systems/Bloom.h/cpp`, `assets/glow.frag`

尾焰使用逐源模式 (`add` → `draw`)，每帧一个 quad。

### 5.1 光晕半径计算 (`Bloom.cpp:55-63`)

```cpp
r      = src.radius × pow(viewZoom, zoomPower);     // zoomPower = -0.7
gSigma = r × coreFraction × (1 + brightness × excessScale);
         // coreFraction = 0.12, excessScale = 1.5
clipR  = gSigma × 25;                              // 25σ 截断
```

`zoomPower = -0.7`: 介于屏幕恒定 (-1) 和世界恒定 (0) 之间。拉远时尾焰光晕略微缩小但不完全按世界比例，保证在任意缩放级别都能看见光晕。

### 5.2 Cauchy 光晕公式 (`glow.frag`)

```glsl
d = distance(pixel, center);

// Cauchy 分布: 1/(1 + d²/σ²), ~1/d² 长尾
cauchy = 1.0 / (1.0 + d²/σ²);

// 远端平滑截断 (避免硬边)
cutoff = 1.0 − smoothstep(clipR × 0.5, clipR, d);

alpha = cauchy × cutoff × 0.3;    // ×0.3 硬编码

// 白核: 仅在 <0.3σ 内
core = 1.0 / (1.0 + d²/(0.3σ)²);
rgb  = mix(edgeColor, white, core);
```

**为什么用 Cauchy 而非 Gaussian？**

- Gaussian `exp(−d²/2σ²)` 尾部衰减极快 (指数级)，光晕范围窄
- Cauchy `1/(1+d²/σ²)` 尾部 ~1/d²，衰减温和得多，产生可见的大范围柔和辉光
- 白核 (0.3σ 半径内的窄 Cauchy) 保证中心有一小团亮白，增加"高温"感

**alpha × 0.3 硬编码**: 防止多个光晕源叠加后 alpha 过曝。这是一个未参数化的调参值，如果将来有多个尾焰同时渲染需要改这里。

---

## 6. 颜色方案：数据来源与物理依据

### 6.1 Brem 层 — 蓝白核心

```
core: (200, 220, 255) — 淡蓝白
tip:  (150, 180, 250) — 深蓝
```

**物理来源**: 轫致辐射 (Bremsstrahlung) 产生连续谱。在聚变温度 (T_e ≈ 20 keV = 2.3×10⁸ K) 下，轫致辐射谱的峰值在 X 射线波段 (~0.06 nm)。可见光区 (400–700 nm) 位于 Rayleigh-Jeans 长波尾部，谱强度 `j_ν ∝ T_e^(−1/2) × exp(−hν/kT_e) × g_ff`。在如此高温下，可见光波段 `hν ≪ kT_e` (2–3 eV vs 20,000 eV)，指数项 ≈ 1，频谱近乎平坦 → 混合为白色。

核心偏蓝白而非纯白的原因：存在少量 H 和杂质离子的束缚-自由跃迁在蓝紫区叠加，并且 Rayleigh 散射 (∝ 1/λ⁴) 在喷流外层优先散射蓝光。

**数据来源**: 等离子体光谱学的标准轫致辐射连续谱 + Rayleigh-Jeans 近似。RGB 值由视觉调校确定——没有做严格的光谱→XYZ→sRGB 转换。

### 6.2 O 层 — 青绿

```
core: ( 80, 180, 255) — 青蓝
tip:  ( 60, 140, 220) — 深青
```

**物理来源**: 氧离子在可见光区有极强的禁戒跃迁线：

| 离子 | 波长 | 颜色 | 跃迁 |
|------|------|------|------|
| [OIII] | 500.7 nm | 绿 | ²D → ³P (Nebulium 线) |
| [OIII] | 495.9 nm | 青绿 | ²D → ³P |
| [OII] | 372.7 nm | 近紫外 | ²D → ⁴S |
| OII | 464.9 nm | 蓝 | 多重态 |

500.7 nm + 495.9 nm 两条绿线是 OIII 的"签名"——在天体物理中，行星状星云和 HII 区的绿色辉光就来自这两条线。叠加 464.9 nm 蓝线后整体呈青绿。

**数据来源**: NIST Atomic Spectra Database 中 OII/OIII 最强可见光线的波长。RGB 值是将主要谱线位置映射到 sRGB 色域后人工调校的结果——精确的光谱→颜色转换未做。

O 层亮度系数 `C_O = 5.0` 远高于 Brem 的 0.5 和 H 的 2.0 ——氧离子线的振子强度远大于轫致辐射连续谱在可见光波段的亮度。注水后 O 密度激增 → 尾焰从蓝白变为青绿主导。

### 6.3 H 层 — 粉色

```
core: (255,  80, 140) — 亮粉
tip:  (255,  40,  80) — 深红
```

**物理来源**: 氢 Balmer 系列在可见光区的四条线：

| 谱线 | 波长 | 颜色 | 相对强度 (Case B, T_e~10⁴K) |
|------|------|------|---------------------------|
| Hα (n=3→2) | 656.3 nm | 深红 | 100% (最强) |
| Hβ (n=4→2) | 486.1 nm | 青 | ~30% |
| Hγ (n=5→2) | 434.0 nm | 蓝紫 | ~15% |
| Hδ (n=6→2) | 410.2 nm | 紫 | ~8% |

人眼对 Hα (深红) + Hβ (青) 的混色感知为**粉/品红色**。这正是天文照片中发射星云 (如猎户座大星云 M42) 的特征颜色——HII 区的 Balmer 线辐射在人眼中就是粉红色。

**数据来源**: Balmer 系列波长来自 Rydberg 公式 `1/λ = R_H(1/2² − 1/n²)`。相对强度比例来自 Case B 复合理论 (Osterbrock & Ferland, *Astrophysics of Gaseous Nebulae*)。RGB 值由 Hα+Hβ 主波长混合调校——未做完整的光谱辐射传输计算。

### 6.4 紫色辉光 — 非物理补光

```
core: (180, 60, 255)
tip:  (120, 30, 200)
```

无物理依据。美术选择：它是 Brem 蓝 + H 粉的混合色，在三层都暗时代替它们的视觉角色。

### 6.5 Bloom 光晕 — 淡紫

```
tint: (180, 130, 255)
```

光晕颜色取 Brem 蓝白和 H 粉的中间色——无论喷流主体偏蓝 (纯氘) 还是偏粉/青 (注水后)，淡紫光晕都能与之协调。

---

## 7. 已知偷懒与简化 (仅尾焰本体)

### 维度/量级问题

| # | 问题 | 位置 | 严重程度 |
|---|------|------|---------|
| 1 | `densityNorm = 1e7` 纯调参旋钮, 无独立物理推导 | `JetExhaust.h:44` | ★★ |
| 2 | `Base_Area = R_e² × v_ex` 漏 π 因子, `n_H_raw` 量纲非数密度 | `JetExhaust.cpp:140` | ★ |
| 3 | `C_H/C_O/C_Br` 吸收激发率/跃迁概率/温度依赖等全部缺失物理 | `JetExhaust.h:47-49` | ★ |

### 美学简化 (有意为之)

| # | 问题 | 位置 | 严重程度 |
|---|------|------|---------|
| 4 | `p_H = p_O = p_Br = 3` 统一衰减指数, 消除层纹 (物理上各层应不同) | `JetExhaust.h:52-54` | ★ |
| 7 | 紫色辉光纯虚构 (已自述) | `JetExhaust.h:81-83` | ☆ |
| 8 | `glow.frag alpha × 0.3` 硬编码 | `glow.frag:20` | ☆ |

> **#5, #6 已于 2026-07-03 修复**: 三层现在各自使用独立的 `k_tan_Br/k_tan_O/k_tan_H`，轴向改为二次反比衰减 `1/(1+(z/L)²)`，不再需要 `coneAngleScale` 美学收窄。

### 物理层 (已在第 2 节详述)

| # | 问题 | 严重程度 |
|---|------|---------|
| 9 | `σ_collision = 1e-18 m²` 硬编码 | ★ |
| 10 | Kn_cont 不自洽 (基于连续流假设估算非连续流) | ★ |
| 11 | ionization degree α 用调和平均而非动力学速率 | ★ |
| 12 | T_mix 系数 0.4 半经验 | ★ |
| 13 | `Z_O = 2` 非 O 真实电荷态, 实为调参权重 | ☆ |

---

## 8. 调参指南

### 尾焰整体亮度/可见性
- **`kAlpha`** (默认 0.1) — 主控。增大 → 低功率也可见，减小 → 只有高功率可见
- **`densityNorm`** (默认 1e7) — 整体量级偏移。翻倍 ≈ 三层同时变亮 ≈ 1 档

### 各层相对亮度
- **`C_Br`** (0.5) — 纯氘工况下的蓝白核心
- **`C_H`** (2.0) — H Balmer 粉色
- **`C_O`** (5.0) — 注水后的青绿暴增程度。增大 → 注水时尾焰更青

### 尾焰长度
- **`p_H/p_O/p_Br`** (3.0) — 越大越短。>5 尾焰很紧凑；<2 尾焰很长
- **`I_min`** (0.001) — 截止阈值。越大越短
- **`L_min/L_max`** (2/20000) — 硬 clamp

### 尾焰锥角
- **`Theta_Frozen`** (0.035) — 最小锥角。高 frozenness 工况 (高空/低压) 的锥角
- **每层各自 `k_tan_Br/k_tan_O/k_tan_H`** — 由物理计算 (热速度/排气速度/frozenness)，不再人工收窄。H 最宽、Brem 中等、O 最窄

### Bloom 光晕
- **`bloomScale`** (4.0) — 光晕总亮度
- **`bloomRadiusBase/bloomRadiusPerUnit`** (1/10) — 光晕范围
- **`BloomRenderer::coreFraction`** (0.12) — 光晕 σ 与标称半径之比。越小 → σ越小 → 光晕越紧凑
- **`BloomRenderer::glowBrightness`** (1.0) — 全局倍率 (影响所有使用 BloomRenderer 的光源)

### 颜色
- **Brem/H/O core/tip** — 在 `JetExhaust.h:69-78` 直接改
- **Bloom 光晕色** — `JetExhaust.cpp:311` `src.tint` (淡紫 `{180,130,255}`)
- **紫色补光** — `JetExhaust.h:82-84`

---

## 9. 玩家引擎参考工况

默认参数 (`throttle=1.0, afterburner=0`) 巡航状态：

| 参数 | 典型量级 | 来源 |
|------|---------|------|
| P_fus | ~6.25×10¹⁰ W | Player::enginePower |
| T_keV | ~20 keV | PI 温度目标 |
| P | ~100 MPa | `√1.0 × 100MPa` |
| m_dot_plasma | ~10⁻⁴–10⁻² kg/s | 逃逸率 |
| m_dot_water | 0 (无加力) | afterburner=0 |
| v_ex | ~200–2000 km/s | Kn 桥接 |
| F_thrust | ~10⁵–10⁷ N | m_dot × v_ex |
| T_mix | ~10⁵–10⁷ K | computeMixture |
| frozenness | ~0.01–0.5 | Kn/(Kn+0.1) |

注水加力 (`afterburner → 1`) 的连锁效应：

```
水注入 → T_mix ↓ (电离吸热) → v_ex ↓ (P_avail 被电离分摊)
      → m_dot_total ↑↑ → F_thrust ↑ (m_dot 主导)
      → n_O ↑↑ → I₀_O 暴增 → 尾焰变青绿、变短、变亮
      → frozenness ↑ (密度↑ → Kn↓ → 连续流)
```

---

## 10. 测试键位 (发布前删除)

| 键 | 参数 | 代码 |
|----|------|------|
| I / J | kAlpha ± | `Player.cpp:233-237` |
| O / K | C_H ± | `Player.cpp:239-243` |
| 控制台 0.5s 打印 | kAlpha, C_H, densityNorm, T_mix, v_ex, m_D, m_W | `Player.cpp:247-253` |

---

*文档最后更新: 2026-07-03*
*基于代码: shader plume 二次反比轴向衰减 + 每层独立 k_tan + shader 优化 (early exit, invL2, dot-instead-of-length)*
*覆盖范围: Reacter → FusionNozzle → FusionEngine → JetExhaust → exhaust_plume.frag + glow.frag + batch_blur.frag + exhaust_impinge.frag*
*不覆盖: Enemy/Missile 尾焰, 曳光弹, 溅射渲染, 面积杀伤 (均未完成修正)*
