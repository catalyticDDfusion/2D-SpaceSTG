# Space STG — 项目总结

> **UI 重做（2026-10）**：整体改为「单色纸白 + 单一信号红 + 近黑底」的指挥台风格。
> 主菜单 / 选关 / 简报 / 暂停 / 结算 / 设置统一使用 1707×1067 逻辑画布（高 DPI 下整页等比放大）；
> HUD 重排为细发丝线 + 小号大写标签；反应堆模式列并入左上 REACTOR 栏位（折线图右侧）；选关卡新增 OBJECTIVES / DEPLOYMENT；
> 设置页移除旧 UI Palette 调试区块，改为 DISPLAY / AUDIO / CONTROLS。新增 `src/ui/UiTheme.*` 与 `src/ui/MenuList.*`。

## 项目身份

**Space STG** 是一款基于 C++17 + SFML 3.1.0 的 2D 俯视角太空射击游戏（STG = Shooting Game）。核心特色是**刚体物理模拟**——所有运动实体（玩家、敌人、导弹）均以质心/转动惯量/力矩/冲量驱动：推进在喷管作用点施力（力臂产生力矩），转向由**固定扭矩动量轮**驱动，质量/质心/惯量随燃料实时变化；没有"魔法"直接改写位置/速度/角速度。

- **构建系统:** CMake (MinGW Makefiles)
- **渲染/音频:** SFML 3.1.0（已 vendored 在 `SFML-3.1.0/`）
- **代码规模:** `src/` 18,702 行 / 198 个文件（不含 `addon/` 与 SFML）
- **最近重构:** Cmd/Entity 分层 + 状态机重写 + UI 组件化 + 系统子目录重组 + **刚体物理升级**（质心/惯量/力矩 + 固定扭矩动量轮，2026-08）+ **碰撞物理模块化**（PlayingState 抽出到 SolidImpact/ShipShipCollision，2026-09）+ **关卡入口流程**（主菜单→选关→游戏，Playing 根状态进入，2026-09）+ **残骸白菱形瞄准框**（debrisBox 中立指示，2026-09）+ **内容资产归位**（`data/`/`assets/` 迁回仓库根 + CMake 同步，2026-09）+ **尾焰伤害 V2**（单一氢半角 + 余弦钟形角向分布 + 饱和沿程；**射线密度与核弹对齐**，2026-09）+ **帧序统一**（tick 内单一位姿基准：`update` 算力 → `render` 画同一状态 → `updateKinematics` 帧末推进；删掉 `2*dt` 扫掠余量、二次鼠标换算、`Camera::snapTo` 等补偿，2026-09）

---

## 目录结构

