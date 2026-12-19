#include "resources/resources.hpp"

#include "core/files.hpp"

#include "renderer/cube.hpp"
#include "renderer/grid.hpp"
#include "renderer/materials.hpp"
#include "renderer/mesh.hpp"
#include "renderer/preview.hpp"
#include "renderer/render_debug.hpp"
#include "renderer/render_passes.hpp"
#include "renderer/vulkan.hpp"

#include <string.h> // for strrchr, strcmp

#include <stb_image.h>

#include <fastgltf/core.hpp>
#include <fastgltf/glm_element_traits.hpp>
#include <fastgltf/tools.hpp>
#include <fastgltf/types.hpp>

#if DEBUG
#include <imgui_impl_vulkan.h>
#endif

using std::string;

namespace fg = fastgltf;
namespace fs = std::filesystem;

static VkFilter get_vk_filter(int gltf_filter) {
  switch (gltf_filter) {
  case 9728:
    return VK_FILTER_NEAREST; // NEAREST
  case 9729:
    return VK_FILTER_LINEAR; // LINEAR
  // For minFilter values that include mipmaps, we still need to pick
  // a base filter for the minFilter field.
  case 9984: // NEAREST_MIPMAP_NEAREST
  case 9986: // NEAREST_MIPMAP_LINEAR
    return VK_FILTER_NEAREST;
  case 9985: // LINEAR_MIPMAP_NEAREST
  case 9987: // LINEAR_MIPMAP_LINEAR
  default:
    return VK_FILTER_LINEAR;
  }
}

static VkSamplerMipmapMode get_vk_mipmap_mode(int gltf_min_filter) {
  switch (gltf_min_filter) {
  case 9984: // NEAREST_MIPMAP_NEAREST
  case 9985: // LINEAR_MIPMAP_NEAREST
    return VK_SAMPLER_MIPMAP_MODE_NEAREST;
  case 9986: // NEAREST_MIPMAP_LINEAR
  case 9987: // LINEAR_MIPMAP_LINEAR
  default:
    return VK_SAMPLER_MIPMAP_MODE_LINEAR;
  }
}

static VkSamplerAddressMode get_vk_address_mode(int gltf_wrap) {
  switch (gltf_wrap) {
  case 33071:
    return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  case 33648:
    return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
  case 10497:
  default:
    return VK_SAMPLER_ADDRESS_MODE_REPEAT;
  }
}

static ImageResource* get_image_with_uri(Resources*  resources,
                                         const char* uri) {
  // strip uri to last folder + file + filetype
  // e.g. "assets/textures/rock.png" -> "textures/rock.png"
  const char* str_id = uri;

  const char* last_slash = strrchr(uri, '/');
  if (last_slash) {
    // Walk back from the last '/' until we hit another '/' (or the start).
    // `p` will end up pointing at the first char of the last folder name.
    const char* p = last_slash;
    while (p > uri && *(p - 1) != '/') {
      --p;
    }
    str_id = p;
  }

  ImageResource* image = nullptr;
  for (uint32_t i = 0; i < resources->image_pool.count; ++i) {
    if (resources->image_pool.alive[i]) {
      ImageResource* data = &resources->image_pool.data[i];

      if (strcmp(data->str_id, str_id) == 0) {
        image = data;
        break;
      }
    }
  }
  ASSERT(image, "IMAGE RESOURCE NOT FOUND WITH URI: %s", uri);
  return image;
}

