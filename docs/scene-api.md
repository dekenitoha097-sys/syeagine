# Guide de création de scènes Syeagine

Ce guide décrit l’API disponible dans le projet aujourd’hui. Il sera complété au
fur et à mesure de l’évolution du moteur. L’exemple complet est
[`examples/scene3d/main.cpp`](../examples/scene3d/main.cpp).

## Ce qui est disponible

- créer, retrouver, parcourir et supprimer des entités ;
- modifier leur position, rotation et échelle ;
- associer un mesh et un matériau à une entité ;
- enregistrer des meshes, matériaux et textures dans un `AssetStore` ;
- importer des fichiers `.gltf` et `.glb` ;
- définir des matériaux metallic/roughness avec émission et textures de base, normale et émission ;
- ajouter des lumières directionnelles, ponctuelles et spot à une entité ;
- créer une caméra et calculer sa projection ;
- envoyer buffers, textures et commandes de dessin au RHI OpenGL.

Il n’existe pas encore de fonction unique comme `DrawModel()` qui prépare et dessine
toute la scène. L’application prépare les ressources GPU, puis parcourt les entités
et envoie les commandes de dessin. La démo `scene3d` montre ce cycle.

## 1. Créer une scène et son stockage d’assets

```cpp
#include "assets/asset_store.hpp"
#include "assets/gltf_importer.hpp"
#include "scene/scene.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <utility>

syeagine::scene::Scene scene;
syeagine::assets::AssetStore assets;
const auto cubeId = syeagine::assets::AssetId::fromUri("example/cube");
```

`AssetId::fromUri()` crée un identifiant stable à partir d’une chaîne. Choisis une
chaîne distincte par asset. Pour identifier un fichier, utilise
`AssetId::fromPath(path)`, qui normalise son chemin.

## 2. Créer un mesh procédural

Chaque sommet contient position, normale, UV et couleur. Voici un triangle coloré :

```cpp
syeagine::assets::MeshAsset mesh;
mesh.id = cubeId;
mesh.name = "Triangle";
mesh.vertices = {
    {{-0.5F, 0.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, {0.0F, 0.0F}, {1.0F, 0.2F, 0.2F, 1.0F}},
    {{ 0.5F, 0.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, {1.0F, 0.0F}, {0.2F, 1.0F, 0.2F, 1.0F}},
    {{ 0.0F, 1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, {0.5F, 1.0F}, {0.2F, 0.2F, 1.0F, 1.0F}},
};
mesh.indices = {0, 1, 2};
assets.addMesh(std::move(mesh));
```

`addMesh()` vérifie l’identifiant, les sommets et les indices. Un mesh destiné à
`drawIndexed()` doit avoir des indices valides.

## 3. Créer un matériau et une entité

```cpp
const auto materialId = syeagine::assets::AssetId::fromUri("example/material/red");
syeagine::assets::MaterialAsset material;
material.id = materialId;
material.name = "Red";
material.baseColor = {1.0F, 0.15F, 0.1F, 1.0F};
material.metallic = 0.0F;
material.roughness = 0.8F;
assets.addMaterial(std::move(material));

const auto entityId = scene.createEntity("Triangle rouge");
auto *entity = scene.findEntity(entityId);
entity->transform.position = {0.0F, 1.0F, 0.0F};
entity->transform.rotation = glm::angleAxis(glm::radians(30.0F), glm::vec3(0, 1, 0));
entity->transform.scale = {1.0F, 1.0F, 1.0F};
entity->meshRenderer = syeagine::scene::MeshRendererComponent{cubeId, materialId};
```

`Transform::matrix()` calcule translation × rotation × échelle. Le composant
`MeshRendererComponent` stocke les identifiants du mesh et du matériau.
`metallic`, `roughness` et `emission` sont évalués par le shader PBR de `scene3d`.
Les facteurs de couleur sont linéaires ; les textures de base et d’émission sont
chargées en sRGB, tandis que les normales restent en espace linéaire.

Les matériaux peuvent également référencer `baseColorTexture`, `normalTexture` et
`emissionTexture`. Le shader applique une BRDF Cook–Torrance et un tone mapping
exponentiel avec conversion de sortie approximée en sRGB. Le normal mapping construit
sa base tangentielle à partir des dérivées de position et d’UV.

## Lumières