```
space_stg/
├── src/main.cpp                   # 入口：窗口1600x1200、音效预加载、启动Game
├── src/core/
│   ├── Game.h / Game.cpp          # 游戏外壳：持有窗口引用+状态机+主循环
│   ├── StateMachine.h / .cpp      # 状态栈：push/replace/pop，延迟执行防迭代器失效
│   ├── IGameState.h               # 状态基类（策略模式）：onEnter/Exit/Pause/Resume + update/render/updateKinematics
│   ├── Body.h / Body.cpp          # ★ 刚体力学核心：position即质心、绕质心转动惯量、力矩/冲量→角速度、
│   │                              #   applyForceAt(作用点施力→力矩)/applyImpulseAt(角冲量Δω=r×J/I)、
│   │                              #   AngularMode(None/Simulated)、Euler积分
│   ├── EntityId.h                 # 实体唯一ID + EntityType枚举（替代裸指针引用）
│   ├── GameSettings.h / .cpp      # 持久化设置（data/settings.txt：相机 look-ahead 等）
│   ├── Constants.h                # 全局常量（Const::PI 等）
│   └── Utility.h / Utility.cpp    # 共享字体（单例）
├── src/entities/                  # 通用战斗实体（非舰船专用）
│   ├── Rocket.h / Rocket.cpp      # ★ 化学/核热推进基类：Config{推力/Ve/推进剂} + ThrustResult + throttle控制
│   ├── Bullet.h / Bullet.cpp      # ★ 投射物：Material* + 半径 + 长度 → 质量推导, 穿透后缩短, 曳光拖尾
│   └── Missile.h / Missile.cpp    # 导弹：PP+PN混合制导、核/动能战斗部、近炸引信自决(resolveProximityFuse)
├── src/entity/                    # 舰船实体（执行层）
│   ├── ShipPlayer.h / .cpp        # ★ 玩家飞船：接收ShipCommand→执行→产出TelemetrySnapshot；固定1MN·m动量轮
│   └── ShipEnemy.h / .cpp         # ★ 敌舰：接收ShipCommand→执行→产出TelemetrySnapshot；固定5MN·m动量轮（AI在EnemyCmd）
├── src/cmd/                       # 指令层（输入→ShipCommand）
│   ├── ShipCommand.h              # ★ 纯数据：推力/旋转/主炮/导弹/反应堆/雷达/ECM 指令
│   ├── ShipCapabilities.h         # ★ 飞船能力清单（从ShipConfig自动生成）
│   ├── PlayerCmd.h / .cpp         # ★ 人类玩家指令：读InputSnapshot+UICommand→产出ShipCommand
│   └── EnemyCmd.h / .cpp          # ★ AI指令：读TelemetrySnapshot+战场状态→产出ShipCommand
├── src/contract/                 # ★ 纯数据契约层（只有 .h，无实现）：跨层共享的数据结构
│   ├── Material.h                 # ★ 均质材料表：4种(钢/钨/铝/钛) + 全属性统一引用
│   ├── ArmorPlate.h               # ★ ArmorPlate(离散甲块+originalThickness)/ModuleDef/HullSection/ModuleSpec
│   ├── AmmoType.h                 # 弹种定义：材料+半径+长度→质量推导, 速度, 颜色
│   ├── MissileAmmoType.h          # 导弹弹种定义 + LaunchCommand + GuidanceMode/FuzeMode枚举
│   ├── WarheadDef.h               # 弹头表（硬编码：名字 + 参数）+ 发射时装订引信
│   ├── FluidType.h                # 流体类型（Deut/H2O）+ 密度
│   ├── TelemetrySnapshot.h        # ★ 遥测快照（纯数据）：游戏→UI 单向数据流
│   └── CommandQueue.h             # UI命令队列：UI→Cmd 层的单向数据流
├── src/levels/                    # 关卡：定义表 + 双轨判定 + 结算统计
│   ├── LevelDef.h / .cpp          # ★ 关卡定义表（硬编码）：spawn 项 + steps/endConds 双轨条件
│   ├── ConditionEval.h / .cpp     # 条件求值（读 TelemetrySnapshot）
│   ├── LevelDirector.h / .cpp     # 关卡推进器：教学步骤(锁存) + 结束判定(每帧)
│   ├── LevelResult.h / .cpp       # 结算统计（部件战损分档等）
│   └── LevelSession.h / .cpp      # 一局的会话状态：锁存/用时/余韵/定格/结算数据（PlayingState 持有）
├── src/shipyard/                  # 舰船配置与工厂
│   ├── ShipConfig.h               # ★ 舰船配置（纯数据）：引擎/武器/装甲/传感器/乘员/碰撞箱
│   ├── ShipConfigIO.h / .cpp      # ★ 舰船配置文本读取：load（严格校验 payload-role 守恒）+ save（编辑器用）
│   ├── ShipMassModel.h            # ★ 质量模型（结构）：装甲几何+结构残余 → 与存活燃料聚合合成质量/质心/绕质心惯量
│   ├── ShipHardware.h / .cpp      # ★ 装配器：ShipConfig → 运行时子系统（BuildArmorGeometry 共享）
│   ├── ModuleRegistry.h / .cpp    # 模块定义注册表（data/modules/*.txt）
│   ├── ModuleDefIO.h / .cpp       # 模块定义读写（pathFor / save）
│   ├── MissileRegistry.h / .cpp   # 导弹弹种注册表（data/missiles/*.txt）
│   └── ValueParse.h               # ★ 配置文本解析工具（setF/setI/parseColor 等，容错带行号）
├── src/editor/                    # ★ 舰船/模块编辑器（主菜单进入；与 PlayingState 零耦合）
│   ├── EditorSession.h / .cpp     # 编辑会话：文档/子编辑器生命周期
│   ├── ArmorEditor.h / .cpp       # 装甲几何编辑
│   ├── ModuleEditor.h / .cpp      # 模块编辑
│   ├── ShipFileIO.h / .cpp        # 舰船文件读写（封装ShipConfigIO::save，防路径穿越）
│   ├── EditorLayout.h             # 编辑器布局
│   └── ModFields.h / .cpp         # 模块字段编辑/派生量计算
├── src/states/                    # 游戏状态（策略模式）
│   ├── PlayingState.h / .cpp      # ★ 游戏本体：持有ShipPlayer/Enemy/Bullet/Missile/UI/系统；碰撞物理委托外部模块（编排而非实现）
│   ├── MainMenuState.h / .cpp     # 主菜单状态（含 Ship Editor 入口）
│   ├── LevelSelectState.h / .cpp  # 关卡选择状态（压栈；Esc/Return → pop 回主菜单）
│   ├── EditorMenuState.h / .cpp   # 编辑器选择页（Ship / Module）
│   ├── EditorState.h / .cpp       # ★ 编辑器状态（纯转发壳）
│   ├── PausedState.h / .cpp       # 暂停浮层（透明状态，覆盖PlayingState）
│   └── SettingsState.h / .cpp     # 设置页面
├── src/system/
│   ├── armor/                     # 装甲子系统
│   │   ├── ArmorFragmentation.h/.cpp # ★ crater/spall/ejecta/等离子体 物理模型
│   │   ├── ArmorSystem.h / .cpp   # ★ 装甲系统：层管理/甲片/模块/范围伤害/crater切削/塌板→模块摧毁
│   │   ├── ArmorCollision.h       # ★ 装甲碰撞：Swept AABB粗筛→Cramer求交→逐板侵彻（子弹/破片路径）
│   │   ├── NukeDamage.h / .cpp    # ★ 射线式面积杀伤（sim 层）：ApplyRay（最近甲片即止）/ ProcessNuke；不认识粒子
│   │   └── ModuleLink.h           # 模块与甲片链接（塌板联动模块）
│   ├── fluid/                     # 流体子系统
│   │   ├── Tank.h                 # 储罐：FluidType(Deut/H2O)+优先级+reserve
│   │   └── FluidSystem.h / .cpp   # ★ 全舰流体分配：draw/reload/多罐优先级排序
│   ├── propulsion/                # 推进子系统
│   │   ├── FusionEngine.h / .cpp  # ★ 聚变引擎：封装Reacter+Nozzle+独立氘/水质量流率
│   │   ├── PropulsionSystem.h / .cpp # ★ 推进系统：统一接口封装FusionEngine+FluidSystem交互
│   │   └── JetExhaust.h / .cpp    # ★ 尾焰渲染器：连续函数plume+Cauchy光晕
│   └── weapon/                    # 武器子系统
│       ├── Gun.h / .cpp           # 武器基类：射速冷却+弹药槽切换
│       ├── Ciws.h / .cpp          # CIWS近防系统：拦截来袭导弹的自动炮台
│       ├── MissileLauncher.h / .cpp # ★ 导弹发射器：弹药源绑定+tryLaunch
│       ├── MissileMagazine.h      # 导弹弹药库（多槽混装）
│       └── warhead/               # 战斗部
│           ├── Warhead.h          # 战斗部基类：detonate()+isKinetic()
│           ├── NuclearWarhead.h / .cpp # 核战斗部：yield+plasma+etaKinetic+爆炸半径
│           └── KineticWarhead.h / .cpp # ★ 动能战斗部：材料+半径+长度, 质量自动推导
├── src/world/                     # 世界系统│   ├── BattleWorld.h              # ★ 一局世界的实体容器（玩家/敌舰/弹丸/破片/导弹 + 配置文档）
│   ├── PhysicsStep.h / .cpp       # ★ 物理阶段编排（弹道→船-船→制导→核弹→尾焰）；段内顺序即契约
│   ├── EntityCleanup.h / .cpp     # 物理阶段末回收（render 之前；步骤顺序即契约）
│   ├── Camera.h / .cpp            # 世界/UI 视图 + zoom + look-ahead 阻尼偏移的唯一持有者
│   ├── PlayingRenderer.h / .cpp   # ★ 战斗场景全部绘制（世界层 → UI 层 → 准星 → 白屏）
│   ├── Nagv.h / Nagv.cpp          # ★ 导航算法库：PP/PN/IPN/轨道AI/预判瞄准
│   ├── aimBox.h / aimBox.cpp      # 屏幕目标指示器：阵营彩色括号框+预瞄三角+点击锁定+锁定标记+残骸白菱形
│   ├── SensorTrack.h              # 威胁航迹数据：sinTheta判定+timeToClosest排序
│   ├── TrackStore.h / .cpp        # ★ 航迹存储器：增量刷新+远离剔除(closingSpeed<0)
│   ├── FireBatch.h / .cpp         # ★ 打击批次：全灭才补发，全局批次计数（用稳定targetId，无悬空指针）
│   ├── FireControl.h / .cpp       # ★ 火控总指挥：TrackStore+CIWS+批次拦截+ASM+核弹
│   ├── effects.h / effects.cpp    # 全局粒子系统（单例）
│   ├── Bloom.h / Bloom.cpp        # ★ 通用光晕渲染器：逐源+批量RT
│   ├── AreaDamage.h / .cpp        # ★ 尾焰伤害（V2）：单一氢半角 + 余弦钟形角向 + 饱和沿程；射线密度与核弹同源
│   ├── ExhaustImpingement.h / .cpp # 喷流烧蚀：能流→亮度+动压→长度
│   ├── SimpleExhaustRenderer.h / .cpp # ★ 批量尾焰渲染器：RT+blur（敌舰用，3 draw calls）
│   ├── SolidImpact.h / .cpp       # ★ 弹道-甲片物理核（碰撞物理模块）：导弹碰炸判定/动能蜕皮→进子弹管线、弹丸-甲片、破片生成、破片同帧再碰撞。PlayingState 只填 solidImpact::World 调 run()
│   ├── ShipShipCollision.h / .cpp # ★ 船-船撞击物理核：resolveShipShipCollisions(liveShips) 多pass ContactManifold 对称冲量+塌板
│   ├── ShipRenderer.h / .cpp      # ★ 舰船程序化渲染器（体积→炮管→模块填充→甲带，全程序无纹理）
│   ├── ShipPalette.h              # ★ 舰船渲染配色（全部来自此，无硬编码）
│   ├── RenderLayer.h              # 渲染分层（ShipBody/WorldEffect/Targeting/Bloom/UI）
│   ├── ScreenFlash.h / .cpp       # ★ 核爆白屏（单例 + 墙上时钟，不依赖 update）
│   ├── exhaust.h / .cpp           # 尾焰伤害/声音的统一出口（thrustSoundActive 等）
│   └── music.h / music.cpp        # 音效+背景音乐播放器（单例）
├── src/ui/                        # UI系统
│   ├── Page.h                     # 抽象页面基类（菜单/暂停/选关）
│   ├── MainMenuPage.h / .cpp      # 主菜单页面（转盘 + 舰船预览）
│   ├── LevelSelectPage.h / .cpp   # 关卡选择页面（关卡按钮 + 右侧简报 + Return）
│   ├── PausePage.h / .cpp         # 暂停页面
│   ├── LevelEndPanel.h / .cpp     # 关卡结算面板（斜切楔形 + 斜向飞入）
│   ├── EditorMenuPage.h / .cpp    # 编辑器选择页（Ship / Module）
│   ├── Ui.h / Ui.cpp              # ★ GameUI：HUD编排（Panel+Instrument+Control）
│   ├── HudWindow.h / .cpp         # HUD 窗口（标题/锁定图标）
│   ├── ReactorTelegraph.h / .cpp  # 反应堆模式列（REACTOR 栏位右侧，档位游标）
│   ├── RadialMenu.h / .cpp        # 转盘菜单
│   ├── Widget.h / Widget.cpp      # UI组件库：TextRender、Button、slider、TextInput、LogBar
│   ├── UiMath.h                   # ui::dirDeg / ui::easeOutCubic（去重后的公共入口）
│   ├── outputFormat.h / .cpp      # 遥测数值格式化
│   ├── core/                      # ★ UI核心抽象（契约数据在 src/contract/）
│   │   ├── Instrument.h           # 显示元素基类（只读）：bind(snap)+render()
│   │   ├── Control.h              # 输入元素基类（只写）：handleEvent→CommandQueue
│   │   └── Panel.h / .cpp         # 布局容器：管理Instrument+Control集合
│   └── layout/                    # 各页几何+配色（DefaultLayout=HUD；各页专属；WidgetLayout=组件出厂默认）
├── addon/                         # 聚变推进模块（fusion/fusion.cpp + fusion/nozzle.cpp 参与编译）
│   └── fusion/                    # 独立聚变堆模拟器（通过FusionEngine接入Player）
│       ├── fusion.hpp / .cpp      # 0D聚变等离子体模型（Bosch-Hale反应率、PI双回路控制）
│       ├── nozzle.hpp / .cpp      # 喷管排气分析（Knudsen桥接、推力/比冲计算）
│       ├── fusion.md              # 聚变模块完整文档
│       └── main.cpp               # 独立 CLI 驱动器（批量/单点/启动爬升/全循环，不参与主程序编译）
├── SFML-3.1.0/                    # Vendored SFML二进制分发包
│   ├── include/SFML/              # 头文件(Audio/Graphics/Window/System)
│   ├── lib/                       # 静态库(.a)
│   └── bin/                       # 运行时DLL
├── assets/                        # ★ 运行时资源（唯一源）: msyh.ttc + 7 个 .ogg + 4 个 GLSL shader
├── data/ships/                    # ★ 舰船配置数据源（*.txt，ShipConfigIO::load 读取；可手写编辑）
├── data/modules/                  # ★ 模块定义数据源（*.txt，ModuleRegistry / ModuleDefIO 读取）
├── data/missiles/                 # ★ 导弹弹种数据源（*.txt，MissileRegistry 读取）
├── build/                         # 构建产物目录（= 运行时 cwd，整体不进仓库）
│   ├── main.exe / Makefile / CMakeCache.txt / CMakeFiles/ / libmain.dll.a
│   ├── assets/  data/             # 由 CMake 从仓库根同步而来（勿在此编辑内容）
│   └── data/settings.txt          # 运行时玩家状态（GameSettings::save() 覆写）
└── CMakeLists.txt                 # 构建：C++17, GLOB_RECURSE src/*.cpp + addon/fusion, 链接5个sfml模块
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
│  │  ShipPlayer │  │  ShipEnemy   │◄───UICommand│            │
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
    float turnRequest;            // -1..1 左/右转（Q/E，玩家）
    sf::Vector2f aimDirection;    // 船头指向目标（敌舰转向用；玩家不读）
    sf::Vector2f aimPoint;        // 常开瞄准点（玩家鼠标，炮管预转）
    FireGun fireGun;              // 主炮: active + aimPoint
    LaunchASM launchASM;          // 对舰导弹批次 (C键)
    LaunchNuke launchNuke;        // 鼠标制导核弹 (V键)
    DetonateNuke detonateNuke;    // 引爆驾束核弹 (空格)
    LaunchMissile launchMissile;  // 敌人AI导弹: active
    ReactorCmd reactor;           // 反应堆: STARTUP/STANDBY/COMBAT/SHUTDOWN/DEPRESS
    RadarCmd radar;               // 雷达（未来）
    ECMCmd ecm;                   // 电子战（未来）
};
```

