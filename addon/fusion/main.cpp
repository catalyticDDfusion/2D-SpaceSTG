#include "fusion.hpp"
#include "nozzle.hpp"
#include <iostream>
#include <fstream>
#include <iomanip>
#include <cmath>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

// ============================================================
// 模式 1: 批量扫描
// ============================================================
void runBatch() {
    double A_keV, B_keV, X_keV;
    double target_P_MPa;
    double a_guess_mg;
    double totalTime_s;
    double dt_ms;

    std::cout << "起始温度 A (keV): ";  std::cin >> A_keV;
    std::cout << "终止温度 B (keV): ";  std::cin >> B_keV;
    std::cout << "温度步长 X (keV): ";  std::cin >> X_keV;
    std::cout << "目标压强 (MPa): ";    std::cin >> target_P_MPa;
    std::cout << "初始注入率猜测 a (mg/m^3/s): "; std::cin >> a_guess_mg;
    std::cout << "总模拟时间 (s): ";    std::cin >> totalTime_s;
    std::cout << "时间步长 (ms): ";     std::cin >> dt_ms;

    double target_P    = target_P_MPa * 1e6;
    double a_guess     = a_guess_mg * 1e-6;
    double dt          = dt_ms * 1e-3;

    int totalSteps  = static_cast<int>(totalTime_s / dt);
    int T_count     = static_cast<int>((B_keV - A_keV) / X_keV) + 1;
    constexpr int stableThreshold = 100;
    constexpr double dead_zone    = 0.001;

    std::cout << "\n--- 参数汇总 ---\n";
    std::cout << "  温度范围: " << A_keV << " ~ " << B_keV << " keV, 步长 " << X_keV << " keV (" << T_count << " 个点)\n";
    std::cout << "  目标压强: " << target_P_MPa << " MPa\n";
    std::cout << "  初始 a:   " << a_guess_mg << " mg/m^3/s\n";
    std::cout << "  Kp:       1.5 (Ki=3.0, 硬编码)\n";
    std::cout << "  总步数:   " << totalSteps << " (dt=" << dt_ms << " ms, 共 " << totalTime_s << " s)\n";
    std::cout << "  判稳条件: 连续 " << stableThreshold << " 步 T/P 误差 < ±0.1%\n\n";

    std::ofstream fout("fusion_result.txt");
    fout << std::scientific << std::setprecision(4);
    fout << "# T_keV  P_Pa  a_kg/m3/s  b  Pfus_W  P_DD1  P_DD2  P_DT  P_DHe3  "
         << "nD  nT  nHe3  np  nn  nHe4  efficiency  stable  steps\n";
    fout << "# target_P = " << target_P_MPa << " MPa, Kp=1.5 Ki=3.0, dt = " << dt_ms << " ms\n";

    std::cout << "开始扫描...\n\n";

    Reacter r(1.0);
    r.reacterTarget(0, target_P);

    for (double T_target = A_keV; T_target <= B_keV + 1e-9; T_target += X_keV) {
        r.reacterTarget(T_target, target_P);
        r.reacterInit(T_target, target_P, a_guess);
        r.reacterSetGoal(T_target, target_P);
        r.reacterCtrlTrigger(2);  // STEADY, PI 接管

        int stableCount = 0, actualSteps = 0;
        bool converged = false;

        for (int step = 0; step < totalSteps; ++step) {
            r.reacterForward(dt);
            actualSteps++;
            if (r.reacterIsAtTarget(dead_zone)) {
                stableCount++;
                if (stableCount >= stableThreshold) { converged = true; break; }
            } else {
                stableCount = 0;
            }
        }

        std::cout << "T=" << std::setw(6) << std::setprecision(1) << T_target
                  << " keV  " << (converged ? "✓ 收敛" : "✗ 未收敛")
                  << "  步数: " << std::setw(6) << actualSteps
                  << "  Pfus: " << std::setw(8) << std::setprecision(1)
                  << r.reacterGetPfus() * 1e-6 << " MW"
                  << "  效率: " << std::setw(5) << std::setprecision(1)
                  << r.reacterGetEfficiency() * 100 << " %"
                  << "  a: " << std::setw(6) << std::setprecision(2)
                  << r.a * 1e6 << " mg/m^3/s"
                  << std::endl;

        fout << T_target << "  " << r.reacterGetPressure() << "  "
             << r.a << "  " << r.b << "  " << r.reacterGetPfus() << "  "
             << r.P_DD1 << "  " << r.P_DD2 << "  " << r.P_DT << "  " << r.P_DHe3 << "  "
             << r.nD << "  " << r.nT << "  " << r.nHe3 << "  "
             << r.np << "  " << r.nn << "  " << r.nHe4 << "  "
             << r.reacterGetEfficiency() << "  " << (converged ? 1 : 0) << "  "
             << actualSteps << "\n";
    }

    fout.close();
    std::cout << "\n--- 最后一个温度点的详细状态 ---\n";
    r.reacterLog();
    std::cout << "\n结果已写入 fusion_result.txt\n";
}

