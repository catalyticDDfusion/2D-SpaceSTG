# CLAUDE.md — Space STG

## 项目身份

**Space STG** 是一款基于 C++17 + SFML 3.1.0 的 2D 俯视角太空射击游戏（STG = Shooting Game）。核心特色是**火箭物理模拟**——所有运动实体（玩家、敌人、导弹）均基于推力、推进剂消耗、聚变引擎功率等真实物理量驱动，而非简单的速度叠加。

- **构建系统:** CMake (MinGW Makefiles)
- **渲染/音频:** SFML 3.1.0（已 vendored 在 `SFML-3.1.0/`）
- **代码规模:** ~5,500+ 行 C++，80+ 个源文件
- **最近重构:** Cmd/Entity 分层 + 状态机重写 + UI 组件化 + 系统子目录重组（2026-07）

---

## 目录结构

```
space_stg/
├── src/main.cpp                   # 入口：窗口1600x1200、音效预加载、启动Game
├── src/core/
│   ├── Game.h / Game.cpp          # 游戏外壳：持有窗口引用+状态机+主循环
│   ├── StateMachine.h / .cpp      # 状态栈：push/replace/pop，延迟执行防迭代器失效
│   ├── IGameState.h               # 状态基类（策略模式）：onEnter/Exit/Pause/Resume+update/render
│   ├── Body.h / Body.cpp          # ★ 纯运动学基类：Euler积分、力/力矩累加、AngularMode(None/Direct/Simulated)
│   ├── WorldContext.h             # 统一更新上下文：player/bullets/missiles/enemies指针聚合
│   ├── EntityId.h                 # 实体唯一ID + EntityType枚举（替代裸指针引用）
│   └── Utility.h / Utility.cpp    # 共享字体(单例)、WASD输入向量、鼠标偏移
├── src/entities/                  # 通用战斗实体（非舰船专用）
│   ├── Rocket.h / Rocket.cpp      # ★ 化学/核热推进基类：Config{推力/Ve/推进剂} + ThrustResult + throttle控制
│   ├── Bullet.h / Bullet.cpp      # 子弹：直线飞行、6秒自毁、曳光拖尾（自声明bloom）
│   └── Missile.h / Missile.cpp    # 导弹：PP+PN混合制导、核战斗部爆炸、比例导引
├── src/entity/                    # 舰船实体（执行层）
│   ├── ShipPlayer.h / .cpp        # ★ 玩家飞船：接收ShipCommand→执行→产出TelemetrySnapshot
│   └── ShipEnemy.h / .cpp         # ★ 敌舰：接收ShipCommand→执行→产出TelemetrySnapshot（AI在EnemyCmd）
├── src/cmd/                       # 指令层（输入→ShipCommand）
│   ├── ShipCommand.h              # ★ 纯数据：推力/旋转/主炮/导弹/反应堆/雷达/ECM 指令
│   ├── ShipCapabilities.h         # ★ 飞船能力清单（从ShipConfig自动生成）
│   ├── PlayerCmd.h / .cpp         # ★ 人类玩家指令：读InputSnapshot+UICommand→产出ShipCommand
│   └── EnemyCmd.h / .cpp          # ★ AI指令：读TelemetrySnapshot+战场状态→产出ShipCommand
├── src/shipyard/                  # 舰船配置与工厂
│   ├── ShipConfig.h               # ★ 舰船配置（纯数据）：引擎/武器/装甲/传感器/乘员/碰撞箱
│   └── PrefabShips.h / .cpp       # 预制舰船库：PlayerStandard() / EnemyStandard()
├── src/states/                    # 游戏状态（策略模式）
│   ├── PlayingState.h / .cpp      # ★ 游戏本体：持有ShipPlayer/Enemy/Bullet/Missile/UI/系统
│   ├── MainMenuState.h / .cpp     # 主菜单状态
│   ├── PausedState.h / .cpp       # 暂停浮层（透明状态，覆盖PlayingState）
│   └── SettingsState.h / .cpp     # 设置页面（占位）
├── src/system/
│   ├── armor/                     # 装甲子系统
│   │   ├── ArmorMaterial.h / .cpp # ★ 5种复合装甲方案 + DamagePacket + ApplyDamageToPlate
│   │   ├── ArmorPlate.h           # ArmorPlate/ModuleDef/HullSection/ModuleSpec纯数据结构
│   │   └── ArmorSystem.h / .cpp   # ★ 装甲系统：层管理/甲片/模块/射线求交/范围伤害
│   ├── fluid/                     # 流体子系统
│   │   ├── Tank.h                 # 储罐：FluidType(Deut/H2O/Coolant)+优先级+reserve
│   │   └── FluidSystem.h / .cpp   # ★ 全舰流体分配：draw/reload/多罐优先级排序
│   ├── propulsion/                # 推进子系统
│   │   ├── FusionEngine.h / .cpp  # ★ 聚变引擎：封装Reacter+Nozzle+独立氘/水质量流率
│   │   ├── PropulsionSystem.h / .cpp # ★ 推进系统：统一接口封装FusionEngine+FluidSystem交互
│   │   └── JetExhaust.h / .cpp    # ★ 尾焰渲染器：连续函数plume+Cauchy光晕
│   └── weapon/                    # 武器子系统
│       ├── AmmoType.h             # 弹种定义（纯数据）：速度/伤害/质量/穿透等级/颜色
│       ├── Gun.h / .cpp           # 武器基类：射速冷却+弹药槽切换
│       ├── Magazine.h / .cpp      # 弹匣：多槽弹药管理
│       ├── Ciws.h / .cpp          # CIWS近防系统：拦截来袭导弹的自动炮台
│       ├── AmmoDistributor.h / .cpp # ★ 全舰弹药分配：子弹/导弹消费者注册+统一请求
│       ├── MissileAmmoType.h      # 导弹弹种定义 + LaunchCommand + GuidanceMode/FuzeMode枚举
│       ├── MissileLauncher.h / .cpp # ★ 导弹发射器：弹药源绑定+tryLaunch
│       ├── MissileMagazine.h      # 导弹弹药库（多槽混装）
│       └── warhead/               # 战斗部
│           ├── Warhead.h          # 战斗部基类：detonate()+onKineticImpact()
│           └── NuclearWarhead.h / .cpp # 核战斗部：yield+plasma+etaKinetic+爆炸半径
├── src/world/                     # 世界系统
│   ├── Nagv.h / Nagv.cpp          # ★ 导航算法库：PP/PN/IPN/轨道AI/预判瞄准
│   ├── aimBox.h / aimBox.cpp      # 屏幕目标指示器：括号框+预瞄三角+点击锁定+锁定标记
│   ├── SensorTrack.h              # 威胁航迹数据：sinTheta判定+timeToClosest排序
│   ├── TrackStore.h / .cpp        # ★ 航迹存储器：增量刷新+远离剔除(closingSpeed<0)
│   ├── FireBatch.h / .cpp         # ★ 打击批次：全灭才补发，全局批次计数
│   ├── FireControl.h / .cpp       # ★ 火控总指挥：TrackStore+CIWS+批次拦截+ASM+核弹
│   ├── effects.h / effects.cpp    # 全局粒子系统（单例）
│   ├── Bloom.h / Bloom.cpp        # ★ 通用光晕渲染器：逐源+批量RT
│   ├── AreaDamage.h / .cpp        # 尾焰锥内伤害：O/H角度加权+1/r²衰减+烧蚀粒子
│   ├── ExhaustImpingement.h / .cpp # 喷流烧蚀：能流→亮度+动压→长度
│   ├── SimpleExhaustRenderer.h / .cpp # ★ 批量尾焰渲染器：RT+blur（敌舰用，3 draw calls）
│   ├── ArmorCollision.h           # 装甲碰撞工具
│   ├── WaveManager.h / .cpp       # 敌人波次管理
│   └── music.h / music.cpp        # 音效+背景音乐播放器（单例）
├── src/ui/                        # UI系统
│   ├── Page.h                     # 抽象页面基类（菜单/暂停）
│   ├── MainMenuPage.h / .cpp      # 主菜单页面
│   ├── PausePage.h / .cpp         # 暂停页面
│   ├── Ui.h / Ui.cpp              # ★ GameUI：HUD编排（3个Panel+Instrument+Control）
│   ├── Widget.h / Widget.cpp      # UI组件库：TextRender、Button、slider
│   ├── core/                      # ★ 新UI核心抽象
│   │   ├── TelemetrySnapshot.h    # ★ 遥测快照（纯数据）：游戏→UI单向数据流
│   │   ├── Instrument.h           # 显示元素基类（只读）：bind(snap)+render()
│   │   ├── Control.h              # 输入元素基类（只写）：handleEvent→CommandQueue
│   │   ├── Panel.h / .cpp         # 布局容器：管理Instrument+Control集合
│   │   └── CommandQueue.h         # UI命令队列：UI→Cmd层的单向数据流
│   └── layout/
│       └── DefaultLayout.h        # HUD布局常量：坐标/间距/字体/颜色
├── addon/
│   ├── system.md                  # "TorchDrive" 装甲碰撞系统设计文档（未实现）
│   └── fusion/                    # 独立聚变堆模拟器（已通过FusionEngine接入Player）
│       ├── fusion.hpp / .cpp      # 0D聚变等离子体模型（Bosch-Hale反应率、PI双回路控制）
│       ├── nozzle.hpp / .cpp      # 喷管排气分析（Knudsen桥接、推力/比冲计算）
│       └── fusion.md              # 聚变模块完整文档
├── SFML-3.1.0/                    # Vendored SFML二进制分发包
│   ├── include/SFML/              # 头文件(Audio/Graphics/Window/System)
│   ├── lib/                       # 静态库(.a)
│   └── bin/                       # 运行时DLL
├── assets/                        # 资源目录: 纹理/音效 + 4 个 GLSL shader
├── output/                        # 编译产物 + arial.ttf + sfml dll
└── CMakeLists.txt                 # 构建：C++17, GLOB_RECURSE src/*.cpp, 链接5个sfml模块
```

