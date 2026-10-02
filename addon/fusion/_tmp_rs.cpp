// 临时: 复现 "先启动 -> shutdown -> 再切模式直接回到平衡态"
#include "fusion.hpp"
#include <cstdio>
#include <cmath>
#include <algorithm>
static constexpr double A0=1e-4;
static void step(Reacter* r, double dt){
    int s=std::clamp((int)std::ceil(dt/0.002),1,50); double sd=dt/s;
    for(int i=0;i<s;i++) r->reacterForward(sd);
}
static void dump(const char* tag, const Reacter& r){
    std::printf("%-22s mode=%d  T=%7.2f keV  P=%8.3f MPa  a=%.2e b=%.3f\n",
        tag, (int)r.mode, r.T_keV, r.P/1e6, r.a, r.b);
}
int main(){
    const double V=(4.0/3.0)*3.14159265358979*125.0, dt=1.0/60.0;
    Reacter r(V);
    // cmdHotFlank 风格: 直接落在 20keV/200MPa 稳态
    r.reacterInit(20.0, 200e6, A0);
    r.reacterSetGoal(20.0, 200e6); r.reacterSetNozzle(50.0,0.0); r.reacterCtrlTrigger(2);
    for(int i=0;i<60*20;i++){ r.reacterSetGoal(20.0,200e6); step(&r,dt); }
    dump("[1] FLANK 稳态", r);

    // cmdShutdown: 引擎只调 reacterShutdown(), 且 update() 在 SHUTDOWN 直接 return(不步进)
    r.reacterShutdown();
    dump("[2] 刚 shutdown", r);
    for(int i=0;i<60*10;i++) step(&r,dt);      // 就算步进, a=b=0 也冻结
    dump("[3] shutdown 10s 后", r);

    // cmdStandby / cmdCombat: 只调 reacterCtrlTrigger(2), 不 reset 状态
    r.reacterCtrlTrigger(2);
    r.reacterSetGoal(20.0, 10e6);              // IDLE 目标
    dump("[4] 切 IDLE 第0帧(未步进)", r);
    step(&r, dt);
    dump("[5] 切 IDLE 1 帧后", r);
    return 0;
}
