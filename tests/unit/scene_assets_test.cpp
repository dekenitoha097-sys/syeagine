#include "assets/asset_store.hpp"
#include "assets/gltf_importer.hpp"
#include "scene/scene.hpp"

#include <exception>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

int main() {
    try {
        using namespace syeagine;

        const assets::AssetId firstPath =
            assets::AssetId::fromPath("assets/models/../models/cube.glb");
        const assets::AssetId normalizedPath = assets::AssetId::fromPath("assets/models/cube.glb");
        if (firstPath != normalizedPath || !firstPath) {
            std::cerr << "Asset IDs are not stable for normalized paths\n";
            return 1;
        }

        assets::AssetStore assets;
        assets::MeshAsset mesh;
        mesh.id = firstPath;
        mesh.name = "test mesh";
        mesh.vertices.push_back({});
        assets.addMesh(std::move(mesh));
        if (assets.findMesh(firstPath) == nullptr) {
            std::cerr << "Asset store did not return its registered mesh\n";
            return 1;
        }

        scene::Scene scene;
        const scene::EntityId entityId = scene.createEntity("camera entity");
        auto *entity = scene.findEntity(entityId);
        if (entity == nullptr || entity->name != "camera entity") {
            std::cerr << "Scene did not find its created entity\n";
            return 1;
        }
        entity->transform.position.x = 2.0F;
        entity->camera = scene::CameraComponent{};
        entity->meshRenderer = scene::MeshRendererComponent{firstPath, {}};
        if (entity->transform.matrix()[3].x != 2.0F ||
            entity->camera->projection(16.0F / 9.0F)[0][0] == 0.0F) {
            std::cerr << "Scene component transforms or camera projection are invalid\n";
            return 1;
        }
        if (!scene.destroyEntity(entityId) || scene.findEntity(entityId) != nullptr) {
            std::cerr << "Scene did not destroy its entity\n";
            return 1;
        }

        assets::AssetStore importedAssets;
        const auto imported = assets::GltfImporter{}.load(
            std::filesystem::path(SYEAGINE_TEST_ASSET_DIR) / "gltf/test_triangle.gltf",
            importedAssets);
        if (imported.meshes.size() != 1 || imported.meshes.front().name != "TestTriangle") {
            std::cerr << "glTF importer did not preserve the mesh node instance\n";
            return 1;
        }
        const auto *importedMesh = importedAssets.findMesh(imported.meshes.front().mesh);
        if (importedMesh == nullptr || importedMesh->vertices.size() != 3 ||
            importedMesh->indices.size() != 3 ||
            imported.meshes.front().position != glm::vec3(1.0F, 2.0F, 3.0F)) {
            std::cerr << "glTF importer returned incorrect triangle data or transform\n";
            return 1;
        }
    } catch (const std::exception &error) {
        std::cerr << "Scene/assets test failed: " << error.what() << '\n';
        return 1;
    }

    return 0;
}
