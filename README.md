# Space STG

基于 C++17 与 SFML 3.1.0 的 2D 俯视角太空射击游戏。

本文描述当前源码。构建入口见 `CMakeLists.txt`，逐帧规则与数据流以 `src/` 内注释和实现为准。

## 构建与运行

```powershell
cmake -S . -B build -G "MinGW Makefiles"
cmake --build build -j 8
cd build
.\main.exe
```

- 需要 C++17 编译器、CMake ≥ 3.12、SFML 3.1.0。Windows/MinGW 使用仓库内 `SFML-3.1.0/` 的静态包；未找到 vendored SFML 时改用系统 `find_package(SFML 3 ...)`。
- 未指定 `CMAKE_BUILD_TYPE` 时默认使用 Release。
- Windows 构建为 GUI 子系统；`-h` / `--help` 会尝试附着父控制台并打印帮助。
- `CMakeLists.txt` 按目录收集 `.cpp`：`stg_core`、`stg_game`、`main` 与 `addon/fusion` 的推进模块。新增或删除源文件后要重新配置。
- 运行时工作目录是 `build/`。每次构建的 `sync_content` 会把根目录的 `data/ships/`、`data/modules/`、`data/missiles/` 与 `assets/` 同步到 `build/`；请改仓库根的源文件。`build/data/settings.txt` 是玩家运行时状态，不由同步覆盖。
- `assets/bgm.ogg` 是有独立版权的背景音乐，不纳入仓库；本地保留该文件时仍会同步到 `build/assets/`。缺少它时程序自动跳过背景音乐，其余功能正常运行。
- `SPACESTG_ENABLE_EDITOR` 控制主菜单是否显示编辑器入口，默认 `ON`；玩家发布版用独立构建目录并关闭：`cmake -S . -B build-release -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DSPACESTG_ENABLE_EDITOR=OFF`，然后 `cmake --build build-release -j 8`。关闭后只隐藏入口，编辑器源码仍保留可编译。
- `Makefile` 只是 CMake 封装：`make`、`make run`、`make reconfigure`、`make clean`。

## 操作

| 输入 | 作用 |
|------|------|
| `W` | 推进开关 |
| `Q` / `E` | 左 / 右转请求 |
| `Z` / `X` | 增加 / 减少油门目标 |
| `LShift` / `LCtrl` | 增加 / 减少加力目标 |
| 移动鼠标 | 主炮指向鼠标世界坐标 |
| 鼠标左键 | 开火（按住持续开火） |
| 鼠标右键 | 锁定 / 解锁光标下目标；小地图内按小地图命中 |
| `C` | 对舰导弹发射请求 |
| `V` | 鼠标制导核弹发射请求 |
| `空格` | 引爆当前位置的己方驾束核弹 |
| 滚轮 | 缩放主视野；按住 `Tab` 时切换主炮炮塔弹药槽 |
| 按住 `Tab` | 遥感瞄准视图；右键改为锁定画面中心最近敌舰 |
| `Esc` | 暂停 |
| `F3` | 开关顶部性能统计条（帧率始终显示） |

反应堆模式与平衡温度、主炮槽、导弹选型、武器组模式、斜发分组开关由 HUD 控件提供；这些操作经 `CommandQueue` 进入 `PlayerCmd`。

## 目录结构

| 路径 | 职责 |
|------|------|
| `src/main.cpp` | 程序入口：读设置、建窗、预加载音效与音乐、启动 `Game` |
| `src/app/` | `Game` 主循环与状态机接线；`StateMachine` 延迟执行状态栈操作 |
| `src/core/` | `Body` 刚体累加器与积分、`GameSettings`、`Palette`、`Nagv` 导航原语、`RedNoise`、`ScreenFlash`、`IGameState`、音频与字体 |
| `src/contract/` | 跨层纯数据：材料、弹种、装甲/模块描述、`ShipCommand`、遥测与 UI 命令队列 |
| `src/cmd/` | `PlayerCmd`（原始输入与 UI 命令 → `ShipCommand`）、`EnemyCmd`（AI → `ShipCommand`）、舰船能力 |
| `src/entities/` | 通用战斗实体：`Rocket`、`Missile`、`Bullet` |
| `src/entity/` | 舰船公共基类 `ShipEntity`，玩家/敌舰执行层 `ShipPlayer`、`ShipEnemy` |
| `src/fleet/` | 舰队编组、阵位解算与 `EnemyFleetCommander` |
| `src/levels/` | 硬编码关卡表、条件求值、关卡导演与单局会话/结算 |
| `src/shipyard/` | 舰船配置与文本读写、模块/导弹注册表、`ShipHardware` 装配、质量模型 |
| `src/editor/` | 舰船与模块编辑器：会话、装甲画布、模块字段、文件保存 |
| `src/states/` | 主菜单、选关、简报、战斗、暂停、设置、编辑器等 `IGameState` 实现 |
| `src/system/armor/` | 装甲几何/甲块、空间索引、侵彻与破片模型、核爆射线伤害、热剥蚀 |
| `src/system/fluid/` | 储罐与优先级抽取、存活罐质量聚合 |
| `src/system/propulsion/` | `PropulsionSystem`、`FusionEngine` 封装、`RcsSystem`、尾焰与羽流渲染 |
| `src/system/weapon/` | `Gun`、`Ciws`、导轨/垂发/导弹发射器、弹仓、战斗部执行 |
| `src/ui/` | `GameUI`、HUD 面板与窗口、图表、页面、控件、布局和格式化 |
| `src/world/` | 世界实体容器、物理编排、碰撞、火控、航迹、渲染、粒子/核爆/命中镜头效果 |
| `addon/fusion/` | 0D 聚变堆与喷管模型；`fusion.cpp`/`nozzle.cpp` 接入主程序，`main.cpp` 是独立算例驱动 |
| `assets/` | 字体、音效/音乐与 GLSL 着色器 |
| `data/` | 舰船、模块、导弹配置文本 |
| `SFML-3.1.0/` | vendored SFML 头文件与静态库；维护范围不包括此目录 |