// ============================================================
// 模式 2: 单点时序
// ============================================================
void runSingle() {
    double T_keV, P_MPa, a_mg, totalTime_s, dt_ms;

    std::cout << "目标温度 (keV): ";     std::cin >> T_keV;
    std::cout << "目标压强 (MPa): ";     std::cin >> P_MPa;
    std::cout << "初始 a (mg/m^3/s): ";  std::cin >> a_mg;
    std::cout << "总模拟时间 (s): ";     std::cin >> totalTime_s;
    std::cout << "时间步长 (ms): ";      std::cin >> dt_ms;

    double P_Pa = P_MPa * 1e6;
    double a_si = a_mg * 1e-6;
    double dt   = dt_ms * 1e-3;

    long long steps = (long long)(totalTime_s / dt);
    long long log_interval = steps / 500;
    if (log_interval < 1) log_interval = 1;

    std::cout << "\n  Target T = " << T_keV << " keV, P = " << P_MPa << " MPa\n";
    std::cout << "  Init a = " << a_mg << " mg/m^3/s, Kp=1.5 Ki=3.0\n";
    std::cout << "  dt = " << dt_ms << " ms, steps = " << steps << "\n\n";

    Reacter r(1.0);
    r.reacterTarget(T_keV, P_Pa);
    r.reacterInit(T_keV, P_Pa, a_si);
    r.reacterSetGoal(T_keV, P_Pa);
    r.reacterCtrlTrigger(2);  // STEADY, PI 接管

    std::ofstream flog("fusion_output.txt");
    flog << std::scientific << std::setprecision(6);
    flog << "# t  T_keV  P_Pa  nD  nT  nHe3  np  nn  nHe4  a  b  Pfus  P_DD1  P_DD2  P_DT  P_DHe3\n";

    std::cout << "    t(s)       T(keV)    P(MPa)   Pfus(MW)   a(mg/m3)    b\n";
    std::cout << "  -----------------------------------------------------------\n";

    for (long long i = 0; i <= steps; ++i) {
        r.reacterForward(dt);
        if (i % log_interval == 0) {
            double t = i * dt;
            std::cout << std::setw(10) << std::setprecision(4) << t
                      << std::setw(12) << std::setprecision(2) << r.T_keV
                      << std::setw(11) << std::setprecision(2) << r.P / 1e6
                      << std::setw(12) << std::setprecision(2) << r.P_fus / 1e6
                      << std::setw(11) << std::setprecision(3) << r.a * 1e6
                      << std::setw(9) << std::setprecision(3) << r.b << "\n";
            flog << t << " " << r.T_keV << " " << r.P << " "
                 << r.nD << " " << r.nT << " " << r.nHe3 << " "
                 << r.np << " " << r.nn << " " << r.nHe4 << " "
                 << r.a << " " << r.b << " " << r.P_fus << " "
                 << r.P_DD1 << " " << r.P_DD2 << " " << r.P_DT << " " << r.P_DHe3 << "\n";
        }
    }

    flog.close();
    std::cout << "\n--- Final state ---\n";
    r.reacterLog();
    std::cout << "\nTime series → fusion_output.txt\n";
}

