// exhaust_impinge.frag — 尾焰/核爆烧蚀着色器
// 射线式亮影：以点光源为原点，沿每条穿过舰体圆盘的射线统一计算
// 舰体受照面 + 越过出射点后的亮阴影尾流，不再拼接圆盘和锥两套 alpha。
// GLSL 1.20 (SFML)

uniform vec2  enemyCenter;
uniform vec2  exhaustDir;     // 敌舰→光源
uniform float sigma_enemy;    // 舰体圆盘半径 (m)
uniform float plumeLength;    // 尾流轴向特征长度 (m)
uniform float sourceDist;     // 有效点光源距离 D（使阴影锥半角 ≤ 60°）
uniform float opacity;
uniform vec4  color;

// 入射面柔化：沿射线进入舰体的前 35% 光程内渐亮，避免硬圆形帽檐。
const float kEntrySoftness = 0.35;

void main()
{
    vec2 worldPos = gl_TexCoord[0].st;
    if (sigma_enemy <= 0.0 || sourceDist <= sigma_enemy) {
        gl_FragColor = vec4(0.0);
        return;
    }

    // 点光源 S 与舰体圆盘圆心 C。
    vec2 sourcePos = enemyCenter + exhaustDir * sourceDist;
    vec2 toCenter  = enemyCenter - sourcePos;       // S → C
    vec2 ray       = worldPos - sourcePos;          // S → 当前片元
    float len2 = dot(ray, ray);
    if (len2 <= 1e-8) {
        gl_FragColor = vec4(0.0);
        return;
    }

    float len = sqrt(len2);
    float proj = dot(ray, toCenter) / len;          // 圆心在射线上的投影距离
    float crossC = ray.x * toCenter.y - ray.y * toCenter.x;
    float impact2 = (crossC * crossC) / len2;       // 射线到圆心的垂距²
    float R2 = sigma_enemy * sigma_enemy;

    if (impact2 >= R2 || proj <= 0.0) {
        gl_FragColor = vec4(0.0);
        return;
    }

    float halfChord = sqrt(max(R2 - impact2, 0.0));
    float entry = proj - halfChord;
    float exitT = proj + halfChord;
    if (len <= entry) {
        gl_FragColor = vec4(0.0);
        return;
    }

    // 统一的角向轮廓：射线越接近切线（impact→R）越透明，
    // 在切点自然归零，因此不会出现圆盘与锥体的拼接边。
    float q = sqrt(max(0.0, 1.0 - impact2 / max(R2, 1e-6)));
    float lateral = q * q * q * q;

    float coverage = 0.0;
    if (len <= exitT) {
        // 舰体内部：不是布尔式全亮，而是从入射面按深度平滑起亮。
        // u=0 在入射面 → 0；u>=kEntrySoftness → 1。出射面 u=1 已完全亮起，
        // 与后方尾流无缝衔接。
        float chord = max(exitT - entry, 1e-4);
        float u = clamp((len - entry) / chord, 0.0, 1.0);
        float entryFade = smoothstep(0.0, kEntrySoftness, u);
        coverage = lateral * entryFade;
    } else {
        // 同一射线离开舰体后继续成为亮阴影尾流：
        // 轴向二次反比，起点接在出射面，与舰体内部亮度连续。
        float s = len - exitT;
        float halfLen = max(plumeLength * 0.5, 1.0);
        float axial = s / halfLen;
        coverage = lateral / (1.0 + axial * axial);
    }

    float alpha = clamp(coverage * opacity, 0.0, 1.0);
    gl_FragColor = vec4(color.rgb, alpha);
}
