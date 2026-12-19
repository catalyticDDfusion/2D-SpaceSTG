// exhaust_plume.frag — 连续函数尾焰着色器
// 基础纯氘层 + 三层随注水变化的发光层，各自不同发散角 + 二次反比轴向衰减
// 横向衰减: (1-(d/σ)²)⁴（核不变，边缘更快收束）
// GLSL 1.20 兼容 (SFML)

uniform vec2  nozzlePos;
uniform vec2  exhaustDir;
uniform float R_e;

// 最宽发散角 (early exit 用)
uniform float kTanWidest;

// Brem 层 (蓝白轫致辐射, 窄角)
uniform float k_tan_Br, invL2_Br, alpha_Br;
uniform vec4  core_Br;

// O 层 (青绿氧线, 中等角)
uniform float k_tan_O, invL2_O, alpha_O;
uniform vec4  core_O;

// H 层 (粉红Balmer, 宽角)
uniform float k_tan_H, invL2_H, alpha_H;
uniform vec4  core_H;

// 基础纯氘等离子体层（不依赖加力/注水）；R_Base 含屏幕空间最小宽度
uniform float R_Base;
uniform float k_tan_Base, invL2_Base, alpha_Base;
uniform vec4  core_Base;

// 紫色辉光 (远端补光)
uniform float purpleAlpha, purpleThresh;
uniform vec4  purpleCore, purpleTip;
uniform float L_purple;

// 敌舰遮挡(阴影): 位置+半宽 (程序化 umbra, 引擎为点光源)
uniform vec2  u_occCenter[16];
uniform float u_occRadius[16];
uniform int   u_occCount;
uniform float u_occHalfDist;   // 纵向二次反比衰减半强度距离 (m)

