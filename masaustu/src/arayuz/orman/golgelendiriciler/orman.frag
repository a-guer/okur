#version 440
// Kotlin: forest3d/ForestRenderer.kt FRAGMENT_SHADER (ShaderSourceTest dökümü forest-art/build/shaders/forest.frag),
// GLSL 440'a (qsb): girdi yerleri açık, uniform'lar orman.vert'le ortak blokta, örnekleyiciler 1–3. Gövde Kotlin'deki
// metnin aynısıdır; sabitler Kotlin'in interpolasyonuyla (f(x): %.4f). Kesinlik niteleyicileri (highp) GLSL 440'ta
// yoktur; qsb'nin ES çıktısında değişkenler highp'tir.
layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec2 vUv;
layout(location = 2) in vec2 vSandUv;
layout(location = 3) in float vSand;
layout(location = 4) in vec2 vMaskAt;
layout(location = 5) flat in float vLevel;
layout(location = 6) in vec4 vShadow;
layout(location = 7) in vec3 vWorld;
layout(location = 8) in float vOcclusion;
layout(location = 0) out vec4 fragColor;
// Kotlin ForestRenderer'ın gölgelendiricilerinin tek uniform bloğu (std140); orman.vert ve orman.frag aynı bloğu
// paylaşır. Adlar Kotlin'deki uniform adlarıdır.
layout(std140, binding = 0) uniform OrmanBirimi {
    mat4 uViewProjection;
    mat4 uLight;
    vec4 uDryBounds;                       // the mask's minX, minZ, 1 / width, 1 / depth
    vec3 uSunDirection;
    float uTime;
    vec3 uSun;
    float uWind;                           // swing, in model units at a tree's top
    vec3 uSky;
    float uShadowLift;                     // shadows are looked up this far off the surface
    vec3 uGround;
    float uShadowSpread;                   // the soft edge's radius, in shadow-map uv
    vec3 uShade;                           // the sky's light where the sun doesn't reach
    vec3 uTint;
    vec3 uEye;
};
layout(binding = 1) uniform sampler2D uTexture;
layout(binding = 2) uniform sampler2DShadow uShadowMap;
// The desert over the xz box uDryBounds: sand, level code / 255 (RGBA8, nearest; the shader blends it itself).
layout(binding = 3) uniform sampler2D uDryMask;

// Five taps first, the middle and four round the rim; only where they disagree (the
// soft edge) sixteen more of a Poisson disc. Each tap is already filtered by the hardware.
// Lookups inside branches use textureLod: no texture here has mipmaps, and so no
// derivatives are needed where neighbouring pixels may take another branch.
const vec2 PROBE[4] = vec2[](vec2(0.0, 1.0), vec2(1.0, 0.0), vec2(0.0, -1.0), vec2(-1.0, 0.0));
const vec2 DISC[16] = vec2[](
    vec2(-0.94201624, -0.39906216), vec2(0.94558609, -0.76890725), vec2(-0.09418410, -0.92938870),
    vec2(0.34495938, 0.29387760), vec2(-0.91588581, 0.45771432), vec2(-0.81544232, -0.87912464),
    vec2(-0.38277543, 0.27676845), vec2(0.97484398, 0.75648379), vec2(0.44323325, -0.97511554),
    vec2(0.53742981, -0.47373420), vec2(-0.26496911, -0.41893023), vec2(0.79197514, 0.19090188),
    vec2(-0.24188840, 0.99706507), vec2(-0.81409955, 0.91437590), vec2(0.19984126, 0.78641367),
    vec2(0.14383161, -0.14100790)
);