---

## 核心架构：Cmd/Entity 分层

```
┌──────────────────────────────────────────────────────────┐
│                     PlayingState                          │
│  ┌─────────────┐  ┌──────────────┐  ┌─────────────────┐  │
│  │  PlayerCmd   │  │   EnemyCmd   │  │  UI (GameUI)    │  │
│  │  (输入→命令)  │  │  (AI→命令)   │  │  (显示+输入)    │  │
│  └──────┬───────┘  └──────┬───────┘  └────────┬────────┘  │
│         │ ShipCommand     │ ShipCommand       │            │
│         ▼                 ▼                    │            │
│  ┌─────────────┐  ┌──────────────┐            │            │
│  │ ShipPlayer  │  │  ShipEnemy   │◄───UICommand│            │
│  │ (执行层)    │  │  (执行层)    │             │            │
│  └──────┬──────┘  └──────┬───────┘             │            │
│         │ snapshot()     │ snapshot()          │            │
│         ▼                 ▼                    ▼            │
│  ┌──────────────────────────────────────────────────────┐  │
│  │            TelemetrySnapshot (只读数据)               │  │
│  └──────────────────────────────────────────────────────┘  │
└──────────────────────────────────────────────────────────┘
```

**核心原则：**
- **Cmd层**（输入→命令）：读原始输入/AI决策，产出`ShipCommand`。不持有子系统引用，不调用游戏逻辑。
- **Entity层**（执行）：接收`ShipCommand`→验证→执行→产出`TelemetrySnapshot`。不读键盘/鼠标，不读UI。
- **UI层**（显示+输入）：`Instrument`只读`TelemetrySnapshot`渲染；`UIControl`只写`CommandQueue`→Cmd层消费。
- **数据流单向**：`Input→Cmd→ShipCommand→Entity→TelemetrySnapshot→UI→UICommand→Cmd`

