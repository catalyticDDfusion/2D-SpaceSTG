// ui_composite.frag — HUD 线框合成：背景灰度互补 + 单趟泛光
// GLSL 1.20 兼容 (SFML)
//
// ★ 补色只取背景亮度，不按 RGB 三通道各自反相：目标是“黑底出白线、
//   白底出黑线”，彩色 UI（警示红）只保留 complement 之外的那部分色相。
// ★ uiTexture 是预乘 alpha；这里先除回直色再混合，最后按
//   (lineColor * alpha + bloom, alpha) 输出，由 One/OneMinusSrcAlpha 叠回世界。

uniform sampler2D uiTexture;
uniform sampler2D sceneTexture;
uniform vec2  texel;          // 1/宽, 1/高
uniform float bloomRadius;    // 采样半径（像素）
uniform float bloomStrength;  // 泛光强度
uniform float complement;     // 0 = 原色，1 = 完全灰度互补
uniform float sceneFlipY;     // 背景纹理上下翻转（实测用）

void main()
{
    vec2 uv = gl_TexCoord[0].st;

    // ── UI 直色（预乘 → 直色）──
    vec4 ui = texture2D(uiTexture, uv);
    float a = ui.a;
    vec3 uiRgb = ui.rgb / max(a, 0.0001);

    // ── 背景亮度 → 互补目标（黑底白、白底黑）──
    vec2 suv = uv;
    suv.y = mix(suv.y, 1.0 - suv.y, sceneFlipY);
    vec3 bg = texture2D(sceneTexture, suv).rgb;
    float bgLum = dot(bg, vec3(0.299, 0.587, 0.114));
    float target = 1.0 - smoothstep(0.35, 0.65, bgLum);
    vec3 lineRgb = mix(uiRgb, vec3(target), complement);

    // ── 单趟泛光：中心 + 四轴 + 四斜，权重和为 1 ──
    vec2 o = texel * bloomRadius;
    vec2 d = o * 0.70710678;
    vec3 bloom = texture2D(uiTexture, uv).rgb * 0.28;
    bloom += texture2D(uiTexture, uv + vec2( o.x, 0.0)).rgb * 0.09;
    bloom += texture2D(uiTexture, uv + vec2(-o.x, 0.0)).rgb * 0.09;
    bloom += texture2D(uiTexture, uv + vec2(0.0,  o.y)).rgb * 0.09;
    bloom += texture2D(uiTexture, uv + vec2(0.0, -o.y)).rgb * 0.09;
    bloom += texture2D(uiTexture, uv + vec2( d.x,  d.y)).rgb * 0.09;
    bloom += texture2D(uiTexture, uv + vec2(-d.x,  d.y)).rgb * 0.09;
    bloom += texture2D(uiTexture, uv + vec2( d.x, -d.y)).rgb * 0.09;
    bloom += texture2D(uiTexture, uv + vec2(-d.x, -d.y)).rgb * 0.09;
    bloom *= bloomStrength;

    gl_FragColor = vec4(lineRgb * a + bloom, a);
}
