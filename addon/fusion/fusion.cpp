#include "fusion.hpp"
#include <iostream>
#include <cmath>
#include <iomanip>

// ============================================================
// Bosch-Hale (1992) 反应率: <sigma*v> 返回 m^3/s, T 单位 keV
// ============================================================
namespace {
    struct BHParams { double BG, mrc2, C1, C2, C3, C4, C5, C6, C7; };

    // D(d,n)3He 分支
    constexpr BHParams BH_DDn  = { 31.3970, 937814, 5.43360e-12, 5.85778e-3, 7.68222e-3, 0, -2.96400e-6, 0, 0 };
    // D(d,p)T 分支
    constexpr BHParams BH_DDp  = { 31.3970, 937814, 5.65718e-12, 3.41267e-3, 1.99167e-3, 0,  1.05060e-5, 0, 0 };
    // T(d,n)4He
    constexpr BHParams BH_DT   = { 34.3827, 1124656, 1.17302e-9, 1.51361e-2, 7.51886e-2, 4.60643e-3, 1.35000e-2, -1.06750e-4, 1.36600e-5 };
    // 3He(d,p)4He
    constexpr BHParams BH_DHe3 = { 68.7508, 1124572, 5.51036e-10, 6.41918e-3, -2.02896e-3, -1.91080e-5, 1.35776e-4, 0, 0 };

    double boschHale(double T_keV, const BHParams& p) {
        if (T_keV <= 0.0) return 0.0;
        double T  = T_keV;
        double T2 = T * T;
        double T3 = T2 * T;
        double num = T * (p.C2 + T * (p.C4 + T * p.C6));
        double den = 1.0 + T * (p.C3 + T * (p.C5 + T * p.C7));
        double theta = T / (1.0 - num / den);
        if (theta <= 0.0) return 0.0;
        double xi = std::cbrt(p.BG * p.BG / (4.0 * theta));
        double sv = 1e-6 * p.C1 * theta * std::sqrt(xi / (p.mrc2 * T3)) * std::exp(-3.0 * xi);
        return sv;
    }
}

double getSigmav(ReactionType type, double temp_keV) {
    switch (type) {
        case ReactionType::DD:
            return boschHale(temp_keV, BH_DDn) + boschHale(temp_keV, BH_DDp);
        case ReactionType::DT:
            return boschHale(temp_keV, BH_DT);
        case ReactionType::DHe3:
            return boschHale(temp_keV, BH_DHe3);
    }
    return 0.0;
}

double getSigmav_log10(ReactionType type, double temp_keV) {
    double sv = getSigmav(type, temp_keV);
    return (sv > 0) ? std::log10(sv * 1e6) : -99.0;  // 转回 cm^3/s 的 log10
}

// ============================================================
// 逃逸孔口物理: 壅塞流到真空
//   ṁ = C · A · P · √(γ·m̄ / (k_B·T))
//   C = (2/(γ+1))^((γ+1)/(2(γ-1))),  γ=5/3 → C = (3/4)² = 0.5625
// ============================================================
namespace {
constexpr double kEscapeGamma = 5.0 / 3.0;
constexpr double kEscapeChoke = 0.5625;
inline double escapeChokedMassFlow(double A, double P, double T_K, double m_avg) {
    return kEscapeChoke * A * P * std::sqrt(kEscapeGamma * m_avg / (k_B * T_K));
}
}

// ============================================================
// Reacter 类实现
// ============================================================

Reacter::Reacter(double volume)
    : T_keV(0), P(0), V(volume)
    , nD(0), nT(0), nHe3(0), nHe4(0), np(0), nn(0), ne(0)
    , a(0), b(1.0), A_vent(0), a0(0), f_inj(1.0), f_esc(1.0)
    , target_T(15.0), target_P(100e6)
    , Kp_T(1.5), Ki_T(3.0), Kp_P(1.5), Ki_P(3.0)
    , err_T_int(0), err_P_int(0)
    , stepCount(0)
    , mode(ReactorMode::SHUTDOWN)
    , goal_T(20.0), goal_P(100e6)
    , tau_T_filter(1.0), tau_P_filter(1.5)
    , b_depress_k(5e7), a_esc_ref(0)
    , expansion_ratio(50.0), water_injection(0.0)
    , P_fus(0), P_esc(0), P_heat_fuel(0)
    , mass_flow_inj(0), mass_flow_esc(0)
    , P_DD1(0), P_DD2(0), P_DT(0), P_DHe3(0)
{}