### ShipCommand（纯数据，无依赖）

```cpp
struct ShipCommand {
    float thrustRequest;          // W键: 推力启用标志
    float throttleTarget;         // Z/X键: 油门目标 (0.25..4.0)
    float afterburnerTarget;      // LShift/LCtrl: 加力目标 k
    bool  shiftHeld;              // Shift物理按下 (控制注水)
    sf::Vector2f thrustDirection; // 推力方向 (世界坐标)
    float turnRequest;            // -1..1 左/右转
    sf::Vector2f aimDirection;    // 船头指向目标
    FireGun fireGun;              // 主炮: active + aimPoint
    LaunchMissile launchMissile;  // 导弹: target + guidanceMode + fuzeMode + salvoSize
    ReactorCmd reactor;           // 反应堆: STARTUP/STANDBY/COMBAT/SHUTDOWN/DEPRESS
    RadarCmd radar;               // 雷达（未来）
    ECMCmd ecm;                   // 电子战（未来）
};
```

### 舰船配置到能力推导

```
ShipConfig (PrefabShips::PlayerStandard())
    │
    ├──▶ ShipPlayer/ShipEnemy 构造函数 — 组装子系统
    │
    └──▶ ShipConfig::toCapabilities()
            │
            └──▶ ShipCapabilities — Cmd层据此决定哪些按键有效/AI策略
```

