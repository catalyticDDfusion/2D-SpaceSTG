#include "nozzle.hpp"
#include <iostream>
#include <cmath>
#include <iomanip>
#include <algorithm>

// ============================================================
// 构造
// ============================================================
// 直径 ↔ 面积的换算只在 setExitDiameter 里定义一次, 构造委托给它 (避免公式重复)。
FusionNozzle::FusionNozzle(double exit_diameter_m, double nozzle_efficiency)
    : exit_diameter_(0.0)      // 由下方 setExitDiameter 统一设定
    , exit_area_(0.0)
    , nozzle_efficiency_(nozzle_efficiency)
    // 等离子体输入
    , m_dot_plasma_(0), P_plasma_in_(0)
    , T_plasma_keV_(0), T_plasma_K_(0)
    , nD_(0), nT_(0), nHe3_(0), nHe4_(0), np_(0), nn_(0)
    , expansion_ratio_(50.0), m_dot_water_(0)
    // 逃逸分数
    , w_D_(0), w_T_(0), w_He3_(0), w_He4_(0), w_p_(0), w_n_(0)
    // 水处理
    , P_water_heat_(0), P_water_vaporize_(0)
    , P_water_dissociate_(0), P_water_total_(0)
    // 混合气
    , m_dot_total_(0), m_avg_(0), T_mix_(0)
    // 速度
    , P_avail_(0), v_cont_(0), v_frozen_(0), Kn_cont_(0), v_exhaust_(0)
    // 出口
    , F_thrust_(0), I_sp_(0), T_exit_K_(0)
    , rho_exit_(0), n_exit_(0), mach_(0)
    , lambda_mfp_(0), Kn_exit_(0)
    // 组分
    , mf_D_(0), mf_H_(0), mf_O_(0)
    // 守卫
    , computed_(false)
{
    setExitDiameter(exit_diameter_m);

    if (nozzle_efficiency_ < 0.01) nozzle_efficiency_ = 0.01;
    if (nozzle_efficiency_ > 1.0)  nozzle_efficiency_ = 1.0;
}

// ============================================================
// 几何配置
// ============================================================

// 喷口出口直径 (m)。直径与出口面积为不变量: 面积参与连续流密度与 Kn_cont_
// (computeVelocity), 直径参与 Kn_cont_/Kn_exit_ 的分母与 getExitRadius
// (computeExitPlane)。两者必须同改, 否则物理量自相矛盾。
void FusionNozzle::setExitDiameter(double exit_diameter_m) {
    if (exit_diameter_m <= 0.0) return;   // 非法输入: 保持原值, 不制造零面积
    exit_diameter_ = exit_diameter_m;
    exit_area_     = 3.141592653589793 * exit_diameter_m * exit_diameter_m * 0.25;
}

// ============================================================
// 输入: 从 Reacter 快照
// ============================================================
void FusionNozzle::setReactorState(const Reacter& r) {
    m_dot_plasma_   = r.mass_flow_esc;
    P_plasma_in_    = r.P_esc;
    T_plasma_keV_   = r.T_keV;
    T_plasma_K_     = r.T_keV * keV_to_J / k_B;
    nD_   = r.nD;
    nT_   = r.nT;
    nHe3_ = r.nHe3;
    nHe4_ = r.nHe4;
    np_   = r.np;
    nn_   = r.nn;
    expansion_ratio_ = r.expansion_ratio;
    m_dot_water_     = r.water_injection;
    computed_ = false;
}