void Reacter::reacterInit(double T_init, double P_init, double a_init) {
    T_keV = T_init;
    P     = P_init;
    a0    = a_init;
    f_inj = 1.0;
    f_esc = 1.0;
    a     = a0 * f_inj;
    b     = f_esc;
    err_T_int = 0;
    err_P_int = 0;

    // ★ 过滤后的 setpoint 归位到当前状态: 否则残留的 target(构造值 15keV / 100MPa)
    //   会让 setpoint filter 从错的地方起步 —— 既是 cmdHotFlank “零误差” 的隐患,
    //   也让 STARTUP 交班判定从错值起算。
    target_T = T_init;
    target_P = P_init;

    double T_K = T_keV * keV_to_J / k_B;
    nD    = P / (2.0 * k_B * T_K);
    nT    = 0;
    nHe3  = 0;
    nHe4  = 0;
    np    = 0;
    nn    = 0;
    ne    = nD;

    stepCount = 0;
}

void Reacter::reacterTarget(double T_target, double P_target) {
    target_T = T_target;
    target_P = P_target;
}

void Reacter::reacterControl(double x) {
    // 旧代码: Kp=1.5, Ki=3.0 固定
    (void)x;
}

void Reacter::reacterCtrlTrigger(int mood) {
    switch (mood) {
        case 0: // SHUTDOWN — 淬灭: 关阀并把等离子体排空
            // ★ 只置 a=b=0 是不够的: 那样堆里还留着关机前的 T/P/密度,
            //   再进 STEADY 会直接“续上”旧平衡态(看起来像瞬间到位)。
            //   这里把状态一并清零, 使关机=真正的死堆, 重启必须走 STARTUP。
            mode = ReactorMode::SHUTDOWN;
            a = 0; b = 0;
            f_inj = 0; f_esc = 0;
            T_keV = 0; P = 0;
            nD = nT = nHe3 = nHe4 = np = nn = ne = 0;
            target_T = 0; target_P = 0;
            err_T_int = 0; err_P_int = 0;
            mass_flow_inj = 0; mass_flow_esc = 0;
            P_fus = 0; P_esc = 0; P_heat_fuel = 0;
            P_DD1 = P_DD2 = P_DT = P_DHe3 = 0;
            break;
        case 1: // STARTUP — 闭口自持爬升
            mode = ReactorMode::STARTUP;
            a = 0; b = 0;
            err_T_int = 0; err_P_int = 0;
            break;
        case 2: // STEADY — PI 接管
            // 已在稳态时(FLANK↔IDLE 只是改 goal)不重置执行器/积分：
            // 否则 f_inj 从稳态值(FLANK 稳态 ~9)瞬间回 1 → 注入/逃逸(∝a)一起塌
            // → 排热骤减 → 压强/温度过冲。
            // 从 STARTUP(闭口 a=b=0) 交接时也不能直接置 f_inj=1/a=a0 —— 那约是
            // 待机平衡的 43 倍, 交班帧会猛灌冷燃料+猛排(∝a), T 一帧掉好几 keV。
            // 改为按待机平衡量级做"免扰种子": f_inj≈0.02, 并把温度积分预置成使
            // PI 输出恰好等于该种子(不然零积分下 PI 会立刻把 f_inj 拉回 1)。
            if (mode != ReactorMode::STEADY) {
                // 免扰交接种子: 平衡 f_inj 随目标压强近似 ∝ P² (聚变 ∝ n² ∝ P²)。
                //   标定: 10 MPa 待机平衡 f_inj≈0.023; 200 MPa 战斗平衡 f_inj≈9
                //   (0.023×20² = 9.2 ✓, 故用固定压强基准即可自适应两个工况)。
                constexpr double kRefP     = 10e6;    // 参考压强 (待机)
                constexpr double kRefFInj  = 0.023;   // 该压强下的平衡 f_inj
                double pRef   = (target_P > 1.0) ? target_P : kRefP;
                double pRatio = pRef / kRefP;
                double fSeed  = kRefFInj * pRatio * pRatio;
                f_inj = fSeed;
                f_esc = 1.0;
                a = a0 * f_inj;
                b = 1.0;
                err_P_int = 0;
                // 令 f_inj_tgt = 1 - (Kp_T*err_T + Ki_T*I)/target_T == fSeed
                // (含当前 err_T 的 P 项, 否则会过冲到负值)
                double err_T = target_T - T_keV;
                err_T_int = (target_T > 0.0)
                          ? (target_T * (1.0 - fSeed) - Kp_T * err_T) / Ki_T
                          : 0.0;
            }
            mode = ReactorMode::STEADY;
            break;
        case 3: // DEPRESS — 紧急泄压 dump (a=0, b开大, 不留控制)
            mode = ReactorMode::DEPRESS;
            a_esc_ref = a;               // 缓存, 防止 a×b=0
            a = 0;
            b = 50.0;                    // ★ 泄压逃逸系数: 逃逸=注入×50, 充分大但不暴力 (原 b_depress_k*a0=5000)
            if (b < 1.0) b = 1.0;
            f_inj = 0; f_esc = b;
            err_T_int = 0; err_P_int = 0;
            break;
    }
}

