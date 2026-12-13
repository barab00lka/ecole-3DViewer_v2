#ifndef GUI_GLSL_EMBED_H_
#define GUI_GLSL_EMBED_H_

inline constexpr const char* kOverlayGridVertexShaderSrc = R"(#version 300 es
precision highp float;

layout(location = 0) in vec2 aPos; // углы квада: (-1,-1)...(1,1)

uniform mat4 uViewProj; 
uniform vec3 uViewPos;  
uniform float uGridSize;

out vec3 vWorldPos;

void main() {
    vec3 world = vec3(uViewPos.x + aPos.x * uGridSize,
                      0.0,
                      uViewPos.z + aPos.y * uGridSize);
    vWorldPos = world;
    gl_Position = uViewProj * vec4(world, 1.0);
}
)";

inline constexpr const char* kOverlayGridFragShaderSrc = R"(#version 300 es
precision highp float;

in vec3 vWorldPos;

uniform vec3 uViewPos;
uniform vec3  uColor;
uniform vec3  uAxisColorX;
uniform vec3  uAxisColorZ;
uniform float uFadeDist;
uniform float uOpacity;

out vec4 FragColor;

float gridLine(vec2 uv, float widthPx) {
    vec2 w = fwidth(uv);
    vec2 d = abs(fract(uv - 0.5) - 0.5) / w;
    float dist = min(d.x, d.y);
    return 1.0 - smoothstep(0.0, widthPx, dist);
}

float axisLine(float coord) {
    float d = abs(coord) / max(fwidth(coord), 1e-6);
    return 1.0 - smoothstep(0.0, 1.5, d);
}

void main() {
    vec2 p = vWorldPos.xz;
    vec2 w = fwidth(p);

    float minor = gridLine(p, 1.0);
    float major = gridLine(p / 10.0, 1.5);
    float minorFade = 1.0 - smoothstep(0.35, 0.6, max(w.x, w.y));
    minor *= minorFade;

    float axX = axisLine(vWorldPos.z);
    float axZ = axisLine(vWorldPos.x);

    float dist = length(vWorldPos.xz - uViewPos.xz);   // было .xy

    float fade = 1.0 - smoothstep(uFadeDist * 0.5, uFadeDist, dist);

    float aGrid = max(minor * 0.35, major * 0.6) * fade;
    float aX = axX * fade;
    float aZ = axZ * fade;

    vec3 rgb = uColor;
    float a = aGrid;
    rgb = mix(rgb, uAxisColorX, aX);  a = max(a, aX);
    rgb = mix(rgb, uAxisColorZ, aZ);  a = max(a, aZ);

    FragColor = vec4(rgb, a * uOpacity);
}
)";

inline constexpr const char* kVertexShaderSrc = R"(#version 300 es
precision highp float;
precision highp int;

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;

uniform mat4 uMVP;
uniform mat4 uModelMatrix;
uniform mat4 uNormalMatrix;

uniform bool isWireframe;
uniform bool uFlatShading;
uniform float uPointSize;

out vec3 FragPos;
out vec3 Normal;
out vec2 vTexCoords;

void main() {
    gl_Position = uMVP * vec4(aPos, 1.0);
    FragPos = vec3(uModelMatrix * vec4(aPos, 1.0));
    Normal = normalize(mat3(uNormalMatrix) * aNormal);
    vTexCoords = aTexCoord;
    gl_PointSize = uPointSize;
}
)";

inline constexpr const char* kFragmentShaderSrc = R"(#version 300 es
precision highp float;
precision highp int;

in vec3 FragPos;
in vec3 Normal;
in vec2 vTexCoords;

uniform bool isWireframe;
uniform vec3 uColor;

uniform bool uDashedEdges;
uniform bool uCircleVertices;
uniform bool uFlatShading;
uniform vec3 uAmbientColor;
uniform float uAmbientIntensity;

// Point lights (max 6)
uniform int uNumPointLights;
uniform vec3 uLightPos[6];
uniform vec3 uLightColor[6];
uniform float uLightIntensity[6];
uniform bool uLightEnabled[6];


uniform vec3 uViewPos;

uniform float uRoughness;

uniform sampler2D uTex;
uniform bool uHasTex;

out vec4 FragColor;

float dashMask(float x, float l, float r);
void makeCircleVertices();

void main() {
    if (isWireframe) {
        float alpha = 1.0;
        if (uDashedEdges) alpha = dashMask(gl_FragCoord.x, 12.0, 0.3);
        FragColor = vec4(uColor, alpha);
    } else {
        vec3 ambientColor = uAmbientColor * uAmbientIntensity;
        vec3 baseColor = uHasTex ? texture(uTex, vTexCoords).rgb : uColor;
        vec3 normalDir = uFlatShading
            ? normalize(cross(dFdx(FragPos), dFdy(FragPos)))
            : normalize(Normal);
        if (!gl_FrontFacing) normalDir = -normalDir;

        vec3 totalDiffuse = vec3(0.0);
        vec3 totalSpecular = vec3(0.0);

        for (int i = 0; i < uNumPointLights; ++i) {
            if (!uLightEnabled[i]) continue;
            
            vec3 lightDir = normalize(uLightPos[i] - FragPos);
            float diff = max(0.0, dot(normalDir, lightDir));
            totalDiffuse += diff * uLightColor[i] * uLightIntensity[i];

            // Blinn-Phong specular
			float shininess = 32.0 * max(0.1, 1.0 - uRoughness);
            const float kSpecularStrength = 0.5;
            vec3 viewDir = normalize(uViewPos - FragPos);
            vec3 halfDir = normalize(lightDir + viewDir);
            float spec = pow(max(0.0, dot(normalDir, halfDir)), shininess);
            totalSpecular += spec * uLightColor[i] * uLightIntensity[i] * kSpecularStrength;
        }

        if (uFlatShading) {
            FragColor = vec4((ambientColor + totalDiffuse) * baseColor, 1.0);
        } else {
            FragColor = vec4((ambientColor + totalDiffuse + totalSpecular) * baseColor, 1.0);
        }
    }

    if (uCircleVertices) makeCircleVertices();
}

float dashMask(float x, float l, float r) {
    float w = 1.0;
    x = x - l * floor(x / l);

    float a = l * r * 0.5 - w * 0.5;
    float b = l * r * 0.5 + w * 0.5;
    float c = l - b;
    float d = l - a;

    float t;
    if      (x < a) t = 1.0;
    else if (x < b) t = 1.0 - (x - a) / w;
    else if (x < c) t = 0.0;
    else if (x < d) t = (x - c) / w;
    else            t = 1.0;

    return 1.0 - smoothstep(0.0, 1.0, t);
}

void makeCircleVertices() {
    vec2 c = gl_PointCoord - vec2(0.5);
    if (dot(c, c) > 0.25) discard;
}
)";

#endif