// ============================================================
// Step 1: 计算逃逸质量分数 (复刻 Reacter::reacterForward 的 1/√m 加权)
// ============================================================
void FusionNozzle::computeEscapeFractions() {
    double inv_sqrt_mD   = 1.0 / std::sqrt(mD_kg);
    double inv_sqrt_mT   = 1.0 / std::sqrt(mT_kg);
    double inv_sqrt_mHe3 = 1.0 / std::sqrt(mHe3_kg);
    double inv_sqrt_mHe4 = 1.0 / std::sqrt(mHe4_kg);
    double inv_sqrt_mp   = 1.0 / std::sqrt(mp_kg);
    double inv_sqrt_mn   = 1.0 / std::sqrt(mn_kg);

    double sum_f = nD_ * inv_sqrt_mD + nT_ * inv_sqrt_mT
                 + nHe3_ * inv_sqrt_mHe3 + nHe4_ * inv_sqrt_mHe4
                 + np_ * inv_sqrt_mp + nn_ * inv_sqrt_mn;

    if (sum_f <= 0) return;

    double f_D   = (nD_   * inv_sqrt_mD)   / sum_f;
    double f_T   = (nT_   * inv_sqrt_mT)   / sum_f;
    double f_He3 = (nHe3_ * inv_sqrt_mHe3) / sum_f;
    double f_He4 = (nHe4_ * inv_sqrt_mHe4) / sum_f;
    double f_p   = (np_   * inv_sqrt_mp)   / sum_f;
    double f_n   = (nn_   * inv_sqrt_mn)   / sum_f;

    double sum_w = f_D * mD_kg + f_T * mT_kg + f_He3 * mHe3_kg
                 + f_He4 * mHe4_kg + f_p * mp_kg + f_n * mn_kg;

    if (sum_w <= 0) return;

    w_D_   = (f_D   * mD_kg)   / sum_w;
    w_T_   = (f_T   * mT_kg)   / sum_w;
    w_He3_ = (f_He3 * mHe3_kg) / sum_w;
    w_He4_ = (f_He4 * mHe4_kg) / sum_w;
    w_p_   = (f_p   * mp_kg)   / sum_w;
    w_n_   = (f_n   * mn_kg)   / sum_w;
}

// ============================================================
// Step 2: 水解离能耗 (100% 解离, 电离在 Step 3 用调和分区处理)
// ============================================================
void FusionNozzle::computeWaterProcessing() {
    if (m_dot_water_ <= 0) {
        P_water_heat_        = 0;
        P_water_vaporize_    = 0;
        P_water_dissociate_  = 0;
        P_water_total_       = 0;
        return;
    }
    // 液态→沸点→汽化 能耗可忽略
    P_water_heat_       = 0;
    P_water_vaporize_   = 0;
    // 100% 解离 (E_diss ≈ 5.15e7 J/kg, 相对排气动能 1.25e9 差 25 倍, 必然发生)
    P_water_dissociate_ = m_dot_water_ * E_diss_H2O;
    P_water_total_      = P_water_dissociate_;  // 电离部分在 computeMixture 中累加
}

