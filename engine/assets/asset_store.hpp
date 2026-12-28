#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include "assets/asset_id.hpp"

namespace syeagine::assets {

struct MeshVertex {
    glm::vec3 position{};
    glm::vec3 normal{0.0F, 1.0F, 0.0F};
    glm::vec2 texCoord0{};
    glm::vec4 color{1.0F};
};

struct MeshAsset {
    AssetId id;
    std::string name;
    std::vector<MeshVertex> vertices;
    std::vector<std::uint32_t> indices;
};

struct TextureAsset {
    AssetId id;
    std::string name;
    std::uint32_t width{};
    std::uint32_t height{};
    std::uint8_t channels{};
    std::vector<std::uint8_t> pixels;
};

struct MaterialAsset {
    AssetId id;
    std::string name;
    glm::vec4 baseColor{1.0F};
    float metallic{};
    float roughness{1.0F};
    glm::vec3 emission{0.0F};
    AssetId baseColorTexture;
    AssetId normalTexture;
    AssetId emissionTexture;
};

class AssetStore {
  public:
    void addMesh(MeshAsset mesh);
    void addTexture(TextureAsset texture);
    void addMaterial(MaterialAsset material);

    [[nodiscard]] const MeshAsset *findMesh(AssetId id) const noexcept;
    [[nodiscard]] const TextureAsset *findTexture(AssetId id) const noexcept;
    [[nodiscard]] const MaterialAsset *findMaterial(AssetId id) const noexcept;

  private:
    std::unordered_map<AssetId, MeshAsset, AssetIdHash> meshes_;
    std::unordered_map<AssetId, TextureAsset, AssetIdHash> textures_;
    std::unordered_map<AssetId, MaterialAsset, AssetIdHash> materials_;
};

} // namespace syeagine::assets
