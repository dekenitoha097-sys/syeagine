#include "scene/scene.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace syeagine::scene {

glm::mat4 Transform::matrix() const {
    const glm::mat4 translation = glm::translate(glm::mat4(1.0F), position);
    const glm::mat4 rotationMatrix = glm::mat4_cast(glm::normalize(rotation));
    const glm::mat4 scaleMatrix = glm::scale(glm::mat4(1.0F), scale);
    return translation * rotationMatrix * scaleMatrix;
}

glm::mat4 CameraComponent::projection(float aspectRatio) const {
    if (aspectRatio <= 0.0F || verticalFieldOfViewDegrees <= 0.0F ||
        verticalFieldOfViewDegrees >= 180.0F || nearPlane <= 0.0F || farPlane <= nearPlane) {
        throw std::invalid_argument("Camera projection parameters are invalid");
    }
    return glm::perspective(glm::radians(verticalFieldOfViewDegrees), aspectRatio, nearPlane,
                            farPlane);
}

EntityId Scene::createEntity(std::string name) {
    if (nextEntityId_ == 0) {
        throw std::overflow_error("Scene entity ID space is exhausted");
    }
    const EntityId id{nextEntityId_++};
    Entity entity;
    entity.id = id;
    entity.name = std::move(name);
    entities_.push_back(std::move(entity));
    return id;
}

bool Scene::destroyEntity(EntityId id) {
    const auto oldSize = entities_.size();
    std::erase_if(entities_, [id](const Entity &entity) { return entity.id == id; });
    return entities_.size() != oldSize;
}

Entity *Scene::findEntity(EntityId id) noexcept {
    const auto iterator = std::ranges::find(entities_, id, &Entity::id);
    return iterator == entities_.end() ? nullptr : &*iterator;
}

const Entity *Scene::findEntity(EntityId id) const noexcept {
    const auto iterator = std::ranges::find(entities_, id, &Entity::id);
    return iterator == entities_.end() ? nullptr : &*iterator;
}

std::span<Entity> Scene::entities() noexcept {
    return entities_;
}

std::span<const Entity> Scene::entities() const noexcept {
    return entities_;
}

} // namespace syeagine::scene