// ============================================================
// Step 3: 混合气参数 (调和分区 — 部分电离模型)
// ============================================================
void FusionNozzle::computeMixture() {
    m_dot_total_ = m_dot_plasma_ + m_dot_water_;
    if (m_dot_total_ <= 0) return;

    // --- A. 扣解离能后的净功率 ---
    double P_net = P_plasma_in_ - P_water_dissociate_;
    if (P_net <= 0) { P_avail_ = 0; return; }

    // --- B. 调和分区计算电离功率 ---
    double alpha = 0.0;
    double P_ion_loss = 0.0;
    if (m_dot_water_ > 0) {
        double P_loss_ideal = m_dot_water_ * E_ion_strip;       // 100%电离
        double P_loss_max   = ETA_ION * P_net;                  // 物理上限
        P_ion_loss = (P_loss_ideal * P_loss_max) / (P_loss_ideal + P_loss_max);
        alpha = P_ion_loss / P_loss_ideal;  // 等效电离度 [0,1]
    }

    // --- C. 可用功率 (不再硬钳归零) ---
    P_avail_ = nozzle_efficiency_ * (P_net - P_ion_loss);
    if (P_avail_ < 1e-3) P_avail_ = 0;

    // 更新水处理总功率 (能量审计)
    P_water_total_ = P_water_dissociate_ + P_ion_loss;

    // --- D. 等离子体各组分质量流率 ---
    double m_dot_D   = w_D_   * m_dot_plasma_;
    double m_dot_T   = w_T_   * m_dot_plasma_;
    double m_dot_He3 = w_He3_ * m_dot_plasma_;
    double m_dot_He4 = w_He4_ * m_dot_plasma_;
    double m_dot_p   = w_p_   * m_dot_plasma_;
    double m_dot_n   = w_n_   * m_dot_plasma_;

    // --- E. 水产物质量流率 (与电离度无关, 电子质量可忽略) ---
    double m_dot_H_water = (2.0 * m_H_kg / m_H2O_kg) * m_dot_water_;
    double m_dot_O_water = (m_O_kg / m_H2O_kg) * m_dot_water_;

    // 质量分数 (忽略聚变产物杂质T/He3/He4/p/n, 归入D)
    mf_D_ = (m_dot_D + m_dot_T + m_dot_He3 + m_dot_He4 + m_dot_p + m_dot_n) / m_dot_total_;
    mf_H_ = m_dot_H_water / m_dot_total_;
    mf_O_ = m_dot_O_water / m_dot_total_;  // 仅水中的氧, 零加力=0

    // --- F. 粒子数流率 (水电离度 α 决定粒子数) ---
    double N_dot_D   = m_dot_D   / mD_kg;
    double N_dot_T   = m_dot_T   / mT_kg;
    double N_dot_He3 = m_dot_He3 / mHe3_kg;
    double N_dot_He4 = m_dot_He4 / mHe4_kg;
    double N_dot_p   = m_dot_p   / mp_kg;
    double N_dot_n   = m_dot_n   / mn_kg;

    double N_dot_e_plasma = N_dot_D + N_dot_T
                          + 2.0 * N_dot_He3 + 2.0 * N_dot_He4 + N_dot_p;

    // 水: 3 解离粒子 (2H+O) + 10α 自由电子
    double N_pH2O = 3.0 + 10.0 * alpha;
    double N_dot_water = (m_dot_water_ / m_H2O_kg) * N_pH2O;

    double N_dot_total = N_dot_D + N_dot_T + N_dot_He3 + N_dot_He4
                       + N_dot_p + N_dot_n + N_dot_e_plasma + N_dot_water;

    m_avg_ = (N_dot_total > 0) ? m_dot_total_ / N_dot_total : mD_kg;

    if (P_avail_ <= 0) return;

    // 混合气滞止温度
    T_mix_ = 0.4 * (P_avail_ / m_dot_total_) * (m_avg_ / k_B);
}

// ============================================================
// Step 4: 两极限速度 + 跨区桥函数
// ============================================================
void FusionNozzle::computeVelocity() {
    if (m_dot_total_ <= 0 || P_avail_ <= 0 || m_avg_ <= 0) {
        v_cont_ = v_frozen_ = v_exhaust_ = 0;
        Kn_cont_ = 0;
        return;
    }

    // 连续流极限 (全部滞止焓 → 动能)
    v_cont_ = std::sqrt(2.0 * P_avail_ / m_dot_total_);

    // 冻结流极限 (喉部冻结, T* = 0.75 T_mix for γ=5/3)
    // v_frozen = c_s* = sqrt(γ k_B T* / m_avg)
    double T_star = T_mix_ * 2.0 / (gamma_gas + 1.0);  // T* = 0.75 T_mix
    v_frozen_ = std::sqrt(gamma_gas * k_B * T_star / m_avg_);

    // --- Knudsen 数 (基于连续流假设估算) ---
    double rho_cont = m_dot_total_ / (exit_area_ * v_cont_);
    double n_cont   = rho_cont / m_avg_;
    double lambda_cont = (n_cont > 0) ? 1.0 / (n_cont * sigma_collision) : 1e99;
    Kn_cont_ = lambda_cont / exit_diameter_;

    // --- 桥函数: 平滑连接连续流和冻结流 ---
    // v_ex = v_frozen + (v_cont - v_frozen) / (1 + Kn/Kn_crit)
    v_exhaust_ = v_frozen_ + (v_cont_ - v_frozen_) / (1.0 + Kn_cont_ / Kn_crit);
}

