// 临时: 验证自适应种子 —— (A) STARTUP交班  (B) cmdHotFlank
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
    double Tk=T_STANDBY*keV_to_J/k_B, nD=P_STANDBY/(2.0*k_B*Tk);
    double Tp=T_PREHEAT*keV_to_J/k_B, Pi=2.0*nD*k_B*Tp;

    // (A) STARTUP -> 交班
    {
        Reacter r(V);
        r.reacterInit(T_PREHEAT, Pi, A0);
        r.reacterSetGoal(T_STANDBY, P_STANDBY); r.reacterSetNozzle(50.0,0.0);
        r.reacterCtrlTrigger(1);
        double Ttrig=0, Th=0, Tmin=1e9, Tmax=0;
        for(int i=0;i<60*60;i++){
            r.reacterSetGoal(T_STANDBY,P_STANDBY);
            bool was=(r.mode==ReactorMode::STARTUP);
            step(&r,dt);
            if (was && r.mode==ReactorMode::STARTUP) Ttrig=std::max(Ttrig,r.T_keV);
            if (was && r.mode==ReactorMode::STEADY){ Th=r.T_keV; break; }
        }
        for(int i=0;i<60*20;i++){ r.reacterSetGoal(T_STANDBY,P_STANDBY); step(&r,dt);
                                  Tmin=std::min(Tmin,r.T_keV); Tmax=std::max(Tmax,r.T_keV); }
        std::printf("(A) STARTUP交班: 触发T=%.2f -> 交班帧末T=%.2f (掉%.2f keV) | 全程T %.2f..%.2f | 20s: T=%.2f P=%.2f\n",
                    Ttrig, Th, Ttrig-Th, Tmin, Tmax, r.T_keV, r.P/1e6);
    }
    // (B) cmdHotFlank (200 MPa 热启)
    {
        Reacter r(V);
        const double P0=200e6;
        r.reacterInit(20.0, P0, A0);
        r.reacterSetGoal(20.0, P0); r.reacterSetNozzle(50.0,0.0);
        r.reacterCtrlTrigger(2);
        std::printf("(B) cmdHotFlank 后: T=%.2f P=%.2f f_inj=%.3f (平衡≈9)\n", r.T_keV, r.P/1e6, r.f_inj);
        double Tmin=r.T_keV,Tmax=r.T_keV,Pmin=r.P,Pmax=r.P;
        for(int i=0;i<60*30;i++){ r.reacterSetGoal(20.0,P0); step(&r,dt);
            Tmin=std::min(Tmin,r.T_keV);Tmax=std::max(Tmax,r.T_keV);
            Pmin=std::min(Pmin,r.P);Pmax=std::max(Pmax,r.P); }
        std::printf("    30s: T=%.2f P=%.2f f_inj=%.3f | 过程 T %.2f..%.2f keV, P %.1f..%.1f MPa\n",
                    r.T_keV, r.P/1e6, r.f_inj, Tmin,Tmax, Pmin/1e6,Pmax/1e6);
    }
    return 0;
}
