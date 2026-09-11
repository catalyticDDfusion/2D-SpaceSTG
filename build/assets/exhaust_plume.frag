// exhaust_plume.frag — 连续函数尾焰着色器
// 三层各自不同发散角 + 二次反比轴向衰减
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

    // ---- early exit: 连最宽的 H 层锥都够不着 ----
    if (d >= R_e + z * kTanWidest) { gl_FragColor = vec4(0.0); return; }

    float z2 = z * z;

    // ---- 三层各自独立: 轴向二次反比 + 横向(1-(d/σ)²)² ----
    vec3 final_rgb = vec3(0.0);
    float final_alpha = 0.0;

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
    // 敌舰遮挡(阴影) — 镜像 exhaust_impinge.frag 的连续软分布 (手电筒阴影)
    //   轴 = 敌舰→引擎; z>0=朝引擎(近侧软半圆帽), z<0=背引擎(软尾, 过引擎切线张开)
    //   全程连续无硬边: 帽沿与尾缘强度=0, 与尾焰本体自然衔接
    //   只乘 alpha: 乘数 = 1 - 0.5*strength ∈ [0.5,1], 永不遮死
    // ==========================================================
    if (u_occCount > 0) {
        float occMul = 1.0;
        float occLh  = max(u_occHalfDist, 1.0);   // 纵向二次反比半强度距离保护 (>0)
        for (int i = 0; i < 16; ++i) {
            if (i >= u_occCount) break;
            vec2  occE = u_occCenter[i];
            float sig  = u_occRadius[i];
            if (sig <= 0.0) continue;
            vec2  toEng = occE - nozzlePos;        // 引擎→敌舰中心
            float occA2 = dot(toEng, toEng);
            if (occA2 <= sig * sig) continue;      // 退化: 敌舰盖住光源
            float occA  = sqrt(occA2);
            vec2  occDir  = -toEng / occA;         // 敌舰→引擎 (轴, 手电筒光来向)
            vec2  occPerp = vec2(-occDir.y, occDir.x);
            vec2  occRel  = worldPos - occE;       // 敌舰中心→片元
            float occZ = dot(occRel, occDir);      // >0=朝引擎(近侧)
            float occD = abs(dot(occRel, occPerp));
            float strength = 0.0;
            if (occZ >= 0.0) {
                // === 近侧软半圆帽 (同烧蚀): (1-(rho/sig)^2)^2 ===
                float rho2 = occZ * occZ + occD * occD;
                float sig2 = sig * sig;
                if (rho2 < sig2) {
                    float v = 1.0 - rho2 / sig2;
                    strength = v * v;
                }
            } else {
                // === 背引擎软尾: 过引擎切线张开 + 纵向二次反比淡出 ===
                float s     = -occZ;               // 自敌舰中心背引擎的距离
                float sigZ  = sig * (occA + s) / occA; // 半宽随距离张开(切线过引擎)
                if (occD < sigZ) {
                    float ratio = occD / sigZ;
                    float lat   = 1.0 - ratio * ratio;
                    lat *= lat;                    // (1-(d/sigZ)^2)^2
                    float h2    = occLh * occLh;
                    float axial = h2 / (h2 + s * s); // s=occHalfDist→0.5
                    strength = lat * axial;
                }
            }
            if (strength <= 0.0) continue;
            if (strength > 1.0) strength = 1.0;
            float m = 1.0 - 0.5 * strength;        // ∈[0.5,1] 永不遮死
            if (m < occMul) occMul = m;            // 取最强遮挡
        }
        final_alpha *= occMul;
    }

    float clamped = clamp(final_alpha, 0.0, 1.0);
    gl_FragColor = vec4(final_rgb, clamped);
}