void Reacter::reacterSetNozzle(double exp_ratio, double water_kg_s) {
    expansion_ratio = exp_ratio;
    water_injection = water_kg_s;
}

// ============================================================
// 玩家目标设定
// ============================================================
void Reacter::reacterSetGoal(double T_goal, double P_goal) {
    goal_T = T_goal;
    goal_P = P_goal;
}

// ============================================================
// 停堆
// ============================================================
void Reacter::reacterShutdown() {
    reacterCtrlTrigger(0);  // SHUTDOWN
}

// ============================================================
// 目标查询
// ============================================================
double Reacter::reacterGetGoalT() const { return goal_T; }
double Reacter::reacterGetGoalP() const { return goal_P; }

void Reacter::reacterForward(double dt) {

    double T_K = T_keV * keV_to_J / k_B;
    double inv_sqrt_mD   = 1.0 / std::sqrt(mD_kg);
    double inv_sqrt_mT   = 1.0 / std::sqrt(mT_kg);
    double inv_sqrt_mHe3 = 1.0 / std::sqrt(mHe3_kg);
    double inv_sqrt_mHe4 = 1.0 / std::sqrt(mHe4_kg);
    double inv_sqrt_mp   = 1.0 / std::sqrt(mp_kg);
    double inv_sqrt_mn   = 1.0 / std::sqrt(mn_kg);

    // ============================================================
    // Step 1: 逃逸
    // ============================================================
    double sum_f = nD * inv_sqrt_mD + nT * inv_sqrt_mT
                 + nHe3 * inv_sqrt_mHe3 + nHe4 * inv_sqrt_mHe4
                 + np * inv_sqrt_mp + nn * inv_sqrt_mn;

    auto esc_frac = [&](double nX, double inv_sqrt_mX) -> double {
        if (sum_f <= 0) return 0;
        return (nX * inv_sqrt_mX) / sum_f;
    };

    double f_D   = esc_frac(nD,   inv_sqrt_mD);
    double f_T   = esc_frac(nT,   inv_sqrt_mT);
    double f_He3 = esc_frac(nHe3, inv_sqrt_mHe3);
    double f_He4 = esc_frac(nHe4, inv_sqrt_mHe4);
    double f_p   = esc_frac(np,   inv_sqrt_mp);
    double f_n   = esc_frac(nn,   inv_sqrt_mn);

    double sum_w = f_D * mD_kg + f_T * mT_kg + f_He3 * mHe3_kg
                 + f_He4 * mHe4_kg + f_p * mp_kg + f_n * mn_kg;

    auto mass_frac = [&](double fX, double mX) -> double {
        if (sum_w <= 0) return 0;
        return (fX * mX) / sum_w;
    };

    double w_D   = mass_frac(f_D,   mD_kg);
    double w_T   = mass_frac(f_T,   mT_kg);
    double w_He3 = mass_frac(f_He3, mHe3_kg);
    double w_He4 = mass_frac(f_He4, mHe4_kg);
    double w_p   = mass_frac(f_p,   mp_kg);
    double w_n   = mass_frac(f_n,   mn_kg);

    // DEPRESS 模式: 注入=0 但逃逸用缓存的切换前注入率驱动, 避免 a×b=0 锁死
    double a_esc = (mode == ReactorMode::DEPRESS) ? a_esc_ref : a;
    double a_total_esc = a_esc * b;

    // —— 逃逸途径 = 真实壅塞孔口 ——
    // 控制量(a_esc·b·V)给出的目标逃逸质量流, 反解成等效孔面积 A_vent,
    // 再按真实孔口流率公式回算 mass_flow_esc。与旧实现数值一致(不改物理),
    // 只是把“虚拟倍率 b”落成“有物理意义的孔面积”, 供后续把 b 直接当阀门开度。
    double mDot_target = a_total_esc * V;
    double fluxDenom   = kEscapeChoke * P * std::sqrt(kEscapeGamma * sum_w / (k_B * T_K));
    A_vent        = (fluxDenom > 0.0) ? mDot_target / fluxDenom : 0.0;
    mass_flow_esc = escapeChokedMassFlow(A_vent, P, T_K, sum_w);
    mass_flow_inj = a * V;

    double m_esc_D   = a_total_esc * w_D;
    double m_esc_T   = a_total_esc * w_T;
    double m_esc_He3 = a_total_esc * w_He3;
    double m_esc_He4 = a_total_esc * w_He4;
    double m_esc_p   = a_total_esc * w_p;
    double m_esc_n   = a_total_esc * w_n;

    nD   -= (m_esc_D   / mD_kg)   * dt;
    nT   -= (m_esc_T   / mT_kg)   * dt;
    nHe3 -= (m_esc_He3 / mHe3_kg) * dt;
    nHe4 -= (m_esc_He4 / mHe4_kg) * dt;
    np   -= (m_esc_p   / mp_kg)   * dt;
    nn   -= (m_esc_n   / mn_kg)   * dt;

    clip(nD); clip(nT); clip(nHe3); clip(nHe4); clip(np); clip(nn);

    double two_kT = 2.0 * k_B * T_K;
    double N_esc_ion = (m_esc_D/mD_kg + m_esc_T/mT_kg + m_esc_He3/mHe3_kg
                      + m_esc_He4/mHe4_kg + m_esc_p/mp_kg) * V;
    double N_esc_n   = (m_esc_n / mn_kg) * V;

    double P_ion_esc = N_esc_ion * two_kT;
    double P_n_esc   = N_esc_n   * two_kT;
    P_esc = 2.0 * P_ion_esc + P_n_esc;

    // ============================================================
    // Step 2: 聚变反应
    // ============================================================
double sv_DD   = getSigmav(ReactionType::DD,   T_keV);
        double sv_DT   = getSigmav(ReactionType::DT,   T_keV);
        double sv_DHe3 = getSigmav(ReactionType::DHe3, T_keV);

    double R_DD_total = 0.5 * nD * nD * sv_DD;
    double R_DT       = nD * nT     * sv_DT;
    double R_DHe3     = nD * nHe3   * sv_DHe3;

    double R_DD1 = 0.5 * R_DD_total;
    double R_DD2 = 0.5 * R_DD_total;

    nD   += - (2.0 * R_DD_total + R_DT + R_DHe3) * dt;
    nT   += + (R_DD1 - R_DT)                      * dt;
    nHe3 += + (R_DD2 - R_DHe3)                    * dt;
    np   += + (R_DD1 + R_DHe3)                    * dt;
    nHe4 += + (R_DT  + R_DHe3)                    * dt;
    nn   += + (R_DD2 + R_DT)                      * dt;
    nD   += + (a / mD_kg) * dt;                   // ← 注入燃料!

    clip(nD); clip(nT); clip(nHe3); clip(nHe4); clip(np); clip(nn);

    P_DD1  = V * MeV_to_J * R_DD1  * E_DD1;
    P_DD2  = V * MeV_to_J * R_DD2  * E_DD2;
    P_DT   = V * MeV_to_J * R_DT   * E_DT;
    P_DHe3 = V * MeV_to_J * R_DHe3 * E_DHe3;
    P_fus  = P_DD1 + P_DD2 + P_DT + P_DHe3;

    // 注入冷燃料仅稀释 (不计入能量收支 — 能量不变, 粒子数增加, T 自然降低)
    double N_inj = a * V / mD_kg;
    P_heat_fuel = N_inj * 3.0 * k_B * T_K;  // 仅诊断, 不参与能量平衡

    // ============================================================
    // Step 4: 更新温度
    // ============================================================
    double N_total = V * (ne + nD + nT + nHe3 + nHe4 + np + nn);
    double E_old   = 1.5 * N_total * k_B * T_K;
    double deltaE  = (P_fus - P_esc) * dt;   // 只有聚变和逃逸影响总能
    double E_new   = E_old + deltaE;

    double N_total_new = V * (ne + nD + nT + nHe3 + nHe4 + np + nn);
    double T_K_new = (N_total_new > 0) ? E_new / (1.5 * N_total_new * k_B) : T_K;
    if (T_K_new < 0) T_K_new = 0;
    T_keV = T_K_new * k_B / keV_to_J;

    // ============================================================
    // Step 5: 更新电子密度和压强
    // ============================================================
    ne = nD + nT + 2.0 * nHe3 + 2.0 * nHe4 + np;
    clip(ne);
    P = (ne + nD + nT + nHe3 + nHe4 + np + nn) * k_B * T_K_new;

    // ============================================================
    // Step 6: Setpoint filter + PI 控制 + 自动模式切换
    // ============================================================

    // --- 6a: Setpoint filter (平滑 goal → target, 所有非 SHUTDOWN 模式) ---
    if (mode != ReactorMode::SHUTDOWN) {
        target_T += (goal_T - target_T) * dt / tau_T_filter;
        target_P += (goal_P - target_P) * dt / tau_P_filter;
    }

    // --- 6b: PI 控制 (T→f_inj, P→f_esc) — 仅稳态模式 ---
    if (mode == ReactorMode::STEADY) {
        // 误差: target − actual (T低→err正→减注入=少冷燃料=T升)
        double err_T = target_T - T_keV;
        double err_P = target_P - P;

        err_T_int += err_T * dt;
        err_P_int += err_P * dt;

        double f_inj_tgt = 1.0 - (1.5 * err_T + 3.0 * err_T_int) / target_T;
        double f_esc_tgt = 1.0 - (1.5 * err_P + 3.0 * err_P_int) / target_P;

        // 条件积分: 执行器饱和时回退积分 (防 windup)
        // 阈值与安全限幅一致, 允许 f_inj 覆盖全范围
        if (f_inj_tgt <= 1e-6 || f_inj_tgt >= 1e6)
            err_T_int -= err_T * dt;
        if (f_esc_tgt <= 1e-6 || f_esc_tgt >= 1e6)
            err_P_int -= err_P * dt;

        // 安全限幅 (仅安全网, 正常工况远不触发)
        if (f_inj_tgt < 1e-6) f_inj_tgt = 1e-6;
        if (f_inj_tgt > 1e6)  f_inj_tgt = 1e6;
        if (f_esc_tgt < 1e-6) f_esc_tgt = 1e-6;
        if (f_esc_tgt > 1e6)  f_esc_tgt = 1e6;

        // 一阶平滑逼近（指数精确离散: 对任意子步长都稳定）
        // ★ 旧写法 `f += (tgt-f)*dt/tau` 是显式欧拉: 60fps 下子步 sdt≈1.85ms > tau_inj=1ms
        //   ⇒ dt/tau=1.85>1 ⇒ 过冲反向、f 正负抖动(a=mD·f 变负 → 氘流率在 0 附近抖)。
        constexpr double tau_inj = 0.001;  // 1 ms
        constexpr double tau_esc = 0.002;  // 2 ms
        f_inj += (f_inj_tgt - f_inj) * (1.0 - std::exp(-dt / tau_inj));
        f_esc += (f_esc_tgt - f_esc) * (1.0 - std::exp(-dt / tau_esc));

        a = a0 * f_inj;
        b = f_esc;
    }

    // --- 6c: 自动模式切换 ---
    // STARTUP → STEADY: T 达到目标温度(goal_T)的 90%
    //   ★ 用 goal_T 而非过滤后的 target_T: target_T 是慢滤波值, 会在爬升初期偏低
    //     → 交班提前触发(孔在爬升末段就被撑开)。
    if (mode == ReactorMode::STARTUP && T_keV >= goal_T * 0.90) {
        reacterCtrlTrigger(2);
    }
    // ★ DEPRESS → SHUTDOWN: 泄压完成（内压降到安全下限, 等离子体基本排空）自动关机
    if (mode == ReactorMode::DEPRESS && P < 1e4) {
        reacterCtrlTrigger(0);
    }
}

