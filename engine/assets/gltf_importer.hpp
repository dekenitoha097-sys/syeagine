#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "assets/asset_store.hpp"

namespace syeagine::assets {

struct ImportedMeshInstance {
    AssetId mesh;
    AssetId material;
    std::string name;
    glm::vec3 position{};
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F};
    glm::vec3 scale{1.0F};
};

struct ImportedModel {
    std::filesystem::path sourcePath;
    std::vector<ImportedMeshInstance> meshes;
};

class GltfImporter {
  public:
    [[nodiscard]] ImportedModel load(const std::filesystem::path &path,
                                     AssetStore &assetStore) const;
};

} // namespace syeagine::assets
