// batch_blur.frag — 3×3 Cauchy 模糊 (9 采样, ~5× 快于 7×7)
// 批量子弹光晕用, 配合十字光点产生曳光效果
// GLSL 1.20 兼容 (SFML)

uniform sampler2D texture;
uniform vec2  texSize;       // vec2(1/width, 1/height)
uniform float invSigma2;     // 1/(sigma*sigma), CPU 预计算

void main()
{
    vec2 uv = gl_TexCoord[0].st;
    vec4 color = vec4(0.0);
    float totalWeight = 0.0;

    for (int x = -1; x <= 1; x++) {
        for (int y = -1; y <= 1; y++) {
            float dx = float(x) * texSize.x;
            float dy = float(y) * texSize.y;
            float d2 = float(x*x + y*y);
            float w  = 1.0 / (1.0 + d2 * invSigma2);
            color += texture2D(texture, uv + vec2(dx, dy)) * w;
            totalWeight += w;
        }
    }

    gl_FragColor = color / totalWeight;
}
