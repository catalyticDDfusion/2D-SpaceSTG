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

    float clamped = clamp(final_alpha, 0.0, 1.0);
    gl_FragColor = vec4(final_rgb, clamped);
}
