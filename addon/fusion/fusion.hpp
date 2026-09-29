#ifndef FUSION_HPP
#define FUSION_HPP

#include <vector>

// ============================================================
// 聚变反应类型
// ============================================================
enum class ReactionType {
    DD,     // D + D  (两个分支: T+p 和 3He+n)
    DT,     // D + T -> 4He + n
    DHe3    // D + 3He -> 4He + p
};

// ============================================================
// 反应堆运行模式
// ============================================================
enum class ReactorMode {
    SHUTDOWN = 0,  // 停堆
    STARTUP  = 1,  // 起堆 (a=b=0, 闭口自持爬升)
    STEADY   = 2,  // 稳态 (PI控制)
    DEPRESS  = 3   // 降压 (a=0, b大开, 泄压至待机)
};

// ============================================================
// 反应率查询 (Bosch-Hale 1992, 返回 m^3/s)
// ============================================================
double getSigmav_log10(ReactionType type, double temp_keV);
double getSigmav(ReactionType type, double temp_keV);

// ============================================================
// 物理常数 (SI)
// ============================================================
inline constexpr double k_B      = 1.380649e-23;      // J/K
inline constexpr double keV_to_J = 1.602176634e-16;   // J/keV
inline constexpr double MeV_to_J = 1.602176634e-13;   // J/MeV
inline constexpr double u_kg     = 1.66053906660e-27; // kg

inline constexpr double mD_kg   = 2.014101778  * u_kg;
inline constexpr double mT_kg   = 3.016049281  * u_kg;
inline constexpr double mHe3_kg = 3.016029321  * u_kg;
inline constexpr double mHe4_kg = 4.002603254  * u_kg;
inline constexpr double mp_kg   = 1.007276467  * u_kg;
inline constexpr double mn_kg   = 1.008664916  * u_kg;

// 反应能量 (MeV) — 总释放能（含中子动能）
inline constexpr double E_DD1   = 4.03;   // D+D -> T+p
inline constexpr double E_DD2   = 3.27;   // D+D -> 3He+n
inline constexpr double E_DT    = 17.6;   // D+T -> 4He+n
inline constexpr double E_DHe3  = 18.3;   // D+3He -> 4He+p

// ============================================================
// Reacter 类
// ============================================================
class Reacter {
public:
    // --- 状态变量 (SI) ---
    double T_keV;        // 等离子体温度 (keV)
    double P;            // 总压强 (Pa)
    double V;            // 体积 (m^3), 固定

    // 各组分密度 (m^-3)
    double nD, nT, nHe3, nHe4, np, nn, ne;

    // --- 控制参数 ---
    double a;            // 实际注入率 (kg/m^3/s) = a0 * f_inj
    double b;            // 实际溢出比 = f_esc
    double A_vent;       // 当前逃逸对应的真实壅塞孔面积 (m²), 由 b 反解(行为不变)
    double a0;           // 初始注入率, 固定基准
    double f_inj;        // 注入控制因子
    double f_esc;        // 逃逸控制因子
    double target_T;     // 目标温度 (keV)
    double target_P;     // 目标压强 (Pa)
    double Kp_T, Ki_T;   // 温度环 PI 参数
    double Kp_P, Ki_P;   // 压强环 PI 参数
    double err_T_int;    // 温度误差积分
    double err_P_int;    // 压强误差积分
    int    stepCount;
    ReactorMode mode;   // 当前运行模式

    // --- 目标值 & 平滑滤波器 ---
    double goal_T;       // 玩家/系统设定的最终温度目标 (keV)
    double goal_P;       // 玩家/系统设定的最终压强目标 (Pa)
    double tau_T_filter; // 温度 setpoint filter 时间常数 (s), 默认 1.0
    double tau_P_filter; // 压强 setpoint filter 时间常数 (s), 默认 1.5

    // --- DEPRESS 参数 ---
    double b_depress_k;  // 降压时 b = k * a0, 默认 5e7 → b≈50 @ a0≈1e-6
    double a_esc_ref;    // 进入 DEPRESS 时缓存的注入率, 用于维持逃逸驱动

    // --- 喷管参数 ---
    double expansion_ratio;  // 喷管扩张比 A_exit / A_throat
    double water_injection;  // 注水率 (kg/s)

    // --- 诊断缓存 (上一步计算值) ---
    double P_fus;        // 聚变功率 (W)
    double P_esc;        // 逃逸热损失 (W)
    double P_heat_fuel;  // 燃料加热功率 (W)
    double mass_flow_inj; // 注入质量流率 (kg/s)
    double mass_flow_esc; // 逃逸质量流率 (kg/s)

    // --- 各反应功率 (W) ---
    double P_DD1, P_DD2, P_DT, P_DHe3;

    // 构造函数
    explicit Reacter(double volume = 1.0);

    // 初始化: 初始只有氘
    void reacterInit(double T_init, double P_init, double a_init);

    // 设定目标
    void reacterTarget(double T_target, double P_target);

    // 调整控制增益
    void reacterControl(double x);

    // 模式切换
    void reacterCtrlTrigger(int mood);

    // 喷管参数设置
    void reacterSetNozzle(double exp_ratio, double water_kg_s);

    // 设定玩家目标 (会通过 setpoint filter 平滑追赶)
    void reacterSetGoal(double T_goal, double P_goal);

    // 停堆快捷方式
    void reacterShutdown();

    // 目标查询
    double reacterGetGoalT() const;
    double reacterGetGoalP() const;

    // 单步模拟, dt (s) — a/b 由内部控制环自动调整
    void reacterForward(double dt);

    // 打印全部状态
    void reacterLog() const;

    // 查询接口
    double reacterGetTemp()         const;
    double reacterGetPressure()     const;
    double reacterGetPfus()         const;
    double reacterGetMassFlowInj()  const;
    double reacterGetMassFlowEsc()  const;
    double reacterGetEfficiency()   const;
    double reacterGetTotalDensity() const;

    // 判稳: T 和 P 是否在目标死区内
    bool reacterIsAtTarget(double dead_zone = 0.001) const;

private:
    static void clip(double& x) { if (x < 0) x = 0; }
};

#endif // FUSION_HPP