// ============================================================
// Step 5: 出口平面参数
// ============================================================
void FusionNozzle::computeExitPlane() {
    if (m_dot_total_ <= 0 || v_exhaust_ <= 0) {
        F_thrust_ = I_sp_ = 0;
        T_exit_K_ = rho_exit_ = n_exit_ = mach_ = 0;
        lambda_mfp_ = Kn_exit_ = 0;
        return;
    }

    // 推力 & 比冲
    F_thrust_ = m_dot_total_ * v_exhaust_;
    I_sp_     = v_exhaust_ / g0;

    // 出口密度 (连续性方程)
    rho_exit_ = m_dot_total_ / (exit_area_ * v_exhaust_);
    n_exit_   = rho_exit_ / m_avg_;

    // 出口温度: 能量守恒
    // h₀ = v_ex²/2 + (5/2)(k_B/m_avg)T_exit
    // → T_exit = T_mix - (m_avg / 5k_B) × v_ex²
    double delta_T = (m_avg_ / (5.0 * k_B)) * v_exhaust_ * v_exhaust_;
    T_exit_K_ = T_mix_ - delta_T;
    if (T_exit_K_ < 0) T_exit_K_ = 0;

    // 声速 & 马赫数
    double c_s = std::sqrt(gamma_gas * k_B * T_exit_K_ / m_avg_);
    mach_ = (c_s > 0) ? v_exhaust_ / c_s : 0;

    // 自由程 & Knudsen 数
    lambda_mfp_ = (n_exit_ > 0) ? 1.0 / (n_exit_ * sigma_collision) : 1e99;
    Kn_exit_    = lambda_mfp_ / exit_diameter_;
}

// ============================================================
// 主计算入口
// ============================================================
void FusionNozzle::compute() {
    computeEscapeFractions();
    computeWaterProcessing();
    computeMixture();
    computeVelocity();
    computeExitPlane();
    computed_ = true;
}

// ============================================================
// 查询接口
// ============================================================
double FusionNozzle::getExhaustVelocity()     const { return v_exhaust_; }
double FusionNozzle::getExhaustVelocityKms()  const { return v_exhaust_ * 1e-3; }
double FusionNozzle::getSpecificImpulse()     const { return I_sp_; }
double FusionNozzle::getThrust()              const { return F_thrust_; }
double FusionNozzle::getExitTemperature()     const { return T_exit_K_; }
double FusionNozzle::getExitDensity()         const { return rho_exit_; }
double FusionNozzle::getExitNumberDensity()   const { return n_exit_; }
double FusionNozzle::getMachNumber()          const { return mach_; }
double FusionNozzle::getMeanFreePath()        const { return lambda_mfp_; }
double FusionNozzle::getKnudsenNumber()       const { return Kn_exit_; }
double FusionNozzle::getFrozenness()          const {
    if (Kn_exit_ <= 0.0) return 0.0;
    return Kn_exit_ / (Kn_exit_ + Kn_crit);  // Kn→0→0(连续), Kn→∞→1(冻结)
}
double FusionNozzle::getContinuumVelocity()   const { return v_cont_; }
double FusionNozzle::getFrozenVelocity()      const { return v_frozen_; }
double FusionNozzle::getMassFlowPlasma()      const { return m_dot_plasma_; }
double FusionNozzle::getMassFlowWater()       const { return m_dot_water_; }
double FusionNozzle::getMassFlowTotal()       const { return m_dot_total_; }
double FusionNozzle::getMassFractionD()       const { return mf_D_; }
double FusionNozzle::getMassFractionH()       const { return mf_H_; }
double FusionNozzle::getMassFractionO()       const { return mf_O_; }
double FusionNozzle::getPowerPlasmaIn()           const { return P_plasma_in_; }
double FusionNozzle::getPowerWaterHeating()       const { return P_water_heat_; }
double FusionNozzle::getPowerWaterVaporization()  const { return P_water_vaporize_; }
double FusionNozzle::getPowerWaterDissociation()  const { return P_water_dissociate_; }
double FusionNozzle::getPowerKinetic()            const { return 0.5 * m_dot_total_ * v_exhaust_ * v_exhaust_; }
double FusionNozzle::getPowerResidualThermal()    const { return P_avail_ - getPowerKinetic(); }
double FusionNozzle::getMixtureTemperature()      const { return T_mix_; }

