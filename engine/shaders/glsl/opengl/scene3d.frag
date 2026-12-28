#version 450 core

in vec3 vertexColor;
in vec2 vertexTexCoord;
in vec3 worldPosition;
in vec3 worldNormal;

uniform sampler2D uBaseColorTexture;
uniform sampler2D uNormalTexture;
uniform sampler2D uEmissionTexture;
uniform int uHasBaseColorTexture;
uniform int uHasNormalTexture;
uniform int uHasEmissionTexture;
uniform vec4 uBaseColorFactor;
uniform float uMetallic;
uniform float uRoughness;
uniform vec3 uEmission;
uniform vec3 uCameraPosition;
uniform vec3 uAmbientColor;
uniform vec3 uDirectionalDirection;
uniform vec3 uDirectionalColor;
uniform vec3 uPointPosition;
uniform vec3 uPointColor;
uniform float uPointRange;
uniform vec3 uSpotPosition;
uniform vec3 uSpotDirection;
uniform vec3 uSpotColor;
uniform float uSpotRange;
uniform float uSpotInnerCos;
uniform float uSpotOuterCos;
out vec4 outColor;

const float PI = 3.14159265359;

float distributionGGX(vec3 n, vec3 h, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float nDotH = max(dot(n, h), 0.0);
    float nDotH2 = nDotH * nDotH;
    float denominator = nDotH2 * (a2 - 1.0) + 1.0;
    return a2 / max(PI * denominator * denominator, 0.0001);
}

float geometrySchlickGGX(float nDotV, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return nDotV / max(nDotV * (1.0 - k) + k, 0.0001);
}

vec3 fresnelSchlick(float cosine, vec3 f0) {
    return f0 + (1.0 - f0) * pow(1.0 - clamp(cosine, 0.0, 1.0), 5.0);
}

vec3 evaluateLight(vec3 n, vec3 v, vec3 l, vec3 radiance, vec3 albedo,
                   float metallic, float roughness) {
    vec3 h = normalize(v + l);
    float nDotV = max(dot(n, v), 0.001);
    float nDotL = max(dot(n, l), 0.0);
    if (nDotL <= 0.0) return vec3(0.0);
    vec3 f0 = mix(vec3(0.04), albedo, metallic);
    vec3 f = fresnelSchlick(max(dot(h, v), 0.0), f0);
    float d = distributionGGX(n, h, roughness);
    float g = geometrySchlickGGX(nDotV, roughness) * geometrySchlickGGX(nDotL, roughness);
    vec3 specular = (d * g * f) / max(4.0 * nDotV * nDotL, 0.001);
    vec3 diffuseWeight = (vec3(1.0) - f) * (1.0 - metallic);
    return (diffuseWeight * albedo / PI + specular) * radiance * nDotL;
}

vec3 mappedNormal(vec3 geometricNormal) {
    if (uHasNormalTexture == 0) return normalize(geometricNormal);
    vec3 dp1 = dFdx(worldPosition);
    vec3 dp2 = dFdy(worldPosition);
    vec2 duv1 = dFdx(vertexTexCoord);
    vec2 duv2 = dFdy(vertexTexCoord);
    vec3 tangent = normalize(dp1 * duv2.y - dp2 * duv1.y);
    vec3 bitangent = normalize(-dp1 * duv2.x + dp2 * duv1.x);
    vec3 sampled = texture(uNormalTexture, vertexTexCoord).xyz * 2.0 - 1.0;
    return normalize(mat3(tangent, bitangent, normalize(geometricNormal)) * sampled);
}

void main() {
    vec4 baseColor = uBaseColorFactor * vec4(vertexColor, 1.0);
    if (uHasBaseColorTexture != 0) baseColor *= texture(uBaseColorTexture, vertexTexCoord);
    vec3 albedo = max(baseColor.rgb, vec3(0.0));
    float metallic = clamp(uMetallic, 0.0, 1.0);
    float roughness = clamp(uRoughness, 0.045, 1.0);
    vec3 n = mappedNormal(normalize(worldNormal));
    vec3 v = normalize(uCameraPosition - worldPosition);

    vec3 color = albedo * uAmbientColor * (1.0 - metallic);
    color += evaluateLight(n, v, normalize(-uDirectionalDirection), uDirectionalColor,
                           albedo, metallic, roughness);

    vec3 toPoint = uPointPosition - worldPosition;
    float pointDistance = length(toPoint);
    float pointAttenuation = 1.0 / max(pointDistance * pointDistance, 0.05);
    float pointWindow = clamp(1.0 - pointDistance / max(uPointRange, 0.001), 0.0, 1.0);
    color += evaluateLight(n, v, normalize(toPoint), uPointColor * pointAttenuation * pointWindow,
                           albedo, metallic, roughness);

    vec3 toSpot = uSpotPosition - worldPosition;
    float spotDistance = length(toSpot);
    vec3 spotL = normalize(toSpot);
    float cone = dot(normalize(-spotL), normalize(uSpotDirection));
    float coneWeight = smoothstep(uSpotOuterCos, uSpotInnerCos, cone);
    float spotWindow = clamp(1.0 - spotDistance / max(uSpotRange, 0.001), 0.0, 1.0);
    color += evaluateLight(n, v, spotL,
                           uSpotColor * coneWeight * spotWindow / max(spotDistance * spotDistance, 0.05),
                           albedo, metallic, roughness);

    vec3 emission = uEmission;
    if (uHasEmissionTexture != 0) emission *= texture(uEmissionTexture, vertexTexCoord).rgb;
    color += emission;
    vec3 mapped = vec3(1.0) - exp(-color);
    mapped = pow(mapped, vec3(1.0 / 2.2));
    outColor = vec4(mapped, baseColor.a);
}