---

## 实体继承树（更新）

```
Body (纯运动学: Euler积分 + 力/力矩累加 + AngularMode)
├── Rocket (化学/核热推进: thrust()+propellant消耗)
│   ├── ShipEnemy (执行层: executeCommand()+snapshot())
│   └── Missile (PP+PN制导 + 核战斗部 + Swept AABB碰撞)
└── ShipPlayer (执行层: executeCommand()+snapshot(), 使用PropulsionSystem)
```

**AngularMode:**
- `None` — 无角运动（Missile）
- `Direct` — AI直接写角度（ShipEnemy）
- `Simulated` — 角加速度→角速度→角度（ShipPlayer，物理旋转）

---

## 游戏状态机

```
StateMachine (状态栈)
│
├── [栈底] MainMenuState  ← 启动时push
│   ├── [Start Game] → replace(PlayingState)
│   ├── [Settings]   → push(SettingsState)
│   └── [Exit]       → window.close()
│
├── PlayingState  ← 游戏本体
│   ├── [Esc] → push(PausedState)  ← 透明状态覆盖
│   └── [Settings] → push(SettingsState)
│
├── PausedState (isTransparent=true)  ← 浮层
│   ├── [Resume] → pop()
│   └── [Return to Menu] → replace(MainMenuState)
│
└── SettingsState  ← 设置浮层
    └── [Back] → pop()
```

**安全机制：** 所有状态切换（replace/push/pop）延迟到当前帧dispatch结束后执行，防迭代器失效。

---

## 每帧流程（PlayingState::update）

1. **input → Cmd**: `InputSnapshot::capture()` + `m_playerCmd.build()` → 产出 `ShipCommand`
2. **AI → Cmd**: `m_enemyCmd.build(telemetry, playerPos, ...)` → 产出 `ShipCommand`
3. **Cmd → Entity**: `ShipPlayer::executeCommand(cmd)` / `ShipEnemy::executeCommand(cmd)`
4. **物理更新**: ShipPlayer/ShipEnemy/Bullet/Missile各`updatePhysics(dt)`
5. **CIWS**: 扫描来袭导弹，预判射击
6. **尾焰伤害**: `ShipPlayer::applyExhaustDamage()` — AreaDamage锥内伤害+烧蚀粒子
7. **碰撞检测**: `processCollisions(dt)` — 导弹 Swept AABB 粗筛 → 装甲线段求交；子弹 vs 装甲
8. **清理**: `cleanupDeadEntities()`
9. **遥测→UI**: `m_ui.update(player->snapshot())`
10. **渲染**: world层→UI层

---

## 子系统架构

### 推进系统（PropulsionSystem → FusionEngine）

```
PropulsionSystem (统一推进接口，ShipPlayer使用)
  ├── FusionEngine (addon/fusion 封装)
  │   ├── Reacter: 0D等离子体 + PI双回路控制 + 四模式(SHUTDOWN/STARTUP/STEADY/DEPRESS)
  │   └── FusionNozzle: Knudsen桥接 + 水注入冷却
  ├── FluidSystem: 氘/水消耗查询
  └── JetExhaust: 尾焰渲染（连续函数plume + Cauchy光晕）
```