### 舰船配置到能力推导

```
ShipConfig (data/ships/*.txt → ShipConfigIO::load)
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
Body (刚体力学核心: position即质心 + 绕质心转动惯量 + 力矩/冲量 + AngularMode)
├── Rocket (化学/核热推进: thrust()+propellant消耗，只供"本身就是火箭"的极简实体)
│   └── Missile (PP+PN制导 + 核/动能战斗部 + Swept AABB碰撞)
├── ShipEnemy (执行层: executeCommand()+prepareStep()+snapshot()；化学推力从储罐抽 H2O，按 F=ṁ·Ve 施力)
└── ShipPlayer (执行层: executeCommand()+prepareStep()+snapshot()，使用PropulsionSystem)
```

**AngularMode:**
- `None` — 不积分角运动（Missile：朝向由制导直接写入）
- `Simulated` — 角加速度→角速度→角度（舰船：物理旋转）

---

## 刚体力学与动量轮（★ 核心，2026-08 物理升级）

**Body 是刚体内核**，`position` 即质心（世界坐标），`m_inertia` 为绕质心转动惯量（kg·m²，随燃料实时变），`m_comLocal` 为质心偏移。船体渲染/装甲枢轴 = `hullOrigin()` = `position + rotate(−comLocal, angle+90)`。

