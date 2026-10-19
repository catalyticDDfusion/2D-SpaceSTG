#ifndef NOZZLE_HPP
#define NOZZLE_HPP

#include "fusion.hpp"

// ============================================================
// 粒子质量 (SI) — 补充 fusion.hpp 中没有的 H, O, H₂O
// ============================================================
inline constexpr double m_H_kg   = 1.007825032  * u_kg;   // H 原子
inline constexpr double m_O_kg   = 15.994914620 * u_kg;   // O 原子
inline constexpr double m_H2O_kg = 18.010564684 * u_kg;   // H₂O 分子

// ============================================================
// 水处理能耗 (SI) — 完全电离: H₂O → 2H⁺ + O⁸⁺ + 10e⁻
// ============================================================
// 解离   H₂O → 2H + O:          ~9.6 eV/分子 ≈ 5.15e7  J/kg
// 电离   2H → 2H⁺ + 2e⁻:        ~27.2 eV/分子
// 电离   O → O⁸⁺ + 8e⁻:         ~2044 eV/分子
// 合计   ~2071 eV/分子 ≈ 1.11e10 J/kg (解离 ~0.5%, 可合并)
inline constexpr double E_process_H2O = 1.115e10;  // H₂O 完全电离总能耗 (J/kg)
inline constexpr double E_diss_H2O    = 5.15e7;    // H₂O → 2H + O 纯解离 (J/kg)
inline constexpr double E_ion_strip   = 1.11e10;   // 解离原子 → 完全电离 (J/kg)
inline constexpr double ETA_ION       = 0.3;       // 电离功率分配系数
inline constexpr double m_e_kg        = 9.1093837e-31;  // 电子质量 (kg)

inline constexpr double g0              = 9.80665;   // 标准重力加速度 (m/s²)
inline constexpr double sigma_collision = 1.0e-18;   // 碰撞截面 (m²)
inline constexpr double Kn_crit         = 0.1;       // 连续流→过渡流 临界 Kn
inline constexpr double gamma_gas       = 5.0 / 3.0; // 单原子气体绝热指数

// ============================================================
// FusionNozzle 类
// ============================================================
class FusionNozzle {
public:
    // 构造: 喷口直径 (m) / 喷嘴效率 (0-1)
    // ★ 直径无默认值: 喷口几何是数据, 只能由使用方给出 (游戏中来自 Nozzle 模块的
    //   装配期推导, 见 ShipHardware::Build)。传 0 表示"未配置", 由 setExitDiameter 补。
    explicit FusionNozzle(double exit_diameter_m,
                          double nozzle_efficiency = 0.85);

    // --- 几何配置 ---
    // 设定喷口出口直径 (m)。直径与出口面积是同一对不变量, 必须同改
    // (面积 → 连续流密度/Kn; 直径 → Kn 分母), 故换算只在实现里定义一次。
    // 非法值 (d <= 0) 忽略, 保持原值。
    void setExitDiameter(double exit_diameter_m);

    void setReactorState(const Reacter& r);

    void compute();

    double getExhaustVelocity()     const;  // m/s
    double getExhaustVelocityKms()  const;  // km/s
    double getSpecificImpulse()     const;  // s
    double getThrust()              const;  // N
    double getExitTemperature()     const;  // K
    double getExitDensity()         const;  // kg/m³
    double getExitNumberDensity()   const;  // m⁻³
    double getMachNumber()          const;
    double getMeanFreePath()        const;  // m
    double getKnudsenNumber()       const;  // Kn at exit
    double getFrozenness()          const;  // 0=continuum, 1=frozen (Kn bridging)

    double getContinuumVelocity()   const;  // m/s
    double getFrozenVelocity()      const;  // m/s

    double getMassFlowPlasma()      const;  // kg/s
    double getMassFlowWater()       const;  // kg/s
    double getMassFlowTotal()       const;  // kg/s

    double getMassFractionD()       const;
    double getMassFractionH()       const;
    double getMassFractionO()       const;

    double getExitTemperature_eV()  const;

    double getExitRadius()          const;  // m

    // 出口各组分粒子数密度 (m⁻³)
    // n_i = n_exit × (mf_i × m_avg / m_i)
    double getNumberDensity_D()     const;
    double getNumberDensity_H()     const;
    double getNumberDensity_O()     const;

    double getPowerPlasmaIn()           const;
    double getPowerWaterHeating()       const;
    double getPowerWaterVaporization()  const;
    double getPowerWaterDissociation()  const;
    double getPowerKinetic()            const;
    double getPowerResidualThermal()    const;

    double getMixtureTemperature()  const;

    void logState() const;

private:
    void computeEscapeFractions();
    void computeWaterProcessing();
    void computeMixture();
    void computeVelocity();
    void computeExitPlane();

    double exit_diameter_;
    double exit_area_;
    double nozzle_efficiency_;

    double m_dot_plasma_;
    double P_plasma_in_;
    double T_plasma_keV_;
    double T_plasma_K_;
    double nD_, nT_, nHe3_, nHe4_, np_, nn_;
    // 反应堆喷管参数
    double expansion_ratio_;
    double m_dot_water_;

    double w_D_, w_T_, w_He3_, w_He4_, w_p_, w_n_;

    double P_water_heat_;
    double P_water_vaporize_;
    double P_water_dissociate_;
    double P_water_total_;

    double m_dot_total_;
    double m_avg_;
    double T_mix_;

    double P_avail_;
    double v_cont_;
    double v_frozen_;
    double Kn_cont_;
    double v_exhaust_;

    double F_thrust_;
    double I_sp_;
    double T_exit_K_;
    double rho_exit_;
    double n_exit_;
    double mach_;
    double lambda_mfp_;
    double Kn_exit_;

    double mf_D_, mf_H_, mf_O_;

    bool computed_;
};

#endif // NOZZLE_HPP
