#include "assets/asset_store.hpp"

#include <limits>
#include <stdexcept>
#include <utility>

namespace syeagine::assets {
namespace {

void requireValidId(AssetId id) {
    if (!id) {
        throw std::invalid_argument("Asset ID must not be empty");
    }
}

void requireInserted(bool inserted) {
    if (!inserted) {
        throw std::invalid_argument("Asset ID is already registered");
    }
}

} // namespace

void AssetStore::addMesh(MeshAsset mesh) {
    requireValidId(mesh.id);
    if (mesh.vertices.empty()) {
        throw std::invalid_argument("Mesh asset must contain vertices");
    }
    for (const std::uint32_t index : mesh.indices) {
        if (index >= mesh.vertices.size()) {
            throw std::invalid_argument("Mesh asset contains an out-of-range index");
        }
    }

    const AssetId id = mesh.id;
    const bool inserted = meshes_.emplace(id, std::move(mesh)).second;
    requireInserted(inserted);
}

void AssetStore::addTexture(TextureAsset texture) {
    requireValidId(texture.id);
    if (texture.width == 0 || texture.height == 0 || texture.channels == 0 ||
        texture.channels > 4) {
        throw std::invalid_argument("Texture asset has invalid dimensions or channel count");
    }

    const auto pixelCount = static_cast<std::uint64_t>(texture.width) * texture.height;
    if (pixelCount > std::numeric_limits<std::size_t>::max() / texture.channels ||
        texture.pixels.size() != static_cast<std::size_t>(pixelCount) * texture.channels) {
        throw std::invalid_argument("Texture asset pixel data does not match its dimensions");
    }

    const AssetId id = texture.id;
    const bool inserted = textures_.emplace(id, std::move(texture)).second;
    requireInserted(inserted);
}

void AssetStore::addMaterial(MaterialAsset material) {
    requireValidId(material.id);
    if (material.metallic < 0.0F || material.metallic > 1.0F || material.roughness < 0.0F ||
        material.roughness > 1.0F) {
        throw std::invalid_argument("Material metallic and roughness values must be in [0, 1]");
    }

    const AssetId id = material.id;
    const bool inserted = materials_.emplace(id, std::move(material)).second;
    requireInserted(inserted);
}

const MeshAsset *AssetStore::findMesh(AssetId id) const noexcept {
    const auto iterator = meshes_.find(id);
    return iterator == meshes_.end() ? nullptr : &iterator->second;
}

const TextureAsset *AssetStore::findTexture(AssetId id) const noexcept {
    const auto iterator = textures_.find(id);
    return iterator == textures_.end() ? nullptr : &iterator->second;
}

const MaterialAsset *AssetStore::findMaterial(AssetId id) const noexcept {
    const auto iterator = materials_.find(id);
    return iterator == materials_.end() ? nullptr : &iterator->second;
}

} // namespace syeagine::assets
