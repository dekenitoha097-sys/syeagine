#version 450 core

layout (location = 0) in vec3 inPosition;
layout (location = 1) in vec3 inColor;
layout (location = 2) in vec2 inTexCoord;
layout (location = 3) in vec3 inNormal;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;

out vec3 vertexColor;
out vec2 vertexTexCoord;
out vec3 worldPosition;
out vec3 worldNormal;

void main() {
    vec4 world = uModel * vec4(inPosition, 1.0);
    worldPosition = world.xyz;
    worldNormal = mat3(transpose(inverse(uModel))) * inNormal;
    vertexColor = inColor;
    vertexTexCoord = inTexCoord;
    gl_Position = uProjection * uView * world;
}