- **作用点施力** `applyForceAt(force, worldPoint)`：线加速度 F/M + 力矩 τ=r×F（r=作用点−质心）→ 推力在喷管尾缘施力，产生力矩。
- **角冲量** `applyImpulseAt(impulse, worldPoint)`：Δv=J/M + Δω_z=(r×J)/I（船-船碰撞用）。
- **转动惯量**：结构属性由 `ShipMassModel::evaluate()` 合成，燃料侧权威量来自 `FluidSystem::getMassAggregate()`，随耗油**与储罐损毁**实时更新 → 船越轻转得越快。
- **质量求和单一实现**：`FluidSystem::getMassAggregate()` 只求和存活罐，是"燃料有多少 / 在哪儿"的唯一来源；质量模型只做刚体叠加（接口只收 kg / m / kg·m²）。
- **"干质量"已退役**：结构质量由 ShipMassModel（装甲几何+结构残余）推导，不再由配置的干质量驱动。
- **动量轮 = 固定扭矩源**：玩家 1 MN·m、敌舰 5 MN·m。控制器先求期望角加速度 α(deg/s²)，所需扭矩 τ=α_rad·I，与轮上限(N·m)同单位 clamp，再经 `applyTorque` 换算成 deg 单位。实际角加速度 α=τ/I。

---

## 游戏状态机

```
StateMachine (状态栈)
│
├── [栈底] MainMenuState  ← 启动时push
│   ├── [Start Game] → push(LevelSelectState)     ← 关卡流程入口
│   ├── [Editor] → push(EditorMenuState)   ← 开关：ui/MainMenuPage.cpp 的 ENABLE_SHIP_EDITOR_UI（发布版置 0）
│   ├── [Settings]   → push(SettingsState)
│   └── [Exit] → window.close()
│
├── LevelSelectState  ← 关卡选择（压栈，非透明）
│   ├── [Level 01 / Level 02] → clear() 清整栈 + push(PlayingState)   ← Playing 作根状态
│   └── [Return / Esc] → pop()                      ← 回主菜单
│
├── PlayingState  ← 游戏本体
│   ├── [Esc] → push(PausedState)  ← 透明状态覆盖
│   └── [Settings] → push(SettingsState)
│
├── EditorMenuState  ← 编辑器选择页（Ship / Module）
│   └── [Ship / Module] → push(EditorState)
│
├── EditorState  ← 舰船/模块编辑器（转发壳，与PlayingState零耦合）
│
├── PausedState (isTransparent=true)  ← 浮层
│   ├── [Resume] → pop()
│   └── [Return to Menu] → pop()×2 后 buildMainMenu 重建主菜单
│
└── SettingsState  ← 设置浮层
    └── [Back] → pop()
```

**安全机制：** 所有状态切换（replace/push/pop）延迟到当前帧dispatch结束后执行，防迭代器失效。

---

## 每帧流程（★ tick 内只有一个状态基准）

顺序即契约：**`update`（读本 tick 的状态、算力）→ `render`（画同一状态）→ `updateKinematics`（末尾推进位姿）**。
因此 tick 内的物理与绘制读到的永远是同一份位姿，不存在“有的读本帧、有的读上帧”的错位。

**`update`（物理阶段，全部读本 tick 状态）**

1. **输入采样 + 相机**: `InputSnapshot::capture()` → `Camera::update()`（推进 look-ahead 偏移并对准，本 tick 唯一一次）
2. **Cmd 生成**: `m_playerCmd.build(input, uiCmds)` → 产出 `ShipCommand`
3. **玩家**: `executeCommand`（只设意图）→ `prepareStep`（引擎/推力/注水/音效 + 尾焰几何喂出）→ `fireWeapons`
4. **敌人**: 逐舰 `EnemyCmd.build` → `executeCommand` → `prepareStep` → `fireWeapons`（残骸跳过）
5. **物理阶段（全部在 `PhysicsStep::step(...)` 内，段间顺序即契约）**：

   1. **弹道-甲片物理** `solidImpact::run(world)` — 导弹近炸(自决)/碰炸判定 + 动能蜕皮→进子弹管线；弹丸 vs 装甲 ArmorFrag 逐板侵彻；破片生成(ejecta/spall→碎片 Bullet)；破片同帧再碰撞。★ 扫掠窗口 = 本 tick 末将要执行的那一步
   2. **船-船碰撞** `resolveShipShipCollisions(liveShips)` — 多 pass ContactManifold：只读聚合接触→对称冲量 `applyImpulseAt`(接触质心)→塌板→物理阶段末统一销毁（render 之前）
   3. **导弹制导/推力/燃料与自毁计时** + 粒子寿命/剔除 + 音效（**位姿推进不在这里**）
   4. **核弹引爆** `detonateBeamNukes()` — 空格空爆己方驾束核弹
   5. **尾焰** `exhaust::applyArmorDamage(...)` → `AreaDamage::ProcessExhaust`（锥内热剥蚀 + 烧蚀粒子）+ `ExhaustImpingement` 遮挡列表；玩家残骸跳过