**ShipPlayer** 使用 `PropulsionSystem`（完整聚变引擎），**ShipEnemy** 继承 `Rocket`（简化化学/核热公式）。

### 武器系统

```
ShipPlayer / ShipEnemy
  ├── AmmoDistributor (全舰弹药总管)
  │   ├── Magazine (子弹弹药库，多槽)
  │   └── MissileMagazine (导弹弹药库，多槽混装)
  ├── Gun → 绑AmmoDistributor consumer → 射速冷却 → 生成Bullet
  ├── MissileLauncher → 绑AmmoDistributor consumer → tryLaunch() → 生成Missile
  └── Ciws → 扫描来袭导弹 → 预判射击 → 拦截
```

**MissileAmmoType** 定义导弹弹种（HVAR等）：弹体参数+战斗部+默认发射指令+生存性。

### 装甲系统（ArmorSystem）

```
ArmorSystem (一艘船的全部防护)
  ├── LayerInfo[] — 多层装甲（惠盾/主甲/内衬等）
  │   ├── ArmorPlate[] — 层内甲片（线段碰撞）
  │   └── 层属性: name + defaultScheme + defaultThickness + reflective
  ├── ModuleDef[] — 内部模块（乘员/弹药库/储罐/反应堆/炮座等）
  │   └── 每个模块独立装甲（不继承外层）
  └── 世界变换: SetPosition/SetRotation/Move + WorldToLocal/LocalToWorld
```

**伤害结算** (ApplyDamageToPlate):
1. 能量结算 → 热抗性折扣 + 热→冲量转换
2. 冲量结算 → 三区间：忽略/降韧/直接破碎
3. 平缓 → hpRatio < toughnessRatio时同步衰减

**ArmorSchemes**（5种预复合）:

| 材料 | ρ kg/m³ | eFail MJ/kg | vSpall m/s | 热抗性 | 等级 |
|------|---------|------------|------------|--------|------|
| C-C 复合 | 1700 | 2.5 | 55 | 0.20 | 2 |
| 陶瓷复合 | 2200 | 2.0 | 48 | 0.00 | 3 |
| 芳纶层压 | 1350 | 3.5 | 78 | -0.50 | 1 |
| 钢复合 | 6000 | 1.0 | 42 | -1.00 | 2 |
| 铝合金 | 2500 | 1.2 | 52 | -2.00 | 1 |

### 流体系统（FluidSystem）

```
FluidSystem (全舰流体分配)
  ├── Tank[] — 多储罐（Deut/H2O/Coolant）
  │   ├── priority (0=优先消耗, 1=常规, 2=应急)
  │   ├── reserve (应急保留量)
  │   └── isAlive (模块损伤标记)
  ├── draw(type, amount) — 按优先级+填充率排序抽取
  └── reload(type, amount) — 按优先级降序+空罐优先补充
```

---

## 渲染管线

### 尾焰渲染

| 系统 | 使用者 | 渲染方式 |
|------|--------|----------|
| **JetExhaust** (exhaust_plume.frag) | ShipPlayer | 连续函数plume：三层(Br/O/H)各自k_tan+1/(1+(z/L)²)轴向+Cauchy光晕 |
| **SimpleExhaustRenderer** (batch_blur.frag) | ShipEnemy | RT批量：渐变三角形→Cauchy模糊→additive合成（3 draw calls） |
| **ExhaustImpingement** (exhaust_impinge.frag) | 敌舰被烧蚀 | 能流→亮度(√)+动压→长度(√)，O→H角度加权 |

### Bloom 通用光晕（BloomRenderer）

- **逐源** (glow.frag): 大光源（引擎尾焰）— Cauchy长尾, 白核→淡紫
- **批量点** (batch_blur.frag): 数百小光源（曳光弹）— RT+3×3 Cauchy模糊
- **批量线**: 曳光弹拖尾 — prevPos→position连线

### 粒子系统（ParticleSystem / Effects）

全局单例，支持：位置抖动、扩散角、速度/寿命/尺寸方差、旋转、自动清理。

