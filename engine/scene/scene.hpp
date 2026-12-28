#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "assets/asset_id.hpp"

namespace syeagine::scene {

struct EntityId {
    std::uint32_t value{};
    friend bool operator==(EntityId, EntityId) = default;
};

struct Transform {
    glm::vec3 position{};
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F};
    glm::vec3 scale{1.0F};

    [[nodiscard]] glm::mat4 matrix() const;
};

struct MeshRendererComponent {
    assets::AssetId mesh;
    assets::AssetId material;
};

struct CameraComponent {
    float verticalFieldOfViewDegrees{60.0F};
    float nearPlane{0.1F};
    float farPlane{1000.0F};
    bool primary{true};

    [[nodiscard]] glm::mat4 projection(float aspectRatio) const;
};

struct DirectionalLightComponent {
    glm::vec3 direction{-0.4F, -1.0F, -0.3F};
    glm::vec3 color{1.0F};
    float intensity{3.0F};
};

struct PointLightComponent {
    glm::vec3 color{1.0F, 0.7F, 0.45F};
    float intensity{18.0F};
    float range{8.0F};
};

struct SpotLightComponent {
    glm::vec3 direction{0.0F, -1.0F, 0.0F};
    glm::vec3 color{0.45F, 0.65F, 1.0F};
    float intensity{24.0F};
    float range{10.0F};
    float innerConeDegrees{18.0F};
    float outerConeDegrees{28.0F};
};

struct Entity {
    EntityId id;
    std::string name;
    Transform transform;
    std::optional<MeshRendererComponent> meshRenderer;
    std::optional<CameraComponent> camera;
    std::optional<DirectionalLightComponent> directionalLight;
    std::optional<PointLightComponent> pointLight;
    std::optional<SpotLightComponent> spotLight;
};

class Scene {
  public:
    [[nodiscard]] EntityId createEntity(std::string name);
    [[nodiscard]] bool destroyEntity(EntityId id);
    [[nodiscard]] Entity *findEntity(EntityId id) noexcept;
    [[nodiscard]] const Entity *findEntity(EntityId id) const noexcept;
    [[nodiscard]] std::span<Entity> entities() noexcept;
    [[nodiscard]] std::span<const Entity> entities() const noexcept;

  private:
    std::uint32_t nextEntityId_{1};
    std::vector<Entity> entities_;
};

} // namespace syeagine::scene