6. **回收**: `entityCleanup::run()` — 在 render 之前，死物不会多画一帧
7. **遥测→UI**: `GameUI::update(player->snapshot())` → **关卡推进** `m_level.tick` → 终局采样

**`render`**：只读（world 层 → UI 层 → 准星 → 核爆白屏）

**`updateKinematics`（tick 末尾，位姿唯一写点）**

逐实体点名：`ShipEntity::updateKinematics`（燃料→质心/惯量重算 → `Body::commitStep` → 装甲位姿同步）
→ 弹丸/破片 → 导弹 → 粒子。定格时不推进（世界整体停摆）。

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

**ShipPlayer** 使用 `PropulsionSystem`（完整聚变引擎）；**ShipEnemy** 走自己的 `applyThrustFromFluid`（同样按 F = ṁ·Ve，工质从储罐抽）。两者推退都通过 `applyForceAt(forwardDir·thrust, nozzle)` 在喷管作用点施力。

### 武器系统

```
ShipPlayer / ShipEnemy
  ├── Gun — 自身弹药槽 m_slots（多弹种切换）→ 射速冷却 → tryFire() → 生成 Bullet
  ├── MissileLauncher — 绑 MissileMagazine（多槽混装）→ tryLaunch() → 生成 Missile
  └── Ciws — 扫描来袭导弹 → 预判射击 → 拦截（内部 Gun 不绑模块，炮管根部取炮台回退点）
```

**MissileAmmoType** 定义导弹弹种（HVAR等）：弹体参数+战斗部+默认发射指令+生存性。

### 材料系统（Material）

**统一材料表** — 弹丸和装甲共用同一套均质材料常量。需要复合材料性能 → 定义一种新材料即可。

`Material` = name + density + overpressureQ(N·s/m³) + soundSpeed_mps + eVapor + vaporSpeed_mps + specificHeat + meltTemp + eFail + kd + tensile_Pa + spallFactor

> ★ `overpressureQ` 与 `tensile_Pa` 当前是占位值（q 由旧 hardness 阈值折算、tensile 为典型值），按真实材料手动填。

| 材料 | ρ kg/m³ | q N·s/m³ | v0 m/s | eVapor J/kg | vaporSpeed | tensile Pa | spallFactor |
|------|---------|---------|--------|-------------|------------|------------|-------------|
| **Steel** | 7800 | 3.42e6 | 5100 | 8.0e6 | 1000 | 1.0e9 | 1 |
| **Tungsten** | 19300 | 4.81e6 | 5220 | 4.2e6 | 800 | 0.9e9 | 1 |
| **Aluminum** | 2700 | 1.16e6 | 5100 | 1.1e7 | 1500 | 0.45e9 | 1 |
| **Titanium** | 4500 | 2.01e6 | 6100 | 7.0e6 | 1250 | 0.95e9 | 1 |
| **CC_composite** | 1800 | 0.849e6 | 4800 | 2.4e7 | 2600 | 0.25e9 | 1 |
| **UHMWPE** | 970 | 0.539e6 | 2500 | 2.0e6 | 700 | 1.0e9 | 0 |

### 装甲系统（ArmorSystem）

```
ArmorSystem (一艘船的全部防护)
  ├── LayerInfo[] — 多层装甲（惠盾/主甲/内衬等）
  │   ├── ArmorPlate[] — 层内甲片（线段碰撞 + 离散甲块）
  │   │   └── blocks[] — BlockInfo{thickness_m, destroyed}; 甲块宽按阵营 (Player 0.01m / Enemy 0.1m)
  │   └── 层属性: name + defaultMaterial + defaultThickness + reflective
  ├── ModuleDef[] — 内部模块
  │   └── 每个模块独立 Material 和厚度
  └── 世界变换: SetPosition/SetRotation/Move + WorldToLocal/LocalToWorld
```

**零高段截面**（BuildHull 自动）: `yStart==yEnd` 的 section = 横向截面（平头/平尾/水平切面），生成一条水平甲片, 跨度 ±max(wStart,wEnd)/2, 按装配注入的段长细分; 不再是两根零长侧腿。尖头由侧腿随宽度收敛到 0 自然成形。尾部默认不封口（喷管/排气/尾焰需开口）。

**甲块损伤模型**（韧性/冲量通道已移除，全部走厚度）:
- **局部厚度** — `blocks[].thickness_m`: 动能孔/圆台经 `ApplyImpact` 梯形轮廓切削（入口面）+ 崩落（出口面），单块 ≤0 → 死, >75% 块死 → 甲片死 (`IsDestroyed`)
- **命中点厚度** — `GetBlockThicknessAt(localPoint)` 把命中点映射到甲块索引取当前厚度
- **热剥蚀** — 非动能 (`AccumulateDamage(plateIdx, energy_J, worldIncomingDir)`) 只剥蚀【受照面】: `removed = E/(eFail·ρ·L)`（甲片不透明，背面照不到）; 反射层(惠盾) 减免 99% 热辐射（残余 1% 仍剥蚀，见 `ArmorSystem.cpp` 的 `kReflectiveTransmit`）
- **塌板→模块摧毁** — `CrumplePlate` 整板塌毁后若甲块损失超阈值则 `DestroyModule` 连带摧毁所属模块（碰撞/弹道/热剥蚀共用同一判定，幂等）

**物理模型** (ArmorFragmentation, 2026-10 新口径):
- 穿透: `d = (ρp·L/ρt)·v0/(v0+v)`，`v0 = 材料声速`；`L' = L − t_eff(ρt/ρp)(v0+v)/v0`
- 能量闭合: `E0 = E_dep + E_res`；`E_dep`（被消耗弹体动能）→ `Eh(0.9)/Ek(0.1)`；`E_res`（残余弹体）→ 冲塞/后向破片
- 孔: 初始盲孔 `r_p×d` → 深度-半径等量 → 到底后水平；圆台套高=实际孔深，`R2=R+h·tanθ_s`
- 崩落: `τ=((L+d)/v)kd`；`h=min(τ·v0·spallFactor, 剩余/2)`；`v_spall=min(sqrt(2·kSpallShare·Ek/m), v0)`
- 破片: 锥前/后按面积比；每源 `N_FRAG_MIN..N_FRAG_MAX` 片等质量；速度按总动能归一
- 气体: 气化质量按质量加权 `vaporSpeed` + 剩余内能；甲片/船体拿 `0.1/0.5·I_gas` 份额（永远施加），全额 `I_gas` 仅 ≥100kN·s 时累进核爆超压途径