// ============================================================
// 模式 3: 起堆模拟
// ============================================================
void runStartup() {
    double T_target, P_target_MPa, T_init, a_steady_mg, dt_ms;

    std::cout << "目标温度 (keV):      ";  std::cin >> T_target;
    std::cout << "目标压强 (MPa):      ";  std::cin >> P_target_MPa;
    std::cout << "预热温度 (keV):      ";  std::cin >> T_init;
    std::cout << "稳态注入率 a (mg/m3/s): "; std::cin >> a_steady_mg;
    std::cout << "时间步长 (ms):       ";  std::cin >> dt_ms;

    double P_target = P_target_MPa * 1e6;
    double a_steady  = a_steady_mg * 1e-6;
    double dt        = dt_ms * 1e-3;

    // 计算填充密度: 纯D, 密度在目标T时对应目标P
    // P = 2 * nD * kB * T  →  nD = P / (2 * kB * T)
    double T_K_target = T_target * keV_to_J / k_B;
    double T_K_init   = T_init   * keV_to_J / k_B;
    double nD_fill    = P_target / (2.0 * k_B * T_K_target);
    double P_init     = 2.0 * nD_fill * k_B * T_K_init;  // P在射线上: P_init = P_target * T_init / T_target
    double E_preheat  = 1.5 * P_init;  // V=1, 只计热化能量 (忽略解离/电离)

    std::cout << "\n  ====== 起堆参数 ======\n";
    std::cout << std::scientific << std::setprecision(3);
    std::cout << "  填充密度 nD:     " << nD_fill << " m^-3\n";
    std::cout << "  初始压强 P_init: " << P_init * 1e-6 << " MPa\n";
    std::cout << std::fixed;
    std::cout << "  预热耗能:        " << std::setprecision(2) << E_preheat * 1e-6 << " MJ\n";
    std::cout << "  (仅热化, 忽略解离/电离)\n\n";

    Reacter r(1.0);
    r.reacterTarget(T_target, P_target);
    r.reacterInit(T_init, P_init, a_steady);  // a0 存稳态注入率, 但模式1会覆盖 a=0
    r.reacterCtrlTrigger(1);                   // STARTUP: a=0, b=0, PI禁用

    std::ofstream flog("fusion_startup.txt");
    flog << std::scientific << std::setprecision(6);
    flog << "# t  T_keV  P_Pa  nD  nT  nHe3  np  nn  nHe4  a  b  Pfus  P_DD1  P_DD2  P_DT  P_DHe3\n";

    std::cout << "    t(s)       T(keV)    P(MPa)   Pfus(MW)   a(mg/m3)    b    mode\n";
    std::cout << "  ---------------------------------------------------------------\n";

    constexpr double T_switch_frac = 0.90;  // T 达到目标 90% 时立刻切入稳态
    long long step  = 0;
    long long log_interval = 500;            // 每500步打印一次

    auto logState = [&](const char* tag) {
        double t = step * dt;
        std::cout << std::setw(4) << tag << std::setw(8) << std::setprecision(3) << t
                  << std::setw(12) << std::setprecision(2) << r.T_keV
                  << std::setw(10) << std::setprecision(2) << r.P * 1e-6
                  << std::setw(12) << std::setprecision(2) << r.P_fus * 1e-6
                  << std::setw(11) << std::setprecision(3) << r.a * 1e6
                  << std::setw(7) << std::setprecision(3) << r.b
                  << std::setw(8) << (r.mode == ReactorMode::STARTUP ? "RAMP" : "STEADY")
                  << std::endl;
        flog << t << " " << r.T_keV << " " << r.P << " "
             << r.nD << " " << r.nT << " " << r.nHe3 << " "
             << r.np << " " << r.nn << " " << r.nHe4 << " "
             << r.a << " " << r.b << " " << r.P_fus << " "
             << r.P_DD1 << " " << r.P_DD2 << " " << r.P_DT << " " << r.P_DHe3 << "\n";
    };

    logState(" ");

    // 爬升阶段: 正反馈过程, T ≥ 90% 目标时立刻切入 PI 防止过冲
    while (r.T_keV < T_target * T_switch_frac) {
        r.reacterForward(dt);
        step++;
        if (step % log_interval == 0) {
            logState(" ");
        }
    }

    // 切入稳态
    logState(" ");
    std::cout << "  ---> 切换至稳态模式 (PI接管) ---\n";
    r.reacterCtrlTrigger(2);  // STEADY

    // 稳态维持阶段: 模拟反应堆持续运行, 同时检测稳态收敛
    constexpr double maintain_s    = 10.0;   // 维持运行 10 秒
    constexpr double dead_zone     = 0.001;  // 0.1% 死区 (与批量扫描一致)
    constexpr int    stableThreshold = 100;  // 连续稳态步数阈值 (与批量扫描一致)
    long long maintainSteps = static_cast<long long>(maintain_s / dt);
    int stableCount = 0;
    bool converged = false;

    for (long long i = 0; i < maintainSteps; ++i) {
        r.reacterForward(dt);
        step++;

        if (!converged && r.reacterIsAtTarget(dead_zone)) {
            stableCount++;
            if (stableCount >= stableThreshold) {
                converged = true;
                std::cout << "  ✓ 稳态达成 (连续 " << stableThreshold << " 步 T/P 误差 < ±0.1%), t="
                          << std::setprecision(4) << step * dt << " s\n";
            }
        } else if (!converged) {
            stableCount = 0;
        }

        if (i % (maintainSteps / 20) == 0) logState(" ");  // 约 20 个采样点
    }
    logState(" ");

    flog.close();
    std::cout << "\n--- 最终状态 ---\n";
    r.reacterLog();
    std::cout << "\n起堆完成, 时序 → fusion_startup.txt\n";
}

