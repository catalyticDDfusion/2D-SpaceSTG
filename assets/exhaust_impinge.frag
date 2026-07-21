// exhaust_impinge.frag — 尾焰烧蚀着色器
// exhaustDir = 敌舰→喷口，z>0=朝向喷口（前半圆），z<0=背离喷口（尾锥）
// GLSL 1.20 (SFML)

uniform vec2  enemyCenter;
uniform vec2  exhaustDir;     // 敌舰→喷口
uniform float sigma_enemy;    // 前半圆半径 (m)
uniform float plumeLength;
uniform float tanHalfAngle;
uniform float opacity;
uniform vec4  color;

void main()
{
    vec2 worldPos = gl_TexCoord[0].st;
    vec2 perp = vec2(-exhaustDir.y, exhaustDir.x);

    vec2 rel = worldPos - enemyCenter;
    float z  = dot(rel, exhaustDir);    // >0=朝向喷口，<0=背离
    float d  = dot(rel, perp);

    float alpha = 0.0;

    if (z > 0.0) {
        // === 前半圆：朝向喷流源 (平方空间, 无 sqrt) ===
        float dist2D_sq = z * z + d * d;
        float sigma2 = sigma_enemy * sigma_enemy;
        if (dist2D_sq < sigma2) {
            float t = dist2D_sq / max(sigma2, 1.0);
            alpha = 1.0 - t;
            alpha *= alpha;
        }
    } else {
        // === 尾锥：背离喷流源 ===
        float absZ   = -z;
        float sigma_z = sigma_enemy + absZ * tanHalfAngle;
        float absD    = abs(d);
        if (absD < sigma_z) {
            float ratio   = absD / max(sigma_z, 1.0);
            float lateral = 1.0 - ratio * ratio;
            lateral *= lateral;
            float axialFade = 1.0 - clamp(absZ / max(plumeLength, 1.0), 0.0, 1.0);
            alpha = lateral * axialFade;
        }
    }

    alpha = clamp(alpha * opacity, 0.0, 1.0);
    gl_FragColor = vec4(color.rgb, alpha);
}