void init_resources(MemoryArenas arenas,
                    Resources*   resources,
                    Renderer*    renderer) {
  // Init images
  {
    pool_init(&resources->image_pool);

    for (std::size_t i = 0; i < asset_image_registry_count; i++) {
      const image_asset_entry& entry = asset_image_registry[i];

      int width    = 0;
      int height   = 0;
      int channels = 0; // will be overwritten to 4 by stbi_load

      // Always request RGBA, stbi_load will convert the source format for us
      // We have to do this because Vulkan driver has poor 24-bit image support
      stbi_uc* pixels =
          stbi_load(entry.path, &width, &height, &channels, STBI_rgb_alpha);

      ASSERT(pixels, "FAILED TO LOAD TEXTURE: %s", entry.path);
      if (!pixels) {
        continue;
      }

      ASSERT(width > 0, "");
      ASSERT(height > 0, "");
      ASSERT(channels >= 1 && channels <= 4, "BAD CHANNEL COUNT %d", channels);
      if (width <= 0 || height <= 0 || channels < 1 || channels > 4) {
        stbi_image_free(pixels);
        continue;
      }

      PoolHandle     handle   = pool_create(&resources->image_pool);
      ImageResource* resource = pool_get(&resources->image_pool, handle);

      // Set resouce ID
      {
        resource->handle  = handle;
        resource->enum_id = entry.id;
        resource->str_id  = entry.key;
      }

      // Create image
      {
        RendererVkImage* vk_image = &resource->vk_image;
        RendererVkView*  vk_view  = &resource->vk_view;

        const VkFormat image_format     = VK_FORMAT_R8G8B8A8_UNORM;
        const int      desired_channels = STBI_rgb_alpha; // 4

        RendererVkImageInfo info = {
            .data = pixels,
            // Size must use desired_channels (4), not the source file's channel count
            .size   = (size_t)width * (size_t)height * (size_t)desired_channels,
            .width  = (uint32_t)width,
            .height = (uint32_t)height,
            .format = image_format,
        };
        vk_create_image(&info, vk_image);

        RendererVkViewInfo view_info = {
            .img    = vk_image,
            .format = image_format,
        };
        vk_create_view(&view_info, vk_view);

        resource->width    = width;
        resource->height   = height;
        resource->channels = channels;

        // LOG_INF("LOADED IMAGE: %s", entry.key);
      }

      stbi_image_free(pixels);
    }
  }

  // Init shaders
  {
    pool_init(&resources->shader_pool);

    // Asset registry
    {
      for (std::size_t i = 0; i < asset_shader_registry_count; i++) {
        const shader_asset_entry& entry  = asset_shader_registry[i];
        PoolHandle                handle = pool_create(&resources->shader_pool);
        ShaderResource* resource = pool_get(&resources->shader_pool, handle);

        // Set resouce ID
        {
          resource->handle  = handle;
          resource->enum_id = entry.id;
          resource->str_id  = entry.key;
        }

        // Create shader
        {
          size_t    vert_spv_size = 0;
          uint32_t* vert_spv      = nullptr;
          size_t    frag_spv_size = 0;
          uint32_t* frag_spv      = nullptr;
          size_t    comp_spv_size = 0;
          uint32_t* comp_spv      = nullptr;

          if (entry.vert_path != nullptr) {
            vert_spv =
                read_spv_file(arenas.temp, entry.vert_path, &vert_spv_size);
          }

          if (entry.frag_path != nullptr) {
            frag_spv =
                read_spv_file(arenas.temp, entry.frag_path, &frag_spv_size);
          }

          if (entry.comp_path != nullptr) {
            comp_spv =
                read_spv_file(arenas.temp, entry.comp_path, &comp_spv_size);
          }

          if (!comp_spv) {
            ASSERT(entry.vert_path, "");
            ASSERT(entry.frag_path, "");
            ASSERT(vert_spv, "");
            ASSERT(frag_spv, "");
            ASSERT(vert_spv_size > 0, "");
            ASSERT(frag_spv_size > 0, "");
          } else {
            ASSERT(entry.comp_path, "");
            ASSERT(comp_spv, "");
            ASSERT(comp_spv_size > 0, "");
          }

          RendererVkShaderInfo shader_info = {
              .vs_spirv           = vert_spv,
              .vs_size            = vert_spv_size,
              .fs_spirv           = frag_spv,
              .fs_size            = frag_spv_size,
              .cs_spirv           = comp_spv,
              .cs_size            = comp_spv_size,
              .push_constant_size = sizeof(uint64_t),
          };
          vk_create_shader(&shader_info, &resource->vk_shader);
        }
      }
    }
  }

  // Init materials
  {
    pool_init(&resources->material_pool);

    // Engine materials
    {
      // Default material
      {
        PoolHandle        handle = pool_create(&resources->material_pool);
        MaterialResource* default_material =
            pool_get(&resources->material_pool, handle);

        default_material->handle = handle;
        default_material->str_id = "#ENGINE_MATERIAL_DEFAULT";
        // default_material->enum_id = -1;

        default_material->shader_id = ASSET_SHADERS_MESH;
      }
    }
  }

  // Init meshes and materials
  {
    pool_init(&resources->mesh_pool);

    // Engine meshes
    {
      // Cube mesh
      {
        PoolHandle    handle    = pool_create(&resources->mesh_pool);
        MeshResource* cube_mesh = pool_get(&resources->mesh_pool, handle);

        cube_mesh->handle = handle;
        strcpy(cube_mesh->str_id, "#ENGINE_MESH_CUBE");

        create_cube_mesh(cube_mesh);

        resources->cube_mesh = cube_mesh;
      }
    }

    // GLTF meshes
    {
      // GLTF-resource: contains all resource references that were imported from
      // a GLTF-file
      //
      // MeshResource: contains all of the mesh primitive resource references,
      // contains material slots (generated default materials), (materials and
      // primitives are dedupped)

      for (std::size_t i = 0; i < asset_gltf_registry_count; i++) {
        const gltf_asset_entry& entry = asset_gltf_registry[i];

        fg::Parser parser;
        fg::Asset  asset;

        // Load GLTF
        {
          auto data = fg::GltfDataBuffer::FromPath(entry.path);
          ASSERT(data.error() == fg::Error::None, "COULD NOT READ FILE");
          if (data.error() != fg::Error::None)
            continue;

          auto options = fg::Options::DontRequireValidAssetMember |
                         fg::Options::LoadExternalBuffers |
                         fg::Options::DecomposeNodeMatrices;

          fg::Expected<fg::Asset> result = parser.loadGltfJson(
              data.get(), fs::path(entry.path).parent_path(), options);
          ASSERT(result.error() == fg::Error::None, "LOAD FAILED: %s",
                 fg::getErrorMessage(result.error()).data());
          if (result.error() != fg::Error::None)
            continue;

          asset = std::move(result.get());
        }

        // Parse asset
        {
          // LOG_INF("");
          // LOG_INF("PARSING GLTF ASSET: %s", entry.key);

          for (const fg::Texture& fg_texture : asset.textures) {
            // LOG_INF("fg_texture: %s", fg_texture.name.c_str());
          }

          for (const fg::Image& fg_image : asset.images) {
            // LOG_INF("fg_image: %s", fg_image.name.c_str());
          }

          for (const fg::Mesh& fg_mesh : asset.meshes) {
            // LOG_INF("fg_mesh: %s", fg_mesh.name.c_str());

            // Determine mesh type by prefix STATIC_ etc.
            {
              // TODO:
            }

            PoolHandle    handle = pool_create(&resources->mesh_pool);
            MeshResource* mesh   = pool_get(&resources->mesh_pool, handle);

            // Set resouce ID
            {
              mesh->handle = handle;

              strcpy(mesh->str_id, fg_mesh.name.c_str());
            }

            // Create mesh
            {
              // Temp arena for uploading vertex and index buffer to gpu
              MemoryArenaCheckpoint cp = mem_arena_checkpoint(arenas.temp);

              MeshVertex* mesh_verts       = nullptr;
              uint32_t    num_mesh_verts   = 0;
              uint32_t*   mesh_indices     = nullptr;
              uint32_t    num_mesh_indices = 0;

              mesh_verts   = mem_arena_alloc_array(arenas.temp, MeshVertex,
                                                   MAX_VERTICES_PER_MESH);
              mesh_indices = mem_arena_alloc_array(arenas.temp, uint32_t,
                                                   MAX_INDICES_PER_MESH);

              // Read mesh_verts, mesh_indices and mesh_primitives from fg_mesh
              for (const fg::Primitive& fg_primitive : fg_mesh.primitives) {
                ASSERT(fg_primitive.type == fg::PrimitiveType::Triangles, "");
                if (fg_primitive.type != fg::PrimitiveType::Triangles)
                  continue;

                auto* pos_attr  = fg_primitive.findAttribute("POSITION");
                auto* norm_attr = fg_primitive.findAttribute("NORMAL");
                auto* uv_attr   = fg_primitive.findAttribute("TEXCOORD_0");
                ASSERT(pos_attr != fg_primitive.attributes.end(), "");
                if (pos_attr == fg_primitive.attributes.end())
                  continue;

                fg::Accessor& position_accessor =
                    asset.accessors[pos_attr->accessorIndex];
                size_t base_vertex_idx = num_mesh_verts;
                num_mesh_verts += position_accessor.count;

                // Positions
                fg::iterateAccessorWithIndex<glm::vec3>(
                    asset, position_accessor, [&](glm::vec3 pos, size_t idx) {
                      mesh_verts[base_vertex_idx + idx].pos = pos;
                    });

                // Normals
                if (norm_attr != fg_primitive.attributes.end()) {
                  fg::Accessor& normal_accessor =
                      asset.accessors[norm_attr->accessorIndex];
                  fg::iterateAccessorWithIndex<glm::vec3>(
                      asset, normal_accessor, [&](glm::vec3 n, size_t idx) {
                        mesh_verts[base_vertex_idx + idx].normal =
                            glm::normalize(n);
                      });
                }

                // UVs
                if (uv_attr != fg_primitive.attributes.end()) {
                  fg::Accessor& uv_accessor =
                      asset.accessors[uv_attr->accessorIndex];
                  fg::iterateAccessorWithIndex<glm::vec2>(
                      asset, uv_accessor, [&](glm::vec2 uv, size_t idx) {
                        mesh_verts[base_vertex_idx + idx].uv = uv;
                      });
                }

                // Indices
                size_t base_indices_idx      = num_mesh_indices;
                size_t num_primitive_indices = 0;
                if (fg_primitive.indicesAccessor.has_value()) {
                  fg::Accessor& indices_accessor =
                      asset.accessors[fg_primitive.indicesAccessor.value()];
                  num_primitive_indices = indices_accessor.count;
                  num_mesh_indices += indices_accessor.count;

                  fg::iterateAccessorWithIndex<uint32_t>(
                      asset, indices_accessor, [&](uint32_t idx, size_t k) {
                        mesh_indices[base_indices_idx + k] = idx;
                      });
                }

                // Primitives
                MeshPrimitive* mesh_primitive =
                    &mesh->primitives[mesh->num_primitives++];
                mesh_primitive->material_idx  = 0; // TEMPORARY
                mesh_primitive->vertex_offset = (uint32_t)base_vertex_idx;
                mesh_primitive->vertex_count =
                    (uint32_t)position_accessor.count;
                mesh_primitive->index_offset = (uint32_t)base_indices_idx;
                mesh_primitive->index_count  = (uint32_t)num_primitive_indices;
              }

              // Calcuate bbox
              {
                glm::vec3 min = glm::vec3(FLT_MAX);
                glm::vec3 max = glm::vec3(-FLT_MAX);

                for (uint32_t i = 0; i < num_mesh_verts; i++) {
                  const glm::vec3& pos = mesh_verts[i].pos;
                  min                  = glm::min(min, pos);
                  max                  = glm::max(max, pos);
                }

                mesh->bbox_min = min;
                mesh->bbox_max = max;
              }

              // Upload mesh data
              {
                // TODO: Get info about if this mesh is static or dynamic

                // Must be dynamic eather way because we need to read the data
                // if we wish to create physics shapes from it later?

                RendererVkBufferInfo vert_info = {
                    .data = mesh_verts,
                    .size = sizeof(MeshVertex) * num_mesh_verts,
                    .type = ENGINE_VK_BUFFER_DYNAMIC,
                };
                vk_create_buffer(&vert_info, &mesh->vk_vert_buf);

                RendererVkBufferInfo idx_info = {
                    .data = mesh_indices,
                    .size = sizeof(uint32_t) * num_mesh_indices,
                    .type = ENGINE_VK_BUFFER_DYNAMIC,
                };
                vk_create_buffer(&idx_info, &mesh->vk_idx_buf);

                mesh->num_vertices = num_mesh_verts;
                mesh->num_indices  = num_mesh_indices;
              }

              mem_arena_restore(cp);
            }
          }
        }
      }
    }
  }

  create_debug_resources(resources, &renderer->resources);
  create_render_pass_resources(&renderer->resources, 800, 600);
  create_material_resources(&renderer->resources);
  create_mesh_resources(resources, &renderer->resources);
  create_grid_resources(resources, &renderer->resources);
  create_preview_resources(resources, &renderer->resources);
}

