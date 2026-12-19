#pragma once

#include <cstddef>

enum asset_shader_id {
    ASSET_SHADERS_DEBUG,
    ASSET_SHADERS_GRID,
    ASSET_SHADERS_MESH,
    ASSET_SHADERS_PREVIEW,
    ASSET_SHADER_NUM
};

struct shader_asset_entry {
    asset_shader_id id;
    const char* key;
    const char* vert_path;  // from .vert.spv, may be nullptr
    const char* frag_path;  // from .frag.spv, may be nullptr
    const char* comp_path;  // from .comp.spv, may be nullptr
};

extern const shader_asset_entry asset_shader_registry[];
extern const std::size_t asset_shader_registry_count;

enum asset_image_id {
    ASSET_BLENDER_UNTITLED_1_PNG,
    ASSET_BLENDER_UNTITLED_PNG,
    ASSET_SPRITES_BITCRAWL_PNG,
    ASSET_IMAGE_NUM
};

struct image_asset_entry {
    asset_image_id id;
    const char* key;
    const char* path;
};

extern const image_asset_entry asset_image_registry[];
extern const std::size_t asset_image_registry_count;

enum asset_gltf_id {
    ASSET_PROTOTYPING_PROTOTYPE_BLOCKS_GLTF,
    ASSET_GLTF_NUM
};

struct gltf_asset_entry {
    asset_gltf_id id;
    const char* key;
    const char* path;
};

extern const gltf_asset_entry asset_gltf_registry[];
extern const std::size_t asset_gltf_registry_count;

enum asset_scene_id {
    ASSET_SCENE_NUM
};

struct scene_asset_entry {
    asset_scene_id id;
    const char* key;
    const char* path;
};

extern const scene_asset_entry asset_scene_registry[];
extern const std::size_t asset_scene_registry_count;

enum asset_asset_id {
    ASSET_ASSET_NUM
};

struct asset_asset_entry {
    asset_asset_id id;
    const char* key;
    const char* path;
};

extern const asset_asset_entry asset_asset_registry[];
extern const std::size_t asset_asset_registry_count;

enum asset_prefab_id {
    ASSET_PREFAB_NUM
};

struct prefab_asset_entry {
    asset_prefab_id id;
    const char* key;
    const char* path;
};

extern const prefab_asset_entry asset_prefab_registry[];
extern const std::size_t asset_prefab_registry_count;

enum asset_node_id {
    ASSET_NODE_NUM
};

struct node_asset_entry {
    asset_node_id id;
    const char* key;
    const char* path;
};

extern const node_asset_entry asset_node_registry[];
extern const std::size_t asset_node_registry_count;

