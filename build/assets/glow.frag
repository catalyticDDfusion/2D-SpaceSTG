// glow.frag — 光晕 (Cauchy 二次反比, 长尾无指数)
// GLSL 1.20 兼容 (SFML)

uniform vec2  center;
uniform float clipRadius;
uniform float glowSigma;
uniform vec4  edgeColor;

void main()
{
    vec2 toPixel = gl_TexCoord[0].st - center;
    float d2 = dot(toPixel, toPixel);
    float clipR2 = clipRadius * clipRadius;
    if (d2 > clipR2) { gl_FragColor = vec4(0.0); return; }

    float d = sqrt(d2);

    float sigma2 = glowSigma * glowSigma;
    float cauchy = 1.0 / (1.0 + d2 / sigma2);

    // 远端平滑截断 (仍需 d)
    float cutoff = 1.0 - smoothstep(clipRadius * 0.5, clipRadius, d);
    float alpha = cauchy * cutoff * 0.3;

    // 白核: narrower Cauchy
    float sigma_core2 = sigma2 * 0.09;
    float core = 1.0 / (1.0 + d2 / sigma_core2);
    vec3 rgb = mix(edgeColor.rgb, vec3(1.0), core);

    gl_FragColor = vec4(rgb, alpha);
}