---

## 导航算法（Nagv.cpp）

- **PP (Pure Pursuit):** 直接飞向目标
- **PN (Proportional Navigation):** 拦截航线，垂直于视线角速度
- **改进PN (IPN):** 消除LOS方向相对速度分量（最有效的拦截算法）
- **轨道AI (EnemyCmd使用):** 径向场(距离吸引/排斥→最优750m)+切向场(绕飞)+线性阻尼(速度匹配)
- **预判瞄准:** 二次方程求解拦截点，用于CIWS和敌人射击

---

## 战斗模型

- **动能子弹:** 视觉飞行轨迹 + 命中时构造 `DamagePacket::Kinetic(½mv², mv)` 结算
- **制导导弹:** 物理飞行 + PP/PN混合制导 + 核战斗部(扩散白圈，1.5s衰减)
- **CIWS近防:** 扫描→优先最近威胁→预判射击→拦截导弹
- **撞击伤害:** 敌人直接碰撞玩家

### 威胁航迹系统（TrackStore）

```
TrackStore (每舰一个实例)
  refresh() 三步:
    1. 清理死导弹 + 拦截弹（拦截弹不进入威胁筛查，防止正反馈）
    2. 更新存量航迹运动参数（closingSpeed, sinTheta, timeToClosest...）
    2b. ★ 剔除正在远离的航迹（closingSpeed < 0 → 不再构成威胁）
    3. 追加新威胁（sinTheta < phi && t_closest >= 0 && relSpeed >= 100）
```

- **威胁判定**: `sinTheta = |cross(relPos, relVel)| / (|relPos|·|relVel|)`，`sinTheta < phi` 即在碰撞航线上
- **远离剔除**: 一旦 `closingSpeed < 0`（导弹已飞越/正在离开），航迹移除，停止消耗拦截弹
- **拦截弹互锁防护**: `isInterceptor()` 的导弹不进入 TrackStore，防止双方互射拦截弹正反馈

### 批次拦截系统（FireBatch + FireControl）

```
FireControl::evaluate():
  updateBatches(allMissiles) → 清理死批次 → decGlobalBatches
  for each threat (按TTI排序):
    if 本舰已有活跃批次 → skip
    if 全局批次数 >= maxBatchesGlobal → skip
    → FireBatch(id, target, batchSize) → incGlobalBatches → launcher.submitBatch()

FireBatch::update(allMissiles):
  扫描 batchId 匹配的导弹，统计 alive（!isDoomed && !isDead）
  totalCount 发全部发射 && alive == 0 → 批次死亡
```

- **Config**: `maxBatchesPerShip=1, maxBatchesGlobal=2, batchSize=2`
- **isDoomed()**: `m_targetDied || m_wastedTimer > 0.f` — 当帧立刻解除锁定，不等 3s 销毁
- **全局计数器**: `s_globalBatches[ownerType][target]`，跨舰共享—防止多舰对同一目标超发
- **悬空指针保护**: `updateBatches()` 在 `cleanupDeadEntities` 的 `remove_if` 之前调用，确保目标指针仍有效
- **发射器 FIFO**: `MissileLauncher` 队列 `deque<LaunchCommand>`，`submitBatch()` 展开为 N 个入队

### 导弹碰撞（Swept AABB）

```cpp
GetSweptAABB(float dt):
  halfExtent = bodyLength * 2.f;                    // 最小半宽 (当前 4m)
  halfW = max(halfExtent, |velocity.x * dt|);        // 慢轴保底
  halfH = max(halfExtent, |velocity.y * dt|);
  AABB = [min(pos, pos+vel*dt)-half, max(pos, pos+vel*dt)+half]
```

- 半宽取自 `bodyLength`（弹种配置），加新弹种自动适配
- 弹长 2m → 半宽 4m，旋转任意角度 AABB 都能兜住
- 粗筛后进入装甲线段求交（`LineSegmentIntersect`）精确判定

### 点击锁定（AimBox 前端命中检测）