void Reacter::reacterLog() const {
    double T_K = T_keV * keV_to_J / k_B;

    const char* modeName = (mode == ReactorMode::SHUTDOWN) ? "SHUTDOWN" :
                           (mode == ReactorMode::STARTUP)  ? "STARTUP"  :
                           (mode == ReactorMode::STEADY)   ? "STEADY"   :
                           (mode == ReactorMode::DEPRESS)  ? "DEPRESS"  : "???";
    std::cout << std::fixed << std::setprecision(2);
    std::cout << "========================================\n";
    std::cout << "  Mode:           " << modeName << "\n";
    std::cout << "  Temperature:    " << std::setw(10) << T_keV << " keV ("
              << std::scientific << std::setprecision(2) << T_K << " K)\n";
    std::cout << "  Pressure:       " << std::setw(10) << std::setprecision(2)
              << P * 1e-6 << " MPa\n";
    std::cout << std::fixed;
    std::cout << "  Goal T/P:       " << std::setw(8) << std::setprecision(1)
              << goal_T << " keV / " << std::setw(8) << std::setprecision(2)
              << goal_P * 1e-6 << " MPa";
    std::cout << "  (target: " << std::setw(6) << std::setprecision(1)
              << target_T << " keV / " << std::setw(6) << std::setprecision(2)
              << target_P * 1e-6 << " MPa)\n";
    std::cout << "  Fusion power:   " << std::setw(10) << std::setprecision(2)
              << P_fus * 1e-6 << " MW";
    if (V > 0) std::cout << " (" << P_fus / V * 1e-6 << " MW/m^3)";
    std::cout << "\n";
    std::cout << "  Fusion efficiency: " << std::setprecision(1)
              << reacterGetEfficiency() * 100 << " %\n";
    std::cout << "  Mass flow inj:  " << std::setw(10) << std::setprecision(3)
              << mass_flow_inj * 1e6 << " mg/s";
    if (V > 0) std::cout << " (" << a * 1e6 << " mg/m^3/s)";
    std::cout << "\n";
    std::cout << "  Mass flow esc:  " << std::setw(10) << std::setprecision(3)
              << mass_flow_esc * 1e6 << " mg/s\n";
    std::cout << "  Injection/esc ratio: " << std::setprecision(2) << b << "\n";

    std::cout << "\n  Species densities (m^-3):\n";
    std::cout << std::scientific << std::setprecision(2);
    std::cout << "    D:   " << nD   << "\n";
    std::cout << "    T:   " << nT   << "\n";
    std::cout << "    3He: " << nHe3 << "\n";
    std::cout << "    p:   " << np   << "\n";
    std::cout << "    n:   " << nn   << "\n";
    std::cout << "    4He: " << nHe4 << "\n";
    std::cout << "    e:   " << ne   << "\n";

    std::cout << "\n  Reaction powers (W):\n";
    std::cout << "    DD -> T+p:     " << P_DD1  << "\n";
    std::cout << "    DD -> 3He+n:   " << P_DD2  << "\n";
    std::cout << "    DT -> 4He+n:   " << P_DT   << "\n";
    std::cout << "    D3He -> 4He+p: " << P_DHe3 << "\n";
    std::cout << "  Total fusion power: " << P_fus << " W\n";
    std::cout << "  Escape heat loss:   " << P_esc << " W\n";
    std::cout << "  Fuel heat cost:     " << P_heat_fuel << " W\n";
    std::cout << "========================================\n";
}

double Reacter::reacterGetTemp()         const { return T_keV; }
double Reacter::reacterGetPressure()     const { return P; }
double Reacter::reacterGetPfus()         const { return P_fus; }
double Reacter::reacterGetMassFlowInj()  const { return mass_flow_inj; }
double Reacter::reacterGetMassFlowEsc()  const { return mass_flow_esc; }

double Reacter::reacterGetEfficiency() const {
    constexpr double DD_max_J_per_kg = 43.2 * MeV_to_J / (6.0 * mD_kg);
    double max_power = mass_flow_inj * DD_max_J_per_kg;
    if (max_power <= 0) return 0;
    return P_fus / max_power;
}

double Reacter::reacterGetTotalDensity() const {
    return nD + nT + nHe3 + nHe4 + np + nn + ne;
}

bool Reacter::reacterIsAtTarget(double dead_zone) const {
    if (target_T <= 0 && target_P <= 0) return false;
    bool t_ok = (target_T <= 0) || (std::abs(T_keV - target_T) / target_T <= dead_zone);
    bool p_ok = (target_P <= 0) || (std::abs(P - target_P) / target_P <= dead_zone);
    return t_ok && p_ok;
}
