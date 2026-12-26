#version 440
// Kotlin: ForestRenderer.kt SHADOW_VERTEX_SHADER (VERTEX_SHADER, "#define SHADOW" ile): güneşin derinlik geçişi;
// aynı yerleştirme ve salınım, başka bir şey yok. Gövde Kotlin'deki metnin aynısıdır.
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;  // Kotlin: GL_BYTE normalleştirilmiş; çizici yüklerken max(c / 127, -1) yapar
layout(location = 2) in vec2 aUv;      // Kotlin: GL_UNSIGNED_SHORT normalleştirilmiş; çizici c / 65535 yapar
layout(location = 3) in vec4 iPlace;   // x, y, z, scale
layout(location = 4) in vec4 iTurn;    // cos yaw, sin yaw, texture shift u, v
layout(location = 5) in vec4 iSway;    // strength, phase, model top, model foot
layout(location = 6) in vec3 iDry;     // desert texture shift u, v; 1 = ground
layout(std140, binding = 0) uniform GolgeBirimi {
    mat4 uViewProjection;
    float uTime;
    float uWind;                           // swing, in model units at a tree's top
};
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
}
