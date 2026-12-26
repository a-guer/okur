#version 440
// Kotlin: forest3d/ForestRenderer.kt VERTEX_SHADER (ShaderSourceTest dökümü forest-art/build/shaders/forest.vert),
// GLSL 440'a (qsb): girdi/çıktı yerleri açık, uniform'lar tek blokta. Gövde Kotlin'deki metnin aynısıdır; sabitler
// Kotlin'in interpolasyonuyla (f(x): %.4f).
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;  // Kotlin: GL_BYTE normalleştirilmiş; çizici yüklerken max(c / 127, -1) yapar
layout(location = 2) in vec2 aUv;      // Kotlin: GL_UNSIGNED_SHORT normalleştirilmiş; çizici c / 65535 yapar
layout(location = 3) in vec4 iPlace;   // x, y, z, scale
layout(location = 4) in vec4 iTurn;    // cos yaw, sin yaw, texture shift u, v
layout(location = 5) in vec4 iSway;    // strength, phase, model top, model foot
layout(location = 6) in vec3 iDry;     // desert texture shift u, v; 1 = ground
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
layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec2 vUv;
layout(location = 2) out vec2 vSandUv;
layout(location = 3) out float vSand;
layout(location = 4) out vec2 vMaskAt;              // where in the world this vertex reads the desert
layout(location = 5) flat out float vLevel;         // its model's top as a DryMask level code
layout(location = 6) out vec4 vShadow;
layout(location = 7) out vec3 vWorld;
layout(location = 8) out float vOcclusion;
void main() {
    float c = iTurn.x;
    float s = iTurn.y;
    vec3 p = aPosition;
    vec3 world = vec3(c * p.x + s * p.z, p.y, -s * p.x + c * p.z) * iPlace.w + iPlace.xyz;
    // Bends more the higher up the model: the trunk's foot stays put, the crown swings.
    float h = clamp(p.y / max(iSway.z, 0.1), 0.0, 1.0);
    float bend = iSway.x * h * h * iPlace.w;
    float t = uTime * 1.3 + iSway.y;
    vec2 swing = vec2(sin(t) + 0.35 * sin(t * 2.3 + 1.7), 0.55 * sin(t * 0.83 + 0.4));
    world.xz += swing * uWind * bend;
    gl_Position = uViewProjection * vec4(world, 1.0);
    vNormal = vec3(c * aNormal.x + s * aNormal.z, aNormal.y, -s * aNormal.x + c * aNormal.z);
    vUv = aUv + iTurn.zw;
    vSandUv = aUv + iDry.xy;
    // The desert takes a ground model's grass, its top and the skirt hanging from its
    // rim, at any slope; never its rock, so ledges and cliff faces keep their colour.
    float belowTop = iSway.z - p.y;
    float grass = 1.0 - step(0.2500, aUv.y);
    vSand = iDry.z * grass * step(belowTop, 0.7500);
    // The skirt reads the desert a little way in, on its own slab's top; the top where it is.
    float skirt = vSand * smoothstep(0.0, 0.1, belowTop);
    vec2 middle = iPlace.xz - world.xz;
    vec2 inward = -vNormal.xz + 0.25 * middle / max(length(middle), 1e-4);
    vMaskAt = world.xz + inward / max(length(inward), 1e-4) * 0.3500 * skirt;
    vLevel = clamp(floor((iPlace.y + iSway.z * iPlace.w) * 4.0 + 0.5) + 128.0, 2.0, 255.0);
    vShadow = uLight * vec4(world + vNormal * uShadowLift, 1.0);
    vWorld = world;
    // Light reaches less into the foot of a wall, a trunk or a rock: each piece darkens
    // towards its bottom, its sides most, as the pack's own renders shade their strata.
    float above = (p.y - iSway.w) * iPlace.w;
    float sideways = 1.0 - clamp(aNormal.y, 0.0, 1.0);
    float foot = mix(mix(0.78, 0.5, sideways), 1.0, smoothstep(0.0, mix(0.45, 1.1, sideways), above));
    // Under a slab's grass skirt its rock lies in the skirt's shade.
    float lip = mix(1.0, mix(0.72, 1.0, smoothstep(0.3, 1.0, belowTop)), iDry.z * (1.0 - grass));
    vOcclusion = foot * lip;
}