// The desert at world xz [at] for ground of level code [level]: blended between the four
// texels about it as linear filtering would, but only those of that level (or of any,
// code 0), so no sand crosses from one level to another; 0 where none of them is.
float desert(vec2 at, float level) {
    ivec2 size = textureSize(uDryMask, 0);
    vec2 t = (at - uDryBounds.xy) * uDryBounds.zw * vec2(size) - 0.5;
    vec2 f = fract(t);
    ivec2 i = ivec2(floor(t));
    float sum = 0.0;
    float weight = 0.0;
    for (int k = 0; k < 4; k++) {
        ivec2 o = ivec2(k & 1, k >> 1);
        vec2 texel = texelFetch(uDryMask, clamp(i + o, ivec2(0), size - 1), 0).rg;
        float code = floor(texel.g * 255.0 + 0.5);
        float same = (code == 0.0 || abs(code - level) < 0.5) ? 1.0 : 0.0;
        float w = (o.x == 1 ? f.x : 1.0 - f.x) * (o.y == 1 ? f.y : 1.0 - f.y) * same;
        sum += texel.r * w;
        weight += w;
    }
    return weight > 0.0 ? sum / weight : 0.0;
}

float sunlight() {
    vec3 p = vShadow.xyz / vShadow.w * 0.5 + 0.5;
    if (p.x < 0.0 || p.x > 1.0 || p.y < 0.0 || p.y > 1.0 || p.z > 1.0) return 1.0;
    float sum = textureLod(uShadowMap, p, 0.0);
    for (int i = 0; i < 4; i++) sum += textureLod(uShadowMap, vec3(p.xy + PROBE[i] * 0.7 * uShadowSpread, p.z), 0.0);
    if (sum < 0.01 || sum > 4.99) return sum / 5.0;
    for (int i = 0; i < 16; i++) sum += textureLod(uShadowMap, vec3(p.xy + DISC[i] * uShadowSpread, p.z), 0.0);
    return sum / 21.0;
}

void main() {
    vec3 n = normalize(vNormal);
    vec3 albedo = pow(texture(uTexture, vUv).rgb, vec3(2.2));
    // The desert: the mask's soft edge drawn in short, so no muddy half-sand shows.
    if (vSand > 0.0) {
        float sand = vSand * smoothstep(0.2000, 0.6000, desert(vMaskAt, vLevel));
        albedo = mix(albedo, pow(textureLod(uTexture, vSandUv, 0.0).rgb, vec3(2.2)), sand);
    }
    float facing = dot(n, uSunDirection);
    // Faces turned away from the sun are in their own shade: no need to look.
    float lit = facing > -0.35 ? sunlight() : 0.0;
    // Wrapped light keeps the shaded sides soft, as in the pack's own renders.
    float direct = max(facing * 0.75 + 0.25, 0.0) * lit;
    // Sky from above, the grass's warm bounce from below; where something stands
    // between a face and the sun, bluer and darker. Faces merely turned away keep the
    // sky's full light, so cliffs in their own shade stay pale, as in the pack's renders.
    float shaded = (1.0 - lit) * smoothstep(-0.35, 0.05, facing);
    vec3 ambient = mix(uGround, uSky, n.y * 0.5 + 0.5) * mix(vec3(1.0), uShade, shaded) * vOcclusion;
    vec3 colour = albedo * (ambient + uSun * direct * mix(0.8, 1.0, vOcclusion));
    // A little sky light along the silhouettes lifts the shapes off each other.
    vec3 toEye = normalize(uEye - vWorld);
    float rim = pow(1.0 - clamp(dot(n, toEye), 0.0, 1.0), 3.0);
    colour += uSky * albedo * rim * 0.3;
    // A soft shoulder rather than a hard clip above 0.7: lit sand and grass keep their hue.
    vec3 knee = vec3(0.7);
    colour = mix(colour, knee + 0.3 * (1.0 - exp(-(colour - knee) / 0.3)), step(knee, colour));
    colour = clamp(pow(colour, vec3(1.0 / 2.2)), 0.0, 1.0);
    // A touch more colour and a soft S-curve, like the pack's renders.
    float luma = dot(colour, vec3(0.299, 0.587, 0.114));
    colour = clamp(mix(vec3(luma), colour, 1.15), 0.0, 1.0);
    colour = mix(colour, colour * colour * (3.0 - 2.0 * colour), 0.18);
    fragColor = vec4(colour * uTint, 1.0);
}
