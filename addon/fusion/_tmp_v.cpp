// 临时: 量 STARTUP 期间 T 的最大值(=交班触发点) 与 全程 min mass_flow_inj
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
    r.reacterSetGoal(T_STANDBY, P_STANDBY); r.reacterSetNozzle(50.0,0.0);
    r.reacterCtrlTrigger(1);
    double TmaxStartup=0, minFlow=1e9;
    for(int i=0;i<60*30 && r.mode==ReactorMode::STARTUP;i++){
        r.reacterSetGoal(T_STANDBY, P_STANDBY);
        step(&r, dt);
        if (r.mode==ReactorMode::STARTUP) TmaxStartup=std::max(TmaxStartup,r.T_keV);
        minFlow=std::min(minFlow,r.mass_flow_inj);
    }
    for(int i=0;i<60*30;i++){
        r.reacterSetGoal(T_STANDBY, P_STANDBY);
        step(&r, dt);
        minFlow=std::min(minFlow,r.mass_flow_inj);
        if (r.reacterIsAtTarget(0.01)) break;
    }
    std::printf("STARTUP 期间 T 最大值(交班触发点) = %.2f keV (阈值 0.9×goal_T = 18.00)\n", TmaxStartup);
    std::printf("全程 mass_flow_inj 最小值 = %.3e kg/s (负值=抖动bug)\n", minFlow);
    std::printf("末态: T=%.2f P=%.2f\n", r.T_keV, r.P/1e6);
    return 0;
}
