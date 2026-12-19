#include "asset_registry/asset_registry.hpp"

const shader_asset_entry asset_shader_registry[] = {
    {ASSET_SHADERS_DEBUG, "shaders/debug", "C:/Users/Elias/source/repos/personal/env_test/assets/generated/shaders/debug.vert.spv", "C:/Users/Elias/source/repos/personal/env_test/assets/generated/shaders/debug.frag.spv", nullptr},
    {ASSET_SHADERS_GRID, "shaders/grid", "C:/Users/Elias/source/repos/personal/env_test/assets/generated/shaders/grid.vert.spv", "C:/Users/Elias/source/repos/personal/env_test/assets/generated/shaders/grid.frag.spv", nullptr},
    {ASSET_SHADERS_MESH, "shaders/mesh", "C:/Users/Elias/source/repos/personal/env_test/assets/generated/shaders/mesh.vert.spv", "C:/Users/Elias/source/repos/personal/env_test/assets/generated/shaders/mesh.frag.spv", nullptr},
    {ASSET_SHADERS_PREVIEW, "shaders/preview", "C:/Users/Elias/source/repos/personal/env_test/assets/generated/shaders/preview.vert.spv", "C:/Users/Elias/source/repos/personal/env_test/assets/generated/shaders/preview.frag.spv", nullptr},
};

const std::size_t asset_shader_registry_count = sizeof(asset_shader_registry) / sizeof(asset_shader_registry[0]);

const image_asset_entry asset_image_registry[] = {
    {ASSET_BLENDER_UNTITLED_1_PNG, "blender/Untitled(1).png", "C:/Users/Elias/source/repos/personal/env_test/assets/blender/Untitled(1).png"},
    {ASSET_BLENDER_UNTITLED_PNG, "blender/Untitled.png", "C:/Users/Elias/source/repos/personal/env_test/assets/blender/Untitled.png"},
    {ASSET_SPRITES_BITCRAWL_PNG, "sprites/bitcrawl.png", "C:/Users/Elias/source/repos/personal/env_test/assets/sprites/bitcrawl.png"},
};

const std::size_t asset_image_registry_count = sizeof(asset_image_registry) / sizeof(asset_image_registry[0]);

const gltf_asset_entry asset_gltf_registry[] = {
    {ASSET_PROTOTYPING_PROTOTYPE_BLOCKS_GLTF, "prototyping/prototype_blocks.gltf", "C:/Users/Elias/source/repos/personal/env_test/assets/prototyping/prototype_blocks.gltf"},
};

const std::size_t asset_gltf_registry_count = sizeof(asset_gltf_registry) / sizeof(asset_gltf_registry[0]);

const scene_asset_entry asset_scene_registry[1] = {};
const std::size_t asset_scene_registry_count = 0;

const asset_asset_entry asset_asset_registry[1] = {};
const std::size_t asset_asset_registry_count = 0;

const prefab_asset_entry asset_prefab_registry[1] = {};
const std::size_t asset_prefab_registry_count = 0;

const node_asset_entry asset_node_registry[1] = {};
const std::size_t asset_node_registry_count = 0;