### 流体系统（FluidSystem）

```
FluidSystem (全舰流体分配)
  ├── Tank[] — 多储罐（Deut/H2O），罐心 localPos 用于质量分布求和
  │   ├── priority (0=优先消耗, 1=常规, 2=应急)
  │   ├── reserve (应急保留量)
  │   └── module (所属装甲模块：模块被摧毁 → 罐停用, 燃料视为泄空丢失)
  ├── draw(type, amount) — 按优先级+填充率排序抽取（唯一通路；补给/加油未接线）
  ├── getTotal / getCapacity — 存活罐存量 / 容量
  └── getMassAggregate() — 存活罐质量/质心/绕质心惯量（质心与惯量的唯一来源）
```

---

## 渲染管线

### 尾焰渲染

| 系统 | 使用者 | 渲染方式 |
|------|--------|----------|
| **JetExhaust** (exhaust_plume.frag) | ShipPlayer | 连续函数plume：三层(Br/O/H)各自k_tan+1/(1+(z/L)²)轴向+Cauchy光晕 |
| **SimpleExhaustRenderer** (batch_blur.frag) | ShipEnemy | RT批量：渐变三角形→Cauchy模糊→additive合成（3 draw calls） |
| **ExhaustImpingement** (exhaust_impinge.frag) | 敌舰被烧蚀 | 能流→亮度(√)+动压→长度(√)，O→H角度加权 |

### 舰船渲染（ShipRenderer）

全程序化，无纹理依赖，颜色全部来自 ShipPalette。绘制顺序：体积→炮管→模块填充→甲带（Band 1px 下限，块毁留缺口，损伤红橙渐变）。

### Bloom 通用光晕（BloomRenderer）

- **逐源** (glow.frag): 大光源（引擎尾焰）— Cauchy长尾, 白核→淡紫
- **批量点** (batch_blur.frag): 数百小光源（曳光弹）— RT+3×3 Cauchy模糊
- **批量线**: 曳光弹拖尾 — 单段条带（头部当前位置 → 上一 tick 位置，相对观察者(玩家)坐标；宽度由弹丸半径推导）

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

- **动能子弹:** 投射物 = Material* + radius + length (mass = ρ·π·r²·L 推导); 穿透后按残余长度/残余速度缩短弹芯继续侵彻; 曳光拖尾
- **弹道-甲片碰撞**（`SolidImpact`）: 导弹近炸(自决)/碰炸判定 + Swept AABB粗筛 → Cramer线段求交 → ArmorFrag::Compute 计算 孔/圆台/崩落/破片/气体 → 逐板侵彻直到耗尽或打穿
- **破片生成:** 命中后 `ArmorFrag::Compute` 的锥/冲塞/崩落输出 → `SolidImpact` 每源 5-20 片等质量（速度按总动能归一 + 锥角喷射 + 寿命∝√E），碎片同帧参与碰撞
- **动能拦截弹:** `KineticWarhead` 命中后蜕皮成钢质杆状投射物（Ø20cm/5kg）直接进 `w.bullets` 子弹管线（此后与导弹无关）→ 走 crater 管线
- **导弹近炸引信:** `Missile::resolveProximityFuse` — 导弹自读距目标距离，进空爆半径自行引爆（自决，不靠甲片几何）；动能弹头不近炸
- **制导导弹:** 物理飞行 + PP/PN混合制导 + 核战斗部(扩散白圈，1.5s衰减)
- **驾束核弹:** C/V 键发射、空格空爆（`detonateBeamNukes`），目标在当前位置引爆
- **船-船碰撞**（`ShipShipCollision`）: `resolveShipShipCollisions` — 多 pass ContactManifold，接触质心对称冲量 `applyImpulseAt` + 塌板，任意装甲船对称撞击（含敌-敌）
- **CIWS近防:** 扫描→优先最近威胁→预判射击→拦截导弹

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
    → FireBatch(id, targetId, batchSize) → incGlobalBatches → launcher.submitBatch()

FireBatch::update(allMissiles):
  扫描 batchId 匹配的导弹，统计 alive（!isDoomed && !isDead）
  totalCount 发全部发射 && alive == 0 → 批次死亡
```

- **Config**: `maxBatchesPerShip=1, maxBatchesGlobal=2, batchSize=2`
- **isDoomed()**: `m_targetDied || m_wastedTimer > 0.f` — 当帧立刻解除锁定，不等 3s 销毁
- **全局计数器**: `s_globalBatches[ownerType][target]`，跨舰共享—防止多舰对同一目标超发
- **悬空指针保护**: `updateBatches()` 在 `entityCleanup::run` 的 `remove_if` 之前调用；批次用稳定 `targetId`（无 Body* 悬空）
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
- **残骸白菱形（中立，不可锁定）**: `debrisBox` — 敌舰死亡转残骸（ownerType −1）后仍留在 `m_enemies`，Targeting 层改用白菱形替代敌红菱形（存活敌=红、敌弹=黄、玩家=蓝/绿、中立残骸=白）；死亡目标不参与命中缓存，`hitTest` 跳过 → 无锁定标记

### 投射物模型

```
统一投射物 = const Material* + float radius_m + float length_m
                ↓
         mass = ρ · π · r² · L    (推导量, 穿透后自动更新)
