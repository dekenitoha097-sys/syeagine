#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <numbers>
#include <span>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <spdlog/spdlog.h>

#include "assets/asset_store.hpp"
#include "assets/gltf_importer.hpp"
#include "free_camera.hpp"
#include "platform/window/glfw_window.hpp"
#include "scene/scene.hpp"
#include "syeagine/rhi/rhi.hpp"

#ifndef SYEAGINE_ENGINE_VERSION
#define SYEAGINE_ENGINE_VERSION "0.1.0"
#endif

namespace {

std::string readTextFile(const std::filesystem::path &path) {
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error("Failed to open shader file: " + path.string());
    }
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

struct Vertex {
    glm::vec3 position;
    glm::vec3 color;
    glm::vec2 texCoord{};
    glm::vec3 normal{0.0F, 1.0F, 0.0F};
};

struct GpuMesh {
    std::unique_ptr<syeagine::rhi::Buffer> vertexBuffer;
    std::unique_ptr<syeagine::rhi::Buffer> indexBuffer;
    std::uint32_t indexCount{};
};

syeagine::assets::MeshAsset makeMeshAsset(syeagine::assets::AssetId id, std::string name,
                                          std::span<const Vertex> vertices,
                                          std::span<const std::uint32_t> indices) {
    syeagine::assets::MeshAsset mesh;
    mesh.id = id;
    mesh.name = std::move(name);
    mesh.indices.assign(indices.begin(), indices.end());
    std::vector<glm::vec3> generatedNormals(vertices.size(), glm::vec3(0.0F));
    for (std::size_t index = 0; index + 2 < indices.size(); index += 3) {
        const auto a = indices[index];
        const auto b = indices[index + 1];
        const auto c = indices[index + 2];
        const glm::vec3 faceNormal = glm::cross(vertices[b].position - vertices[a].position,
                                                vertices[c].position - vertices[a].position);
        generatedNormals[a] += faceNormal;
        generatedNormals[b] += faceNormal;
        generatedNormals[c] += faceNormal;
    }
    mesh.vertices.reserve(vertices.size());
    for (std::size_t index = 0; index < vertices.size(); ++index) {
        const Vertex &vertex = vertices[index];
        const glm::vec3 normal = glm::dot(generatedNormals[index], generatedNormals[index]) >
                                         0.000001F
                                     ? glm::normalize(generatedNormals[index])
                                     : vertex.normal;
        mesh.vertices.push_back(
            {vertex.position, normal, vertex.texCoord, glm::vec4(vertex.color, 1.0F)});
    }
    return mesh;
}

GpuMesh uploadMesh(syeagine::rhi::RenderDevice &device,
                   const syeagine::assets::MeshAsset &meshAsset) {
    std::vector<Vertex> vertices;
    vertices.reserve(meshAsset.vertices.size());
    for (const auto &vertex : meshAsset.vertices) {
        vertices.push_back({vertex.position, glm::vec3(vertex.color), vertex.texCoord0, vertex.normal});
    }

    GpuMesh mesh;
    mesh.vertexBuffer =
        device.createBuffer({vertices.size() * sizeof(Vertex), syeagine::rhi::BufferUsage::Vertex},
                            std::as_bytes(std::span(vertices)));
    mesh.indexBuffer = device.createBuffer(
        {meshAsset.indices.size() * sizeof(std::uint32_t), syeagine::rhi::BufferUsage::Index},
        std::as_bytes(std::span(meshAsset.indices)));
    mesh.indexCount = static_cast<std::uint32_t>(meshAsset.indices.size());
    return mesh;
}

syeagine::assets::MeshAsset createSphereAsset(syeagine::assets::AssetId id) {
    constexpr std::uint32_t latitudeSegments = 16;
    constexpr std::uint32_t longitudeSegments = 24;
    constexpr float radius = 0.72F;

    syeagine::assets::MeshAsset mesh;
    mesh.id = id;
    mesh.name = "Sphere";
    mesh.vertices.reserve((latitudeSegments + 1) * (longitudeSegments + 1));
    for (std::uint32_t latitude = 0; latitude <= latitudeSegments; ++latitude) {
        const float phi = std::numbers::pi_v<float> * static_cast<float>(latitude) /
                          static_cast<float>(latitudeSegments);
        for (std::uint32_t longitude = 0; longitude <= longitudeSegments; ++longitude) {
            const float theta = 2.0F * std::numbers::pi_v<float> * static_cast<float>(longitude) /
                                static_cast<float>(longitudeSegments);
            const glm::vec3 normal{std::sin(phi) * std::cos(theta), std::cos(phi),
                                   std::sin(phi) * std::sin(theta)};
            const glm::vec3 color{0.20F + 0.65F * (normal.x * 0.5F + 0.5F),
                                  0.22F + 0.60F * (normal.y * 0.5F + 0.5F), 0.85F};
            mesh.vertices.push_back({normal * radius,
                                     normal,
                                     {static_cast<float>(longitude) / longitudeSegments,
                                      static_cast<float>(latitude) / latitudeSegments},
                                     glm::vec4(color, 1.0F)});
        }
    }

    mesh.indices.reserve(latitudeSegments * longitudeSegments * 6);
    for (std::uint32_t latitude = 0; latitude < latitudeSegments; ++latitude) {
        for (std::uint32_t longitude = 0; longitude < longitudeSegments; ++longitude) {
            const std::uint32_t first = latitude * (longitudeSegments + 1) + longitude;
            const std::uint32_t nextRow = first + longitudeSegments + 1;
            mesh.indices.insert(mesh.indices.end(),
                                {first, first + 1, nextRow, first + 1, nextRow + 1, nextRow});
        }
    }
    return mesh;
}

void drawMesh(syeagine::rhi::CommandList &commands, const GpuMesh &mesh, const glm::mat4 &model,
              const glm::mat4 &view, const glm::mat4 &projection) {
    commands.setUniformMat4("uModel", std::span<const float, 16>(glm::value_ptr(model), 16));
    commands.setUniformMat4("uView", std::span<const float, 16>(glm::value_ptr(view), 16));
    commands.setUniformMat4("uProjection",
                            std::span<const float, 16>(glm::value_ptr(projection), 16));
    commands.bindVertexBuffer(*mesh.vertexBuffer);
    commands.bindIndexBuffer(*mesh.indexBuffer);
    commands.drawIndexed(mesh.indexCount);
}

} // namespace

