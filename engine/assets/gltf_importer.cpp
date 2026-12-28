#include "assets/gltf_importer.hpp"

#include <assimp/Importer.hpp>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <spdlog/spdlog.h>
#include <stb/stb_image.h>

#ifndef GLM_ENABLE_EXPERIMENTAL
#define GLM_ENABLE_EXPERIMENTAL
#endif
#include <glm/gtx/matrix_decompose.hpp>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace syeagine::assets {
namespace {

std::string makeAssetUri(const std::filesystem::path &path, std::string_view kind,
                         std::uint32_t index) {
    return path.lexically_normal().generic_string() + "#" + std::string(kind) + "/" +
           std::to_string(index);
}

bool loadTexturePixels(const std::filesystem::path &path, TextureAsset &texture) {
    int width = 0;
    int height = 0;
    int sourceChannels = 0;
    stbi_uc *pixels = stbi_load(path.string().c_str(), &width, &height, &sourceChannels, 4);
    if (pixels == nullptr) {
        return false;
    }

    std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> ownedPixels(pixels, stbi_image_free);
    if (width <= 0 || height <= 0) {
        return false;
    }

    texture.width = static_cast<std::uint32_t>(width);
    texture.height = static_cast<std::uint32_t>(height);
    texture.channels = 4;
    const auto byteCount = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
    texture.pixels.assign(pixels, pixels + byteCount);
    return true;
}

bool loadEmbeddedTexture(const aiTexture &source, TextureAsset &texture) {
    if (source.mHeight == 0) {
        int width = 0;
        int height = 0;
        int sourceChannels = 0;
        const auto *bytes = reinterpret_cast<const stbi_uc *>(source.pcData);
        stbi_uc *pixels = stbi_load_from_memory(bytes, static_cast<int>(source.mWidth), &width,
                                                &height, &sourceChannels, 4);
        if (pixels == nullptr) {
            return false;
        }
        std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> ownedPixels(pixels, stbi_image_free);
        if (width <= 0 || height <= 0) {
            return false;
        }
        texture.width = static_cast<std::uint32_t>(width);
        texture.height = static_cast<std::uint32_t>(height);
        texture.channels = 4;
        const auto byteCount =
            static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
        texture.pixels.assign(pixels, pixels + byteCount);
        return true;
    }

    texture.width = source.mWidth;
    texture.height = source.mHeight;
    texture.channels = 4;
    const std::uint64_t pixelCount = static_cast<std::uint64_t>(source.mWidth) * source.mHeight;
    if (pixelCount > std::numeric_limits<std::size_t>::max() / 4) {
        return false;
    }
    texture.pixels.reserve(static_cast<std::size_t>(pixelCount) * 4);
    for (std::uint64_t index = 0; index < pixelCount; ++index) {
        texture.pixels.push_back(source.pcData[index].r);
        texture.pixels.push_back(source.pcData[index].g);
        texture.pixels.push_back(source.pcData[index].b);
        texture.pixels.push_back(source.pcData[index].a);
    }
    return true;
}

AssetId loadMaterialTexture(const aiScene &scene, const aiMaterial &material,
                            const std::filesystem::path &modelPath, AssetStore &assetStore,
                            std::uint32_t materialIndex, aiTextureType textureType,
                            aiTextureType fallbackType = aiTextureType_NONE) {
    aiString texturePath;
    if (material.GetTexture(textureType, 0, &texturePath) != AI_SUCCESS) {
        if (fallbackType == aiTextureType_NONE ||
            material.GetTexture(fallbackType, 0, &texturePath) != AI_SUCCESS) {
            return {};
        }
    }

    const std::string pathString = texturePath.C_Str();
    const AssetId textureId =
        AssetId::fromUri(modelPath.lexically_normal().generic_string() + "#texture/" + pathString);
    if (assetStore.findTexture(textureId) != nullptr) {
        return textureId;
    }

    TextureAsset texture;
    texture.id = textureId;
    texture.name = modelPath.filename().string() + " texture " + std::to_string(materialIndex);
    bool loaded = false;
    if (pathString.starts_with('*')) {
        const aiTexture *embedded = scene.GetEmbeddedTexture(pathString.c_str());
        loaded = embedded != nullptr && loadEmbeddedTexture(*embedded, texture);
    } else {
        std::filesystem::path imagePath(pathString);
        if (imagePath.is_relative()) {
            imagePath = modelPath.parent_path() / imagePath;
        }
        texture.name = imagePath.filename().string();
        loaded = loadTexturePixels(imagePath, texture);
    }

    if (!loaded) {
        spdlog::warn(
            "Could not load texture '{}' referenced by '{}'; material will use its base color",
            pathString, modelPath.string());
        return {};
    }

    assetStore.addTexture(std::move(texture));
    return textureId;
}

MaterialAsset importMaterial(const aiScene &scene, const aiMaterial &source,
                             const std::filesystem::path &path, AssetStore &assetStore,
                             std::uint32_t index) {
    MaterialAsset material;
    material.id = AssetId::fromUri(makeAssetUri(path, "material", index));
    aiString materialName;
    if (source.Get(AI_MATKEY_NAME, materialName) == AI_SUCCESS) {
        material.name = materialName.C_Str();
    } else {
        material.name = "Material " + std::to_string(index);
    }

    aiColor4D baseColor(1.0F, 1.0F, 1.0F, 1.0F);
    if (aiGetMaterialColor(&source, AI_MATKEY_BASE_COLOR, &baseColor) != AI_SUCCESS) {
        (void)aiGetMaterialColor(&source, AI_MATKEY_COLOR_DIFFUSE, &baseColor);
    }
    material.baseColor = {baseColor.r, baseColor.g, baseColor.b, baseColor.a};
    (void)source.Get(AI_MATKEY_METALLIC_FACTOR, material.metallic);
    (void)source.Get(AI_MATKEY_ROUGHNESS_FACTOR, material.roughness);
    material.metallic = std::clamp(material.metallic, 0.0F, 1.0F);
    material.roughness = std::clamp(material.roughness, 0.0F, 1.0F);
    material.baseColorTexture = loadMaterialTexture(
        scene, source, path, assetStore, index, aiTextureType_BASE_COLOR, aiTextureType_DIFFUSE);
    material.normalTexture = loadMaterialTexture(
        scene, source, path, assetStore, index, aiTextureType_NORMALS, aiTextureType_HEIGHT);
    aiColor3D emission(0.0F, 0.0F, 0.0F);
    if (source.Get(AI_MATKEY_COLOR_EMISSIVE, emission) == AI_SUCCESS) {
        material.emission = {emission.r, emission.g, emission.b};
    }
    material.emissionTexture =
        loadMaterialTexture(scene, source, path, assetStore, index, aiTextureType_EMISSIVE);
    return material;
}

MeshAsset importMesh(const aiMesh &source, AssetId id, const std::string &name) {
    MeshAsset mesh;
    mesh.id = id;
    mesh.name = name;
    mesh.vertices.reserve(source.mNumVertices);
    for (std::uint32_t index = 0; index < source.mNumVertices; ++index) {
        MeshVertex vertex;
        const aiVector3D &position = source.mVertices[index];
        vertex.position = {position.x, position.y, position.z};
        if (source.HasNormals()) {
            const aiVector3D &normal = source.mNormals[index];
            vertex.normal = {normal.x, normal.y, normal.z};
        }
        if (source.HasTextureCoords(0)) {
            const aiVector3D &uv = source.mTextureCoords[0][index];
            vertex.texCoord0 = {uv.x, uv.y};
        }
        if (source.HasVertexColors(0)) {
            const aiColor4D &color = source.mColors[0][index];
            vertex.color = {color.r, color.g, color.b, color.a};
        }
        mesh.vertices.push_back(vertex);
    }

    for (std::uint32_t faceIndex = 0; faceIndex < source.mNumFaces; ++faceIndex) {
        const aiFace &face = source.mFaces[faceIndex];
        if (face.mNumIndices != 3) {
            throw std::runtime_error("Assimp returned a non-triangle face after triangulation");
        }
        for (std::uint32_t index = 0; index < face.mNumIndices; ++index) {
            mesh.indices.push_back(face.mIndices[index]);
        }
    }

    if (mesh.vertices.empty() || mesh.indices.empty()) {
        throw std::runtime_error("Imported glTF mesh has no drawable vertices or triangles");
    }
    return mesh;
}

void appendNodeInstances(const aiNode &node, const glm::mat4 &parentTransform,
                         const std::vector<AssetId> &meshIds,
                         const std::vector<AssetId> &meshMaterialIds, ImportedModel &model) {
    const aiMatrix4x4 &source = node.mTransformation;
    const glm::mat4 nodeTransform(glm::vec4(source.a1, source.b1, source.c1, source.d1),
                                  glm::vec4(source.a2, source.b2, source.c2, source.d2),
                                  glm::vec4(source.a3, source.b3, source.c3, source.d3),
                                  glm::vec4(source.a4, source.b4, source.c4, source.d4));
    const glm::mat4 worldTransform = parentTransform * nodeTransform;

    glm::vec3 scale;
    glm::quat rotation;
    glm::vec3 position;
    glm::vec3 skew;
    glm::vec4 perspective;
    if (!glm::decompose(worldTransform, scale, rotation, position, skew, perspective)) {
        throw std::runtime_error("Could not decompose a glTF node transform");
    }

    for (std::uint32_t index = 0; index < node.mNumMeshes; ++index) {
        const std::uint32_t meshIndex = node.mMeshes[index];
        const AssetId materialId = meshMaterialIds[meshIndex];
        model.meshes.push_back({meshIds[meshIndex], materialId, node.mName.C_Str(), position,
                                glm::normalize(rotation), scale});
    }
    for (std::uint32_t index = 0; index < node.mNumChildren; ++index) {
        appendNodeInstances(*node.mChildren[index], worldTransform, meshIds, meshMaterialIds,
                            model);
    }
}

} // namespace