- **屏幕空间固定半径**: `hitTest(screenPos)` 遍历帧内缓存的全部敌人屏幕投影，距离 < 30px 命中
- **与缩放无关**: 30px 固定像素半径，放大缩小都不影响判定
- **锁定标记**: `EnemyAimBox::drawLockMarker()` — 静态倒三角 ▼，绘制在锁定目标的 AimBox 上方
- **帧缓存**: `beginHitFrame()` / `feedHitTarget()` 在 render 循环中重建，`hitTest` 遍历缓存

### 伤害系统（能量+冲量双轨）

所有伤害统一用焦耳(J)和牛·秒(N·s)计量。详见 `ArmorMaterial.h`。

**DamagePacket** — 一次伤害事件：
- `energy_J`：沉积能量 (J)
- `impulse_Ns`：冲量 (N·s)
- `type`：DT_Kinetic / DT_Exhaust / DT_Nuke

**结算流程** (ApplyDamageToPlate):
1. **能量结算** — `E_absorbed = E × (1-thermalResist)`, 产生 `bonusI = E_absorbed × k_convert` (热→冲量转换)
2. **冲量结算** — 三区间: `<5% I_max` 忽略 / `5%~80%` 降韧 / `>80%` 直接破碎
3. **平缓** — `if hpRatio < toughnessRatio: toughnessRatio = hpRatio`

### 尾焰 AreaDamage（O/H 角度加权）

**Energy分配**: `E_to_target = E_total × targetAngSpan/(2×θ_H) × coneFrac`
**射线跨度**: ±θ_H (氢锥), 氧层内 w=1.0, 氢区 w = 1/(1+100×((|α|-θ_O)/Δθ)²) → 边界~0.01
**z轴衰减**: `1/(θ_O × dist)` (小角度 tan≈θ)
**锥角预筛**: 目标中心与喷流夹角 > 1.5×θ_H 时跳过
**烧蚀粒子**: 随机生成, pExpect = absorbed × 1e-4, 小数部分按概率roll

---

## 玩家操作

| 按键 | 功能 |
|------|------|
| 鼠标移动 | 瞄准（船体指向鼠标） |
| 左键 | 发射子弹 |
| W + 鼠标方向 | 推力前进 |
| Q / E | 左/右旋转 (最大240°/s) |
| LShift / LCtrl | 油门增减 (0.1x–2.0x) |
| Z / X | 加力燃烧室增减 |
| C | 发射导弹（锁定最近敌人） |
| 滚轮 | 缩放视野 (0.2x–20x) |
| Esc | 暂停 |

---

## 构建与运行

```bash
cd build
cmake .. -G "MinGW Makefiles"      # 首次配置
cmake --build . -j 8               # 编译
./main.exe                         # 运行
```

**依赖:** SFML 3.1.0（已 vendored，无需系统安装）、MinGW-w64、CMake ≥ 3.10

**运行时资源:** 期望在 `assets/` 找到 `arial.ttf`, `hero.png`, `shoot.ogg`, `hit.ogg`, `launch.ogg`, `ciws.ogg`, `nuke.ogg`, `thrust.ogg`, `bgm.ogg`（当前实际在 `output/` 目录下）

---

## Shader 清单

| 文件 | 用途 | 关键公式 |
|------|------|----------|
| `assets/exhaust_plume.frag` | 尾焰连续函数 | 三层各自`k_tan`+轴向`1/(1+(z/L)²)`+横向`(1-(d/σ)²)²`+early exit |
| `assets/glow.frag` | 逐源光晕 | Cauchy `1/(1+d²/σ²)`, `dot()`替`length()`, d²复用 |
| `assets/batch_blur.frag` | RT批量模糊 | 3×3 Cauchy核, `invSigma2`预计算 |
| `assets/exhaust_impinge.frag` | 尾焰烧蚀 | 前半圆平方空间+尾锥线性衰减, 三角核`(1-(d/σ)²)²` |

所有shader均为GLSL 1.20兼容(SFML)。batch_blur.frag需纹理采样，其余无纹理绑定。

---

## 已知问题 / 待完成

