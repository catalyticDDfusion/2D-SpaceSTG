// 临时: 验证免扰交接种子 (对比交班帧 T 掉多少)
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
    double Tk=T_STANDBY*keV_to_J/k_B, nD=P_STANDBY/(2.0*k_B*Tk);
    double Tp=T_PREHEAT*keV_to_J/k_B, Pi=2.0*nD*k_B*Tp;
    r.reacterInit(T_PREHEAT, Pi, A0);
    r.reacterSetGoal(T_STANDBY, P_STANDBY); r.reacterSetNozzle(50.0,0.0);
    r.reacterCtrlTrigger(1);

    double Ttrigger=0, Thandoff=0;
    int i=0;
    for(; i<60*60; i++){
        r.reacterSetGoal(T_STANDBY, P_STANDBY);
        bool was=(r.mode==ReactorMode::STARTUP);
        step(&r,dt);
        if (was && r.mode==ReactorMode::STARTUP) Ttrigger=std::max(Ttrigger,r.T_keV);
        if (was && r.mode==ReactorMode::STEADY){ Thandoff=r.T_keV; break; }
    }
    std::printf("交班触发 T=%.2f keV  ->  交班帧末 T=%.2f keV (掉 %.2f keV)\n",
                Ttrigger, Thandoff, Ttrigger-Thandoff);
    std::printf("  帧  T(keV)  P(MPa)   a         f_inj    b      mInj(kg/s)\n");
    double Tmin=Thandoff;
    for(int k=0;k<12;k++){
        std::printf("  +%2d %7.3f %7.3f  %.3e %8.4f %6.4f %.6f\n",
                    k, r.T_keV, r.P/1e6, r.a, r.f_inj, r.b, r.mass_flow_inj);
        r.reacterSetGoal(T_STANDBY,P_STANDBY); step(&r,dt);
        Tmin=std::min(Tmin,r.T_keV);
    }
    for(int k=0;k<60*20;k++){ r.reacterSetGoal(T_STANDBY,P_STANDBY); step(&r,dt); Tmin=std::min(Tmin,r.T_keV); }
    std::printf("全程 T 最低=%.2f keV ; 20s 后 T=%.2f P=%.2f a=%.2e\n",
                Tmin, r.T_keV, r.P/1e6, r.a);
    return 0;
}