Une entité peut porter un composant `DirectionalLightComponent`, `PointLightComponent`
ou `SpotLightComponent`. Les lumières ponctuelles et spot utilisent la position de
l’entité. La démo accepte actuellement une lumière de chaque type et utilise une
couleur ambiante uniforme comme environnement simple. Il n’y a pas encore d’ombres,
d’IBL ni de gestion HDR de l’exposition.

Pour gérer les entités, l’API fournit aussi :

```cpp
auto *found = scene.findEntity(entityId);
const bool removed = scene.destroyEntity(entityId);
for (const auto &current : scene.entities()) {
    // examiner les entités de la scène
}
```

## 4. Importer un modèle glTF ou GLB

```cpp
syeagine::assets::GltfImporter importer;
const auto model = importer.load("assets/extra.glb", assets);

for (const auto &instance : model.meshes) {
    const auto importedEntityId = scene.createEntity(instance.name);
    auto *importedEntity = scene.findEntity(importedEntityId);
    importedEntity->transform.position = instance.position;
    importedEntity->transform.rotation = instance.rotation;
    importedEntity->transform.scale = instance.scale;
    importedEntity->meshRenderer =
        syeagine::scene::MeshRendererComponent{instance.mesh, instance.material};
}
```

`load()` ajoute dans `assets` les données CPU qu’il peut importer et retourne les
instances de mesh avec leurs transformations de nœuds. Il faut ensuite créer les
ressources GPU pour les dessiner.

## 5. Ajouter une caméra

```cpp
const auto cameraId = scene.createEntity("Camera");
auto *cameraEntity = scene.findEntity(cameraId);
cameraEntity->transform.position = {4.0F, 3.0F, 6.0F};
cameraEntity->camera = syeagine::scene::CameraComponent{};

const float aspect = static_cast<float>(framebufferWidth) /
                     static_cast<float>(framebufferHeight);
const glm::mat4 projection = cameraEntity->camera->projection(aspect);
```

La caméra utilise par défaut 60 degrés de champ de vision vertical, un plan proche
à `0.1` et un plan lointain à `1000`. L’application calcule la matrice de vue selon
sa logique de caméra. `examples/scene3d/free_camera.hpp` contient la caméra libre de
la démo ; elle n’est pas encore une classe publique de l’engine.

## 6. Dessiner la scène avec le RHI

Avant la boucle, l’application crée un device avec
`syeagine::rhi::createRenderDevice()`, charge les shaders et crée un pipeline. Elle
convertit ensuite chaque `MeshAsset` en buffers GPU grâce à
`RenderDevice::createBuffer()`. Les images utilisent `RenderDevice::createTexture()`.

Pour chaque frame, le cycle est :

```cpp
commands->begin();
commands->clearColor(0.08F, 0.10F, 0.14F);
commands->clear();
commands->bindPipeline(*pipeline);

for (const auto &current : scene.entities()) {
    if (!current.meshRenderer) {
        continue;
    }

    // Retrouver les buffers GPU du mesh référencé par current.meshRenderer->mesh.
    // Définir uModel, uView et uProjection avec setUniformMat4().
    // Binder la texture du matériau avec bindTexture() si elle existe.
    // Binder les buffers avec bindVertexBuffer() et bindIndexBuffer().
    // Appeler drawIndexed() avec le nombre d’indices du mesh.
}

commands->end();
device->present();
```

Le pipeline décrit le format des sommets. Les emplacements doivent correspondre
aux entrées du shader. Dans `scene3d`, position utilise `0`, couleur `1`, UV `2` et
normale `3`.
La préparation GPU et cette boucle sont encore gérées par l’application ; l’API
n’a pas encore de renderer de scène automatique.

## Référence rapide

| Besoin | Fonction ou donnée |
| --- | --- |
| Créer une entité | `scene.createEntity(name)` |
| Retrouver une entité | `scene.findEntity(id)` |
| Supprimer une entité | `scene.destroyEntity(id)` |
| Parcourir la scène | `scene.entities()` |
| Modifier un objet | `entity->transform.position / rotation / scale` |
| Calculer la matrice modèle | `entity->transform.matrix()` |
| Associer un mesh | `entity->meshRenderer = MeshRendererComponent{meshId, materialId}` |
| Enregistrer un mesh | `assets.addMesh(mesh)` |
| Importer glTF / GLB | `GltfImporter{}.load(path, assets)` |
| Ajouter une caméra | `entity->camera = CameraComponent{}` |
| Calculer la projection | `entity->camera->projection(aspect)` |