- [ ] **assets/ 为空** — 资源文件实际分散在output/和build/中，需统一管理
- [ ] **addon/fusion/** — 已通过FusionEngine接入ShipPlayer，ShipEnemy仍用简化Rocket公式
- [ ] **Enemy 纹理缺失** — ShipEnemy当前用矩形色块渲染，无纹理
- [ ] **Settings 页面** — SettingsState存在但为占位实现
- [ ] **惠盾碎片云衰减** — 外层惠盾被击穿后，碎片云对主甲的冲击衰减未实现
- [ ] **eFail 偏高 ~5×** — 板甲能量容量偏大约5倍，需除以5使AP子弹2~4发击穿
- [x] **装甲双轨伤害** — 能量(J)+冲量(N·s)双轨，5种复合方案，ArmorNode多层节点，模块独立装甲
- [x] **dt 爆炸** — Game::run()已加dt cap 0.1s，FusionEngine steps上限50
- [x] **窗口resize** — uiView/gameView在Resized事件中重建，letterbox viewport同步
- [x] **尾焰渲染** — 每层独立k_tan+二次反比轴向衰减+early exit优化
- [x] **尾焰伤害** — O/H角度加权，1/r²双维度衰减，锥角预筛，烧蚀粒子随机生成
- [x] **Bloom泛光** — 通用BloomRenderer替代旧Gaussian blur管线
- [x] **曳光弹** — Bullet自声明光晕+prevPos→position连线拖尾
- [x] **烧蚀视觉** — ExhaustImpingement (exhaust_impinge.frag)，能流→亮度+动压→长度
- [x] **Cmd/Entity分层** — 输入/AI→ShipCommand→Entity→TelemetrySnapshot单向数据流
- [x] **状态机重写** — 栈式StateMachine+延迟执行+透明状态(Paused/Settings浮层)
- [x] **UI组件化** — Instrument(只读)/Control(只写)/Panel(布局)/CommandQueue
- [x] **ShipConfig配置化** — 舰船由纯数据配置组装，PrefabShips工厂
- [x] **系统子目录重组** — armor/fluid/propulsion/weapon/子系统独立目录+世界系统移至world/
- [x] **拦截弹正反馈** — TrackStore 剔除拦截弹（isInterceptor），防止双方互射
- [x] **批次拦截体系** — FireBatch 批次管理，全灭才补发，全局批次计数
- [x] **TrackStore 远离剔除** — closingSpeed < 0 的导弹自动移除航迹
- [x] **导弹碰撞 AABB** — Swept AABB（半宽 = max(2×弹长, |v·dt|)），替代魔法数 ±1.5f
- [x] **点击锁定** — AimBox 屏幕空间 30px 固定半径命中检测，LockIndicator 归入 EnemyAimBox

## 稳定性 & 调试

- **deltaTime cap**: `Game::run()` 中 `dt = min(clock.restart(), 0.1f)`，失焦回来最多模拟100ms
- **反应堆子步**: `runReactorSteps` steps上限50，dt=0.1s时50步×2ms=匹配PI控制器τ=1ms
- **测试键位** (PlayerCmd/ShipPlayer, 发布前删除):
  - `I`/`J` — kAlpha ±
  - `O`/`K` — C_H ±
  - 控制台每0.5s打印当前值
  - `main.cpp` 有 `AllocConsole()` 分配控制台

---

## addon/ 补充模块

### TorchDrive（system.md）

装甲碰撞系统设计——基于线段的飞船装甲模拟：
- `Armor`类：装甲片(线段)+内部模块，支持世界变换、关联销毁
- `CollisionSystem`：AABB粗筛→Cramer法则精确求交→穿透逐层判定
- 声明式舰船配置（`HullSection[]`+`ModuleSpec[]`数组）

### Fusion Reactor（fusion/）

独立C++17聚变堆模拟器（~1,700行实现）：
- 0D D-fueled聚变等离子体模型（Bosch-Hale 1992反应率）
- 粒子平衡+能量平衡ODE
- 双回路PI控制器（温度+压力）
- 四模式运行：SHUTDOWN/STARTUP/STEADY/DEPRESS
- 喷管模型（FusionNozzle）：Knudsen桥接、水注入冷却、推力/比冲计算
- CLI四种运行模式：批量扫描、单点、启动爬升、全推进循环
