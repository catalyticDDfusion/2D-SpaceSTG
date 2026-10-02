// 临时: 追踪冷启动 STARTUP 全程, 看孔口 A_vent 何时变成非零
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
    // 复刻 igniteReactor
    double Tk=T_STANDBY*keV_to_J/k_B, nD=P_STANDBY/(2.0*k_B*Tk);
    double Tp=T_PREHEAT*keV_to_J/k_B, Pi=2.0*nD*k_B*Tp;
    r.reacterInit(T_PREHEAT, Pi, A0);
    r.reacterSetGoal(T_STANDBY, P_STANDBY);
    r.reacterSetNozzle(50.0, 0.0);
    r.reacterCtrlTrigger(1);   // STARTUP
    std::printf("点火后: a=%.3e b=%.3f A_vent=%.3e\n", r.a, r.b, r.A_vent);
    std::printf("   t(s)   mode        T(keV)   P(MPa)     a         b      A_vent(m2)   mass_esc\n");
    for(int i=0;i<60*30;i++){
        r.reacterSetGoal(T_STANDBY, P_STANDBY);
        step(&r, dt);
        double t=(i+1)*dt;
        if (r.A_vent > 0.0 || i%120==0)
            std::printf("%7.3f  %-10s %7.2f  %7.2f  %.3e  %7.4f  %.4e  %.5f\n",
                        t, (r.mode==ReactorMode::STARTUP?"STARTUP":
                            r.mode==ReactorMode::STEADY?"STEADY":"other"),
                        r.T_keV, r.P/1e6, r.a, r.b, r.A_vent, r.mass_flow_esc);
        if (r.mode==ReactorMode::STEADY && r.reacterIsAtTarget(0.01)) { std::printf("... 达到稳态 t=%.2f\n",t); break; }
    }
    return 0;
}
