#include "KineticWarhead.h"

// 动能战斗部不引爆、无视听。detonate() 为空操作——伤害全走碰炸蜕皮成钢柱
// （PlayingState 近炸分支跳过动能，动能永远碰炸），不经此函数。
// 空实现保留以符合同一抽象接口。