ImportedModel GltfImporter::load(const std::filesystem::path &path, AssetStore &assetStore) const {
    const std::string extension = path.extension().string();
    if (extension != ".gltf" && extension != ".glb" && extension != ".GLTF" &&
        extension != ".GLB") {
        throw std::invalid_argument("Model importer accepts .gltf and .glb files");
    }

    Assimp::Importer importer;
    constexpr unsigned int importFlags =
        aiProcess_Triangulate | aiProcess_GenSmoothNormals | aiProcess_JoinIdenticalVertices |
        aiProcess_ImproveCacheLocality | aiProcess_ValidateDataStructure;
    const aiScene *source = importer.ReadFile(path.string(), importFlags);
    if (source == nullptr || source->mRootNode == nullptr) {
        throw std::runtime_error("Failed to import '" + path.string() +
                                 "': " + importer.GetErrorString());
    }
    if (source->mNumMeshes == 0) {
        throw std::runtime_error("glTF file contains no meshes: " + path.string());
    }

    std::vector<AssetId> materialIds;
    materialIds.reserve(source->mNumMaterials);
    for (std::uint32_t index = 0; index < source->mNumMaterials; ++index) {
        MaterialAsset material =
            importMaterial(*source, *source->mMaterials[index], path, assetStore, index);
        materialIds.push_back(material.id);
        if (assetStore.findMaterial(material.id) == nullptr) {
            assetStore.addMaterial(std::move(material));
        }
    }
    if (materialIds.empty()) {
        MaterialAsset defaultMaterial;
        defaultMaterial.id =
            AssetId::fromUri(path.lexically_normal().generic_string() + "#material/default");
        defaultMaterial.name = "Default Material";
        materialIds.push_back(defaultMaterial.id);
        assetStore.addMaterial(std::move(defaultMaterial));
    }

    std::vector<AssetId> meshIds;
    std::vector<AssetId> meshMaterialIds;
    meshIds.reserve(source->mNumMeshes);
    meshMaterialIds.reserve(source->mNumMeshes);
    for (std::uint32_t index = 0; index < source->mNumMeshes; ++index) {
        const AssetId id = AssetId::fromUri(makeAssetUri(path, "mesh", index));
        const aiMesh &sourceMesh = *source->mMeshes[index];
        const std::string name = sourceMesh.mName.length > 0 ? sourceMesh.mName.C_Str()
                                                             : "Mesh " + std::to_string(index);
        if (assetStore.findMesh(id) == nullptr) {
            assetStore.addMesh(importMesh(sourceMesh, id, name));
        }
        meshIds.push_back(id);
        meshMaterialIds.push_back(sourceMesh.mMaterialIndex < materialIds.size()
                                      ? materialIds[sourceMesh.mMaterialIndex]
                                      : materialIds.front());
    }

    ImportedModel model;
    model.sourcePath = path;
    appendNodeInstances(*source->mRootNode, glm::mat4(1.0F), meshIds, meshMaterialIds, model);
    if (model.meshes.empty()) {
        throw std::runtime_error("glTF scene has no mesh instances: " + path.string());
    }

    spdlog::info("Imported '{}' with {} mesh instance(s) and {} material(s)", path.string(),
                 model.meshes.size(), materialIds.size());
    return model;
}

} // namespace syeagine::assets
