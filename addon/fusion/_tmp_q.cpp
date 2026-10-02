// 临时: 验证 [关机淬灭] + [冷堆按 FLANK 走起堆]
#include "fusion.hpp"
#include <cstdio>
#include <cmath>
#include <algorithm>
static constexpr double A0=1e-4, T_PREHEAT=8.0, T_STANDBY=20.0, P_STANDBY=10e6;
static void step(Reacter* r, double dt){
    int s=std::clamp((int)std::ceil(dt/0.002),1,50); double sd=dt/s;
    for(int i=0;i<s;i++) r->reacterForward(sd);
}
static void line(const char* tag, const Reacter& r){
    std::printf("%-26s mode=%d  T=%8.3f keV  P=%9.3f MPa  a=%.2e b=%.3f\n",
        tag, (int)r.mode, r.T_keV, r.P/1e6, r.a, r.b);
}
int main(){
    const double V=(4.0/3.0)*3.14159265358979*125.0, dt=1.0/60.0;
    Reacter r(V);
    auto ignite=[&](double T){   // igniteReactor
        double Tk=T_STANDBY*keV_to_J/k_B, nD=P_STANDBY/(2.0*k_B*Tk);
        double Tp=T*keV_to_J/k_B, Pi=2.0*nD*k_B*Tp;
        r.reacterInit(T, Pi, A0);
        r.reacterSetGoal(T_STANDBY, P_STANDBY);
        r.reacterSetNozzle(50.0, 0.0);
    };
    // 1) 热 FLANK
    ignite(T_STANDBY); r.reacterSetGoal(T_STANDBY, 200e6); r.reacterCtrlTrigger(2);
    for(int i=0;i<60*20;i++){ r.reacterSetGoal(T_STANDBY,200e6); step(&r,dt); }
    line("[1] 热 FLANK 稳态", r);

    // 2) cmdShutdown
    r.reacterShutdown();
    line("[2] shutdown 后(淬灭)", r);

    // 3) cmdCombat 从冷堆 -> beginStartup(COMBAT)
    ignite(T_PREHEAT);            // igniteReactor
    r.reacterCtrlTrigger(1);      // STARTUP
    line("[3] 按 FLANK 后第0帧(起堆初值)", r);
    int i=0;
    for(; i<60*60; i++){ r.reacterSetGoal(T_STANDBY, P_STANDBY); step(&r,dt);
                         if (r.mode==ReactorMode::STEADY) break; }
    std::printf("    起堆完成 t=%.2fs\n", (i+1)*dt);
    for(int k=0;k<60*15;k++){ r.reacterSetGoal(T_STANDBY, 200e6); step(&r,dt); }
    line("[4] 落到 COMBAT 15s 后", r);
    return 0;
}