// ============================================================
// 模式 4: 推进模拟 (起堆→待机→战斗 全流程)
// ============================================================
void runPropulsion() {
    double T_combat, P_combat_MPa, a0_combat_mg;
    double T_standby, P_standby_MPa, a0_standby_mg;
    double T_preheat, dt_ms;
    double exp_ratio, water_g_s;

    std::cout << "=== 战斗模式参数 ===\n";
    std::cout << "  温度 (keV):             "; std::cin >> T_combat;
    std::cout << "  压强 (MPa):             "; std::cin >> P_combat_MPa;
    std::cout << "  a0 注入率 (mg/m^3/s):   "; std::cin >> a0_combat_mg;
    std::cout << "\n=== 待机模式参数 ===\n";
    std::cout << "  温度 (keV):             "; std::cin >> T_standby;
    std::cout << "  压强 (MPa):             "; std::cin >> P_standby_MPa;
    std::cout << "  a0 注入率 (mg/m^3/s):   "; std::cin >> a0_standby_mg;
    std::cout << "\n=== 通用参数 ===\n";
    std::cout << "  预热温度 (keV):         "; std::cin >> T_preheat;
    std::cout << "  时间步长 (ms):          "; std::cin >> dt_ms;
    std::cout << "  喷管扩张比:             "; std::cin >> exp_ratio;
    std::cout << "  注水率 (g/s):           "; std::cin >> water_g_s;

    double P_combat  = P_combat_MPa  * 1e6;
    double P_standby = P_standby_MPa * 1e6;
    double a0_c = a0_combat_mg  * 1e-6;
    double dt   = dt_ms * 1e-3;

    // 初始填充: 纯D, 密度对应 standby 目标 (先待机)
    double T_K_standby = T_standby * keV_to_J / k_B;
    double T_K_init    = T_preheat * keV_to_J / k_B;
    double nD_fill     = P_standby / (2.0 * k_B * T_K_standby);
    double P_init      = 2.0 * nD_fill * k_B * T_K_init;

    std::cout << "\n========== 参数汇总 ==========\n";
    std::cout << std::scientific << std::setprecision(3);
    std::cout << "  填充密度 nD: " << nD_fill << " m^-3";
    std::cout << " (基于 standby " << T_standby << " keV, " << P_standby_MPa << " MPa)\n";
    std::cout << "  初始压强:    " << P_init * 1e-6 << " MPa @ " << T_preheat << " keV\n";
    std::cout << std::fixed;
    std::cout << "  dt: " << dt_ms << " ms\n";
    std::cout << "  扩张比: " << exp_ratio << ", 注水: " << water_g_s << " g/s\n";

    // --- 通用常量 ---
    constexpr double dead_zone     = 0.001;
    constexpr int stableThreshold  = 100;

    // --- 反应堆初始化 ---
    Reacter r(1.0);
    r.reacterInit(T_preheat, P_init, a0_c);  // 初始等离子体, 统一 a0, PI 自行调节 f_inj
    r.reacterSetNozzle(exp_ratio, water_g_s * 1e-3);

    // ================================================================
    // Phase 1: 冷启动 → 待机
    // ================================================================
    std::cout << "\n========== Phase 1: 冷启动 → 待机 ==========\n";
    r.reacterSetGoal(T_standby, P_standby);
    r.reacterCtrlTrigger(1);  // STARTUP → 自动切 STEADY

    constexpr double phase1_s = 30.0;
    long long phase1Steps = static_cast<long long>(phase1_s / dt);
    long long logInt = phase1Steps / 150;
    if (logInt < 1) logInt = 1;

    double t = 0;
    int stableCount = 0;
    bool standbyReady = false;

    std::cout << "  t(s)       T(keV)    P(MPa)   Pfus(MW)   a(mg/m3)    b     mode\n";
    std::cout << "  -----------------------------------------------------------------\n";

    for (long long i = 0; i < phase1Steps; ++i) {
        r.reacterForward(dt);
        t += dt;

        if (!standbyReady && r.mode == ReactorMode::STEADY
            && r.reacterIsAtTarget(dead_zone)) {
            stableCount++;
            if (stableCount >= stableThreshold) {
                standbyReady = true;
                std::cout << "\n  >>> 待机稳态达成 @ t=" << std::setprecision(2) << t << "s <<<\n\n";
            }
        } else if (!standbyReady && r.mode == ReactorMode::STEADY) {
            stableCount = 0;
        }

        if (i % logInt == 0) {
            const char* m = (r.mode == ReactorMode::STARTUP)  ? "RAMP" :
                            (r.mode == ReactorMode::STEADY)   ? "STEADY" :
                            (r.mode == ReactorMode::DEPRESS)  ? "DEPRESS" : "????";
            std::cout << std::setw(8) << std::setprecision(2) << t
                      << std::setw(12) << std::setprecision(1) << r.T_keV
                      << std::setw(10) << std::setprecision(2) << r.P * 1e-6
                      << std::setw(12) << std::setprecision(1) << r.P_fus * 1e-6
                      << std::setw(10) << std::setprecision(2) << r.a * 1e6
                      << std::setw(8) << std::setprecision(2) << r.b
                      << std::setw(8) << m << "\n";
        }

        if (standbyReady) break;
    }

    std::cout << "\n--- 待机模式 最终状态 ---\n";
    r.reacterLog();

    // 待机喷管分析
    FusionNozzle nozzle_standby(8.0, 0.85);
    nozzle_standby.setReactorState(r);
    nozzle_standby.compute();
    std::cout << "\n[待机喷管性能]\n";
    nozzle_standby.logState();

    // ================================================================
    // Phase 2: 待机 → 战斗
    // ================================================================
    std::cout << "\n========== Phase 2: 待机 → 战斗 ==========\n";
    r.reacterSetGoal(T_combat, P_combat);   // 只改 goal, setpoint filter 平滑追
    // a0 不变 (全程统一), 保持在 STEADY, PI 双环独立调节 (P 环收紧 f_esc 推压强)

    stableCount = 0;
    bool combatReady = false;
    constexpr double phase2_s = 30.0;
    long long phase2Steps = static_cast<long long>(phase2_s / dt);

    for (long long i = 0; i < phase2Steps; ++i) {
        r.reacterForward(dt);
        t += dt;

        if (!combatReady && r.mode == ReactorMode::STEADY
            && r.reacterIsAtTarget(dead_zone)) {
            stableCount++;
            if (stableCount >= stableThreshold) {
                combatReady = true;
                std::cout << "\n  >>> 战斗稳态达成 @ t=" << std::setprecision(2) << t << "s <<<\n\n";
            }
        } else if (!combatReady && r.mode == ReactorMode::STEADY) {
            stableCount = 0;
        }

        if (i % logInt == 0) {
            const char* m = (r.mode == ReactorMode::STARTUP) ? "RAMP" :
                            (r.mode == ReactorMode::STEADY)  ? "STEADY" : "????";
            std::cout << std::setw(8) << std::setprecision(2) << t
                      << std::setw(12) << std::setprecision(1) << r.T_keV
                      << std::setw(10) << std::setprecision(2) << r.P * 1e-6
                      << std::setw(12) << std::setprecision(1) << r.P_fus * 1e-6
                      << std::setw(10) << std::setprecision(2) << r.a * 1e6
                      << std::setw(8) << std::setprecision(2) << r.b
                      << std::setw(8) << m << "\n";
        }

        if (combatReady) break;
    }

    std::cout << "\n--- 战斗模式 最终状态 ---\n";
    r.reacterLog();

    // --- 战斗喷管分析 ---
    FusionNozzle nozzle_combat(8.0, 0.85);
    nozzle_combat.setReactorState(r);
    nozzle_combat.compute();
    std::cout << "\n[战斗喷管性能]\n";
    nozzle_combat.logState();

    // --- 文件输出总结 ---
    std::ofstream fout("fusion_nozzle.txt");
    fout << std::scientific << std::setprecision(6);
    fout << "# Fusion Propulsion — Standby→Combat Cycle\n";
    fout << "# Standby: T=" << T_standby << " keV, P=" << P_standby_MPa << " MPa"
         << ", a0=" << a0_standby_mg << " mg/m3/s\n";
    fout << "# Combat: T=" << T_combat << " keV, P=" << P_combat_MPa << " MPa"
         << ", a0=" << a0_combat_mg << " mg/m3/s\n";
    fout << "# Expansion ratio=" << exp_ratio << ", Water=" << water_g_s << " g/s\n";
    fout << "# Final state (combat) — v_ex(km/s)  Isp(s)  Thrust(N)  T_exit(K)  "
         << "rho(kg/m3)  Mach  lambda(m)  Kn  v_cont(km/s)  v_froz(km/s)  "
         << "mf_D  mf_H  mf_O  P_kin(MW)  P_res(MW)\n";

    fout << nozzle_combat.getExhaustVelocityKms() << "  "
         << nozzle_combat.getSpecificImpulse() << "  "
         << nozzle_combat.getThrust() << "  "
         << nozzle_combat.getExitTemperature() << "  "
         << nozzle_combat.getExitDensity() << "  "
         << nozzle_combat.getMachNumber() << "  "
         << nozzle_combat.getMeanFreePath() << "  "
         << nozzle_combat.getKnudsenNumber() << "  "
         << nozzle_combat.getContinuumVelocity() * 1e-3 << "  "
         << nozzle_combat.getFrozenVelocity() * 1e-3 << "  "
         << nozzle_combat.getMassFractionD() << "  "
         << nozzle_combat.getMassFractionH() << "  "
         << nozzle_combat.getMassFractionO() << "  "
         << nozzle_combat.getPowerKinetic() * 1e-6 << "  "
         << nozzle_combat.getPowerResidualThermal() * 1e-6 << "\n";
    fout.close();

    std::cout << "\n全流程完成, 结果 → fusion_nozzle.txt\n";
}

// ============================================================
// 主入口
// ============================================================
int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    std::cout << "========================================\n";
    std::cout << "  聚变堆模拟\n";
    std::cout << "  1 — 批量扫描 (fusion_result.txt)\n";
    std::cout << "  2 — 单点时序 (fusion_output.txt)\n";
    std::cout << "  3 — 起堆模拟 (fusion_startup.txt)\n";
    std::cout << "  4 — 推进模拟 (fusion_nozzle.txt)\n";
    std::cout << "========================================\n";
    std::cout << "选择模式: ";

    int mode;
    std::cin >> mode;

    if (mode == 1) {
        runBatch();
    } else if (mode == 2) {
        runSingle();
    } else if (mode == 3) {
        runStartup();
    } else {
        runPropulsion();
    }

    std::cout << "\n按 Enter 退出...";
    std::cin.ignore();
    std::cin.get();
    return 0;
}