```

**弹药尺寸一览:**

| 弹药 | 材料 | Ø | L | 质量 |
|------|------|---|---|------|
| 玩家主炮 AP | Steel | 8 cm | 2.55 cm | 1.0 kg |
| 敌方主炮 AP | Steel | 6 cm | 4.53 cm | 1.0 kg |
| CIWS | Steel | 2 cm | 20.4 cm | 0.5 kg |
| 动能拦截战斗部 | Steel | 20 cm | 2.04 cm | 5.0 kg |

### 伤害系统

伤害统一用焦耳(J)计量。旧的 DamagePacket / 冲量(韧性)双轨已移除。

**动能伤害**（子弹/破片/动能战斗部）:
1. `ArmorFrag::Compute` 按撞击参数算 孔/圆台/崩落/破片/气体 + 残余长度/残余速度
2. `ArmorSystem::ApplyImpact` 梯形轮廓切削入口面孔+圆台，崩落切削出口面
3. `exitLength ≤ 0` 或弹体汽化 → 弹丸耗尽 Kill；否则 `Bullet::ApplyPenetration` 缩短弹芯并按残余速度更新
4. 锥/冲塞/崩落由 `SolidImpact` 每源 5-20 片生成碎片 Bullet

**热伤害**（核弹 `ProcessNuke` / 尾焰 `ProcessExhaust`）:
- `AccumulateDamage(plateIdx, energy_J, worldIncomingDir)` 只剥蚀【受照面】: `removed = E/(eFail·ρ·L)`
- 反射层（惠盾 isReflective）减免 99% 热辐射（残余 1% 穿透 ⇒ 核弹/尾焰对反射舰是慢速侵蚀，不是无敌）

### 尾焰 AreaDamage（V2 规格）

**单射线能量**（三因子相乘）: `E_ray = E_total × w(θ) × dθ/(2θ_H) × D/(r·θ_H + D)`
- `w(θ) = (π/2)·cos(πθ/(2θ_H))`：锥内（角度测度）均值 = 1、轴心 π/2、边缘 0；θ = 射线相对**尾焰轴**的夹角
- 形状 × 占比 ⇒ 全锥求和 = `E_total`（能量精确守恒）
- 沿程 `D/(rθ_H+D)`，`D = 1 m`（= 甲片"每米宽度"虚拟深度，与装甲 `energyPerMeter` 同一口径）；r→0 饱和到 1，不会超发

**采样窗口**: `[船心方向 ± 1.5×船半张角] ∩ [尾焰轴 ± θ_H]` —— 两把剪刀同时生效（锥外的船体照不到、船外的锥体不发线）
**粗筛**: 目标中心角偏差 > `θ_H + 2.5×船半张角` 时跳过（廉价，留大余量）
**射线密度**: 与核弹 `ComputeRayFan` 同源 —— 弧间距 = 甲片标准长/8，按"最远甲片 = dist + 半船长"定标（最远那片正面朝射线时拿 8 个采样点）；无上限截断
**命中判定**: 角事件扫描线给出候选甲片（~6~20 片）→ `LineSegmentIntersect` → 沿射线**最近**的一片，命中即止（无穿透）
**衰减**: 命中条数（船张角/锥角）∝1/r × 沿程 ∝1/r ⇒ **二次反比**；只用氢半角 θ_H，氧层不参与伤害
**目标表**: 全体敌舰（含残骸）+ 非己方导弹；己方导弹免疫
**烧蚀粒子**: 随机生成, pExpect = absorbed × 1e-5, 小数部分按概率roll

---

## 玩家操作

| 按键 | 功能 |
|------|------|
| 鼠标移动 | 瞄准（船体指向鼠标，炮管预转） |
| 左键 | 发射子弹 |
| W + 鼠标方向 | 推力前进 |
| Q / E | 左/右旋转 (最大240°/s) |
| Z / X | 油门增减 |
| LShift / LCtrl | 加力燃烧室增减 |
| C | 对舰导弹批次（锁定最近敌人） |
| V | 鼠标制导核弹 |
| 空格 | 引爆己方驾束核弹 |
| 滚轮 | 缩放视野 (0.2x–20x) |
| Esc | 暂停 |

---

## 构建与运行

```bash
cmake -S . -B build -G "MinGW Makefiles"   # 首次配置（新增 .cpp 后也需重跑：源文件是 GLOB_RECURSE）
cmake --build build -j 8                   # 编译（顺带把 data/ assets/ 同步进 build/）
./build/main.exe                           # 运行（cwd 必须是 build/ —— 代码里用相对路径）
```

**依赖:** SFML 3.1.0（已 vendored，无需系统安装）、MinGW-w64、CMake ≥ 3.10

**内容与资源（唯一源在仓库根）:**
- `data/ships/*.txt`、`data/modules/*.txt`、`data/missiles/*.txt` — 舰船/模块/弹种配置
- `assets/` — `msyh.ttc`（字体）、`shoot/hit/launch/nuke/thrust/bgm.ogg`（**6 个**）、4 个 `.frag`（见下节）
- 构建时由 `sync_content` 目标同步进 `build/`；`build/data/settings.txt` 是运行时玩家状态，**不会**被覆盖
- ★ 改内容/着色器请改**仓库根**的 `data/`、`assets/`，再 `cmake --build build` —— 直接改 `build/` 下的副本会在下次构建被覆盖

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

- [x] **资产归位** — `data/` 与 `assets/` 迁回仓库根（唯一内容源），CMake 构建时同步进运行目录；此前分散在 `build/` 内，删掉构建目录即丢全部内容
- [ ] **Settings 页面** — SettingsState存在但为占位实现
- [ ] **子弹穿透后继续飞行** — exitLength 仅驱动逐板侵彻，弹丸穿出后仍在同一帧 Kill，未实现"打穿飞船继续飞"
- [ ] **敌舰 AI 部分停用** — `launchMissile` 消费逻辑测试期间禁用，AI 当前近似靶船
- [x] **尾焰对导弹伤害** — 非己方导弹并入尾焰目标表（己方导弹免疫）；烧穿甲片 → `Missile::isDead()` 自然失效
- [x] **统一材料系统** — Material 4种均质材料替代旧 ArmorScheme 5种复合方案；弹丸+甲板共用
- [x] **统一投射物模型** — Material* + radius + length, mass = ρ·π·r²·L 推导
- [x] **装甲甲块损伤** — 离散甲块厚度(crater切削) + 热单面剥蚀(只削受照面)，韧性/冲量通道已移除
- [x] **逐板侵彻** — exitLength 驱动穿透循环，弹丸逐层缩短，耗尽或打穿后 Kill
- [x] **破片生成** — ArmorFrag ejecta/spall → SolidImpact 生成碎片 Bullet（lognormal质量分布+锥角喷射+同帧碰撞）
- [x] **碰撞物理模块化** — processCollisions/processShipCollisions 自 PlayingState 抽到 SolidImpact/ShipShipCollision；导弹近炸引信自决进 Missile
- [x] **ArmorFrag 物理模型** — crater/spall/ejecta/plasma/exitLength 完整移植进主代码库
- [x] **dt 爆炸** — Game::run()已加dt cap 0.1s，FusionEngine steps上限50
- [x] **窗口resize** — uiView/gameView在Resized事件中重建，letterbox viewport同步
- [x] **尾焰渲染** — 每层独立k_tan+二次反比轴向衰减+early exit优化
- [x] **尾焰伤害 V2** — 单一氢半角 + 余弦钟形角向分布（锥内均值 1，能量守恒）+ 饱和沿程 D/(rθ_H+D)；窗口∩锥采样 + 角扫描候选 + 最近甲片
- [x] **射线密度对齐核弹** — 尾焰与 `ComputeRayFan` 同源（弧间距 = 甲片标准长/8，按最远甲片 8 点定标），采样数随距离有界（~130~240）；此前用"平均甲片宽/4"，比核弹密 8.75×
- [ ] **发布检查项**：`ui/MainMenuPage.cpp` 的 `ENABLE_SHIP_EDITOR_UI` 改回 0（现为 1 = 开发期开放编辑器入口）
- [x] **Bloom泛光** — 通用BloomRenderer替代旧Gaussian blur管线
- [x] **曳光弹** — Bullet 自声明光晕 + 单段条带拖尾（头 → 上一 tick 位置，相对观察者坐标；宽度由弹丸半径推导）
- [x] **烧蚀视觉** — ExhaustImpingement (exhaust_impinge.frag)，能流→亮度+动压→长度
- [x] **Cmd/Entity分层** — 输入/AI→ShipCommand→Entity→TelemetrySnapshot单向数据流
- [x] **状态机重写** — 栈式StateMachine+延迟执行+透明状态(Paused/Settings浮层)
- [x] **UI组件化** — Instrument(只读)/Control(只写)/Panel(布局)/CommandQueue
- [x] **ShipConfig配置化** — 舰船由纯数据配置组装；data/ships/*.txt 为唯一数据源
- [x] **系统子目录重组** — armor/fluid/propulsion/weapon/子系统独立目录+世界系统移至world/
- [x] **拦截弹正反馈** — TrackStore 剔除拦截弹（isInterceptor），防止双方互射
- [x] **批次拦截体系** — FireBatch 批次管理，全灭才补发，全局批次计数
- [x] **帧序统一（tick 单一位姿基准）** — `update`（读本 tick 状态算力）→ `render`（画同一状态）→ `updateKinematics`（帧末推进位姿）；位姿只有一个写点，tick 内物理与绘制不可能错位；`Body::update`→`commitStep`（去虚）、`ShipPlayer/Enemy::updatePhysics`→`prepareStep`
- [ ] **CIWS 音效缺失** — `main.cpp` 加载 `assets/ciws.ogg`，但根 `assets/`（唯一内容源）里没有该文件且此处无回退 → 该音效静默失效；需补素材或改指向已有音效
- [ ] **编辑器 `tracerWidth` 字段无效** — `AmmoType::tracerWidth` 与编辑器输入框仍在，但 `Bullet` 已改为按弹丸半径推导 → 改它没有任何效果（待决：删字段，或恢复接收参数）
- [ ] **`Bullet::Id` 全链无用** — id 从 `Gun`/`SolidImpact` 一路传到构造，但全项目无人读取（活的只有 `Missile::getId`，被 FireBatch/FireControl 用）
- [x] **TrackStore 远离剔除** — closingSpeed < 0 的导弹自动移除航迹
- [x] **导弹碰撞 AABB** — Swept AABB（半宽 = max(2×弹长, |v·dt|)），替代魔法数 ±1.5f
- [x] **点击锁定** — AimBox 屏幕空间 30px 固定半径命中检测，LockIndicator 归入 EnemyAimBox
- [x] **刚体物理升级** — Body刚体化（质心/惯量/力矩/冲量）、ShipMassModel、"干质量"退役
- [x] **固定扭矩动量轮** — 玩家1MN·m/敌舰5MN·m，α=τ/I 随燃料变
- [x] **船-船碰撞** — 多 pass ContactManifold 对称冲量 + 塌板→模块摧毁
- [x] **舰船编辑器** — src/editor/ 主菜单进入，save/load 往返一致，与PlayingState零耦合
- [x] **关卡入口流程** — MainMenu→LevelSelect→Briefing→Playing；选关/简报压栈导航（Esc/Return 逐层回退），Launch 清栈后 Playing 作根进入
- [x] **残骸白菱形瞄准框** — debrisBox 中立白菱形替代敌红菱形；死亡舰不可锁定、无锁标

## 稳定性 & 调试

- **deltaTime cap**: `Game::run()` 中 `dt = min(clock.restart(), 0.1f)`，失焦回来最多模拟100ms
- **反应堆子步**: `runReactorSteps` steps上限50，dt=0.1s时50步×2ms=匹配PI控制器τ=1ms
- **控制台输出**: `main.cpp` 用 `AttachConsole(ATTACH_PARENT_PROCESS)` 附着父控制台 —— **不是** `AllocConsole()`（那会在玩家双击运行时弹出黑色终端窗口）。
  exe 是 GUI 子系统（`add_executable(main WIN32 ...)`），无父控制台时 stdio 静默；从终端启动时 `./build/main.exe -h` 可打印玩法说明。

---

## addon/ 补充模块

### TorchDrive（已实现）

装甲碰撞系统已完整集成到主代码库：
- `ArmorSystem` + `ArmorCollision.h`：Swept AABB粗筛 → Cramer法则精确求交 → ArmorFrag物理模型逐板侵彻
- `ArmorPlate` + `BlockInfo`：线段甲片 + 离散甲块（厚度切削 + >75%死判定）
- 声明式舰船配置（`HullSection[]`+`ModuleSpec[]`→`ArmorSystem::BuildHull/BuildModules`）
- 破片生成：`ArmorFrag::Compute` → `SolidImpact` 消费 ejecta/spall 输出生成碎片 Bullet

### Fusion Reactor（fusion/）

独立C++17聚变堆模拟器（~1,700行实现）：
- 0D D-fueled聚变等离子体模型（Bosch-Hale 1992反应率）
- 粒子平衡+能量平衡ODE
- 双回路PI控制器（温度+压力）
- 四模式运行：SHUTDOWN/STARTUP/STEADY/DEPRESS
- 喷管模型（FusionNozzle）：Knudsen桥接、水注入冷却、推力/比冲计算
- CLI四种运行模式：批量扫描、单点、启动爬升、全推进循环