int main(int argc, char **argv) {
    spdlog::set_level(spdlog::level::info);
    spdlog::set_pattern("[%T] [%^%l%$] %v");
    spdlog::info("Syeagine 3D scene starting...");
    spdlog::info("WASD: move, mouse: look, Space/Shift: move vertically, Escape: quit");
    if (argc > 2) {
        spdlog::critical("Usage: syeagine_scene3d [model.gltf|model.glb]");
        return EXIT_FAILURE;
    }

    try {
        syeagine::platform::GLFWWindow window({"Syeagine - 3D Scene", 1280, 720, true});
        window.setCursorCaptured(true);
        auto device =
            syeagine::rhi::createRenderDevice(syeagine::rhi::GraphicsAPI::OpenGL, &window);

        constexpr std::array<Vertex, 8> cubeVertices{{
            {{-0.75F, -0.75F, -0.75F}, {0.85F, 0.25F, 0.20F}},
            {{0.75F, -0.75F, -0.75F}, {0.95F, 0.55F, 0.20F}},
            {{0.75F, 0.75F, -0.75F}, {0.95F, 0.80F, 0.25F}},
            {{-0.75F, 0.75F, -0.75F}, {0.30F, 0.75F, 0.35F}},
            {{-0.75F, -0.75F, 0.75F}, {0.25F, 0.55F, 0.90F}},
            {{0.75F, -0.75F, 0.75F}, {0.30F, 0.80F, 0.90F}},
            {{0.75F, 0.75F, 0.75F}, {0.70F, 0.40F, 0.90F}},
            {{-0.75F, 0.75F, 0.75F}, {0.90F, 0.35F, 0.65F}},
        }};
        constexpr std::array<std::uint32_t, 36> cubeIndices{
            4, 5, 6, 6, 7, 4, 1, 0, 3, 3, 2, 1, 0, 4, 7, 7, 3, 0,
            5, 1, 2, 2, 6, 5, 3, 7, 6, 6, 2, 3, 0, 1, 5, 5, 4, 0,
        };

        constexpr std::array<Vertex, 4> planeVertices{{
            {{-6.0F, 0.0F, -6.0F}, {0.30F, 0.42F, 0.50F}},
            {{-6.0F, 0.0F, 6.0F}, {0.30F, 0.42F, 0.50F}},
            {{6.0F, 0.0F, 6.0F}, {0.42F, 0.52F, 0.58F}},
            {{6.0F, 0.0F, -6.0F}, {0.42F, 0.52F, 0.58F}},
        }};
        constexpr std::array<std::uint32_t, 6> planeIndices{0, 1, 2, 0, 2, 3};

        constexpr std::array<Vertex, 5> pyramidVertices{{
            {{-0.78F, 0.0F, -0.78F}, {0.95F, 0.40F, 0.15F}},
            {{0.78F, 0.0F, -0.78F}, {0.95F, 0.72F, 0.15F}},
            {{0.78F, 0.0F, 0.78F}, {0.90F, 0.25F, 0.18F}},
            {{-0.78F, 0.0F, 0.78F}, {0.95F, 0.48F, 0.20F}},
            {{0.0F, 1.55F, 0.0F}, {1.0F, 0.90F, 0.35F}},
        }};
        constexpr std::array<std::uint32_t, 18> pyramidIndices{
            0, 2, 3, 0, 1, 2, 3, 2, 4, 2, 1, 4, 1, 0, 4, 0, 3, 4,
        };

        syeagine::assets::AssetStore assetStore;
        const auto cubeMeshId = syeagine::assets::AssetId::fromUri("procedural/cube");
        const auto planeMeshId = syeagine::assets::AssetId::fromUri("procedural/plane");
        const auto sphereMeshId = syeagine::assets::AssetId::fromUri("procedural/sphere");
        const auto pyramidMeshId = syeagine::assets::AssetId::fromUri("procedural/pyramid");
        assetStore.addMesh(makeMeshAsset(cubeMeshId, "Cube", cubeVertices, cubeIndices));
        assetStore.addMesh(makeMeshAsset(planeMeshId, "Plane", planeVertices, planeIndices));
        assetStore.addMesh(createSphereAsset(sphereMeshId));
        assetStore.addMesh(
            makeMeshAsset(pyramidMeshId, "Pyramid", pyramidVertices, pyramidIndices));

        syeagine::assets::ImportedModel importedModel;
        if (argc == 2) {
            importedModel = syeagine::assets::GltfImporter{}.load(argv[1], assetStore);
        }

        std::unordered_map<syeagine::assets::AssetId, GpuMesh, syeagine::assets::AssetIdHash>
            gpuMeshes;
        std::unordered_map<syeagine::assets::AssetId, std::unique_ptr<syeagine::rhi::Texture>,
                           syeagine::assets::AssetIdHash>
            gpuTextures;
        for (const auto &entityMeshId : {cubeMeshId, planeMeshId, sphereMeshId, pyramidMeshId}) {
            const auto *meshAsset = assetStore.findMesh(entityMeshId);
            if (meshAsset == nullptr) {
                throw std::runtime_error("Procedural mesh asset registration failed");
            }
            gpuMeshes.emplace(entityMeshId, uploadMesh(*device, *meshAsset));
        }

        for (const auto &instance : importedModel.meshes) {
            if (gpuMeshes.contains(instance.mesh)) {
                continue;
            }
            const auto *meshAsset = assetStore.findMesh(instance.mesh);
            const auto *materialAsset = assetStore.findMaterial(instance.material);
            if (meshAsset == nullptr) {
                throw std::runtime_error("Imported model references a missing mesh asset");
            }
            gpuMeshes.emplace(instance.mesh, uploadMesh(*device, *meshAsset));
            if (materialAsset != nullptr) {
                for (const auto &[textureId, format] : {
                         std::pair{materialAsset->baseColorTexture,
                                   syeagine::rhi::TextureFormat::SRGBA8},
                         std::pair{materialAsset->normalTexture,
                                   syeagine::rhi::TextureFormat::RGBA8},
                         std::pair{materialAsset->emissionTexture,
                                   syeagine::rhi::TextureFormat::SRGBA8}}) {
                    if (!textureId || gpuTextures.contains(textureId)) {
                        continue;
                    }
                    const auto *textureAsset = assetStore.findTexture(textureId);
                    if (textureAsset != nullptr) {
                        gpuTextures.emplace(
                            textureAsset->id,
                            device->createTexture({textureAsset->width, textureAsset->height, format},
                                                  std::span<const std::uint8_t>(textureAsset->pixels)));
                    }
                }
            }
        }

        syeagine::scene::Scene scene;
        const auto createMeshEntity = [&scene](std::string name, syeagine::assets::AssetId mesh,
                                               const glm::vec3 &position,
                                               syeagine::assets::AssetId material = {}) {
            const auto entityId = scene.createEntity(std::move(name));
            auto *entity = scene.findEntity(entityId);
            entity->transform.position = position;
            entity->meshRenderer = syeagine::scene::MeshRendererComponent{mesh, material};
            return entityId;
        };
        const auto makeMaterial = [&assetStore](std::string name, glm::vec4 color,
                                                float metallic, float roughness) {
            syeagine::assets::MaterialAsset material;
            material.id = syeagine::assets::AssetId::fromUri("procedural/material/" + name);
            material.name = name;
            material.baseColor = color;
            material.metallic = metallic;
            material.roughness = roughness;
            const auto id = material.id;
            assetStore.addMaterial(std::move(material));
            return id;
        };
        const auto redMetal = makeMaterial("red-metal", {0.72F, 0.08F, 0.035F, 1.0F}, 0.72F, 0.24F);
        const auto matte = makeMaterial("matte", {0.34F, 0.42F, 0.48F, 1.0F}, 0.0F, 0.82F);
        const auto blueMetal = makeMaterial("blue-metal", {0.035F, 0.20F, 0.72F, 1.0F}, 0.88F, 0.18F);
        const auto gold = makeMaterial("gold", {0.82F, 0.42F, 0.055F, 1.0F}, 0.78F, 0.30F);
        const auto cubeEntity = createMeshEntity("Cube", cubeMeshId, {0.0F, 0.82F, 0.0F}, redMetal);
        createMeshEntity("Plane", planeMeshId, {0.0F, 0.0F, 0.0F}, matte);
        createMeshEntity("Sphere", sphereMeshId, {-2.15F, 0.73F, 0.0F}, blueMetal);
        createMeshEntity("Pyramid", pyramidMeshId, {2.15F, 0.02F, 0.0F}, gold);
        auto *directional = scene.findEntity(scene.createEntity("Directional light"));
        directional->directionalLight = syeagine::scene::DirectionalLightComponent{};
        auto *point = scene.findEntity(scene.createEntity("Point light"));
        point->transform.position = {-2.2F, 3.0F, 1.0F};
        point->pointLight = syeagine::scene::PointLightComponent{};
        auto *spot = scene.findEntity(scene.createEntity("Spot light"));
        spot->transform.position = {2.8F, 4.2F, 2.0F};
        spot->spotLight = syeagine::scene::SpotLightComponent{};
        for (const auto &instance : importedModel.meshes) {
            const auto entityId = scene.createEntity(instance.name);
            auto *entity = scene.findEntity(entityId);
            entity->transform.position = instance.position;
            entity->transform.rotation = instance.rotation;
            entity->transform.scale = instance.scale;
            entity->meshRenderer =
                syeagine::scene::MeshRendererComponent{instance.mesh, instance.material};
        }
        const auto cameraEntityId = scene.createEntity("Free Camera");
        scene.findEntity(cameraEntityId)->camera = syeagine::scene::CameraComponent{};

        auto vertexShader = device->createShader(
            {syeagine::rhi::ShaderStage::Vertex,
             readTextFile(std::filesystem::path(SYEAGINE_SHADER_DIR) / "scene3d.vert")});
        auto fragmentShader = device->createShader(
            {syeagine::rhi::ShaderStage::Fragment,
             readTextFile(std::filesystem::path(SYEAGINE_SHADER_DIR) / "scene3d.frag")});

        syeagine::rhi::PipelineDesc pipelineDesc;
        pipelineDesc.vertexStride = sizeof(Vertex);
        pipelineDesc.vertexAttributes = {
            {0, syeagine::rhi::VertexFormat::Float3, offsetof(Vertex, position)},
            {1, syeagine::rhi::VertexFormat::Float3, offsetof(Vertex, color)},
            {2, syeagine::rhi::VertexFormat::Float2, offsetof(Vertex, texCoord)},
            {3, syeagine::rhi::VertexFormat::Float3, offsetof(Vertex, normal)},
        };
        pipelineDesc.depthTest = true;
        pipelineDesc.backFaceCulling = true;
        auto pipeline = device->createPipeline(pipelineDesc, *vertexShader, *fragmentShader);
        auto commands = device->createCommandList();

        syeagine::examples::FreeCamera camera;
        using Clock = std::chrono::steady_clock;
        auto previousFrame = Clock::now();
        float elapsedSeconds = 0.0F;

        while (!window.shouldClose()) {
            const auto frameStart = Clock::now();
            const float deltaTime =
                std::chrono::duration<float>(frameStart - previousFrame).count();
            previousFrame = frameStart;

            window.pollEvents();
            if (window.isKeyPressed(syeagine::platform::Key::Escape)) {
                window.requestClose();
            }
            camera.update(window, deltaTime);
            elapsedSeconds += deltaTime;

            const auto framebuffer = window.framebufferSize();
            if (framebuffer.width <= 0 || framebuffer.height <= 0) {
                continue;
            }

            auto *cameraEntity = scene.findEntity(cameraEntityId);
            cameraEntity->transform.position = camera.position();
            const glm::mat4 view = camera.view();
            const glm::mat4 projection = cameraEntity->camera->projection(
                static_cast<float>(framebuffer.width) / static_cast<float>(framebuffer.height));
            scene.findEntity(cubeEntity)->transform.rotation =
                glm::angleAxis(elapsedSeconds * 0.35F, glm::vec3(0.0F, 1.0F, 0.0F));

            commands->begin();
            commands->clearColor(0.08F, 0.10F, 0.14F);
            commands->clear();
            commands->bindPipeline(*pipeline);
            const auto setVec3 = [&commands](std::string_view name, const glm::vec3 &value) {
                commands->setUniformVec3(name, std::span<const float, 3>(&value.x, 3));
            };
            setVec3("uCameraPosition", camera.position());
            setVec3("uAmbientColor", {0.28F, 0.31F, 0.38F});
            const syeagine::scene::DirectionalLightComponent *directionalLight = nullptr;
            const syeagine::scene::Entity *pointLightEntity = nullptr;
            const syeagine::scene::Entity *spotLightEntity = nullptr;
            for (const auto &lightEntity : scene.entities()) {
                if (lightEntity.directionalLight) directionalLight = &*lightEntity.directionalLight;
                if (lightEntity.pointLight) pointLightEntity = &lightEntity;
                if (lightEntity.spotLight) spotLightEntity = &lightEntity;
            }
            if (directionalLight != nullptr) {
                setVec3("uDirectionalDirection", glm::normalize(directionalLight->direction));
                setVec3("uDirectionalColor", directionalLight->color * directionalLight->intensity);
            }
            if (pointLightEntity != nullptr) {
                const auto &light = *pointLightEntity->pointLight;
                setVec3("uPointPosition", pointLightEntity->transform.position);
                setVec3("uPointColor", light.color * light.intensity);
                commands->setUniformFloat("uPointRange", light.range);
            }
            if (spotLightEntity != nullptr) {
                const auto &light = *spotLightEntity->spotLight;
                setVec3("uSpotPosition", spotLightEntity->transform.position);
                setVec3("uSpotDirection", glm::normalize(light.direction));
                setVec3("uSpotColor", light.color * light.intensity);
                commands->setUniformFloat("uSpotRange", light.range);
                commands->setUniformFloat("uSpotInnerCos", std::cos(glm::radians(light.innerConeDegrees)));
                commands->setUniformFloat("uSpotOuterCos", std::cos(glm::radians(light.outerConeDegrees)));
            }
            for (const auto &entity : scene.entities()) {
                if (!entity.meshRenderer) {
                    continue;
                }
                const auto gpuMesh = gpuMeshes.find(entity.meshRenderer->mesh);
                if (gpuMesh == gpuMeshes.end()) {
                    throw std::runtime_error("Scene references an unavailable GPU mesh");
                }
                const syeagine::assets::MaterialAsset *material = nullptr;
                if (entity.meshRenderer->material) {
                    material = assetStore.findMaterial(entity.meshRenderer->material);
                    if (material != nullptr && material->baseColorTexture) {
                        const auto texture = gpuTextures.find(material->baseColorTexture);
                        if (texture != gpuTextures.end()) {
                            commands->bindTexture(*texture->second, 0);
                            commands->setUniformInt("uBaseColorTexture", 0);
                        }
                    }
                }
                const glm::vec4 baseColor = material != nullptr ? material->baseColor : glm::vec4(1.0F);
                commands->setUniformVec4("uBaseColorFactor", std::span<const float, 4>(&baseColor.x, 4));
                commands->setUniformFloat("uMetallic", material != nullptr ? material->metallic : 0.0F);
                commands->setUniformFloat("uRoughness", material != nullptr ? material->roughness : 0.8F);
                const glm::vec3 emission = material != nullptr ? material->emission : glm::vec3(0.0F);
                setVec3("uEmission", emission);
                const auto bindMaterialTexture = [&commands, &gpuTextures](
                    const syeagine::assets::AssetId &id, const char *samplerName,
                    const char *enabledName, int slot) {
                    const auto found = gpuTextures.find(id);
                    const bool enabled = id && found != gpuTextures.end();
                    commands->setUniformInt(enabledName, enabled ? 1 : 0);
                    if (enabled) {
                        commands->bindTexture(*found->second, static_cast<std::uint32_t>(slot));
                        commands->setUniformInt(samplerName, slot);
                    }
                };
                if (material != nullptr) {
                    bindMaterialTexture(material->baseColorTexture, "uBaseColorTexture",
                                        "uHasBaseColorTexture", 0);
                    bindMaterialTexture(material->normalTexture, "uNormalTexture", "uHasNormalTexture", 1);
                    bindMaterialTexture(material->emissionTexture, "uEmissionTexture",
                                        "uHasEmissionTexture", 2);
                } else {
                    commands->setUniformInt("uHasNormalTexture", 0);
                    commands->setUniformInt("uHasEmissionTexture", 0);
                }
                drawMesh(*commands, gpuMesh->second, entity.transform.matrix(), view, projection);
            }
            commands->end();
            device->present();
        }
    } catch (const std::exception &error) {
        spdlog::critical("3D scene failed: {}", error.what());
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