## 分层与数据流

```
输入 / UICommand ──▶ PlayerCmd ──┐
战场/遥测 ─────────▶ EnemyCmd ───┼──▶ ShipCommand ──▶ ShipPlayer / ShipEnemy
                                                      │
                                                      ├─▶ 武器/推进/姿控/装甲/流体
                                                      ▼
玩家/敌舰/关卡管理员 ◀──────── TelemetrySnapshot ─────▶ GameUI（只读搭帧）
```

- `PlayerCmd` 读取 `InputSnapshot` 与 `UICommand`，`EnemyCmd` 读取遥测与舰队阵位；二者只产出 `ShipCommand`，不操作子系统。
- `ShipEntity` 及其子类执行命令并产出 `TelemetrySnapshot`。玩家与敌舰共用装甲、流体、RCS 接口、火控、质量模型、渲染和运动学推进；差异集中在各自的 `executeCommand` / `prepareStep` / `snapshot`。
- `GameUI` 只消费遥测并通过 `CommandQueue` 写回 `UICommand`，不直接改舰船状态。
- `GameSettings` 保存相机 look-ahead 开关/强度、音乐/音效开关与音量、窗口模式、UI 配色/透明度。配色与窗口模式的变更按设置页说明在重启后生效。

### 状态流

- 主菜单 → 选关 → 简报 → 战斗；进入战斗时清空状态栈。
- 战斗中按 `Esc` 压入暂停浮层；暂停可恢复或返回主菜单。
- 设置从主菜单压栈，返回时弹出。
- 主菜单是否显示 `EDITOR` 由 CMake 选项 `SPACESTG_ENABLE_EDITOR`（默认 `ON`）控制；开启时可进入舰船/模块编辑器，玩家发布版为 `OFF`。
- `StateMachine` 将 `replace` / `push` / `pop` / `clear` 排到当前分发之后执行，避免回调中改栈；只向栈顶状态分发更新与运动学推进。

### 每帧顺序

`Game::run()` 采样事件，将帧间隔封顶在 0.1 秒，然后依次执行：

1. `update(dt)`：输入、指令、力/冲量/意图与阶段内规则；
2. `render()`：绘制同一份 tick 内状态；
3. `display()`；
4. `updateKinematics(dt)`：帧末推进位姿（物理阶段末的清理已由 `entityCleanup::run` 在绘制前完成）。

`PlayingState::update` 的编排顺序：冻结早退 → 输入/相机/遥控瞄准 → 玩家指令与武器 → 舰队与敌舰 → `PhysicsStep::step` → `entityCleanup::run` → 性能统计与遥测 → 关卡推进/终局采样。

`PhysicsStep::step` 的段序：弹道-甲片物理（`solidImpact::run`）→ 船-船碰撞 → 导弹推进/制导与计时 → 粒子与音效 → 核弹引爆与批次连锁 → 尾焰伤害/烧蚀 → 各装甲热更新与冲量结算。

`PlayingState::updateKinematics` 在帧末推进玩家、敌舰、弹丸、破片、导弹与粒子；暂停或结算定格时由状态机/早退阻止世界推进。

## 核心模型

### 刚体与舰船

