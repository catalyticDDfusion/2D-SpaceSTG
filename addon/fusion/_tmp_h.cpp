// 临时: STARTUP->STEADY 交班前后逐帧(定位跳变来源)
#include "fusion.hpp"
#include <cstdio>
#include <cmath>
#include <algorithm>
static constexpr double A0=1e-4, T_PREHEAT=8.0, T_STANDBY=20.0, P_STANDBY=10e6;
static void step(Reacter* r, double dt){
    int s=std::clamp((int)std::ceil(dt/0.002),1,50); double sd=dt/s;
    for(int i=0;i<s;i++) r->reacterForward(sd);
}
int main(){
    const double V=(4.0/3.0)*3.14159265358979*125.0, dt=1.0/60.0;
    Reacter r(V);
    // igniteReactor
    double Tk=T_STANDBY*keV_to_J/k_B, nD=P_STANDBY/(2.0*k_B*Tk);
    double Tp=T_PREHEAT*keV_to_J/k_B, Pi=2.0*nD*k_B*Tp;
    r.reacterInit(T_PREHEAT, Pi, A0);
    r.reacterSetGoal(T_STANDBY, P_STANDBY); r.reacterSetNozzle(50.0,0.0);
    r.reacterCtrlTrigger(1);

    std::printf("   t(s)  mode      T(keV)   P(MPa)    a         f_inj     b      f_esc   mInj(kg/s)  mEsc(kg/s)\n");
    int i=0;
    for(; i<60*60; i++){                       // 爬升
        r.reacterSetGoal(T_STANDBY, P_STANDBY);
        bool was = (r.mode==ReactorMode::STARTUP);
        step(&r, dt);
        if (!was && r.mode==ReactorMode::STEADY) break;   // 刚交班
    }
    std::printf("--- 交班发生在 t=%.3fs ---\n", (i+1)*dt);
    for(int k=0;k<12;k++){                     // 交班后 12 帧逐帧
        std::printf("  +%2d  STEADY  %7.3f  %7.3f  %.3e  %8.4f  %6.4f  %7.4f  %.5f   %.6f\n",
                    k, r.T_keV, r.P/1e6, r.a, r.f_inj, r.b, r.f_esc, r.mass_flow_inj, r.mass_flow_esc);
        r.reacterSetGoal(T_STANDBY, P_STANDBY); step(&r, dt);
    }
    for(int k=0;k<60*6;k++){ r.reacterSetGoal(T_STANDBY,P_STANDBY); step(&r,dt); }
    std::printf("6s 后: T=%.2f P=%.2f  a=%.3e  mInj=%.6f\n", r.T_keV, r.P/1e6, r.a, r.mass_flow_inj);
    std::printf("参考: 待机平衡 a=a0*f_inj=%.3e (f_inj~0.023)\n", A0*0.023);
    return 0;
}