double FusionNozzle::getExitTemperature_eV() const {
    return T_exit_K_ * k_B / keV_to_J;
}

double FusionNozzle::getExitRadius() const {
    return exit_diameter_ * 0.5;
}

double FusionNozzle::getNumberDensity_D() const {
    // n_D = n_exit × (mf_D × m_avg / mD)
    if (n_exit_ <= 0 || m_avg_ <= 0) return 0;
    return n_exit_ * (mf_D_ * m_avg_ / mD_kg);
}

double FusionNozzle::getNumberDensity_H() const {
    if (n_exit_ <= 0 || m_avg_ <= 0) return 0;
    return n_exit_ * (mf_H_ * m_avg_ / m_H_kg);
}

double FusionNozzle::getNumberDensity_O() const {
    if (n_exit_ <= 0 || m_avg_ <= 0) return 0;
    return n_exit_ * (mf_O_ * m_avg_ / m_O_kg);
}

// ============================================================
// 格式化输出
// ============================================================
void FusionNozzle::logState() const {
    if (!computed_) {
        std::cout << "Nozzle: 尚未计算. 请先调用 setReactorState() 和 compute().\n";
        return;
    }

    std::cout << std::fixed;
    std::cout << "========================================\n";
    std::cout << "  聚变推进喷管 — 排气分析\n";
    std::cout << "========================================\n";

    // 工况标识
    std::cout << "\n--- 流态诊断 ---\n";
    std::cout << "  Kn_cont (连续流假设): " << std::scientific << std::setprecision(3)
              << Kn_cont_ << std::fixed << "\n";
    std::cout << "  Kn_exit (实际出口):   " << std::scientific << std::setprecision(3)
              << Kn_exit_ << std::fixed << "\n";
    const char* regime = (Kn_exit_ < 0.01) ? "连续流" :
                         (Kn_exit_ < 0.1)  ? "滑移流" :
                         (Kn_exit_ < 10.0) ? "过渡流" : "自由分子流 (冻结)";
    std::cout << "  流态: " << regime;
    if (Kn_exit_ > 0.1) std::cout << "  ⚠ 连续流假设不适用, 已启用冻结修正";
    std::cout << "\n";

    // 排气速度
    std::cout << "\n--- 排气速度 ---\n";
    std::cout << "  v_cont   (连续流极限): " << std::setw(10) << std::setprecision(2)
              << v_cont_ * 1e-3 << " km/s\n";
    std::cout << "  v_frozen (冻结流极限): " << std::setw(10) << std::setprecision(2)
              << v_frozen_ * 1e-3 << " km/s\n";
    std::cout << "  v_ex     (实际排气):   " << std::setw(10) << std::setprecision(2)
              << v_exhaust_ * 1e-3 << " km/s\n";

    // 推进性能
    std::cout << "\n--- 推进性能 ---\n";
    std::cout << "  推力:       " << std::setw(10) << std::setprecision(2);
    if (F_thrust_ > 1e6)      std::cout << F_thrust_ * 1e-6 << " MN\n";
    else if (F_thrust_ > 1e3) std::cout << F_thrust_ * 1e-3 << " kN\n";
    else                      std::cout << F_thrust_ << " N\n";

    std::cout << "  比冲 I_sp:  " << std::setw(10) << std::setprecision(1)
              << I_sp_ << " s";

    // 比冲分类
    if (I_sp_ > 10000)       std::cout << "  (聚变推进级)";
    else if (I_sp_ > 1000)   std::cout << "  (电推进级)";
    else if (I_sp_ > 300)    std::cout << "  (化学推进上限)";
    std::cout << "\n";

    // 质量流率
    std::cout << "\n--- 质量流率 ---\n";
    std::cout << "  等离子体逃逸: " << std::setw(10) << std::setprecision(3)
              << m_dot_plasma_ * 1e6 << " mg/s\n";
    std::cout << "  注水率:       " << std::setw(10) << std::setprecision(3)
              << m_dot_water_ * 1e3 << " g/s  (" << m_dot_water_ * 1e6 << " mg/s)\n";
    std::cout << "  总质量流率:   " << std::setw(10) << std::setprecision(3)
              << m_dot_total_ * 1e3 << " g/s\n";

    // 出口平面
    std::cout << "\n--- 出口平面 (D=" << std::setprecision(1) << exit_diameter_ << " m, A="
              << std::setprecision(2) << exit_area_ << " m²) ---\n";
    std::cout << "  温度:     " << std::scientific << std::setprecision(2)
              << T_exit_K_ << " K" << std::fixed << "\n";
    std::cout << "  密度:     " << std::scientific << std::setprecision(2)
              << rho_exit_ << " kg/m³\n" << std::fixed;
    std::cout << "  数密度:   " << std::scientific << std::setprecision(2)
              << n_exit_ << " m⁻³\n" << std::fixed;
    std::cout << "  马赫数:   " << std::setw(8) << std::setprecision(2) << mach_ << "\n";
    std::cout << "  自由程:   " << std::setw(8) << std::setprecision(3)
              << lambda_mfp_ << " m";
    if (lambda_mfp_ > exit_diameter_) std::cout << "  ⚠ λ > D_exit";
    std::cout << "\n";

    // 组分
    std::cout << "\n--- 出口组分 (质量分数) ---\n";
    std::cout << "  D: " << std::setw(8) << std::setprecision(4) << mf_D_ * 100 << " %\n";
    std::cout << "  H: " << std::setw(8) << std::setprecision(4) << mf_H_ * 100 << " %\n";
    std::cout << "  O: " << std::setw(8) << std::setprecision(4) << mf_O_ * 100 << " %\n";

    // 能量审计
    std::cout << "\n--- 能量审计 ---\n";
    double scale = (P_plasma_in_ > 1e6) ? 1e-6 : 1e-3;
    const char* unit = (P_plasma_in_ > 1e6) ? "MW" : "kW";
    std::cout << "  等离子体热功率:     " << std::setw(10) << std::setprecision(3)
              << P_plasma_in_ * scale << " " << unit << "\n";
    std::cout << "  水完全电离 (解离+电离): " << std::setw(10) << std::setprecision(3)
              << P_water_dissociate_ * scale << " " << unit;
    if (P_water_dissociate_ > P_plasma_in_ * 0.5)
        std::cout << "  ⚠ 电离能耗占比过高, P_avail 严重不足";
    std::cout << "\n";
    std::cout << "  可用功率:           " << std::setw(10) << std::setprecision(3)
              << P_avail_ * scale << " " << unit;
    if (P_avail_ <= 0) std::cout << "  ⚠ 功率不足!";
    std::cout << "\n";
    std::cout << "  动能功率:           " << std::setw(10) << std::setprecision(3)
              << getPowerKinetic() * scale << " " << unit << "\n";
    std::cout << "  残余热功率:         " << std::setw(10) << std::setprecision(3)
              << getPowerResidualThermal() * scale << " " << unit << "\n";

    // 综合效率
    double overall_eff = (P_plasma_in_ > 0) ? getPowerKinetic() / P_plasma_in_ * 100 : 0;
    std::cout << "  总能效 (动能/输入): " << std::setw(10) << std::setprecision(1)
              << overall_eff << " %\n";

    std::cout << "========================================\n";
}