void shut_resources(Resources* resources, Renderer* renderer) {
  destroy_preview_resources(&renderer->resources);
  destroy_grid_resources(&renderer->resources);
  destroy_mesh_resources(&renderer->resources);
  destroy_material_resources(&renderer->resources);
  destroy_render_pass_resources(&renderer->resources);
  destroy_debug_resources(&renderer->resources);

  // Shut meshes
  {
    for (uint32_t i = 0; i < resources->mesh_pool.count; ++i) {
      if (resources->mesh_pool.alive[i]) {
        MeshResource* mesh = &resources->mesh_pool.data[i];
        vk_destroy_buffer(&mesh->vk_vert_buf);
        vk_destroy_buffer(&mesh->vk_idx_buf);

#if DEBUG
        if (mesh->preview_vk_image.vk_image != VK_NULL_HANDLE)
          vk_destroy_image(&mesh->preview_vk_image);
        if (mesh->preview_vk_view.vk_view != VK_NULL_HANDLE)
          vk_destroy_view(&mesh->preview_vk_view);
        if (mesh->preview_imgui_tex != VK_NULL_HANDLE) {
          ImGui_ImplVulkan_RemoveTexture(mesh->preview_imgui_tex);
        }
#endif
      }
    }

    pool_shut(&resources->mesh_pool);
  }

  // Shut materials
  {
    pool_shut(&resources->material_pool);
  }

  // Shut shaders
  {
    for (uint32_t i = 0; i < resources->shader_pool.count; ++i) {
      if (resources->shader_pool.alive[i]) {
        vk_destroy_shader(&resources->shader_pool.data[i].vk_shader);
      }
    }

    pool_shut(&resources->shader_pool);
  }

  // Shut images
  {
    for (uint32_t i = 0; i < resources->image_pool.count; ++i) {
      if (resources->image_pool.alive[i]) {
        ImageResource* image = &resources->image_pool.data[i];
        vk_destroy_image(&image->vk_image);
        vk_destroy_view(&image->vk_view);
      }
    }
    pool_shut(&resources->image_pool);
  }
}

ShaderResource* get_shader(Resources* r, asset_shader_id id) {
  ShaderResource* shader = nullptr;
  for (uint32_t i = 0; i < r->shader_pool.count; ++i) {
    if (r->shader_pool.alive[i]) {
      ShaderResource* data = &r->shader_pool.data[i];
      if (data->enum_id == id) {
        shader = data;
        break;
      }
    }
  }
  ASSERT(shader, "SHADER RESOURCE NOT FOUND WITH ID: %i", id);
  return shader;
}
