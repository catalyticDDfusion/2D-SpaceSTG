// 临时: 验证 1(平滑稳定) + 2(target归位/交班阈值) 的效果
#include "fusion.hpp"
#include <cstdio>
#include <cmath>
#include <algorithm>

static constexpr double T_STANDBY=20.0, P_STANDBY=10e6, T_PREHEAT=8.0, A0=1e-4;
static void step(Reacter* r, double dt){
    int s=std::clamp((int)std::ceil(dt/0.002),1,50); double sd=dt/s;
    for(int i=0;i<s;i++) r->reacterForward(sd);
}
int main(){
    const double V=(4.0/3.0)*3.14159265358979*125.0, dt=1.0/60.0;
    Reacter r(V);
    double Tk=T_STANDBY*keV_to_J/k_B, nD=P_STANDBY/(2.0*k_B*Tk);
    double Tp=T_PREHEAT*keV_to_J/k_B, Pi=2.0*nD*k_B*Tp;
    r.reacterInit(T_PREHEAT, Pi, A0);
    r.reacterSetGoal(T_STANDBY, P_STANDBY);
    r.reacterSetNozzle(50.0, 0.0);
    std::printf("init 后 target_T=%.2f target_P=%.3f MPa (期望 8.0 / %.3f)\n",
                r.target_T, r.target_P/1e6, Pi/1e6);
    r.reacterCtrlTrigger(1);
    std::printf("   t(s)  mode      T(keV)  P(MPa)    a          b      A_vent    mass_esc  minFlow\n");
    double minFlow=1e9, handoffT=-1;
    for(int i=0;i<60*30;i++){
        r.reacterSetGoal(T_STANDBY, P_STANDBY);
        bool wasStartup = (r.mode==ReactorMode::STARTUP);
        step(&r, dt);
        double t=(i+1)*dt;
        minFlow = std::min(minFlow, r.mass_flow_inj);
        if (wasStartup && r.mode==ReactorMode::STEADY) handoffT = r.T_keV;
        if (i%90==0 || (wasStartup && r.mode==ReactorMode::STEADY))
            std::printf("%7.3f  %-8s %7.2f  %7.2f  %9.3e  %7.4f  %.3e  %.5f\n",
                        t, (r.mode==ReactorMode::STARTUP?"STARTUP":
                            r.mode==ReactorMode::STEADY?"STEADY":"other"),
                        r.T_keV, r.P/1e6, r.a, r.b, r.A_vent, r.mass_flow_esc);
        if (r.mode==ReactorMode::STEADY && r.reacterIsAtTarget(0.01)) { std::printf("... 稳态 t=%.2f  T=%.2f P=%.2f  minFlow=%.3e\n",t,r.T_keV,r.P/1e6,minFlow); break; }
    }
    std::printf("交班时 T=%.2f keV (期望 ~18=0.9×20);  全程 mass_flow_inj 最小值=%.3e (期望 ≥0)\n",
                handoffT, minFlow);
    return 0;
}
