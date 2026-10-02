// 临时: 检查 cmdHotFlank(关卡热启 200MPa) 受新种子的影响
#include "fusion.hpp"
#include <cstdio>
#include <cmath>
#include <algorithm>
static constexpr double A0=1e-4;
static void step(Reacter* r, double dt){
    int s=std::clamp((int)std::ceil(dt/0.002),1,50); double sd=dt/s;
    for(int i=0;i<s;i++) r->reacterForward(sd);
}
int main(){
    const double V=(4.0/3.0)*3.14159265358979*125.0, dt=1.0/60.0;
    Reacter r(V);
    const double P0=200e6;
    // cmdHotFlank
    r.reacterInit(20.0, P0, A0);
    r.reacterSetGoal(20.0, P0); r.reacterSetNozzle(50.0,0.0);
    r.reacterCtrlTrigger(2);
    std::printf("cmdHotFlank 后: T=%.3f P=%.3f  f_inj=%.4f a=%.3e err_T_int=%.3f\n",
                r.T_keV, r.P/1e6, r.f_inj, r.a, r.err_T_int);
    double Tmin=r.T_keV,Tmax=r.T_keV,Pmin=r.P,Pmax=r.P;
    for(int i=0;i<60*30;i++){
        r.reacterSetGoal(20.0, P0); step(&r,dt);
        Tmin=std::min(Tmin,r.T_keV); Tmax=std::max(Tmax,r.T_keV);
        Pmin=std::min(Pmin,r.P); Pmax=std::max(Pmax,r.P);
        if (i==0)          std::printf("  第1帧: T=%.3f P=%.3f f_inj=%.4f\n", r.T_keV,r.P/1e6,r.f_inj);
        else if (i==59)    std::printf("  1s 后: T=%.3f P=%.3f f_inj=%.4f\n", r.T_keV,r.P/1e6,r.f_inj);
    }
    std::printf("30s: T=%.2f P=%.2f f_inj=%.3f (平衡应≈9)\n", r.T_keV, r.P/1e6, r.f_inj);
    std::printf("过程极值: T %.2f..%.2f keV, P %.1f..%.1f MPa\n", Tmin,Tmax,Pmin/1e6,Pmax/1e6);
    return 0;
}