void main()
{
    vec2 worldPos = gl_TexCoord[0].st;
    vec2 toPixel  = worldPos - nozzlePos;
    float z       = dot(toPixel, exhaustDir);
    if (z <= 0.0) { gl_FragColor = vec4(0.0); return; }

    vec2 perp = vec2(-exhaustDir.y, exhaustDir.x);
    float d   = abs(dot(toPixel, perp));

    float R_widest = max(R_e, R_Base);
    if (d >= R_widest + z * kTanWidest) { gl_FragColor = vec4(0.0); return; }

    float z2 = z * z;

    // ---- 三层各自独立: 轴向二次反比 + 横向(1-(d/σ)²)² ----
    vec3 final_rgb = vec3(0.0);
    float final_alpha = 0.0;

    // Base：引擎运行时始终可见的稀薄冷色等离子尾流
    {
        float axial  = 1.0 / (1.0 + z2 * invL2_Base);
        float sigma  = R_Base + z * k_tan_Base;
        float ratio  = d / sigma;
        float t      = max(1.0 - ratio * ratio, 0.0);
        float lateral = t * t * t * t;
        float contrib = alpha_Base * axial * lateral;
        final_rgb   += contrib * core_Base.rgb;
        final_alpha += contrib;
    }

    // Brem
    {
        float axial  = 1.0 / (1.0 + z2 * invL2_Br);
        float sigma  = R_e + z * k_tan_Br;
        float ratio  = d / sigma;
        float t      = max(1.0 - ratio * ratio, 0.0);
        float lateral = t * t * t * t;   // (1-(d/σ)²)⁴：更快横向衰减
        float contrib = alpha_Br * axial * lateral;
        final_rgb   += contrib * core_Br.rgb;
        final_alpha += contrib;
    }

    // O
    {
        float axial  = 1.0 / (1.0 + z2 * invL2_O);
        float sigma  = R_e + z * k_tan_O;
        float ratio  = d / sigma;
        float t      = max(1.0 - ratio * ratio, 0.0);
        float lateral = t * t * t * t;   // (1-(d/σ)²)⁴：更快横向衰减
        float contrib = alpha_O * axial * lateral;
        final_rgb   += contrib * core_O.rgb;
        final_alpha += contrib;
    }

    // H
    {
        float axial  = 1.0 / (1.0 + z2 * invL2_H);
        float sigma  = R_e + z * k_tan_H;
        float ratio  = d / sigma;
        float t      = max(1.0 - ratio * ratio, 0.0);
        float lateral = t * t * t * t;   // (1-(d/σ)²)⁴：更快横向衰减
        float contrib = alpha_H * axial * lateral;
        final_rgb   += contrib * core_H.rgb;
        final_alpha += contrib;
    }

    // ---- 紫色辉光 (远端三层都暗时补光, 复用 H 层 sigma) ----
    if (purpleAlpha > 0.0 && z < 4.0 * L_purple && final_alpha < purpleThresh) {
        float pFactor  = 1.0 - final_alpha / purpleThresh;
        float t_purple = min(z / L_purple, 1.0);
        vec3  purpRGB  = mix(purpleCore.rgb, purpleTip.rgb, t_purple);
        float axial_p  = 1.0 / (1.0 + z2 / (L_purple * L_purple));
        float ratio_p  = d / (R_e + z * k_tan_H);   // H = 最宽层
        float tp       = max(1.0 - ratio_p * ratio_p, 0.0);
        float lateral_p = tp * tp * tp * tp;   // (1-(d/σ)²)⁴：与主层一致更快横向衰减
        float pContrib = purpleAlpha * pFactor * axial_p * lateral_p;
        final_rgb   += purpRGB * pContrib;
        final_alpha += pContrib;
    }

    // ==========================================================
    // 敌舰遮挡(阴影): 以引擎为点光源, 敌舰圆盘在该像素方向投 umbra
    //   - 形状 = 敌舰近侧(朝引擎)半圆帽 + 两条过引擎的切线 → 向远处张开的梯形
    //   - 横向二次剖面 t∈[0,1]; 纵向(自敌舰中心)二次反比衰减(与尾焰本体同型)
    //   - 只乘 alpha: 乘数 ∈ [0.5,1], 永不遮死
    // ==========================================================
    if (u_occCount > 0) {
        float occMul = 1.0;
        float occLh  = max(u_occHalfDist, 1.0);   // 半强度距离保护 (>0)
        for (int i = 0; i < 16; ++i) {
            if (i >= u_occCount) break;
            vec2  e  = u_occCenter[i] - nozzlePos;   // 引擎→敌舰中心
            vec2  p  = worldPos - nozzlePos;         // 引擎→当前片元
            float r  = u_occRadius[i];
            float A2 = dot(e, e);
            if (r <= 0.0 || A2 <= r * r) continue;   // 退化: 敌舰盖住光源
            float ca = dot(p, e);
            if (ca <= 0.0) continue;                 // 敌舰在片元后方 → 无阴影
            float d2 = dot(p, p);
            if (d2 < 1e-6) continue;                 // 片元≈引擎点 → 无意义
            float cr     = p.x * e.y - p.y * e.x;    // 叉积 (带符号横向)
            float perpD2 = (cr * cr) / d2;           // 射线到圆心垂距²
            if (perpD2 > r * r) continue;            // 射线错过圆盘
            float lenP   = sqrt(d2);
            // 沿射线进入敌舰圆盘的距离 (近侧轮廓, 朝引擎)
            float entryT = ca / lenP - sqrt(r * r - perpD2);
            float past   = lenP - entryT;            // 越过近弧的距离 (≤0 = 影区外)
            if (past <= 0.0) continue;
            // 近弧淡入 (penumbra): 让"半圆"边缘像羽流一样软, 而非阶跃
            float fade   = clamp(past / r, 0.0, 1.0);
            fade         = fade * fade * (3.0 - 2.0 * fade);   // smoothstep
            // 横向二次剖面: 影轴 0.5 → 边界 1.0
            float t      = abs(cr) * sqrt(max(A2 - r * r, 0.0)) / (ca * r);
            if (t > 1.0) t = 1.0;
            float latMul = 0.5 + 0.5 * t * t;
            // 纵向二次反比衰减: s = 自敌舰中心沿延伸方向的距离
            float A      = sqrt(A2);
            float s      = max(ca / A - A, 0.0);
            float h2     = occLh * occLh;
            float axialF = h2 / (h2 + s * s);      // s=0→1, s=occHalfDist→0.5
            float removed = 1.0 - latMul;            // 该处最大扣除量 (≤0.5)
            float m       = 1.0 - removed * axialF * fade;  // 组合乘数: 近处≈latMul, 远处→1
            if (m < occMul) occMul = m;              // 取最强遮挡 (仍≥0.5)
        }
        final_alpha *= occMul;
    }

    float clamped = clamp(final_alpha, 0.0, 1.0);
    gl_FragColor = vec4(final_rgb, clamped);
}