- `Body` 以力、作用点力、作用点冲量和力矩为输入，`commitStep(dt)` 消耗本 tick 累加器并更新线/角运动；`AngularMode::Simulated` 用于舰船。导弹使用 `AngularMode::None`，制导直接设置其朝向，这是当前代码与舰船刚体路径不同的既有实现。
- 舰船世界变换以质心 `position` 为基准，装甲/渲染使用 `hullOrigin()`；`ShipMassModel` 合成结构质量、质心与惯量，`FluidSystem::getMassAggregate()` 聚合存活储罐的燃料质量/质心/惯量。
- `ShipEntity` 共享 `ArmorSystem`、`FluidSystem`、`ShipHardware`、`FireControl`、RCS 与推进器锚点。`ShipPlayer` 使用 `PropulsionSystem`/`FusionEngine` 和玩家操控状态；`ShipEnemy` 从储罐抽取 `H2O` 产生化学推力，并由 `EnemyCmd` 决策。
- `Body` 暴露 `applyForce`、`applyForceAt`、`applyImpulseAt`、`applyTorque`；舰船姿态由 RCS 或配置的反应轮力矩上限经 `applyAttitudeTorque` 处理。出生朝向由 `setSpawnAngle` 单独设置。

### 配置、装配与关卡

- `ShipConfigIO::load` 读取 `data/ships/*.txt` 并校验；`ShipHardware::Build` 把配置装配为装甲、枪炮、发射器、CIWS、传感器/推进/流体等子系统。
- `ModuleRegistry` 读取 `data/modules/*.txt`，`MissileRegistry` 读取 `data/missiles/*.txt`；注册表字符串在对应实体/武器存续期间保持有效。
- `ShipCapabilities` 由配置推导，玩家输入层和敌舰 AI 据此限制可用操作。
- `src/levels/LevelDef.cpp` 内置 4 个关卡（移动教学、武器操作、交战、高难度交战）；`LevelDirector` 锁存教学步骤并按 `ConditionEval` 判定结束条件，`LevelSession` 保存用时、余韵、定格与结算结果。

### 武器、伤害与推进

- `Gun` 管理炮塔/弹药槽、冷却与射击；`RailLauncher`、`VlsLauncher` 和 `MissileLauncher` 管对应发射方式；`Ciws` 负责近防拦截；`MissileMagazine` 管理混装库存；`Warhead` 与 `WarheadDef` 处理战斗部参数与效果。
- `FireControl` 维护目标锁定、威胁批次、待发架与发射分配；`TrackStore`/`SensorTrack` 维护发现航迹、接近判定与剔除。具体算法以对应源码及 `core/Nagv` 实现为准。
- `ArmorSystem` 保存多层甲片、离散甲块与模块链接；`ArmorCollision`/`ArmorFragmentation` 计算弹道求交、侵彻与破片；`NukeDamage` 负责核爆射线伤害；热剥蚀、结构塌毁和模块失能均由装甲系统统一处理。材料表与投射物质量公式的唯一定义在 `contract/Material.h`。
- `PropulsionSystem` 汇总聚变引擎、流体消耗、RCS 与尾焰状态；`addon/fusion/Reacter`/`FusionNozzle` 提供 0D 等离子体与喷管模型。玩家和敌舰的推力最终都通过作用点力施于刚体，尾焰伤害在 `PhysicsStep` 的专用阶段结算。

### 渲染与界面

- `PlayingRenderer` 分世界层与 HUD 覆盖层绘制：世界层包括舰船（`ShipRenderer`）、导弹、弹丸/破片拖尾、瞄准框、尾焰、粒子、泛光、核爆与命中镜头效果；HUD 由 `GameUI`、`HudWindow`、`ReactorKinematicsPanel`、`TerminalHud`、读数/图表和各页面组成。
- `JetExhaust` 画玩家连续函数羽流；`SimpleExhaustRenderer` 批量画敌舰/导弹尾焰；`ExhaustImpingement` 表现羽流烧蚀；`Bloom` 提供批量光晕；`ParticleSystem` 由 `PlayingState` 持有，经依赖注入传给需要发射粒子的系统。
- 着色器：`exhaust_plume.frag`（连续羽流）、`batch_blur.frag`（批量模糊）、`exhaust_impinge.frag`（烧蚀遮罩）。资源文件均从 `assets/` 相对当前运行目录加载。
- 编辑器由 `EditorSession` 组织文档，`ArmorEditor`/`EditorCanvas` 编辑装甲几何，`ModFields`/`ModuleEditor` 编辑模块字段，`ShipFileIO` 封装舰船保存并限制路径。

## 诊断

当前仅保留 `F3` 诊断：切换顶部性能统计条。统计内容由 `PlayingState` 汇总，涵盖子弹/破片数量与峰值、指令/物理/清理/运动学/渲染分段耗时、`solidImpact` 分段与破片级联轮数；实现见 `PlayingState.cpp`、`world/SolidImpact.h`、`ui/Ui.*`。

仓库不包含自动化测试目录或测试可执行目标。`idea.md` 是历史性能优化笔记，`传感器.md` 是传感器设计设想，二者不代表当前已实现功能；`addon/fusion/fusion.md` 说明聚变模块的使用与模型。
